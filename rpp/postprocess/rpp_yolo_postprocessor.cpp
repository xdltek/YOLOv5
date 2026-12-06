#include "rpp_yolo_postprocessor.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace
{
using Clock = std::chrono::steady_clock;

double elapsed_ms(Clock::time_point start)
{
    return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}

void reset_profile(RppPostprocessProfile* profile)
{
    if (profile != nullptr) *profile = RppPostprocessProfile{};
}

class OwnedStream
{
public:
    OwnedStream(rtStream_t stream, bool owned) : stream_(stream), owned_(owned) {}
    ~OwnedStream()
    {
        if (owned_ && stream_ != nullptr) rtStreamDestroy(stream_);
    }

    OwnedStream(const OwnedStream&) = delete;
    OwnedStream& operator=(const OwnedStream&) = delete;

private:
    rtStream_t stream_ = nullptr;
    bool owned_ = false;
};

cv::Rect clip_rect(float left, float top, float right, float bottom,
                   int width, int height)
{
    left = std::max(0.0F, std::min(left, static_cast<float>(width - 1)));
    top = std::max(0.0F, std::min(top, static_cast<float>(height - 1)));
    right = std::max(0.0F, std::min(right, static_cast<float>(width - 1)));
    bottom = std::max(0.0F, std::min(bottom, static_cast<float>(height - 1)));
    const int x0 = static_cast<int>(left);
    const int y0 = static_cast<int>(top);
    const int x1 = static_cast<int>(right);
    const int y1 = static_cast<int>(bottom);
    return {x0, y0, std::max(0, x1 - x0), std::max(0, y1 - y0)};
}

struct CompactDetection
{
    uint32_t class_id = 0U;
    float confidence = 0.0F;
    float left = 0.0F;
    float top = 0.0F;
    float right = 0.0F;
    float bottom = 0.0F;
};

float box_iou(const CompactDetection& left, const CompactDetection& right)
{
    const float intersection_width =
        std::max(0.0F, std::min(left.right, right.right) -
                           std::max(left.left, right.left));
    const float intersection_height =
        std::max(0.0F, std::min(left.bottom, right.bottom) -
                           std::max(left.top, right.top));
    const float intersection = intersection_width * intersection_height;
    const float left_area = std::max(0.0F, left.right - left.left) *
                            std::max(0.0F, left.bottom - left.top);
    const float right_area = std::max(0.0F, right.right - right.left) *
                             std::max(0.0F, right.bottom - right.top);
    const float union_area = left_area + right_area - intersection;
    return union_area > 0.0F ? intersection / union_area : 0.0F;
}

}  // namespace

rpp_nms_opt::NmsArgs MakeRppNmsArgs(
    const RppYoloPostprocessConfig& config)
{
    rpp_nms_opt::NmsArgs args{};
    args.model.N = static_cast<uint32_t>(config.output_rows);
    args.model.row_stride = static_cast<uint16_t>(config.output_dimensions);
    args.model.num_classes = static_cast<uint16_t>(config.class_count);
    args.model.box_offset = 0U;
    args.model.confidence_offset = 4U;
    args.model.class_offset = static_cast<uint16_t>(
        config.has_box_confidence ? 5U : 4U);
    args.model.has_box_confidence = config.has_box_confidence;
    args.model.output_layout = rpp_nms_opt::NmsOutputLayout::RowMajor;
    args.hints.family = config.has_box_confidence
        ? rpp_nms_opt::NmsModelFamily::YoloV5
        : rpp_nms_opt::NmsModelFamily::YoloV8;
    args.hints.candidate_order =
        rpp_nms_opt::NmsCandidateOrder::ScaleMajorSpatial;
    args.hints.input_width =
        static_cast<uint16_t>(std::max(config.input_width, 0));
    args.hints.input_height =
        static_cast<uint16_t>(std::max(config.input_height, 0));
    args.data_type = config.output_is_fp32
        ? rpp_nms_opt::NmsDataType::Float32
        : rpp_nms_opt::NmsDataType::BFloat16;
    args.index_type = rpp_nms_opt::NmsIndexType::Auto;
    args.iou_matrix_format = config.iou_matrix_format;
    args.geometry.policy = config.geometry_policy;
    args.geometry.bucket_input_row = config.bucket_input_row;
    args.geometry.bucket_block_dim_x = config.bucket_block_dim_x;
    args.geometry.bucket_block_dim_y = config.bucket_block_dim_y;
    args.score_threshold = config.confidence_threshold;
    args.iou_threshold = config.nms_threshold;
    args.output_capacity = static_cast<uint32_t>(config.max_output_boxes);
    args.class_agnostic = config.agnostic;
    args.output_format = rpp_nms_opt::NmsOutputFormat::BoxScores;
    return args;
}

