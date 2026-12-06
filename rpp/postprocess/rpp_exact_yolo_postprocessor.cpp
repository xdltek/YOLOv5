#include "rpp_exact_yolo_postprocessor.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>

namespace
{
struct Candidate
{
    float left = 0.0F;
    float top = 0.0F;
    float right = 0.0F;
    float bottom = 0.0F;
    float confidence = 0.0F;
    int class_id = -1;
};

float bf16_to_float(std::uint16_t value)
{
    const std::uint32_t bits = static_cast<std::uint32_t>(value) << 16;
    float result = 0.0F;
    std::memcpy(&result, &bits, sizeof(result));
    return result;
}

float iou(const Candidate& left, const Candidate& right)
{
    const float intersection_width = std::max(
        0.0F, std::min(left.right, right.right) - std::max(left.left, right.left));
    const float intersection_height = std::max(
        0.0F, std::min(left.bottom, right.bottom) - std::max(left.top, right.top));
    const float intersection = intersection_width * intersection_height;
    const float left_area = std::max(0.0F, left.right - left.left) *
                            std::max(0.0F, left.bottom - left.top);
    const float right_area = std::max(0.0F, right.right - right.left) *
                             std::max(0.0F, right.bottom - right.top);
    const float union_area = left_area + right_area - intersection;
    return union_area > 0.0F ? intersection / union_area : 0.0F;
}

class OwnedStream
{
public:
    OwnedStream(rtStream_t stream, bool owned) : stream_(stream), owned_(owned) {}
    ~OwnedStream() { if (owned_ && stream_ != nullptr) rtStreamDestroy(stream_); }
private:
    rtStream_t stream_ = nullptr;
    bool owned_ = false;
};
}

RppExactYoloPostprocessor::~RppExactYoloPostprocessor()
{
    releaseResources();
}

bool RppExactYoloPostprocessor::init(const RppYoloPostprocessConfig& config)
{
    releaseResources();
    if (config.output_rows <= 0 || config.output_dimensions != config.class_count +
            (config.has_box_confidence ? 5 : 4) || config.class_count <= 0 ||
        config.max_output_boxes <= 0 || config.output_is_fp32) {
        std::cerr << "Invalid exact BF16 YOLO postprocess configuration.\n";
        return false;
    }
    config_ = config;
    rows_bytes_ = static_cast<std::size_t>(config_.output_rows) *
                  static_cast<std::size_t>(config_.output_dimensions) *
                  sizeof(std::uint16_t);
    if (rtHostAlloc(&rows_host_, rows_bytes_, 0U) != rtSuccess ||
        rtEventCreateWithFlags(&d2h_start_event_, rtEventEnableTiming) != rtSuccess ||
        rtEventCreateWithFlags(&d2h_end_event_, rtEventEnableTiming) != rtSuccess) {
        releaseResources();
        return false;
    }
    initialized_ = true;
    std::cout << "Using exact NMS fallback: model_N=" << config_.output_rows
              << " input=bf16 transfer=" << rows_bytes_ << " bytes\n";
    return true;
}

