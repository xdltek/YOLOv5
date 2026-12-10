#include "rpp_exact_yolo_postprocessor.h"
#include "rpp_postprocess_kernels.cuh"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <exception>
#include <iostream>
#include <limits>

namespace
{
class PostprocessLogger : public infer1::ILogger
{
public:
    void log(Severity severity, const char* message) override
    {
        if (severity <= Severity::kERROR) {
            std::cerr << "[RPP exact postprocess] " << message << std::endl;
        }
    }
};

PostprocessLogger& postprocess_logger()
{
    static PostprocessLogger instance;
    return instance;
}

std::size_t align_up(std::size_t value, std::size_t alignment)
{
    return (value + alignment - 1U) / alignment * alignment;
}

int dims_volume(const infer1::Dims& dims)
{
    int volume = 1;
    for (int index = 0; index < dims.nbDims; ++index) {
        if (dims.d[index] <= 0 ||
            volume > std::numeric_limits<int>::max() / dims.d[index]) {
            return 0;
        }
        volume *= dims.d[index];
    }
    return volume;
}

std::uint16_t float_to_bf16(float value)
{
    std::uint32_t bits = 0U;
    std::memcpy(&bits, &value, sizeof(bits));
    return static_cast<std::uint16_t>(bits >> 16U);
}

}

RppExactYoloPostprocessor::~RppExactYoloPostprocessor()
{
    releaseResources();
}

bool RppExactYoloPostprocessor::gatherSelectedRows() const
{
    return config_.has_dfl_logits ||
           (!config_.has_box_confidence && !config_.output_is_fp32 &&
            config_.output_rows >= config_.max_output_boxes);
}

