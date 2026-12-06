<a id="english"></a>

# RPP Acceleration Layer

Language: **English** | [中文](#chinese)

This directory contains the hardware-facing implementation for YOLOv5 preprocessing, OpenRT inference, and postprocessing. Applications normally integrate through `src/yolov5/YoloV5Pipeline`.

## Modules

- `preprocess/`: RPP letterbox resize, color/format conversion, and normalization for RGB/BGR and I420 input.
- `inference/`: OpenRT ONNX loading, engine cache management, device bindings, and inference execution.
- `postprocess/`: RPP classic-output extraction, YOLOv5u DFL decoding, confidence reduction, NMS, and compact-result generation.

## Per-frame Transfer Contract

```text
Host RGB/BGR or I420 input
        |
        | exactly one H2D
        v
RPP preprocess -> OpenRT inference -> RPP decode/filter/NMS/compact
                                                        |
                                                        | exactly one D2H
                                                        v
                                               Compact detections
```

The preprocessing output remains on the device and becomes the inference input directly. Inference outputs also remain on the device and are consumed directly by `RppExactYoloPostprocessor`. The host never receives a full input tensor or full detection tensor between stages, and it does not run model preprocessing, DFL decoding, confidence reduction, or NMS.

The final D2H operation returns a fixed 7,232-byte packet containing final source-image coordinates, confidence, and class ID. The host only unpacks these records for drawing and file output.

Large static resolutions may require internal RPP DDR↔SRAM staging or per-scale bindings to stay within the 24 MiB SRAM limit. This traffic remains entirely on the accelerator and does not add Host↔Device transfers.

## Supported Output Contracts

The qualified release profiles cover classic YOLOv5 `[N,85]` output and YOLOv5u `[84,N]` output. High-resolution YOLOv5u inference exposes DFL and class planes per detection scale; RPP decodes these bindings directly without assembling a full host-side tensor.

The exact supported model and resolution combinations are listed in the root [README](../README.md#validated-models).

## Timing

Applications report these independent intervals:

```text
Input H2D | RPP preprocess | OpenRT model | RPP postprocess | Output D2H
```

`End-to-end FPS` covers the complete measured frame. `OpenRT model FPS` covers model execution only. `Accelerator compute FPS` covers RPP preprocessing, OpenRT inference, and RPP postprocessing. Optional detailed device tracing is available with `-DYOLO_ENABLE_RPP_PERF=ON`.

## Integration Guidance

1. Use `YoloV5Pipeline` as the normal application entry point.
2. Select `runRgb()` or `runI420()` for the source format.
3. Keep warmup and loop policy in the application executable.
4. Use the lower-level RPP classes directly only for focused module integration or measurement.

`RppInferEngine` owns model execution and device bindings. `RppYoloPreprocessor` owns input tensor preparation. `RppExactYoloPostprocessor` owns detection decoding, filtering, NMS, and compact result generation. Labels, visualization, CLI parsing, and files remain in the application layer.

---

<a id="chinese"></a>

# RPP 加速层

语言：[English](#english) | **中文**

本目录包含 YOLOv5 前处理、OpenRT 推理和后处理的硬件侧实现。应用通常通过 `src/yolov5/YoloV5Pipeline` 集成。

## 模块

- `preprocess/`：面向 RGB/BGR 和 I420 输入的 RPP letterbox resize、颜色/格式转换和归一化。
- `inference/`：OpenRT ONNX 加载、engine cache 管理、device binding 和推理执行。
- `postprocess/`：RPP 经典输出提取、YOLOv5u DFL 解码、置信度规约、NMS 和紧凑结果生成。

## 单帧传输约束

```text
Host RGB/BGR 或 I420 输入
        |
        | 仅一次 H2D
        v
RPP 前处理 -> OpenRT 推理 -> RPP 解码/过滤/NMS/压缩
                                                |
                                                | 仅一次 D2H
                                                v
                                            紧凑检测结果
```

前处理输出始终保留在 device 侧并直接作为推理输入。推理输出同样保留在 device 侧，由 `RppExactYoloPostprocessor` 直接消费。各阶段之间不会向 host 回传完整输入 tensor 或完整检测 tensor；host 不执行模型前处理、DFL 解码、置信度规约或 NMS。

最终 D2H 仅回传固定 7,232 字节的紧凑结果包，其中已包含最终原图坐标、置信度和类别 ID。Host 随后只解包记录，用于绘制和文件输出。

大尺寸静态输入可能需要 RPP 内部 DDR↔SRAM 分段搬运或按尺度 binding，以满足 24 MiB SRAM 限制。这些流量全部发生在加速器内部，不会增加 Host↔Device 传输次数。

## 支持的输出约束

已验证发布规格覆盖经典 YOLOv5 `[N,85]` 输出和 YOLOv5u `[84,N]` 输出。高分辨率 YOLOv5u 推理按检测尺度暴露 DFL 与类别平面，RPP 直接解码这些 binding，不在 host 侧组装完整 tensor。

具体支持的模型与分辨率组合请参见根目录 [README](../README.md#已验证模型)。

## 性能计时

应用分别报告以下区间：

```text
输入 H2D | RPP 前处理 | OpenRT 模型 | RPP 后处理 | 输出 D2H
```

`端到端 FPS` 覆盖完整测量帧；`OpenRT 模型 FPS` 仅覆盖模型执行；`加速计算 FPS` 覆盖 RPP 前处理、OpenRT 推理和 RPP 后处理。使用 `-DYOLO_ENABLE_RPP_PERF=ON` 可启用更细粒度的 device trace。

## 集成建议

1. 正常应用使用 `YoloV5Pipeline` 作为入口。
2. 根据输入格式选择 `runRgb()` 或 `runI420()`。
3. Warmup 和循环测量策略保留在应用可执行程序中。
4. 仅在模块集成或专项测量时直接使用底层 RPP 类。

`RppInferEngine` 管理模型执行和 device binding；`RppYoloPreprocessor` 管理输入 tensor 准备；`RppExactYoloPostprocessor` 管理检测解码、过滤、NMS 和紧凑结果生成。标签、可视化、命令行解析和文件处理属于应用层。
