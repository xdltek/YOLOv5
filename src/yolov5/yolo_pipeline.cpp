#include "yolo_pipeline.h"

#include "perf_trace_session.h"
#include "rpp_infer_engine.h"
#include "rpp_exact_yolo_postprocessor.h"
#include "rpp_yolo_preprocessor.h"

#include <Infer.h>

#include <algorithm>
#include <chrono>
#include <iostream>

namespace
{
using Clock = std::chrono::steady_clock;

double milliseconds(Clock::time_point begin, Clock::time_point end)
{
    return std::chrono::duration<double, std::milli>(end - begin).count();
}
}

YoloV5Pipeline::YoloV5Pipeline() = default;
YoloV5Pipeline::~YoloV5Pipeline()
{
    if (pipeline_stream_ != nullptr) rtStreamSynchronize(pipeline_stream_);
    // Runtime contexts may retain stream-associated launch bookkeeping. Destroy
    // them while the shared pipeline stream is still valid.
    exact_postprocessor_.reset();
    preprocessor_.reset();
    infer_engine_.reset();
    if (inference_start_event_ != nullptr) rtEventDestroy(inference_start_event_);
    if (inference_end_event_ != nullptr) rtEventDestroy(inference_end_event_);
    if (pipeline_stream_ != nullptr) rtStreamDestroy(pipeline_stream_);
}

bool YoloV5Pipeline::init(const YoloV5PipelineOptions& options,
                          const std::vector<std::string>& class_names)
{
    options_ = options;
    if (options_.inference_count < 1) options_.inference_count = 1;
    config_ = options.config;
    class_count_ = static_cast<int>(class_names.size());
    if (class_count_ <= 0) return false;
    if (rtStreamCreate(&pipeline_stream_) != rtSuccess ||
        rtEventCreateWithFlags(&inference_start_event_, rtEventEnableTiming) != rtSuccess ||
        rtEventCreateWithFlags(&inference_end_event_, rtEventEnableTiming) != rtSuccess) {
        std::cerr << "Unable to create the RPP pipeline stream or timing events.\n";
        return false;
    }

    infer_engine_ = std::make_unique<RppInferEngine>(options.model_path, options.use_bf16_input);
    const auto expected_input_type = options.use_bf16_input ? infer1::DataType::kBF : infer1::DataType::kFLOAT;
    if (!infer_engine_->init() ||
        infer_engine_->getInputDataType() != expected_input_type ||
        (infer_engine_->getOutputDataType() != infer1::DataType::kBF &&
         infer_engine_->getOutputDataType() != infer1::DataType::kFLOAT)) {
        std::cerr << "The SDK 1.6.12 path requires FP32 or BF16 model input and a normalized FP32/BF16 output.\n";
        return false;
    }
    config_.input_width = infer_engine_->getInputWidth();
    config_.input_height = infer_engine_->getInputHeight();
    const infer1::Dims dims = infer_engine_->getOutputDimensions();
    if (dims.nbDims != 2 || dims.d[0] <= 0 || dims.d[1] <= 0) return false;
    config_.output_rows = dims.d[0];
    config_.output_dimensions = dims.d[1];
    const bool has_dfl_logits = config_.output_dimensions == class_count_ + 64;
    const bool has_objectness = !has_dfl_logits &&
                                config_.output_dimensions == class_count_ + 5;
    if (!has_dfl_logits && !has_objectness &&
        config_.output_dimensions != class_count_ + 4) {
        std::cerr << "Unsupported detection output width: "
                  << config_.output_dimensions << '\n';
        return false;
    }
    dfl_timing_ = has_dfl_logits
        ? YoloV5DflTiming::kRppPostprocess
        : (has_objectness ? YoloV5DflTiming::kNotApplicable
                          : YoloV5DflTiming::kIncludedInModel);

    RppYoloPostprocessConfig post{};
    post.output_rows = config_.output_rows;
    post.output_dimensions = config_.output_dimensions;
    post.class_count = class_count_;
    post.confidence_threshold = config_.score_threshold;
    post.nms_threshold = config_.nms_threshold;
    post.max_output_boxes = 300;
    post.agnostic = true;
    post.has_box_confidence = has_objectness;
    post.has_dfl_logits = has_dfl_logits;
    post.dfl_planar_output = infer_engine_->hasPlanarDflOutput();
    post.output_is_fp32 =
        infer_engine_->getOutputDataType() == infer1::DataType::kFLOAT;
    post.input_width = config_.input_width;
    post.input_height = config_.input_height;
    // DFL decode (when required), confidence evaluation, and NMS all execute on
    // RPP. The host receives only one compact final result packet.
    exact_postprocessor_ = std::make_unique<RppExactYoloPostprocessor>();
    if (!exact_postprocessor_->init(post)) return false;
    initialized_ = true;
    std::cout << "[READY   ] Model output and validated postprocessing are configured\n";
    return true;
}

bool YoloV5Pipeline::ensurePreprocessor(int width, int height)
{
    if (preprocessor_ != nullptr && preprocessor_width_ >= width &&
        preprocessor_height_ >= height) return true;
    preprocessor_ = std::make_unique<RppYoloPreprocessor>();
    if (!preprocessor_->init(width, height, config_.input_width,
                             config_.input_height,
                             infer_engine_->getInputDataType() == infer1::DataType::kBF)) {
        preprocessor_.reset();
        return false;
    }
    preprocessor_width_ = width;
    preprocessor_height_ = height;
    return true;
}