bool RppExactYoloPostprocessor::buildSdkNmsEngine()
{
    std::unique_ptr<infer1::IBuilder> builder {
        infer1::createInferBuilder(postprocess_logger())};
    std::unique_ptr<infer1::INetworkDefinition> network {
        builder == nullptr ? nullptr : builder->createNetwork()};
    std::unique_ptr<infer1::IBuilderConfig> builder_config {
        builder == nullptr ? nullptr : builder->createBuilderConfig()};
    if (builder == nullptr || network == nullptr || builder_config == nullptr) {
        return false;
    }

    infer1::ITensor* boxes_tensor = nullptr;
    infer1::ITensor* scores_tensor = nullptr;
    infer1::ITensor* objectness_tensor = nullptr;
    infer1::ITensor* planar_classes = nullptr;
    infer1::ITensor* normalized_rows_tensor = nullptr;
    if (config_.has_dfl_logits) {
        const infer1::TensorFormats linear =
            1U << static_cast<int>(infer1::TensorFormat::kLINEAR);
        infer1::Dims boxes_dims{};
        boxes_dims.nbDims = 2;
        boxes_dims.d[0] = 4;
        boxes_dims.d[1] = config_.output_rows;
        infer1::ITensor* boxes_input = network->addInput(
            "dfl_boxes", infer1::DataType::kBF, boxes_dims);
        if (boxes_input == nullptr) return false;
        boxes_input->setAllowedFormats(linear);
        infer1::IShuffleLayer* boxes_transpose = network->addShuffle(*boxes_input);
        if (boxes_transpose == nullptr) return false;
        infer1::Permutation transpose{};
        transpose.order[0] = 1;
        transpose.order[1] = 0;
        boxes_transpose->setFirstTranspose(transpose);
        boxes_tensor = boxes_transpose->getOutput(0);
        boxes_tensor->setAllowedFormats(linear);

        infer1::ITensor* class_planes[3] = {};
        const int strides[] = {8, 16, 32};
        for (int scale = 0; scale < 3; ++scale) {
            const int scale_rows = (config_.input_width / strides[scale]) *
                                   (config_.input_height / strides[scale]);
            infer1::Dims class_dims{};
            class_dims.nbDims = 2;
            class_dims.d[0] = config_.class_count;
            class_dims.d[1] = scale_rows;
            const std::string name = "dfl_classes_" + std::to_string(strides[scale]);
            infer1::ITensor* class_input = network->addInput(
                name.c_str(), infer1::DataType::kBF, class_dims);
            if (class_input == nullptr) return false;
            class_input->setAllowedFormats(linear);
            class_planes[scale] = class_input;
        }
        infer1::IConcatenationLayer* class_concat =
            network->addConcatenation(class_planes, 3);
        if (class_concat == nullptr) return false;
        class_concat->setAxis(1);
        class_concat->setPrecision(infer1::DataType::kBF);
        class_concat->setOutputType(0, infer1::DataType::kBF);
        class_concat->getOutput(0)->setType(infer1::DataType::kBF);
        class_concat->getOutput(0)->setAllowedFormats(linear);
        planar_classes = class_concat->getOutput(0);
        if (config_.agnostic) {
            // Reduce the planar class scores before converting to [N,1].
            // NMS needs one score per anchor. The original classes are
            // gathered only for the selected rows below.
            infer1::IReduceLayer* best_score = network->addReduce(
                *planar_classes, infer1::ReduceOperation::kMAX, 1U, true);
            if (best_score == nullptr) return false;
            best_score->setPrecision(infer1::DataType::kBF);
            best_score->setOutputType(0, infer1::DataType::kBF);
            best_score->getOutput(0)->setType(infer1::DataType::kBF);
            infer1::IShuffleLayer* best_score_rows = network->addShuffle(
                *best_score->getOutput(0));
            if (best_score_rows == nullptr) return false;
            infer1::Dims best_dims{};
            best_dims.nbDims = 2;
            best_dims.d[0] = config_.output_rows;
            best_dims.d[1] = 1;
            best_score_rows->setReshapeDimensions(best_dims);
            scores_tensor = best_score_rows->getOutput(0);
        }
        else {
            infer1::IShuffleLayer* scores_transpose =
                network->addShuffle(*planar_classes);
            if (scores_transpose == nullptr) return false;
            scores_transpose->setFirstTranspose(transpose);
            scores_tensor = scores_transpose->getOutput(0);
            scores_tensor->setAllowedFormats(linear);
            infer1::ITensor* normalized_parts[] = {boxes_tensor, scores_tensor};
            infer1::IConcatenationLayer* normalized =
                network->addConcatenation(normalized_parts, 2);
            if (normalized == nullptr) return false;
            normalized->setAxis(1);
            normalized->setPrecision(infer1::DataType::kBF);
            normalized->setOutputType(0, infer1::DataType::kBF);
            normalized->getOutput(0)->setType(infer1::DataType::kBF);
            normalized->getOutput(0)->setAllowedFormats(linear);
            normalized_rows_tensor = normalized->getOutput(0);
        }
    }
    else {
        infer1::Dims rows_dims{};
        rows_dims.nbDims = 2;
        rows_dims.d[0] = config_.output_rows;
        rows_dims.d[1] = normalized_output_dimensions_;
        infer1::ITensor* rows = network->addInput(
            "yolo_rows", infer1::DataType::kBF, rows_dims);
        if (rows == nullptr) return false;
        normalized_rows_tensor = rows;
        infer1::Dims start{};
        start.nbDims = 2;
        start.d[0] = 0;
        start.d[1] = 0;
        infer1::Dims stride{};
        stride.nbDims = 2;
        stride.d[0] = 1;
        stride.d[1] = 1;
        infer1::Dims boxes_size{};
        boxes_size.nbDims = 2;
        boxes_size.d[0] = config_.output_rows;
        boxes_size.d[1] = 4;
        infer1::ISliceLayer* boxes = network->addSlice(
            *rows, start, boxes_size, stride);
        if (boxes == nullptr) return false;
        boxes->setPrecision(infer1::DataType::kBF);
        boxes->setOutputType(0, infer1::DataType::kBF);
        boxes->getOutput(0)->setType(infer1::DataType::kBF);
        boxes_tensor = boxes->getOutput(0);
        if (config_.has_box_confidence) {
            start.d[1] = 4;
            infer1::Dims objectness_size{};
            objectness_size.nbDims = 2;
            objectness_size.d[0] = config_.output_rows;
            objectness_size.d[1] = 1;
            infer1::ISliceLayer* objectness = network->addSlice(
                *rows, start, objectness_size, stride);
            if (objectness == nullptr) return false;
            objectness->setPrecision(infer1::DataType::kBF);
            objectness->setOutputType(0, infer1::DataType::kBF);
            objectness->getOutput(0)->setType(infer1::DataType::kBF);
            objectness_tensor = objectness->getOutput(0);
        }
        start.d[1] = config_.has_box_confidence ? 5 : 4;
        infer1::Dims scores_size{};
        scores_size.nbDims = 2;
        scores_size.d[0] = config_.output_rows;
        scores_size.d[1] = config_.class_count;
        infer1::ISliceLayer* scores = network->addSlice(
            *rows, start, scores_size, stride);
        if (scores == nullptr) return false;
        scores->setPrecision(infer1::DataType::kBF);
        scores->setOutputType(0, infer1::DataType::kBF);
        scores->getOutput(0)->setType(infer1::DataType::kBF);
        scores_tensor = scores->getOutput(0);
    }

    infer1::ITensor* nms_scores = scores_tensor;
    if (objectness_tensor != nullptr) {
        infer1::IElementWiseLayer* confidence = network->addElementWise(
            *objectness_tensor, *scores_tensor, infer1::ElementWiseOperation::kPROD);
        if (confidence == nullptr) return false;
        confidence->setPrecision(infer1::DataType::kBF);
        confidence->setOutputType(0, infer1::DataType::kBF);
        confidence->getOutput(0)->setType(infer1::DataType::kBF);
        nms_scores = confidence->getOutput(0);
    }
    reduce_classes_for_nms_ = config_.agnostic;
    if (reduce_classes_for_nms_ && !config_.has_dfl_logits) {
        infer1::IReduceLayer* best_score = network->addReduce(
            *nms_scores, infer1::ReduceOperation::kMAX, 1U << 1U, true);
        if (best_score == nullptr) return false;
        best_score->setPrecision(infer1::DataType::kBF);
        best_score->setOutputType(0, infer1::DataType::kBF);
        best_score->getOutput(0)->setType(infer1::DataType::kBF);
        nms_scores = best_score->getOutput(0);
    }

    infer1::Dims scalar{};
    scalar.nbDims = 1;
    scalar.d[0] = 1;
    const std::int32_t max_output_value = config_.max_output_boxes;
    const std::uint16_t iou_threshold_value =
        float_to_bf16(config_.nms_threshold);
    const std::uint16_t score_threshold_value =
        float_to_bf16(config_.confidence_threshold);
    infer1::IConstantLayer* max_output_constant = network->addConstant(
        scalar, infer1::Weights{infer1::DataType::kINT32,
                               &max_output_value, 1});
    infer1::IConstantLayer* iou_threshold_constant = network->addConstant(
        scalar, infer1::Weights{infer1::DataType::kBF,
                               &iou_threshold_value, 1});
    infer1::IConstantLayer* score_threshold_constant = network->addConstant(
        scalar, infer1::Weights{infer1::DataType::kBF,
                               &score_threshold_value, 1});
    if (max_output_constant == nullptr || iou_threshold_constant == nullptr ||
        score_threshold_constant == nullptr) {
        return false;
    }

    infer1::INMSLayer* nms = network->addNMS(
        *boxes_tensor, *nms_scores, *max_output_constant->getOutput(0));
    if (nms == nullptr) return false;
    nms->setBoundingBoxFormat(infer1::BoundingBoxFormat::kCENTER_SIZES);
    nms->setInput(3, *iou_threshold_constant->getOutput(0));
    nms->setInput(4, *score_threshold_constant->getOutput(0));
    nms->setTopKBoxLimit(512);
    nms->setPrecision(infer1::DataType::kBF);
    nms->setOutputType(0, infer1::DataType::kINT32);
    nms->setOutputType(1, infer1::DataType::kINT32);
    nms->setHasBoxConfidence(false);
    nms->setIsAgnostic(config_.agnostic && !reduce_classes_for_nms_);
    if (normalized_rows_tensor == nullptr && planar_classes == nullptr) return false;

    infer1::ITensor* exported_indices = nms->getOutput(0);
    infer1::ITensor* exported_rows = nullptr;
    if (gatherSelectedRows()) {
        // Keep only the NMS result prefix. Split agnostic DFL outputs
        // gather class planes before transposing to [K,C].
        infer1::Dims prefix_start{};
        prefix_start.nbDims = 2;
        prefix_start.d[0] = 0;
        prefix_start.d[1] = 0;
        infer1::Dims prefix_size{};
        prefix_size.nbDims = 2;
        prefix_size.d[0] = config_.max_output_boxes;
        prefix_size.d[1] = 2;
        infer1::Dims prefix_stride{};
        prefix_stride.nbDims = 2;
        prefix_stride.d[0] = 1;
        prefix_stride.d[1] = 1;
        infer1::ISliceLayer* selected_prefix = network->addSlice(
            *nms->getOutput(0), prefix_start, prefix_size, prefix_stride);
        if (selected_prefix == nullptr) return false;
        exported_indices = selected_prefix->getOutput(0);

        infer1::Dims row_start = prefix_start;
        row_start.d[1] = 1;
        infer1::Dims row_size = prefix_size;
        row_size.d[1] = 1;
        infer1::ISliceLayer* selected_rows = network->addSlice(
            *exported_indices, row_start, row_size, prefix_stride);
        if (selected_rows == nullptr) return false;
        infer1::IShuffleLayer* flatten_rows =
            network->addShuffle(*selected_rows->getOutput(0));
        if (flatten_rows == nullptr) return false;
        infer1::Dims flat_rows_dims{};
        flat_rows_dims.nbDims = 1;
        flat_rows_dims.d[0] = config_.max_output_boxes;
        flatten_rows->setReshapeDimensions(flat_rows_dims);
        if (config_.has_dfl_logits && config_.agnostic) {
            infer1::IGatherLayer* gathered_boxes = network->addGather(
                *boxes_tensor, *flatten_rows->getOutput(0), 0);
            infer1::IGatherLayer* gathered_planes = network->addGather(
                *planar_classes, *flatten_rows->getOutput(0), 1);
            if (gathered_boxes == nullptr || gathered_planes == nullptr) return false;
            for (auto* gather : {gathered_boxes, gathered_planes}) {
                gather->setPrecision(infer1::DataType::kBF);
                gather->setOutputType(0, infer1::DataType::kBF);
                gather->getOutput(0)->setType(infer1::DataType::kBF);
            }
            infer1::IShuffleLayer* gathered_scores = network->addShuffle(
                *gathered_planes->getOutput(0));
            if (gathered_scores == nullptr) return false;
            infer1::Permutation transpose{};
            transpose.order[0] = 1;
            transpose.order[1] = 0;
            gathered_scores->setFirstTranspose(transpose);
            infer1::ITensor* parts[] = {
                gathered_boxes->getOutput(0), gathered_scores->getOutput(0)};
            infer1::IConcatenationLayer* gathered = network->addConcatenation(parts, 2);
            if (gathered == nullptr) return false;
            gathered->setAxis(1);
            gathered->setPrecision(infer1::DataType::kBF);
            gathered->setOutputType(0, infer1::DataType::kBF);
            gathered->getOutput(0)->setType(infer1::DataType::kBF);
            exported_rows = gathered->getOutput(0);
        }
        else {
            infer1::IGatherLayer* gathered_rows = network->addGather(
                *normalized_rows_tensor, *flatten_rows->getOutput(0), 0);
            if (gathered_rows == nullptr) return false;
            gathered_rows->setPrecision(infer1::DataType::kBF);
            gathered_rows->setOutputType(0, infer1::DataType::kBF);
            gathered_rows->getOutput(0)->setType(infer1::DataType::kBF);
            exported_rows = gathered_rows->getOutput(0);
        }
        exported_rows->setName("post_selected_rows");
    }

    exported_indices->setName("post_selected_indices");
    nms->getOutput(1)->setName("post_selected_count");
    network->markOutput(*exported_indices);
    if (exported_rows != nullptr) network->markOutput(*exported_rows);
    network->markOutput(*nms->getOutput(1));

    builder->setMaxBatchSize(1);
    builder_config->setMaxWorkspaceSize(static_cast<std::size_t>(16) << 20U);
    builder_config->setFlag(infer1::BuilderFlag::kBF16);
    try {
        device_engine_.reset(builder->buildEngineWithConfig(*network, *builder_config));
    }
    catch (const std::exception& error) {
        std::cerr << "Unable to build the RPP postprocess engine: "
                  << error.what() << '\n';
        return false;
    }
    device_context_.reset(device_engine_ == nullptr
                              ? nullptr
                              : device_engine_->createExecutionContext());
    if (device_engine_ == nullptr || device_context_ == nullptr) return false;

    if (config_.has_dfl_logits) {
        dfl_boxes_index_ = device_engine_->getBindingIndex("dfl_boxes");
        dfl_class_indices_[0] = device_engine_->getBindingIndex("dfl_classes_8");
        dfl_class_indices_[1] = device_engine_->getBindingIndex("dfl_classes_16");
        dfl_class_indices_[2] = device_engine_->getBindingIndex("dfl_classes_32");
    }
    else {
        input_index_ = device_engine_->getBindingIndex("yolo_rows");
    }
    selected_indices_index_ = device_engine_->getBindingIndex("post_selected_indices");
    gathered_rows_index_ = gatherSelectedRows()
        ? device_engine_->getBindingIndex("post_selected_rows")
        : -1;
    selected_count_index_ = device_engine_->getBindingIndex("post_selected_count");
    const bool valid_inputs = config_.has_dfl_logits
        ? dfl_boxes_index_ >= 0 && dfl_class_indices_[0] >= 0 &&
          dfl_class_indices_[1] >= 0 && dfl_class_indices_[2] >= 0
        : input_index_ >= 0;
    if (!valid_inputs || selected_indices_index_ < 0 ||
        (gatherSelectedRows() && gathered_rows_index_ < 0) ||
        selected_count_index_ < 0) {
        return false;
    }
    const infer1::Dims indices_dims =
        device_engine_->getBindingDimensions(selected_indices_index_);
    const infer1::Dims count_dims =
        device_engine_->getBindingDimensions(selected_count_index_);
    selected_indices_elements_ = dims_volume(indices_dims);
    selected_count_elements_ = dims_volume(count_dims);
    if (indices_dims.nbDims > 0) {
        const int tuple = indices_dims.d[indices_dims.nbDims - 1];
        if (tuple == 2 || tuple == 3) selected_index_tuple_size_ = tuple;
    }
    return selected_indices_elements_ > 0 && selected_count_elements_ > 0;
}

