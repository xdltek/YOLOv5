#ifndef XDLTEK_SAMPLES_RPP_EXACT_YOLO_POSTPROCESSOR_H
#define XDLTEK_SAMPLES_RPP_EXACT_YOLO_POSTPROCESSOR_H

#include "detection_types.h"
#include "rpp_postprocess_types.h"

#include <Infer.h>
#include <rpp_runtime.h>

#include <memory>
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
             RppPostprocessProfile* profile = nullptr,
             const std::vector<const void*>& split_dfl_outputs = {});

    // Queue DFL using the supplied SRAM after earlier work on the same stream.
    // A null workspace keeps the standalone allocation path.
    bool runWithDflWorkspace(const void* yolo_output_device,
                             const LetterboxInfo& letterbox,
                             std::vector<Detection>& detections,
                             rtStream_t stream, RppPostprocessProfile* profile,
                             const std::vector<const void*>& split_dfl_outputs,
                             void* dfl_workspace);
    std::size_t dflWorkspaceBytes() const { return dfl_decode_sram_bytes_; }

    /** @brief Return true when postprocessing allocates SRAM only during run(). */
    bool usesTemporarySram() const { return !owns_persistent_sram_; }

private:
    bool gatherSelectedRows() const;
    bool buildSdkNmsEngine();
    bool allocateDeviceResources();
    bool decodeDflOnRpp(const std::vector<const void*>& split_dfl_outputs,
                        rtStream_t stream,
                        void* decode_workspace);
    bool runDevice(const void* yolo_output_device,
                   const LetterboxInfo& letterbox,
                   std::vector<Detection>& detections,
                   rtStream_t stream,
                   RppPostprocessProfile* profile,
                   const std::vector<const void*>& split_dfl_outputs,
                   void* dfl_workspace);
    void releaseResources();

    RppYoloPostprocessConfig config_{};

    std::unique_ptr<infer1::IEngine> device_engine_;
    std::unique_ptr<infer1::IExecutionContext> device_context_;
    int input_index_ = -1;
    int dfl_boxes_index_ = -1;
    int dfl_class_indices_[3] = {-1, -1, -1};
    int gathered_rows_index_ = -1;
    int selected_indices_index_ = -1;
    int selected_count_index_ = -1;
    int selected_index_tuple_size_ = 3;
    int selected_indices_elements_ = 0;
    int selected_count_elements_ = 0;

    void* device_packet_ = nullptr;
    void* host_packet_ = nullptr;
    void* selected_indices_device_ = nullptr;
    void* selected_count_device_ = nullptr;
    void* compact_device_ = nullptr;
    void* compact_sram_ = nullptr;
    void* gathered_rows_device_ = nullptr;
    void* dfl_boxes_device_ = nullptr;
    std::size_t selected_indices_offset_ = 0U;
    std::size_t selected_count_offset_ = 0U;
    std::size_t device_packet_bytes_ = 0U;
    std::size_t compact_packet_bytes_ = 0U;
    std::size_t rows_sram_bytes_ = 0U;
    std::size_t indices_sram_offset_ = 0U;
    std::size_t count_sram_offset_ = 0U;
    std::size_t compact_sram_offset_ = 0U;
    std::size_t compact_sram_bytes_ = 0U;
    std::size_t raw_rows_bytes_ = 0U;
    std::size_t gathered_rows_bytes_ = 0U;
    std::size_t dfl_decode_sram_bytes_ = 0U;
    std::size_t dfl_boxes_bytes_ = 0U;
    int normalized_output_dimensions_ = 0;
    bool owns_persistent_sram_ = false;
    bool reduce_classes_for_nms_ = false;

    rtEvent_t post_start_event_ = nullptr;
    rtEvent_t decode_end_event_ = nullptr;
    rtEvent_t nms_end_event_ = nullptr;
    rtEvent_t post_end_event_ = nullptr;
    rtEvent_t d2h_start_event_ = nullptr;
    rtEvent_t d2h_end_event_ = nullptr;
    rtStream_t run_stream_ = nullptr;
    bool initialized_ = false;
};

#endif
