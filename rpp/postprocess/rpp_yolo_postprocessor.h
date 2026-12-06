#ifndef XDLTEK_SAMPLES_RPP_YOLO_POSTPROCESSOR_H
#define XDLTEK_SAMPLES_RPP_YOLO_POSTPROCESSOR_H

#include "detection_types.h"

#include <rpp_nms_opt.h>
#include <rpp_runtime.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

struct RppYoloPostprocessConfig
{
    int output_rows = 0;
    int output_dimensions = 0;
    int class_count = 0;
    float confidence_threshold = 0.0f;
    float nms_threshold = 0.0f;
    int max_output_boxes = 300;
    bool agnostic = false;
    bool has_box_confidence = true;
    bool has_dfl_logits = false;
    bool dfl_planar_output = false;
    int dfl_bins = 16;
    bool output_is_fp32 = true;
    int input_width = 0;
    int input_height = 0;
    uint16_t bucket_input_row = 0U;
    uint16_t bucket_block_dim_x = 0U;
    uint16_t bucket_block_dim_y = 0U;
    rpp_nms_opt::NmsGeometryPolicy geometry_policy =
        rpp_nms_opt::NmsGeometryPolicy::Performance;
    rpp_nms_opt::NmsIouMatrixFormat iou_matrix_format =
        rpp_nms_opt::NmsIouMatrixFormat::Auto;
};

struct RppPostprocessProfile
{
    double nms_device_ms = 0.0;
    double device_to_host_device_ms = 0.0;
    double host_parse_ms = 0.0;
    double device_total_ms = 0.0;
    size_t device_to_host_bytes = 0;
    size_t logical_output_bytes = 0;
};

rpp_nms_opt::NmsArgs MakeRppNmsArgs(
    const RppYoloPostprocessConfig& config);

bool ParseCompactNmsResults(
    const RppYoloPostprocessConfig& config,
    const LetterboxInfo& letterbox,
    const rpp_nms_opt::NmsOutputs& output,
    std::vector<Detection>& detections);

class RppYoloPostprocessor
{
public:
    RppYoloPostprocessor() = default;
    ~RppYoloPostprocessor();

    RppYoloPostprocessor(const RppYoloPostprocessor&) = delete;
    RppYoloPostprocessor& operator=(const RppYoloPostprocessor&) = delete;

    bool init(const RppYoloPostprocessConfig& config);
    bool run(const void* yolo_output_device,
             const LetterboxInfo& letterbox,
             std::vector<Detection>& detections,
             rtStream_t stream = nullptr,
             RppPostprocessProfile* profile = nullptr);

private:
    bool copyCompactResults(rtStream_t stream,
                            rpp_nms_opt::NmsOutputs& output,
                            double* elapsed,
                            size_t* transferred_bytes,
                            size_t* logical_bytes);
    bool parseResults(const LetterboxInfo& letterbox,
                       const rpp_nms_opt::NmsOutputs& output,
                       std::vector<Detection>& detections) const;
    void releaseResources();

    RppYoloPostprocessConfig config_{};
    std::unique_ptr<rpp_nms_opt::Nms> nms_;
    void* result_packet_host_ = nullptr;
    std::size_t result_packet_bytes_ = 0U;
    void* compact_count_host_ = nullptr;
    void* compact_detections_host_ = nullptr;
    rtEvent_t nms_start_event_ = nullptr;
    rtEvent_t nms_end_event_ = nullptr;
    rtEvent_t d2h_start_event_ = nullptr;
    rtEvent_t d2h_end_event_ = nullptr;
    bool initialized_ = false;
};

#endif
