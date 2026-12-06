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

float row_value(const void* rows, std::size_t index, bool fp32)
{
    if (fp32) return static_cast<const float*>(rows)[index];
    return bf16_to_float(static_cast<const std::uint16_t*>(rows)[index]);
}

float sigmoid(float value)
{
    if (value >= 0.0F) return 1.0F / (1.0F + std::exp(-value));
    const float exponent = std::exp(value);
    return exponent / (1.0F + exponent);
}

class DflRowAccessor
{
public:
    DflRowAccessor(const void* rows, int row_index,
                   const RppYoloPostprocessConfig& config)
        : rows_(rows), config_(config), local_row_(row_index)
    {
        if (!config_.has_dfl_logits) return;
        constexpr int kStrides[] = {8, 16, 32};
        for (int stride : kStrides) {
            const int grid_width = config_.input_width / stride;
            const int scale_rows = grid_width * (config_.input_height / stride);
            if (local_row_ < scale_rows) {
                stride_ = stride;
                grid_width_ = grid_width;
                scale_rows_ = scale_rows;
                valid_ = true;
                return;
            }
            local_row_ -= scale_rows;
            scale_base_ += static_cast<std::size_t>(scale_rows) *
                           static_cast<std::size_t>(config_.output_dimensions);
        }
    }

    float get(int column) const
    {
        if (!config_.dfl_planar_output) {
            const std::size_t index = static_cast<std::size_t>(global_row()) *
                                      config_.output_dimensions + column;
            return row_value(rows_, index, config_.output_is_fp32);
        }
        const int regression_columns = 4 * config_.dfl_bins;
        const std::size_t column_base = column < regression_columns
            ? static_cast<std::size_t>(column) * scale_rows_
            : static_cast<std::size_t>(regression_columns) * scale_rows_ +
              static_cast<std::size_t>(column - regression_columns) * scale_rows_;
        return row_value(rows_, scale_base_ + column_base + local_row_,
                         config_.output_is_fp32);
    }

    bool valid() const { return valid_; }
    int stride() const { return stride_; }
    int gridWidth() const { return grid_width_; }
    int localRow() const { return local_row_; }

private:
    int global_row() const
    {
        return static_cast<int>(scale_base_ /
               static_cast<std::size_t>(config_.output_dimensions)) + local_row_;
    }

    const void* rows_ = nullptr;
    const RppYoloPostprocessConfig& config_;
    std::size_t scale_base_ = 0;
    int local_row_ = 0;
    int scale_rows_ = 0;
    int stride_ = 0;
    int grid_width_ = 0;
    bool valid_ = false;
};

