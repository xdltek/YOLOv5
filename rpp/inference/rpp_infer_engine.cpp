/**
 * @file rpp_infer_engine.cpp
 * @brief Reusable RppRT inference engine wrapper implementation.
 */
#include "rpp_infer_engine.h"

#include "logger.h"
#include "parser_api.h"
#include "sampleCommon.h"

#include <algorithm>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <vector>

namespace
{
/**
 * @brief Read model input tensor dimensions and infer the spatial width and height.
 * @param dims Runtime binding dimensions.
 * @param width Output spatial width.
 * @param height Output spatial height.
 */
bool parseInputSpatialDims(const infer1::Dims& dims, int& width, int& height)
{
    if (dims.nbDims < 2) {
        return false;
    }

    if (dims.nbDims >= 3 && dims.d[dims.nbDims - 1] == 3) {
        height = dims.d[dims.nbDims - 3];
        width = dims.d[dims.nbDims - 2];
    }
    else {
        height = dims.d[dims.nbDims - 2];
        width = dims.d[dims.nbDims - 1];
    }

    return width > 0 && height > 0;
}

infer1::ITensor* findTensorByName(infer1::INetworkDefinition& network,
                                  const std::string& name)
{
    for (int layer_index = 0; layer_index < network.getNbLayers(); ++layer_index) {
        infer1::ILayer* layer = network.getLayer(layer_index);
        for (int output_index = 0; output_index < layer->getNbOutputs(); ++output_index) {
            infer1::ITensor* tensor = layer->getOutput(output_index);
            if (tensor != nullptr && tensor->getName() != nullptr &&
                name == tensor->getName()) {
                return tensor;
            }
        }
    }
    return nullptr;
}

infer1::ILayer* findProducer(infer1::INetworkDefinition& network,
                             const infer1::ITensor* tensor)
{
    for (int layer_index = 0; layer_index < network.getNbLayers(); ++layer_index) {
        infer1::ILayer* layer = network.getLayer(layer_index);
        for (int output_index = 0; output_index < layer->getNbOutputs(); ++output_index) {
            if (layer->getOutput(output_index) == tensor) return layer;
        }
    }
    return nullptr;
}

std::string modelFingerprint(const std::string& model_path)
{
    std::ifstream input(model_path, std::ios::binary);
    if (!input) {
        return {};
    }

    // FNV-1a provides a deterministic content key without adding a crypto-library dependency.
    std::uint64_t hash = 14695981039346656037ULL;
    char buffer[64 * 1024];
    while (input.read(buffer, sizeof(buffer)) || input.gcount() > 0) {
        for (std::streamsize i = 0; i < input.gcount(); ++i) {
            hash ^= static_cast<unsigned char>(buffer[i]);
            hash *= 1099511628211ULL;
        }
    }

    std::ostringstream value;
    value << std::hex << std::setfill('0') << std::setw(16) << hash;
    return value.str();
}

std::filesystem::path engineCachePath(const std::string& model_path, const std::string& fingerprint,
                                      bool bf16_input)
{
    std::filesystem::path model(model_path);
    std::ostringstream filename;
    filename << model.filename().string() << ".openrt" << OPENRT_VERSION
             << ".sdk1612.phase2.planar-dfl-v6."
             << (bf16_input ? "input-bf16-v1." : "") << fingerprint << ".engine";
    return model.parent_path() / ".engine_cache" / filename.str();
}

bool loadCachedEngine(const std::filesystem::path& cache_path,
                      std::unique_ptr<infer1::IRuntime>& runtime,
                      std::shared_ptr<infer1::IEngine>& engine)
{
    std::ifstream input(cache_path, std::ios::binary | std::ios::ate);
    if (!input || input.tellg() <= 0) {
        return false;
    }

    const std::streamsize size = input.tellg();
    input.seekg(0, std::ios::beg);
    std::vector<char> data(static_cast<size_t>(size));
    if (!input.read(data.data(), size)) {
        return false;
    }

    runtime.reset(infer1::createInferRuntime(sample::gLogger.getLogger()));
    if (!runtime) {
        return false;
    }

    // Some SDK/runtime combinations can return a non-null engine while reporting
    // missing serialized weights. Treat any deserialization error as a cache miss
    // so inference never continues with a partially restored engine.
    sample::gLogger.clearRuntimeErrorCount();
    engine.reset(runtime->deserializeCudaEngine(data.data(), data.size()));
    if (!engine || sample::gLogger.getRuntimeErrorCount() != 0) {
        engine.reset();
        runtime.reset();
        std::cout << "[ENGINE  ] Cached engine could not be restored safely; "
                     "rebuilding from ONNX: "
                  << cache_path << std::endl;
        return false;
    }
    return true;
}

bool saveEngineCache(const std::filesystem::path& cache_path, const infer1::IEngine& engine)
{
    std::unique_ptr<infer1::IHostMemory> serialized(engine.serialize());
    if (!serialized || serialized->data() == nullptr || serialized->size() == 0) {
        return false;
    }

    std::error_code error;
    std::filesystem::create_directories(cache_path.parent_path(), error);
    if (error) {
        return false;
    }

    const std::filesystem::path temporary_path = cache_path.string() + ".tmp";
    std::ofstream output(temporary_path, std::ios::binary | std::ios::trunc);
    if (!output.write(static_cast<const char*>(serialized->data()),
                      static_cast<std::streamsize>(serialized->size()))) {
        return false;
    }
    output.close();
    std::filesystem::rename(temporary_path, cache_path, error);
    return !error;
}
}