bool RppExactYoloPostprocessor::allocateDeviceResources()
{
    constexpr std::size_t kAlignment = 64U;
    selected_indices_offset_ = 0U;
    const std::size_t indices_bytes =
        static_cast<std::size_t>(selected_indices_elements_) * sizeof(std::int32_t);
    selected_count_offset_ = align_up(selected_indices_offset_ + indices_bytes, kAlignment);
    const std::size_t count_bytes =
        static_cast<std::size_t>(selected_count_elements_) * sizeof(std::int32_t);
    device_packet_bytes_ = align_up(selected_count_offset_ + count_bytes, kAlignment);
    compact_packet_bytes_ = align_up(
        sizeof(std::uint32_t) + static_cast<std::size_t>(config_.max_output_boxes) *
                                    6U * sizeof(float),
        kAlignment);
    gathered_rows_bytes_ = static_cast<std::size_t>(config_.max_output_boxes) *
                           static_cast<std::size_t>(normalized_output_dimensions_) *
                           sizeof(std::uint16_t);
    rows_sram_bytes_ = gatherSelectedRows()
        ? gathered_rows_bytes_
        : static_cast<std::size_t>(config_.output_rows) *
              static_cast<std::size_t>(normalized_output_dimensions_) *
              sizeof(std::uint16_t);
    indices_sram_offset_ = align_up(rows_sram_bytes_, kAlignment);
    count_sram_offset_ = align_up(indices_sram_offset_ + indices_bytes, kAlignment);
    compact_sram_offset_ = align_up(count_sram_offset_ + count_bytes, kAlignment);
    compact_sram_bytes_ = compact_sram_offset_ + compact_packet_bytes_;
    constexpr std::size_t kSramBudget = 22U * 1024U * 1024U;
    if (compact_sram_bytes_ > kSramBudget) return false;

    if (config_.has_dfl_logits) {
        raw_rows_bytes_ = static_cast<std::size_t>(config_.output_rows) *
                          64U * sizeof(std::uint16_t);
        dfl_boxes_bytes_ = static_cast<std::size_t>(config_.output_rows) *
                           4U * sizeof(std::uint16_t);
        dfl_decode_sram_bytes_ = align_up(raw_rows_bytes_, kAlignment) +
                                 dfl_boxes_bytes_;
        if (dfl_decode_sram_bytes_ > kSramBudget ||
            rtMalloc(&dfl_boxes_device_, dfl_boxes_bytes_) != rtSuccess) {
            return false;
        }
    }

    if (gatherSelectedRows() &&
        rtMalloc(&gathered_rows_device_, gathered_rows_bytes_) != rtSuccess) {
        return false;
    }
    if (rtMalloc(&device_packet_, device_packet_bytes_) != rtSuccess ||
        rtMalloc(&compact_device_, compact_packet_bytes_) != rtSuccess ||
        rtHostAlloc(&host_packet_, compact_packet_bytes_, 0U) != rtSuccess) {
        return false;
    }
    // The bounded workspace can stay resident alongside inference.
    // Full-row staging at higher resolutions uses temporary SRAM.
    owns_persistent_sram_ = gatherSelectedRows() ||
        (config_.input_width <= 640 && config_.input_height <= 640);
    if (owns_persistent_sram_ &&
        rtMallocSram(&compact_sram_, compact_sram_bytes_) != rtSuccess) {
        return false;
    }
    auto* base = static_cast<unsigned char*>(device_packet_);
    selected_indices_device_ = base + selected_indices_offset_;
    selected_count_device_ = base + selected_count_offset_;
    return true;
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
    if (config.has_dfl_logits &&
        (config.dfl_bins != 16 || config.output_is_fp32)) {
        std::cerr << "The RPP DFL decoder requires 16-bin BF16 output.\n";
        return false;
    }
    config_ = config;
    normalized_output_dimensions_ = config_.class_count +
        (config_.has_box_confidence ? 5 : 4);
    if (!buildSdkNmsEngine() || !allocateDeviceResources()) {
        releaseResources();
        return false;
    }
    if (rtStreamCreate(&run_stream_) != rtSuccess ||
        rtEventCreateWithFlags(&post_start_event_, rtEventEnableTiming) != rtSuccess ||
        (config_.has_dfl_logits &&
         rtEventCreateWithFlags(&decode_end_event_, rtEventEnableTiming) != rtSuccess) ||
        rtEventCreateWithFlags(&nms_end_event_, rtEventEnableTiming) != rtSuccess ||
        rtEventCreateWithFlags(&post_end_event_, rtEventEnableTiming) != rtSuccess ||
        rtEventCreateWithFlags(&d2h_start_event_, rtEventEnableTiming) != rtSuccess ||
        rtEventCreateWithFlags(&d2h_end_event_, rtEventEnableTiming) != rtSuccess) {
        releaseResources();
        return false;
    }
    initialized_ = true;
    std::cout << "[POST    ] Exact RPP postprocess ready: rows="
              << config_.output_rows
              << ", model output="
              << (config_.output_is_fp32 ? "FP32" : "BF16")
              << ", D2H="
              << compact_packet_bytes_
              << " bytes\n";
    return true;
}

