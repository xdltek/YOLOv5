<a id="english"></a>

# RPP Inference Module

Language switch: click [English](#english) or [中文](#chinese) to jump to the corresponding section.

This module wraps OpenRT on RPP inference for the validated classic YOLOv5 n/s/m/l/x and YOLOv5u nu/su/mu/lu/xu COCO80 detection profiles at static 640×640, 1280×1024, and 1920×1088 input shapes.

## Responsibilities

- Parse the ONNX model.
- Build the OpenRT on RPP execution engine on the first run, then safely validate and reuse its cache when supported by the installed SDK.
- Own model input and output binding buffers.
- Enqueue inference and adaptive output assembly on the pipeline stream.
- Expose model input shape, output shape, and tensor data types to the pipeline.

## Main API

- `RppInferEngine::init()`
  Builds the inference engine and allocates bindings.
- `RppInferEngine::enqueue()`
  Appends one inference pass to the supplied RPP stream using the current bindings.
- `RppInferEngine::getInputDeviceBuffer()`
  Returns the device buffer consumed by preprocessing.
- `RppInferEngine::getOutputDeviceBuffer()`
  Returns the classic detection output device buffer consumed by postprocessing.
- `RppInferEngine::getPlanarDflOutputDeviceBuffers()`
  Returns the per-scale DFL/class device bindings consumed directly by RPP postprocessing.

## Input And Output

- Input: supported static, simplified YOLOv5 ONNX model path.
- Input binding: Linear BF16 NCHW by default for static three-channel FP32 ONNX models. FP32 is available through `--fp32-input`. The two input bindings use separate engine cache entries.
- Output bindings: BF16 detection data. Classic high-resolution profiles may use a device-side scale concatenation; YOLOv5u profiles expose six per-scale DFL/class bindings that RPP postprocessing consumes directly without a host copy or full-output merge.

## Reuse Notes

Reuse this module when the model can be loaded through the same OpenRT on RPP ONNX flow. Keep model-specific preprocessing, postprocessing, labels, and visualization outside this module.

The cache is stored under `<model-directory>/.engine_cache/`. Its key includes ONNX content, OpenRT version, and engine build settings. Initialization prints whether it built, reused, or rejected a cached engine. Any OpenRT error reported during deserialization makes the cache invalid and triggers a safe ONNX rebuild.

---

<a id="chinese"></a>

# RPP 推理模块

语言切换：点击 [English](#english) 或 [中文](#chinese) 跳转到对应语言章节。

本模块封装已验证的经典 YOLOv5 n/s/m/l/x 与 YOLOv5u nu/su/mu/lu/xu COCO80 检测模型在 OpenRT on RPP 上的推理流程，支持静态 640×640、1280×1024 和 1920×1088 输入尺寸。

## 模块职责

- 解析 ONNX 模型。
- 首次运行时构建 OpenRT on RPP 执行 engine；后续在本机 SDK 支持时安全验证并复用缓存。
- 管理模型输入和输出 binding buffer。
- 在 pipeline 执行流上提交推理和自适应输出拼接。
- 向 pipeline 暴露模型输入尺寸、输出尺寸和 tensor 数据类型。

## 主要 API

- `RppInferEngine::init()`
  构建推理 engine 并分配 binding。
- `RppInferEngine::enqueue()`
  使用当前 binding 将一次推理提交到指定 RPP stream。
- `RppInferEngine::getInputDeviceBuffer()`
  返回前处理写入的 device buffer。
- `RppInferEngine::getOutputDeviceBuffer()`
  返回后处理读取的经典检测输出 device buffer。
- `RppInferEngine::getPlanarDflOutputDeviceBuffers()`
  返回 RPP 后处理直接消费的分尺度 DFL/类别 device binding。

## 输入输出

- 输入：受支持的静态维度、已简化 YOLOv5 ONNX 模型路径。
- 输入绑定：三通道静态 FP32 ONNX 模型默认使用线性 BF16 NCHW。通过 `--fp32-input` 可选择 FP32，两种输入绑定分别缓存引擎。
- 输出 binding：BF16 检测数据。高分辨率经典模型可在 device 侧拼接各尺度输出；YOLOv5u 模型暴露六个分尺度 DFL/类别 binding，由 RPP 后处理直接消费，不回传 host，也不合并完整输出。

## 复用说明

当模型可以通过相同的 OpenRT on RPP ONNX 流程加载时，可复用本模块。模型相关的前处理、后处理、标签和可视化逻辑应放在本模块之外。

缓存保存在 `<模型目录>/.engine_cache/` 下，缓存键包含 ONNX 内容、OpenRT 版本和 engine 构建配置。初始化日志会明确打印本次是新建、复用还是拒绝缓存。反序列化期间只要 OpenRT 报告错误，该缓存即视为无效，并安全回退到 ONNX 重建。