bool YoloV5Pipeline::runRgb(const cv::Mat& image,
                            std::vector<Detection>& detections,
                            YoloV5StageTimes* times)
{
    if (image.empty() || image.channels() != 3) return false;
    cv::Mat continuous = image.isContinuous() ? image : image.clone();
    return runInput(continuous.data,
                    continuous.total() * continuous.elemSize(),
                    continuous.cols, continuous.rows,
                    static_cast<int>(continuous.step[0]), 3, true,
                    static_cast<int>(PreprocessInputFormat::BGR_HWC),
                    detections, times);
}

bool YoloV5Pipeline::runI420(const void* data, size_t bytes,
                             int width, int height,
                             std::vector<Detection>& detections,
                             YoloV5StageTimes* times)
{
    return runInput(data, bytes, width, height, width, 1, true,
                    static_cast<int>(PreprocessInputFormat::YUV_I420),
                    detections, times);
}

bool YoloV5Pipeline::runInput(const void* data, size_t bytes,
                              int width, int height, int, int, bool continuous,
                              int format, std::vector<Detection>& detections,
                              YoloV5StageTimes* times)
{
    if (!initialized_ || data == nullptr || bytes == 0U || width <= 0 ||
        height <= 0 || !continuous || !ensurePreprocessor(width, height)) {
        return false;
    }
    YoloV5StageTimes result;
    result.dfl_timing = dfl_timing_;
    const Clock::time_point total_begin = Clock::now();
    PreprocessInput input{};
    input.data = data;
    input.width = width;
    input.height = height;
    input.format = static_cast<PreprocessInputFormat>(format);
    input.memory_type = PreprocessMemoryType::Host;
    input.bytes = bytes;
    LetterboxInfo letterbox;
    const auto drain = [&]() {
        rtStreamSynchronize(pipeline_stream_);
        return false;
    };
    const bool release_preprocess_sram = exact_postprocessor_->usesTemporarySram();
    if (release_preprocess_sram) {
        // Large classic outputs need this workspace released before postprocessing.
        if (!preprocessor_->run(input, infer_engine_->getInputDeviceBuffer(),
                                letterbox, pipeline_stream_)) {
            std::cerr << "RPP preprocessing failed.\n";
            return false;
        }
        preprocessor_->releaseSramBuffers();
    } else if (!preprocessor_->enqueue(input, infer_engine_->getInputDeviceBuffer(),
                                       letterbox, pipeline_stream_)) {
        std::cerr << "RPP preprocessing submission failed.\n";
        return drain();
    }

    if (rtEventRecord(inference_start_event_, pipeline_stream_) != rtSuccess) return drain();
    for (int index = 0; index < options_.inference_count; ++index) {
        if (!infer_engine_->enqueue(pipeline_stream_)) {
            std::cerr << "OpenRT model execution failed.\n";
            return drain();
        }
    }
    if (rtEventRecord(inference_end_event_, pipeline_stream_) != rtSuccess) return drain();

    RppPostprocessProfile postprocess;
    const std::vector<const void*> split_dfl_outputs =
        infer_engine_->getPlanarDflOutputDeviceBuffers();
    const auto dfl_bytes = exact_postprocessor_->dflWorkspaceBytes();
    void* dfl_workspace = dfl_bytes == 0 ? nullptr : preprocessor_->modelInputWorkspace(dfl_bytes);
    if (!exact_postprocessor_->runWithDflWorkspace(
            infer_engine_->getOutputDeviceBuffer(), letterbox, detections,
            pipeline_stream_, &postprocess, split_dfl_outputs, dfl_workspace)) {
        std::cerr << "YOLO postprocessing failed.\n";
        return drain();
    }

    // The final D2H event has completed all earlier work on this stream.
    RppPreprocessProfile preprocess;
    if (!preprocessor_->readProfile(input, preprocess)) return false;
    result.preprocess_ms = preprocess.total_ms;
    result.input_h2d_ms = preprocess.host_to_device_ms;
    result.input_h2d_bytes = preprocess.host_to_device_bytes;
    float inference_ms = 0.0F;
    if (rtEventElapsedTime(&inference_ms, inference_start_event_,
                           inference_end_event_) != rtSuccess) {
        return false;
    }
    result.inference_ms = inference_ms;
    // Stage timing names the complete accelerator-side postprocess only.
    // D2H and host record unpacking are reported as separate boundaries.
    result.postprocess_ms = postprocess.nms_device_ms;
    result.postprocess_decode_ms = postprocess.dfl_decode_device_ms;
    result.postprocess_nms_ms = postprocess.sdk_nms_device_ms;
    result.postprocess_compact_ms = postprocess.compact_device_ms;
    result.output_d2h_ms = postprocess.device_to_host_device_ms;
    result.output_d2h_bytes = postprocess.device_to_host_bytes;
    result.logical_output_bytes = postprocess.logical_output_bytes;
    result.host_parse_ms = postprocess.host_parse_ms;
    result.accelerator_compute_ms = result.preprocess_ms + result.inference_ms +
                                    result.postprocess_ms;
    result.end_to_end_ms = milliseconds(total_begin, Clock::now());
    const double measured_device_ms = result.input_h2d_ms +
        result.accelerator_compute_ms + result.output_d2h_ms;
    result.host_overhead_ms = result.end_to_end_ms - measured_device_ms - result.host_parse_ms;
    if (times != nullptr) *times = result;
    return true;
}