bool RppExactYoloPostprocessor::run(const void* yolo_output_device,
                                    const LetterboxInfo& letterbox,
                                    std::vector<Detection>& detections,
                                    rtStream_t stream,
                                    RppPostprocessProfile* profile,
                                    const std::vector<const void*>& split_dfl_outputs)
{
    return runWithDflWorkspace(yolo_output_device, letterbox, detections, stream,
                               profile, split_dfl_outputs, nullptr);
}

bool RppExactYoloPostprocessor::runWithDflWorkspace(
    const void* yolo_output_device, const LetterboxInfo& letterbox,
    std::vector<Detection>& detections, rtStream_t stream,
    RppPostprocessProfile* profile, const std::vector<const void*>& split_dfl_outputs,
    void* dfl_workspace)
{
    detections.clear();
    if (profile) *profile = RppPostprocessProfile{};
    if (!initialized_ || letterbox.scale <= 0.0F ||
        (!config_.has_dfl_logits && yolo_output_device == nullptr) ||
        (config_.has_dfl_logits && split_dfl_outputs.size() != 6U)) {
        return false;
    }
    return runDevice(yolo_output_device, letterbox, detections, stream, profile,
                     split_dfl_outputs, dfl_workspace);
}

bool RppExactYoloPostprocessor::decodeDflOnRpp(
    const std::vector<const void*>& split_dfl_outputs,
    rtStream_t stream,
    void* decode_workspace)
{
    if (!config_.has_dfl_logits || split_dfl_outputs.size() != 6U) return false;
    auto* regression_sram = static_cast<unsigned char*>(decode_workspace);
    auto* boxes_sram = regression_sram + align_up(raw_rows_bytes_, 64U);
    std::size_t regression_offset = 0U;
    bool copied = true;
    const int strides[] = {8, 16, 32};
    for (int scale = 0; scale < 3 && copied; ++scale) {
        const std::size_t scale_rows =
            static_cast<std::size_t>(config_.input_width / strides[scale]) *
            static_cast<std::size_t>(config_.input_height / strides[scale]);
        const std::size_t bytes = scale_rows * 64U * sizeof(std::uint16_t);
        copied = split_dfl_outputs[static_cast<std::size_t>(scale) * 2U] != nullptr &&
            rtMemcpyAsync(regression_sram + regression_offset,
                          split_dfl_outputs[static_cast<std::size_t>(scale) * 2U],
                          bytes, rtMemcpyDeviceToSram, stream) == rtSuccess;
        regression_offset += bytes;
    }
    if (copied) {
        launch_decode_yolov5u_dfl(
            stream, regression_sram, boxes_sram, config_.output_rows,
            config_.input_width, config_.input_height);
    }
    const bool submitted = copied && rtGetLastError() == rtSuccess &&
        rtMemcpyAsync(dfl_boxes_device_, boxes_sram, dfl_boxes_bytes_,
                      rtMemcpySramToDevice, stream) == rtSuccess;
    return submitted;
}

