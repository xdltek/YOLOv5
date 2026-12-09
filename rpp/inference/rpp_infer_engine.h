/**
 * @file rpp_infer_engine.h
 * @brief Reusable RppRT inference engine wrapper.
 */
#ifndef XDLTEK_SAMPLES_RPP_INFER_ENGINE_H
#define XDLTEK_SAMPLES_RPP_INFER_ENGINE_H

#include "rpp_buffer_manager.h"

#include <rpp_runtime.h>

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

/**
 * @brief Reusable RppRT inference wrapper that owns the model engine, bindings, and context.
 */
class RppInferEngine
{
public:
    /**
     * @brief Store the ONNX path used during runtime engine initialization.
     * @param onnx_path Path to a supported ONNX model file.
     * @param bf16_input Request a linear BF16 binding for a static FP32 model.
     */
    explicit RppInferEngine(const std::string& onnx_path, bool bf16_input = true)
        : onnx_model_path_(onnx_path), bf16_input_(bf16_input) {}
    ~RppInferEngine();

    /**
     * @brief Parse ONNX, build the RppRT engine, allocate bindings, and create execution context.
     */
    bool init();

    /**
     * @brief Return the model input tensor width derived from the ONNX binding.
     */
    int getInputWidth() const { return input_width_; }
    /**
     * @brief Return the model input tensor height derived from the ONNX binding.
     */
    int getInputHeight() const { return input_height_; }
    /**
     * @brief Return the total element count of the model output tensor.
     */
    size_t getOutputSize() const { return output_tensor_size_; }

    /**
     * @brief Return the model output tensor dimensions.
     */
    infer1::Dims getOutputDimensions() const { return output_dimensions_; }
    /**
     * @brief Return the model input tensor data type.
     */
    infer1::DataType getInputDataType() const { return input_data_type_; }
    /**
     * @brief Return the model output tensor data type.
     */
    infer1::DataType getOutputDataType() const { return output_data_type_; }
    /**
     * @brief Return true when DFL regression and class logits use split planar bindings.
     */
    bool hasPlanarDflOutput() const { return output_is_planar_dfl_; }

    /**
     * @brief Return the device buffer bound to the model input tensor.
     */
    void* getInputDeviceBuffer() const;
    /**
     * @brief Return the device buffer bound to the model output tensor.
     */
    void* getOutputDeviceBuffer() const;
    std::vector<const void*> getPlanarDflOutputDeviceBuffers() const;

    /**
     * @brief Enqueue the runtime context and any adaptive output assembly on one stream.
     */
    bool enqueue(rtStream_t stream);

private:
    /**
     * @brief Queue inference and adaptive output assembly on the supplied stream.
     */
    bool enqueueContext(rtStream_t stream);

    std::unique_ptr<infer1::IRuntime> runtime_ptr_ {nullptr};
    std::shared_ptr<infer1::IEngine> engine_ptr_ {nullptr};
    std::shared_ptr<samplesCommon::RppBufferManager> buffer_ptr_ {nullptr};
    std::unique_ptr<infer1::IExecutionContext> context_ptr_ {nullptr};

    int input_width_ = 0;
    int input_height_ = 0;
    size_t output_tensor_size_ = 0;
    std::string onnx_model_path_;
    bool bf16_input_;

    std::string input_name_;
    std::string output_name_;
    std::vector<std::string> output_names_;
    std::vector<std::size_t> output_bytes_;
    void* combined_output_device_ = nullptr;
    bool output_is_planar_dfl_ = false;
    infer1::Dims output_dimensions_;
    infer1::DataType input_data_type_ {infer1::DataType::kFLOAT};
    infer1::DataType output_data_type_ {infer1::DataType::kFLOAT};
};

#endif // XDLTEK_SAMPLES_RPP_INFER_ENGINE_H