RppYoloPostprocessor::~RppYoloPostprocessor()
{
    releaseResources();
}

bool RppYoloPostprocessor::init(const RppYoloPostprocessConfig& config)
{
    releaseResources();
    if (config.output_rows <= 0 ||
        config.output_dimensions != config.class_count +
            (config.has_box_confidence ? 5 : 4) ||
        config.output_dimensions > std::numeric_limits<uint16_t>::max() ||
        config.class_count <= 0 ||
        config.class_count > std::numeric_limits<uint16_t>::max() ||
        config.max_output_boxes <= 0) {
        std::cerr << "Invalid nms_opt_lib YOLO postprocess configuration." << std::endl;
        return false;
    }

    config_ = config;
    try {
        nms_ = std::make_unique<rpp_nms_opt::Nms>(
            static_cast<uint32_t>(config.output_rows),
            static_cast<uint16_t>(config.class_count));
        nms_->setArgs(MakeRppNmsArgs(config));
        auto& args = nms_->args();
        const auto plan = rpp_nms_opt::compileNmsPlan(args);
        const std::size_t copied_records = std::min<std::size_t>(
            static_cast<std::size_t>(config.max_output_boxes),
            static_cast<std::size_t>(plan.output_capacity));
        result_packet_bytes_ =
            sizeof(uint32_t) + copied_records * 6U * sizeof(float);
        if (plan.selected_detections_bytes == 0U ||
            rtHostAlloc(&result_packet_host_, result_packet_bytes_, 0U) !=
                rtSuccess) {
            throw std::runtime_error("compact NMS result-packet allocation failed");
        }
        std::memset(result_packet_host_, 0, result_packet_bytes_);
        compact_count_host_ = result_packet_host_;
        compact_detections_host_ =
            static_cast<std::uint8_t*>(result_packet_host_) + sizeof(uint32_t);
        nms_->init();
        if (rtEventCreateWithFlags(&nms_start_event_, rtEventEnableTiming) !=
                rtSuccess ||
            rtEventCreateWithFlags(&nms_end_event_, rtEventEnableTiming) !=
                rtSuccess ||
            rtEventCreateWithFlags(&d2h_start_event_, rtEventEnableTiming) !=
                rtSuccess ||
            rtEventCreateWithFlags(&d2h_end_event_, rtEventEnableTiming) !=
                rtSuccess) {
            throw std::runtime_error("RPP timing-event allocation failed");
        }
    } catch (const std::exception& error) {
        std::cerr << "nms_opt_lib initialization failed: " << error.what() << std::endl;
        releaseResources();
        return false;
    }

    const auto& plan = nms_->plan();
    initialized_ = true;
    std::cout << "Using nms_opt_lib: model_N=" << plan.input_N
              << " input=" << (config_.output_is_fp32 ? "fp32" : "bf16")
              << " backend=" << (plan.resolved_index_type == rpp_nms_opt::NmsIndexType::U16 ? "U16" : "U32")
              << " geometry=" << plan.bucket_input_row << ','
              << plan.bucket_block_dim_x << 'x' << plan.bucket_block_dim_y
              << " grid=" << plan.bucket_grid_dim_x << 'x' << plan.bucket_grid_dim_y
              << " bucket_count=" << plan.candidate_capacity
              << " physical_N=" << plan.physical_N
              << " iou_format=" << static_cast<int>(plan.resolved_iou_matrix_format)
              << " profile=" << plan.experience_profile_id
              << " source=" << static_cast<int>(plan.geometry_source)
              << std::endl;
    return true;
}