bool RppExactYoloPostprocessor::runDevice(
    const void* yolo_output_device,
    const LetterboxInfo& letterbox,
    std::vector<Detection>& detections,
    rtStream_t stream,
    RppPostprocessProfile* profile,
    const std::vector<const void*>& split_dfl_outputs,
    void* dfl_workspace)
{
    rtStream_t run_stream = stream != nullptr ? stream : run_stream_;
    if (run_stream == nullptr) return false;

    const bool temporary_decode = config_.has_dfl_logits && dfl_workspace == nullptr;
    if (temporary_decode && rtMallocSram(&dfl_workspace, dfl_decode_sram_bytes_) != rtSuccess) {
        return false;
    }
    // DFL and NMS share a stream. Keep the temporary workspace live until
    // the final result event or an error-path stream drain completes.
    const auto release_decode = [&]() {
        if (temporary_decode) rtFreeSram(dfl_workspace);
    };
    if (rtEventRecord(post_start_event_, run_stream) != rtSuccess) {
        release_decode();
        return false;
    }
    if (config_.has_dfl_logits &&
        !decodeDflOnRpp(split_dfl_outputs, run_stream, dfl_workspace)) {
        rtStreamSynchronize(run_stream);
        release_decode();
        return false;
    }
    if (config_.has_dfl_logits && rtEventRecord(decode_end_event_, run_stream) != rtSuccess) {
        rtStreamSynchronize(run_stream);
        release_decode();
        return false;
    }

    std::vector<void*> bindings(
        static_cast<std::size_t>(device_engine_->getNbBindings()), nullptr);
    if (config_.has_dfl_logits) {
        bindings[static_cast<std::size_t>(dfl_boxes_index_)] =
            dfl_boxes_device_;
        for (int scale = 0; scale < 3; ++scale) {
            bindings[static_cast<std::size_t>(dfl_class_indices_[scale])] =
                const_cast<void*>(split_dfl_outputs[
                    static_cast<std::size_t>(scale) * 2U + 1U]);
        }
    }
    else {
        bindings[static_cast<std::size_t>(input_index_)] =
            const_cast<void*>(yolo_output_device);
    }
    bindings[static_cast<std::size_t>(selected_indices_index_)] =
        selected_indices_device_;
    if (gatherSelectedRows()) {
        bindings[static_cast<std::size_t>(gathered_rows_index_)] =
            gathered_rows_device_;
    }
    bindings[static_cast<std::size_t>(selected_count_index_)] =
        selected_count_device_;

    if (!device_context_->enqueue(1, bindings.data(), run_stream, nullptr) ||
        rtEventRecord(nms_end_event_, run_stream) != rtSuccess) {
        rtStreamSynchronize(run_stream);
        release_decode();
        return false;
    }

    void* sram = compact_sram_;
    const bool temporary_sram = sram == nullptr;
    if (temporary_sram && rtMallocSram(&sram, compact_sram_bytes_) != rtSuccess) {
        rtStreamSynchronize(run_stream);
        release_decode();
        return false;
    }
    auto* sram_base = static_cast<unsigned char*>(sram);
    void* indices_sram = sram_base + indices_sram_offset_;
    void* count_sram = sram_base + count_sram_offset_;
    void* compact_sram = sram_base + compact_sram_offset_;
    const void* compact_rows = gatherSelectedRows()
        ? gathered_rows_device_
        : yolo_output_device;
    // Indices and count have the same aligned layout in DDR and SRAM.
    const bool compact_ok =
        rtMemcpyAsync(sram, compact_rows, rows_sram_bytes_,
                      rtMemcpyDeviceToSram, run_stream) == rtSuccess &&
        rtMemcpyAsync(indices_sram, device_packet_, device_packet_bytes_,
                      rtMemcpyDeviceToSram, run_stream) == rtSuccess;
    if (compact_ok) {
        launch_compact_yolo_nms_results(
            run_stream, sram, indices_sram, count_sram, compact_sram,
            config_.output_rows, normalized_output_dimensions_, config_.class_count,
            config_.has_box_confidence, reduce_classes_for_nms_,
            gatherSelectedRows(),
            selected_index_tuple_size_,
            config_.max_output_boxes,
            letterbox.scale,
            letterbox.pad_x,
            letterbox.pad_y,
            letterbox.source_width,
            letterbox.source_height);
    }
    // Submit the dependent work in stream order and wait for the single
    // compact D2H transfer before reading results or releasing SRAM.
    const bool copied_compact = compact_ok &&
        rtGetLastError() == rtSuccess &&
        rtMemcpyAsync(compact_device_, compact_sram, compact_packet_bytes_,
                      rtMemcpySramToDevice, run_stream) == rtSuccess &&
        rtEventRecord(post_end_event_, run_stream) == rtSuccess &&
        rtEventRecord(d2h_start_event_, run_stream) == rtSuccess &&
        rtMemcpyAsync(host_packet_, compact_device_, compact_packet_bytes_,
                      rtMemcpyDeviceToHost, run_stream) == rtSuccess &&
        rtEventRecord(d2h_end_event_, run_stream) == rtSuccess &&
        rtEventSynchronize(d2h_end_event_) == rtSuccess;
    if (!copied_compact) rtStreamSynchronize(run_stream);
    release_decode();
    if (temporary_sram) rtFreeSram(sram);
    if (!copied_compact) return false;

    float device_ms = 0.0F;
    float decode_ms = 0.0F;
    float sdk_nms_ms = 0.0F;
    float compact_ms = 0.0F;
    const rtEvent_t nms_start_event =
        config_.has_dfl_logits ? decode_end_event_ : post_start_event_;
    if (rtEventElapsedTime(&device_ms, post_start_event_, post_end_event_) != rtSuccess ||
        (config_.has_dfl_logits &&
         rtEventElapsedTime(&decode_ms, post_start_event_, decode_end_event_) != rtSuccess) ||
        rtEventElapsedTime(&sdk_nms_ms, nms_start_event, nms_end_event_) != rtSuccess ||
        rtEventElapsedTime(&compact_ms, nms_end_event_, post_end_event_) != rtSuccess) {
        return false;
    }
    float d2h_ms = 0.0F;
    if (rtEventElapsedTime(&d2h_ms, d2h_start_event_, d2h_end_event_) !=
        rtSuccess) {
        return false;
    }

    const auto parse_start = std::chrono::steady_clock::now();
    const auto* count = static_cast<const std::uint32_t*>(host_packet_);
    const auto* records = reinterpret_cast<const float*>(count + 1);
    const std::uint32_t selected_count = std::min<std::uint32_t>(
        count[0], static_cast<std::uint32_t>(config_.max_output_boxes));
    const int selected = static_cast<int>(selected_count);
    detections.reserve(static_cast<std::size_t>(selected));
    for (int index = 0; index < selected; ++index) {
        const float* record = records + static_cast<std::size_t>(index) * 6U;
        const int class_id = static_cast<int>(record[5]);
        if (class_id < 0 || class_id >= config_.class_count) continue;
        const float score = record[4];
        if (!std::isfinite(score) || score < config_.confidence_threshold) continue;
        const cv::Rect box(static_cast<int>(record[0]),
                           static_cast<int>(record[1]),
                           static_cast<int>(record[2]),
                           static_cast<int>(record[3]));
        if (!box.empty()) detections.push_back({class_id, score, box});
    }
    const double parse_ms = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - parse_start).count();
    if (profile != nullptr) {
        profile->nms_device_ms = static_cast<double>(device_ms);
        profile->dfl_decode_device_ms = static_cast<double>(decode_ms);
        profile->sdk_nms_device_ms = static_cast<double>(sdk_nms_ms);
        profile->compact_device_ms = static_cast<double>(compact_ms);
        profile->device_to_host_device_ms = static_cast<double>(d2h_ms);
        profile->host_parse_ms = parse_ms;
        profile->device_total_ms = static_cast<double>(device_ms + d2h_ms);
        profile->device_to_host_bytes = compact_packet_bytes_;
        profile->logical_output_bytes = sizeof(std::uint32_t) +
            detections.size() * 6U * sizeof(float);
    }
    return true;
}

