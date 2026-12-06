#ifndef XDLTEK_SAMPLES_RPP_EXACT_YOLO_POSTPROCESSOR_H
#define XDLTEK_SAMPLES_RPP_EXACT_YOLO_POSTPROCESSOR_H

#include "rpp_yolo_postprocessor.h"

#include <vector>

class RppExactYoloPostprocessor
{
public:
    RppExactYoloPostprocessor() = default;
    ~RppExactYoloPostprocessor();

    RppExactYoloPostprocessor(const RppExactYoloPostprocessor&) = delete;
    RppExactYoloPostprocessor& operator=(const RppExactYoloPostprocessor&) = delete;

    bool init(const RppYoloPostprocessConfig& config);
    bool run(const void* yolo_output_device,
             const LetterboxInfo& letterbox,
             std::vector<Detection>& detections,
             rtStream_t stream = nullptr,
             RppPostprocessProfile* profile = nullptr);

private:
    void releaseResources();

    RppYoloPostprocessConfig config_{};
    void* rows_host_ = nullptr;
    std::size_t rows_bytes_ = 0U;
    rtEvent_t d2h_start_event_ = nullptr;
    rtEvent_t d2h_end_event_ = nullptr;
    bool initialized_ = false;
};

#endif