bool RppYoloPostprocessor::run(const void* yolo_output_device,
                               const LetterboxInfo& letterbox,
                               std::vector<Detection>& detections,
                               rtStream_t stream,
                               RppPostprocessProfile* profile)
{
    reset_profile(profile);
    detections.clear();
    if (!initialized_ || nms_ == nullptr || yolo_output_device == nullptr ||
        letterbox.scale <= 0.0F) {
        return false;
    }

    rtStream_t run_stream = stream;
    const bool owns_stream = run_stream == nullptr;
    if (owns_stream && rtStreamCreate(&run_stream) != rtSuccess) {
        std::cerr << "Failed to create the optimized NMS stream." << std::endl;
        return false;
    }
    OwnedStream stream_owner(run_stream, owns_stream);

    try {
        if (rtEventRecord(nms_start_event_, run_stream) != rtSuccess) {
            std::cerr << "Failed to record the RPP NMS start event." << std::endl;
            return false;
        }
        nms_->record(yolo_output_device, reinterpret_cast<void*>(run_stream));
        if (rtEventRecord(nms_end_event_, run_stream) != rtSuccess) {
            std::cerr << "Failed to record the RPP NMS end event." << std::endl;
            return false;
        }
        rpp_nms_opt::NmsOutputs output{};
        double d2h_ms = 0.0;
        size_t d2h_bytes = 0U;
        size_t logical_bytes = 0U;
        if (!copyCompactResults(run_stream, output, &d2h_ms, &d2h_bytes,
                                &logical_bytes)) return false;
        float nms_device_ms = 0.0F;
        if (rtEventElapsedTime(&nms_device_ms, nms_start_event_,
                               nms_end_event_) != rtSuccess) {
            std::cerr << "Failed to read the RPP NMS device time." << std::endl;
            return false;
        }
        const auto parse_start = Clock::now();
        if (!parseResults(letterbox, output, detections)) return false;
        const double host_parse_ms = elapsed_ms(parse_start);
        if (profile != nullptr) {
            profile->nms_device_ms = static_cast<double>(nms_device_ms);
            profile->device_to_host_device_ms = d2h_ms;
            profile->host_parse_ms = host_parse_ms;
            profile->device_total_ms = profile->nms_device_ms + d2h_ms;
            profile->device_to_host_bytes = d2h_bytes;
            profile->logical_output_bytes = logical_bytes;
        }
        return true;
    } catch (const std::exception& error) {
        std::cerr << "nms_opt_lib execution failed: " << error.what() << std::endl;
        return false;
    }
}

bool RppYoloPostprocessor::copyCompactResults(
    rtStream_t stream,
    rpp_nms_opt::NmsOutputs& output,
    double* elapsed,
    size_t* transferred_bytes,
    size_t* logical_bytes)
{
    if (nms_ == nullptr || stream == nullptr || compact_count_host_ == nullptr ||
        compact_detections_host_ == nullptr) {
        return false;
    }
    const auto device = nms_->deviceOutputs();
    if (device.num_selected == nullptr || device.selected_detections == nullptr ||
        reinterpret_cast<const std::uint8_t*>(device.selected_detections) !=
            reinterpret_cast<const std::uint8_t*>(device.num_selected) +
                sizeof(uint32_t) ||
        rtEventRecord(d2h_start_event_, stream) != rtSuccess ||
        rtMemcpyAsync(result_packet_host_, device.num_selected,
                      result_packet_bytes_, rtMemcpyDeviceToHost, stream) !=
            rtSuccess ||
        rtEventRecord(d2h_end_event_, stream) != rtSuccess ||
        rtEventSynchronize(d2h_end_event_) != rtSuccess) {
        std::cerr << "Failed to copy the compact NMS result packet." << std::endl;
        return false;
    }
    const auto& plan = nms_->plan();
    const uint32_t count = std::min<uint32_t>(
        *static_cast<const uint32_t*>(compact_count_host_),
        std::min<uint32_t>(plan.output_capacity,
                           static_cast<uint32_t>(config_.max_output_boxes)));
    const size_t selected_bytes = static_cast<size_t>(count) * 6U * sizeof(float);
    if (selected_bytes > plan.selected_detections_bytes) {
        std::cerr << "Compact NMS count exceeds the copied packet." << std::endl;
        return false;
    }
    output.num_selected = static_cast<const uint32_t*>(compact_count_host_);
    output.selected_detections = static_cast<const float*>(compact_detections_host_);
    output.index_type = plan.resolved_index_type;
    output.count = count;
    output.capacity = plan.output_capacity;
    if (elapsed != nullptr) {
        float device_ms = 0.0F;
        if (rtEventElapsedTime(&device_ms, d2h_start_event_,
                               d2h_end_event_) != rtSuccess) {
            std::cerr << "Failed to read the result D2H device time." << std::endl;
            return false;
        }
        *elapsed = static_cast<double>(device_ms);
    }
    if (transferred_bytes != nullptr) {
        *transferred_bytes = result_packet_bytes_;
    }
    if (logical_bytes != nullptr) *logical_bytes = sizeof(uint32_t) + selected_bytes;
    return true;
}