bool RppExactYoloPostprocessor::run(const void* yolo_output_device,
                                    const LetterboxInfo& letterbox,
                                    std::vector<Detection>& detections,
                                    rtStream_t stream,
                                    RppPostprocessProfile* profile)
{
    detections.clear();
    if (profile) *profile = RppPostprocessProfile{};
    if (!initialized_ || yolo_output_device == nullptr || letterbox.scale <= 0.0F) return false;
    rtStream_t run_stream = stream;
    const bool owns_stream = run_stream == nullptr;
    if (owns_stream && rtStreamCreate(&run_stream) != rtSuccess) return false;
    OwnedStream owner(run_stream, owns_stream);
    if (rtEventRecord(d2h_start_event_, run_stream) != rtSuccess ||
        rtMemcpyAsync(rows_host_, yolo_output_device, rows_bytes_, rtMemcpyDeviceToHost,
                      run_stream) != rtSuccess ||
        rtEventRecord(d2h_end_event_, run_stream) != rtSuccess ||
        rtEventSynchronize(d2h_end_event_) != rtSuccess) return false;
    float d2h_ms = 0.0F;
    if (rtEventElapsedTime(&d2h_ms, d2h_start_event_, d2h_end_event_) != rtSuccess) return false;

    const auto parse_start = std::chrono::steady_clock::now();
    const auto* rows = static_cast<const std::uint16_t*>(rows_host_);
    std::vector<Candidate> candidates;
    candidates.reserve(static_cast<std::size_t>(config_.output_rows) / 16U);
    const int class_offset = config_.has_box_confidence ? 5 : 4;
    for (int row_index = 0; row_index < config_.output_rows; ++row_index) {
        const std::uint16_t* row = rows +
            static_cast<std::size_t>(row_index) * config_.output_dimensions;
        int class_id = 0;
        float class_score = bf16_to_float(row[class_offset]);
        for (int index = 1; index < config_.class_count; ++index) {
            const float score = bf16_to_float(row[class_offset + index]);
            if (score > class_score) {
                class_score = score;
                class_id = index;
            }
        }
        const float confidence = config_.has_box_confidence
            ? class_score * bf16_to_float(row[4]) : class_score;
        if (!std::isfinite(confidence) || confidence < config_.confidence_threshold) continue;
        const float x = bf16_to_float(row[0]);
        const float y = bf16_to_float(row[1]);
        const float width = bf16_to_float(row[2]);
        const float height = bf16_to_float(row[3]);
        if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(width) ||
            !std::isfinite(height) || width <= 0.0F || height <= 0.0F) continue;
        candidates.push_back({x - width * 0.5F, y - height * 0.5F,
                              x + width * 0.5F, y + height * 0.5F,
                              confidence, class_id});
    }
    std::stable_sort(candidates.begin(), candidates.end(),
                     [](const Candidate& left, const Candidate& right) {
                         return left.confidence > right.confidence;
                     });
    std::vector<Candidate> selected;
    selected.reserve(std::min<std::size_t>(
        candidates.size(), static_cast<std::size_t>(config_.max_output_boxes)));
    for (const Candidate& candidate : candidates) {
        bool suppressed = false;
        for (const Candidate& accepted : selected) {
            if ((config_.agnostic || candidate.class_id == accepted.class_id) &&
                iou(candidate, accepted) > config_.nms_threshold) {
                suppressed = true;
                break;
            }
        }
        if (suppressed) continue;
        selected.push_back(candidate);
        if (selected.size() >= static_cast<std::size_t>(config_.max_output_boxes)) break;
    }

    std::vector<float> records(selected.size() * 6U);
    for (std::size_t index = 0; index < selected.size(); ++index) {
        records[index * 6U] = selected[index].left;
        records[index * 6U + 1U] = selected[index].top;
        records[index * 6U + 2U] = selected[index].right;
        records[index * 6U + 3U] = selected[index].bottom;
        records[index * 6U + 4U] = selected[index].confidence;
        records[index * 6U + 5U] = static_cast<float>(selected[index].class_id);
    }
    rpp_nms_opt::NmsOutputs output{};
    output.selected_detections = records.data();
    output.count = static_cast<std::uint32_t>(selected.size());
    output.capacity = output.count;
    if (!ParseCompactNmsResults(config_, letterbox, output, detections)) return false;
    const double parse_ms = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - parse_start).count();
    if (profile) {
        profile->device_to_host_device_ms = d2h_ms;
        profile->host_parse_ms = parse_ms;
        profile->device_total_ms = d2h_ms;
        profile->device_to_host_bytes = rows_bytes_;
        profile->logical_output_bytes = sizeof(std::uint32_t) +
            selected.size() * 6U * sizeof(float);
    }
    return true;
}

void RppExactYoloPostprocessor::releaseResources()
{
    if (d2h_start_event_) rtEventDestroy(d2h_start_event_);
    if (d2h_end_event_) rtEventDestroy(d2h_end_event_);
    d2h_start_event_ = d2h_end_event_ = nullptr;
    if (rows_host_) rtFreeHost(rows_host_);
    rows_host_ = nullptr;
    rows_bytes_ = 0U;
    initialized_ = false;
}