RppInferEngine::~RppInferEngine()
{
    if (combined_output_device_ != nullptr) {
        rtFree(combined_output_device_);
        combined_output_device_ = nullptr;
    }
}

/**
 * @brief Build the RppRT engine from ONNX and prepare device binding buffers.
 */
bool RppInferEngine::init()
{
    const std::string fingerprint = modelFingerprint(onnx_model_path_);
    if (fingerprint.empty()) {
        std::cerr << "Unable to fingerprint ONNX model: " << onnx_model_path_ << std::endl;
        return false;
    }
    const std::filesystem::path cache_path =
        engineCachePath(onnx_model_path_, fingerprint, bf16_input_);

    if (loadCachedEngine(cache_path, runtime_ptr_, engine_ptr_)) {
        std::cout << "[ENGINE  ] Reusing cached OpenRT engine: " << cache_path << std::endl;
    }
    else {
        std::cout << "[ENGINE  ] No reusable engine cache found; building from ONNX: "
                  << onnx_model_path_ << std::endl;
    // Create the builder, network, and config objects that turn ONNX into an executable engine.
    std::unique_ptr<infer1::IBuilder> builder {infer1::createInferBuilder(sample::gLogger.getLogger())};
    if (builder == nullptr) {
        std::cerr << "Unable to create builder object." << std::endl;
        return false;
    }

    std::unique_ptr<infer1::INetworkDefinition> network {builder->createNetwork()};
    if (network == nullptr) {
        std::cerr << "Unable to create network object." << std::endl;
        return false;
    }

    std::unique_ptr<infer1::IBuilderConfig> config {builder->createBuilderConfig()};
    if (config == nullptr) {
        std::cerr << "Unable to create config object." << std::endl;
        return false;
    }

    // Parse the configured ONNX file into the runtime network definition.
    std::unique_ptr<onnxparser::IParser> parser {onnxparser::createParser(*network, sample::gLogger.getLogger())};
    if (parser == nullptr) {
        std::cerr << "Unable to parse ONNX model file: " << onnx_model_path_ << std::endl;
        return false;
    }
    try {
        if (onnx_parser(onnx_model_path_, builder.get(), network.get(), parser.get()) != 0) {
            return false;
        }
    }
    catch (const std::exception& error) {
        std::cerr << "OpenRT could not import the ONNX model: " << error.what() << std::endl;
        return false;
    }

    if (bf16_input_) {
        auto* input = network->getNbInputs() == 1 ? network->getInput(0) : nullptr;
        if (input == nullptr) {
            std::cerr << "BF16 input requires exactly one ONNX input.\n";
            return false;
        }
        const auto dims = input->getDimensions();
        if (input->getType() != infer1::DataType::kFLOAT || dims.nbDims != 3 ||
            dims.d[0] != 3 || dims.d[1] <= 0 || dims.d[2] <= 0) {
            std::cerr << "BF16 input requires a static three-channel FP32 ONNX input. "
                         "Select --fp32-input to use the original binding.\n";
            return false;
        }
        for (int index = 0; index < network->getNbLayers(); ++index) {
            const auto type = network->getLayer(index)->getType();
            if (type == infer1::LayerType::kQUANTIZE || type == infer1::LayerType::kDEQUANTIZE) {
                std::cerr << "Select --fp32-input for quantized ONNX models.\n";
                return false;
            }
        }
        input->setType(infer1::DataType::kBF);
        input->setAllowedFormats(1U << static_cast<unsigned>(infer1::TensorFormat::kLINEAR));
    }

    // Normalize supported detection heads before engine construction. Classic
    // YOLOv5 already exposes [N, 5+C]; YOLOv5u exposes [4+C, N]. The optimized
    // NMS backend consumes row-major BF16, so transpose only the latter and
    // keep the normalized tensor on the accelerator boundary.
    if (network->getNbOutputs() != 1) {
        std::cerr << "Exactly one detection output is required." << std::endl;
        return false;
    }
    infer1::ITensor* raw_output = network->getOutput(0);
    infer1::Dims raw_dims = raw_output->getDimensions();
    if (raw_dims.nbDims != 2) {
        std::cerr << "Detection output must be [N,C] or [C,N]." << std::endl;
        return false;
    }
    const bool channel_major = raw_dims.d[0] >= 5 && raw_dims.d[0] <= 1024 &&
                               raw_dims.d[1] > raw_dims.d[0];
    const int normalized_rows = channel_major ? raw_dims.d[1] : raw_dims.d[0];
    const bool host_dfl_decode = channel_major && raw_dims.d[0] == 84 &&
                                 normalized_rows > 8400;
    infer1::ILayer* raw_producer = findProducer(*network, raw_output);
    const bool split_classic_scales = !channel_major && normalized_rows > 25200 &&
                                      raw_producer != nullptr &&
                                      raw_producer->getNbInputs() == 3;
    network->unmarkOutput(*raw_output);
    if (host_dfl_decode) {
        const char* regression_names[] = {
            "/model.24/Reshape_output_0",
            "/model.24/Reshape_1_output_0",
            "/model.24/Reshape_2_output_0"};
        const char* class_names[] = {
            "/model.24/Reshape_3_output_0",
            "/model.24/Reshape_4_output_0",
            "/model.24/Reshape_5_output_0"};
        const int strides[] = {8, 16, 32};
        for (int scale = 0; scale < 3; ++scale) {
            infer1::ITensor* regression = findTensorByName(*network, regression_names[scale]);
            infer1::ITensor* class_logits = findTensorByName(*network, class_names[scale]);
            if (regression == nullptr || class_logits == nullptr) {
                std::cerr << "Unable to locate YOLOv5u scale tensors for stride "
                          << strides[scale] << '.' << std::endl;
                return false;
            }
            infer1::ITensor* tensors[] = {regression, class_logits};
            const char* roles[] = {"reg", "cls"};
            for (int role = 0; role < 2; ++role) {
                infer1::ITensor* tensor = tensors[role];
                if (role == 1) {
                    infer1::IActivationLayer* sigmoid = network->addActivation(
                        *tensor, infer1::ActivationType::kSIGMOID);
                    if (sigmoid == nullptr) return false;
                    sigmoid->setPrecision(infer1::DataType::kBF);
                    sigmoid->setOutputType(0, infer1::DataType::kBF);
                    sigmoid->getOutput(0)->setType(infer1::DataType::kBF);
                    tensor = sigmoid->getOutput(0);
                }
                infer1::IIdentityLayer* output = network->addIdentity(*tensor);
                if (output == nullptr) return false;
                output->setPrecision(infer1::DataType::kBF);
                output->setOutputType(0, infer1::DataType::kBF);
                output->getOutput(0)->setType(infer1::DataType::kBF);
                const std::string output_name =
                    "yolo_dfl_" + std::string(roles[role]) + "_stride_" +
                    std::to_string(strides[scale]) + "_bf16";
                output->getOutput(0)->setName(output_name.c_str());
                network->markOutput(*output->getOutput(0));
            }
        }
    }
    else if (split_classic_scales) {
        const int strides[] = {8, 16, 32};
        int total_rows = 0;
        for (int scale = 0; scale < 3; ++scale) {
            infer1::ITensor* scale_rows = raw_producer->getInput(scale);
            const infer1::Dims scale_dims = scale_rows->getDimensions();
            if (scale_dims.nbDims != 2 || scale_dims.d[0] <= 0 ||
                scale_dims.d[1] != raw_dims.d[1]) {
                std::cerr << "Unable to split classic YOLOv5 detection scale "
                          << scale << '.' << std::endl;
                return false;
            }
            total_rows += scale_dims.d[0];
            infer1::IIdentityLayer* output = network->addIdentity(*scale_rows);
            if (output == nullptr) return false;
            output->setPrecision(infer1::DataType::kBF);
            output->setOutputType(0, infer1::DataType::kBF);
            output->getOutput(0)->setType(infer1::DataType::kBF);
            const std::string output_name =
                "yolo_classic_stride_" + std::to_string(strides[scale]) + "_bf16";
            output->getOutput(0)->setName(output_name.c_str());
            network->markOutput(*output->getOutput(0));
        }
        if (total_rows != raw_dims.d[0]) {
            std::cerr << "Classic YOLOv5 scale rows do not match the model output."
                      << std::endl;
            return false;
        }
    }
    else {
        infer1::ITensor* rows = raw_output;
        if (channel_major) {
            infer1::IShuffleLayer* transpose = network->addShuffle(*raw_output);
            if (transpose == nullptr) {
                std::cerr << "Unable to normalize channel-major detection output." << std::endl;
                return false;
            }
            infer1::Permutation permutation{};
            permutation.order[0] = 1;
            permutation.order[1] = 0;
            transpose->setFirstTranspose(permutation);
            rows = transpose->getOutput(0);
        }
        infer1::IIdentityLayer* normalized_output = network->addIdentity(*rows);
        if (normalized_output == nullptr) {
            std::cerr << "Unable to create normalized detection output." << std::endl;
            return false;
        }
        normalized_output->setPrecision(infer1::DataType::kBF);
        normalized_output->setOutputType(0, infer1::DataType::kBF);
        normalized_output->getOutput(0)->setType(infer1::DataType::kBF);
        normalized_output->getOutput(0)->setName("yolo_rows_bf16");
        network->markOutput(*normalized_output->getOutput(0));
    }

    // Build a single-batch BF16-capable engine. High-resolution YOLOv5u heads
    // expose one compact BF16 output per detection scale; they are combined in
    // DDR after inference so no full-resolution head tensor occupies SRAM.
    builder->setMaxBatchSize(1);
    config->setMaxWorkspaceSize((size_t)1_GiB);
    config->setFlag(BuilderFlag::kBF16);

    engine_ptr_ = std::shared_ptr<infer1::IEngine>(builder->buildEngineWithConfig(*network, *config));
    if (!engine_ptr_) {
        return false;
    }

    if (config->getFlag(infer1::BuilderFlag::kINT8)) {
        sample::user_visible_log("Since the model includes quantization layers, inference is performed with int8 precision.");
    }

        if (saveEngineCache(cache_path, *engine_ptr_)) {
            std::cout << "[ENGINE  ] Built and cached OpenRT engine: " << cache_path << std::endl;
        }
        else {
            std::cout << "[ENGINE  ] Built OpenRT engine; cache could not be written: "
                      << cache_path << std::endl;
        }
    }

    struct OutputBinding
    {
        std::string name;
        infer1::Dims dimensions;
        infer1::DataType data_type;
        std::size_t elements;
        std::size_t bytes;
        int stride;
        int role;
    };
    std::vector<OutputBinding> outputs;

    // Cache binding names, shapes, data types, and element counts for pipeline stages.
    for (int i = 0; i < engine_ptr_->getNbBindings(); i++) {
        if (engine_ptr_->bindingIsInput(i)) {
            input_name_ = engine_ptr_->getBindingName(i);
            infer1::Dims input_dimensions = engine_ptr_->getBindingDimensions(i);
            input_data_type_ = engine_ptr_->getBindingDataType(i);

            if (bf16_input_) {
                if (!input_name_.empty() && input_dimensions.nbDims == 3 &&
                    input_dimensions.d[0] == 3 && input_dimensions.d[1] > 0 &&
                    input_dimensions.d[2] > 0) {
                    input_height_ = input_dimensions.d[1];
                    input_width_ = input_dimensions.d[2];
                } else {
                    std::cerr << "OpenRT returned invalid BF16 CHW input dimensions.\n";
                    return false;
                }
            } else if (!parseInputSpatialDims(input_dimensions, input_width_, input_height_)) {
                std::cerr << "Invalid model input dimensions." << std::endl;
                return false;
            }
        }
        else {
            OutputBinding output;
            output.name = engine_ptr_->getBindingName(i);
            output.dimensions = engine_ptr_->getBindingDimensions(i);
            output.data_type = engine_ptr_->getBindingDataType(i);
            output.elements = samplesCommon::volume(output.dimensions);
            output.bytes = output.elements * samplesCommon::getElementSize(output.data_type);
            output.stride = 0;
            output.role = 0;
            if (output.name.find("stride_8_") != std::string::npos) output.stride = 8;
            if (output.name.find("stride_16_") != std::string::npos) output.stride = 16;
            if (output.name.find("stride_32_") != std::string::npos) output.stride = 32;
            if (output.name.find("yolo_dfl_reg_") != std::string::npos) output.role = 1;
            if (output.name.find("yolo_dfl_cls_") != std::string::npos) output.role = 2;
            outputs.push_back(output);
        }
    }

    if (input_name_.empty() || outputs.empty()) {
        std::cerr << "Engine bindings do not contain one input and at least one output."
                  << std::endl;
        return false;
    }

    if (outputs.size() == 1) {
        output_name_ = outputs.front().name;
        output_names_ = {output_name_};
        output_bytes_ = {outputs.front().bytes};
        output_dimensions_ = outputs.front().dimensions;
        output_data_type_ = outputs.front().data_type;
        output_tensor_size_ = outputs.front().elements;
    }
    else if (outputs.size() == 6) {
        std::sort(outputs.begin(), outputs.end(), [](const OutputBinding& left,
                                                     const OutputBinding& right) {
            if (left.stride != right.stride) return left.stride < right.stride;
            return left.role < right.role;
        });
        std::size_t total_rows = 0;
        std::size_t total_elements = 0;
        output_data_type_ = outputs.front().data_type;
        for (std::size_t index = 0; index < outputs.size(); ++index) {
            const OutputBinding& output = outputs[index];
            const int expected_role = index % 2 == 0 ? 1 : 2;
            const int expected_channels = expected_role == 1 ? 64 : 80;
            if (output.stride == 0 || output.role != expected_role ||
                output.dimensions.nbDims != 2 ||
                output.dimensions.d[0] != expected_channels ||
                output.dimensions.d[1] <= 0 ||
                output.data_type != output_data_type_) {
                std::cerr << "Invalid planar DFL output: " << output.name << std::endl;
                return false;
            }
            if (index % 2 == 0) {
                total_rows += static_cast<std::size_t>(output.dimensions.d[1]);
            }
            else if (output.dimensions.d[1] != outputs[index - 1].dimensions.d[1]) {
                std::cerr << "DFL regression and class row counts do not match for stride "
                          << output.stride << '.' << std::endl;
                return false;
            }
            total_elements += output.elements;
            output_names_.push_back(output.name);
            output_bytes_.push_back(output.bytes);
        }
        output_dimensions_ = infer1::Dims{};
        output_dimensions_.nbDims = 2;
        output_dimensions_.d[0] = static_cast<int>(total_rows);
        output_dimensions_.d[1] = 144;
        output_tensor_size_ = total_elements;
        output_is_planar_dfl_ = true;
        output_name_.clear();
    }
    else {
        if (outputs.size() != 3) {
            std::cerr << "Adaptive detection output splitting requires exactly three scales."
                      << std::endl;
            return false;
        }
        std::sort(outputs.begin(), outputs.end(), [](const OutputBinding& left,
                                                     const OutputBinding& right) {
            return left.stride < right.stride;
        });

        std::size_t total_rows = 0;
        int row_width = -1;
        output_data_type_ = outputs.front().data_type;
        for (const OutputBinding& output : outputs) {
            if (output.stride == 0 || output.dimensions.nbDims != 2 ||
                output.dimensions.d[0] <= 0 || output.dimensions.d[1] <= 0 ||
                output.data_type != output_data_type_ ||
                (row_width >= 0 && output.dimensions.d[1] != row_width)) {
                std::cerr << "Invalid adaptive detection scale output: " << output.name
                          << std::endl;
                return false;
            }
            row_width = output.dimensions.d[1];
            total_rows += static_cast<std::size_t>(output.dimensions.d[0]);
            output_names_.push_back(output.name);
            output_bytes_.push_back(output.bytes);
        }
        output_dimensions_ = infer1::Dims{};
        output_dimensions_.nbDims = 2;
        output_dimensions_.d[0] = static_cast<int>(total_rows);
        output_dimensions_.d[1] = row_width;
        output_tensor_size_ = total_rows * static_cast<std::size_t>(row_width);
        output_name_.clear();
    }

    if (bf16_input_) {
        const int binding = engine_ptr_->getBindingIndex(input_name_.c_str());
        if (binding < 0 || input_data_type_ != infer1::DataType::kBF ||
            engine_ptr_->getBindingFormat(binding) != infer1::TensorFormat::kLINEAR) {
            std::cerr << "OpenRT did not provide the requested linear BF16 input. "
                         "Select --fp32-input to use the original binding.\n";
            return false;
        }
        std::cout << "[ENGINE  ] Model input binding: BF16 NCHW\n";
    }

    // Allocate host and device buffers for every engine binding.
    buffer_ptr_ = std::make_shared<samplesCommon::RppBufferManager>(engine_ptr_);
    if (buffer_ptr_ == nullptr) {
        return false;
    }

    if (output_names_.size() > 1 && !output_is_planar_dfl_) {
        const std::size_t combined_bytes =
            output_tensor_size_ * samplesCommon::getElementSize(output_data_type_);
        if (rtMalloc(&combined_output_device_, combined_bytes) != rtError_t::rtSuccess) {
            std::cerr << "Unable to allocate the adaptive DDR output buffer ("
                      << combined_bytes << " bytes)." << std::endl;
            return false;
        }
        std::cout << "[ENGINE  ] Adaptive detection output split: "
                  << output_names_.size()
                  << " bindings across 3 scales; device-only DDR concatenation"
                  << std::endl;
    }
    else if (output_is_planar_dfl_) {
        std::cout << "[ENGINE  ] Adaptive DFL output split: 6 bindings across 3 scales; "
                     "RPP postprocess consumes them directly"
                  << std::endl;
    }

    // Create the execution context used by enqueue().
    context_ptr_.reset(engine_ptr_->createExecutionContext());
    return context_ptr_ != nullptr;
}