void RppExactYoloPostprocessor::releaseResources()
{
    if (run_stream_) rtStreamSynchronize(run_stream_);
    device_context_.reset();
    device_engine_.reset();
    if (post_start_event_) rtEventDestroy(post_start_event_);
    if (decode_end_event_) rtEventDestroy(decode_end_event_);
    if (nms_end_event_) rtEventDestroy(nms_end_event_);
    if (post_end_event_) rtEventDestroy(post_end_event_);
    if (d2h_start_event_) rtEventDestroy(d2h_start_event_);
    if (d2h_end_event_) rtEventDestroy(d2h_end_event_);
    post_start_event_ = decode_end_event_ = nms_end_event_ = post_end_event_ = nullptr;
    d2h_start_event_ = d2h_end_event_ = nullptr;
    if (device_packet_) rtFree(device_packet_);
    if (compact_device_) rtFree(compact_device_);
    if (gathered_rows_device_) rtFree(gathered_rows_device_);
    if (dfl_boxes_device_) rtFree(dfl_boxes_device_);
    if (compact_sram_) rtFreeSram(compact_sram_);
    if (host_packet_) rtFreeHost(host_packet_);
    device_packet_ = compact_device_ = compact_sram_ = host_packet_ = nullptr;
    gathered_rows_device_ = nullptr;
    dfl_boxes_device_ = nullptr;
    selected_indices_device_ = selected_count_device_ = nullptr;
    selected_indices_offset_ = selected_count_offset_ = 0U;
    device_packet_bytes_ = 0U;
    compact_packet_bytes_ = 0U;
    rows_sram_bytes_ = 0U;
    indices_sram_offset_ = count_sram_offset_ = compact_sram_offset_ = 0U;
    compact_sram_bytes_ = 0U;
    raw_rows_bytes_ = gathered_rows_bytes_ = 0U;
    dfl_decode_sram_bytes_ = 0U;
    dfl_boxes_bytes_ = 0U;
    normalized_output_dimensions_ = 0;
    owns_persistent_sram_ = false;
    reduce_classes_for_nms_ = false;
    if (run_stream_) rtStreamDestroy(run_stream_);
    run_stream_ = nullptr;
    input_index_ = -1;
    dfl_boxes_index_ = gathered_rows_index_ = -1;
    dfl_class_indices_[0] = dfl_class_indices_[1] = dfl_class_indices_[2] = -1;
    selected_indices_index_ = selected_count_index_ = -1;
    selected_indices_elements_ = selected_count_elements_ = 0;
    selected_index_tuple_size_ = 3;
    initialized_ = false;
}