bool decode_dfl_box(const DflRowAccessor& row,
                    const RppYoloPostprocessConfig& config,
                    float* left,
                    float* top,
                    float* right,
                    float* bottom)
{
    if (!row.valid()) return false;

    float distances[4] = {};
    for (int side = 0; side < 4; ++side) {
        const int side_offset = side * config.dfl_bins;
        float maximum = row.get(side_offset);
        for (int bin = 1; bin < config.dfl_bins; ++bin) {
            maximum = std::max(
                maximum,
                row.get(side_offset + bin));
        }
        float denominator = 0.0F;
        float weighted = 0.0F;
        for (int bin = 0; bin < config.dfl_bins; ++bin) {
            const float probability = std::exp(
                row.get(side_offset + bin) - maximum);
            denominator += probability;
            weighted += probability * static_cast<float>(bin);
        }
        if (!std::isfinite(denominator) || denominator <= 0.0F) return false;
        distances[side] = weighted / denominator;
    }

    const float anchor_x = static_cast<float>(row.localRow() % row.gridWidth()) + 0.5F;
    const float anchor_y = static_cast<float>(row.localRow() / row.gridWidth()) + 0.5F;
    *left = (anchor_x - distances[0]) * row.stride();
    *top = (anchor_y - distances[1]) * row.stride();
    *right = (anchor_x + distances[2]) * row.stride();
    *bottom = (anchor_y + distances[3]) * row.stride();
    return std::isfinite(*left) && std::isfinite(*top) &&
           std::isfinite(*right) && std::isfinite(*bottom) &&
           *right > *left && *bottom > *top;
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
    const int expected_dimensions = config.has_dfl_logits
        ? config.class_count + 4 * config.dfl_bins
        : config.class_count + (config.has_box_confidence ? 5 : 4);
    if (config.output_rows <= 0 || config.output_dimensions != expected_dimensions ||
        config.class_count <= 0 || config.dfl_bins <= 0 ||
        config.max_output_boxes <= 0) {
        std::cerr << "Invalid exact YOLO postprocess configuration.\n";
        return false;
    }
    config_ = config;
    rows_bytes_ = static_cast<std::size_t>(config_.output_rows) *
                  static_cast<std::size_t>(config_.output_dimensions) *
                  (config_.output_is_fp32 ? sizeof(float) : sizeof(std::uint16_t));
    if (rtHostAlloc(&rows_host_, rows_bytes_, 0U) != rtSuccess ||
        rtEventCreateWithFlags(&d2h_start_event_, rtEventEnableTiming) != rtSuccess ||
        rtEventCreateWithFlags(&d2h_end_event_, rtEventEnableTiming) != rtSuccess) {
        releaseResources();
        return false;
    }
    initialized_ = true;
    std::cout << "[POST    ] Exact host postprocess ready: rows="
              << config_.output_rows
              << ", model output="
              << (config_.output_is_fp32 ? "FP32" : "BF16")
              << ", D2H=" << rows_bytes_ << " bytes\n";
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
    std::vector<Candidate> candidates;
    candidates.reserve(static_cast<std::size_t>(config_.output_rows) / 16U);
    const int class_offset = config_.has_dfl_logits
        ? 4 * config_.dfl_bins : (config_.has_box_confidence ? 5 : 4);
    for (int row_index = 0; row_index < config_.output_rows; ++row_index) {
        const std::size_t row_offset =
            static_cast<std::size_t>(row_index) * config_.output_dimensions;
        const DflRowAccessor dfl_row(rows_host_, row_index, config_);
        int class_id = 0;
        float class_score = config_.has_dfl_logits
            ? dfl_row.get(class_offset)
            : row_value(rows_host_, row_offset + class_offset,
                        config_.output_is_fp32);
        if (config_.has_dfl_logits) class_score = sigmoid(class_score);
        for (int index = 1; index < config_.class_count; ++index) {
            float score = config_.has_dfl_logits
                ? dfl_row.get(class_offset + index)
                : row_value(rows_host_, row_offset + class_offset + index,
                            config_.output_is_fp32);
            if (config_.has_dfl_logits) score = sigmoid(score);
            if (score > class_score) {
                class_score = score;
                class_id = index;
            }
        }
        const float confidence = config_.has_box_confidence
            ? class_score * row_value(rows_host_, row_offset + 4U,
                                      config_.output_is_fp32) : class_score;
        if (!std::isfinite(confidence) || confidence < config_.confidence_threshold) continue;
        float left = 0.0F;
        float top = 0.0F;
        float right = 0.0F;
        float bottom = 0.0F;
        if (config_.has_dfl_logits) {
            if (!decode_dfl_box(dfl_row, config_, &left, &top, &right, &bottom)) continue;
        }
        else {
            const float x = row_value(rows_host_, row_offset, config_.output_is_fp32);
            const float y = row_value(rows_host_, row_offset + 1U, config_.output_is_fp32);
            const float width = row_value(rows_host_, row_offset + 2U, config_.output_is_fp32);
            const float height = row_value(rows_host_, row_offset + 3U, config_.output_is_fp32);
            if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(width) ||
                !std::isfinite(height) || width <= 0.0F || height <= 0.0F) continue;
            left = x - width * 0.5F;
            top = y - height * 0.5F;
            right = x + width * 0.5F;
            bottom = y + height * 0.5F;
        }
        candidates.push_back({left, top, right, bottom, confidence, class_id});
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