/**
 * @brief Return the device buffer associated with the model input binding.
 */
void* RppInferEngine::getInputDeviceBuffer() const
{
    return buffer_ptr_ == nullptr ? nullptr : buffer_ptr_->getDeviceBuffer(input_name_);
}

/**
 * @brief Return the device buffer associated with the model output binding.
 */
void* RppInferEngine::getOutputDeviceBuffer() const
{
    if (combined_output_device_ != nullptr) {
        return combined_output_device_;
    }
    return buffer_ptr_ == nullptr ? nullptr : buffer_ptr_->getDeviceBuffer(output_name_);
}

std::vector<const void*> RppInferEngine::getPlanarDflOutputDeviceBuffers() const
{
    std::vector<const void*> outputs;
    if (!output_is_planar_dfl_ || buffer_ptr_ == nullptr) return outputs;
    outputs.reserve(output_names_.size());
    for (const std::string& name : output_names_) {
        outputs.push_back(buffer_ptr_->getDeviceBuffer(name));
    }
    return outputs;
}

/**
 * @brief Queue one model inference and adaptive output assembly on one stream.
 */
bool RppInferEngine::enqueueContext(rtStream_t stream)
{
    if (context_ptr_ == nullptr || buffer_ptr_ == nullptr || stream == nullptr) {
        sample::LOG_ERROR() << "RPP inference engine has not been initialized." << std::endl;
        return false;
    }

    bool ok = context_ptr_->enqueue(
        1, buffer_ptr_->getDeviceBindings().data(), stream, nullptr);
    if (!ok) {
        sample::LOG_ERROR() << "do inference failed." << std::endl;
        return false;
    }


    if (combined_output_device_ != nullptr) {
        std::size_t offset = 0;
        auto* destination = static_cast<unsigned char*>(combined_output_device_);
        for (std::size_t index = 0; index < output_names_.size(); ++index) {
            const void* source = buffer_ptr_->getDeviceBuffer(output_names_[index]);
            if (source == nullptr ||
                rtMemcpyAsync(destination + offset, source, output_bytes_[index],
                              rtMemcpyDeviceToDevice, stream) != rtError_t::rtSuccess) {
                sample::LOG_ERROR() << "Unable to combine adaptive detection outputs."
                                    << std::endl;
                return false;
            }
            offset += output_bytes_[index];
        }
    }
    return true;
}

/**
 * @brief Public asynchronous inference entry point used by the YOLOv5 pipeline.
 */
bool RppInferEngine::enqueue(rtStream_t stream)
{
    return enqueueContext(stream);
}