bool RppYoloPostprocessor::parseResults(const LetterboxInfo& letterbox,
                                         const rpp_nms_opt::NmsOutputs& output,
                                         std::vector<Detection>& detections) const
{
    return ParseCompactNmsResults(config_, letterbox, output, detections);
}

bool ParseCompactNmsResults(
    const RppYoloPostprocessConfig& config,
    const LetterboxInfo& letterbox,
    const rpp_nms_opt::NmsOutputs& output,
    std::vector<Detection>& detections)
{
    if (output.selected_detections == nullptr) return false;
    const uint32_t selected_count = std::min(output.count, output.capacity);
    std::vector<CompactDetection> candidates;
    candidates.reserve(selected_count);
    for (uint32_t rank = 0U; rank < selected_count; ++rank) {
        uint32_t class_id = 0U;
        float confidence = 0.0F;
        float left = 0.0F;
        float top = 0.0F;
        float right = 0.0F;
        float bottom = 0.0F;
        const float* result = output.selected_detections + rank * 6U;
        left = result[0];
        top = result[1];
        right = result[2];
        bottom = result[3];
        confidence = result[4];
        if (!std::isfinite(result[5]) || result[5] < 0.0F) continue;
        class_id = static_cast<uint32_t>(result[5]);
        if (class_id >= static_cast<uint32_t>(config.class_count) ||
            !std::isfinite(confidence) || !std::isfinite(left) ||
            !std::isfinite(top) || !std::isfinite(right) ||
            !std::isfinite(bottom) || right <= left || bottom <= top) continue;
        candidates.push_back(
            {class_id, confidence, left, top, right, bottom});
    }

    // The device path performs the expensive full-head filtering, sorting,
    // and suppression.  Its bucketed geometry can still leave a few duplicate
    // boxes at strip boundaries, so run a final exact NMS only on the compact
    // selected list.  Real workloads normally contain single-digit entries;
    // this is a correctness guard, not a fallback to full host-side NMS.
    std::stable_sort(candidates.begin(), candidates.end(),
                     [](const CompactDetection& left,
                        const CompactDetection& right) {
                         return left.confidence > right.confidence;
                     });
    std::vector<CompactDetection> selected;
    selected.reserve(std::min<std::size_t>(
        candidates.size(), static_cast<std::size_t>(config.max_output_boxes)));
    for (const CompactDetection& candidate : candidates) {
        bool suppressed = false;
        for (const CompactDetection& accepted : selected) {
            if ((config.agnostic || candidate.class_id == accepted.class_id) &&
                box_iou(candidate, accepted) > config.nms_threshold) {
                suppressed = true;
                break;
            }
        }
        if (suppressed) continue;
        selected.push_back(candidate);
        if (selected.size() >= static_cast<std::size_t>(config.max_output_boxes)) break;
    }

    detections.reserve(selected.size());
    for (const CompactDetection& selected_detection : selected) {
        const float left =
            (selected_detection.left - letterbox.pad_x) / letterbox.scale;
        const float top =
            (selected_detection.top - letterbox.pad_y) / letterbox.scale;
        const float right =
            (selected_detection.right - letterbox.pad_x) / letterbox.scale;
        const float bottom =
            (selected_detection.bottom - letterbox.pad_y) / letterbox.scale;
        Detection detection{};
        detection.class_id = static_cast<int>(selected_detection.class_id);
        detection.confidence = selected_detection.confidence;
        detection.box = clip_rect(left, top, right, bottom,
                                  letterbox.source_width, letterbox.source_height);
        if (detection.box.width > 0 && detection.box.height > 0) {
            detections.push_back(detection);
        }
    }
    return true;
}

void RppYoloPostprocessor::releaseResources()
{
    compact_detections_host_ = nullptr;
    compact_count_host_ = nullptr;
    if (result_packet_host_ != nullptr) {
        rtFreeHost(result_packet_host_);
        result_packet_host_ = nullptr;
    }
    if (nms_start_event_ != nullptr) {
        rtEventDestroy(nms_start_event_);
        nms_start_event_ = nullptr;
    }
    if (nms_end_event_ != nullptr) {
        rtEventDestroy(nms_end_event_);
        nms_end_event_ = nullptr;
    }
    if (d2h_start_event_ != nullptr) {
        rtEventDestroy(d2h_start_event_);
        d2h_start_event_ = nullptr;
    }
    if (d2h_end_event_ != nullptr) {
        rtEventDestroy(d2h_end_event_);
        d2h_end_event_ = nullptr;
    }
    result_packet_bytes_ = 0U;
    nms_.reset();
    initialized_ = false;
}
