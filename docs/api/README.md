<a id="english"></a>

# API Documentation

Language: **English** | [中文](#chinese)

This page links to the reusable interfaces in the RPP-accelerated YOLOv5 application.

## Modules

- [RPP acceleration layer](../../rpp/README.md)
- [OpenRT inference](../../rpp/inference/README.md)
- [RPP preprocessing](../../rpp/preprocess/README.md)
- [RPP postprocessing](../../rpp/postprocess/README.md)
- [YOLOv5 application pipeline](../../src/yolov5/README.md)
- [Shared utilities](../../src/utils/README.md)
- [Performance tracing](../../src/perf/README.md)
- [RGB image application](../../demos/rgb_image/README.md)
- [I420 YUV frame application](../../demos/yuv_frame/README.md)

## Primary Interfaces

- `YoloV5Pipeline`: composes one input H2D, RPP preprocessing, OpenRT inference, RPP postprocessing, and one compact result D2H.
- `RppInferEngine`: loads ONNX, creates or restores the OpenRT engine, manages device bindings, and enqueues inference on the pipeline stream.
- `RppYoloPreprocessor`: performs letterbox resize, format conversion, and normalization on RPP.
- `RppExactYoloPostprocessor`: performs output normalization, DFL decoding when required, confidence reduction, NMS, and result compaction on RPP.

Use the module guides for detailed input/output contracts and integration boundaries.

---

<a id="chinese"></a>

# API 文档

语言：[English](#english) | **中文**

本页提供 RPP 加速 YOLOv5 应用的可复用接口入口。

## 模块

- [RPP 加速层](../../rpp/README.md)
- [OpenRT 推理](../../rpp/inference/README.md)
- [RPP 前处理](../../rpp/preprocess/README.md)
- [RPP 后处理](../../rpp/postprocess/README.md)
- [YOLOv5 应用 pipeline](../../src/yolov5/README.md)
- [公共工具](../../src/utils/README.md)
- [性能追踪](../../src/perf/README.md)
- [RGB 图片应用](../../demos/rgb_image/README.md)
- [I420 YUV 帧应用](../../demos/yuv_frame/README.md)

## 主要接口

- `YoloV5Pipeline`：组装一次输入 H2D、RPP 前处理、OpenRT 推理、RPP 后处理和一次紧凑结果 D2H。
- `RppInferEngine`：负责 ONNX 加载、OpenRT engine 创建或恢复、device binding 管理，并在 pipeline stream 上提交推理。
- `RppYoloPreprocessor`：在 RPP 上执行 letterbox resize、格式转换和归一化。
- `RppExactYoloPostprocessor`：在 RPP 上执行输出归一化、必要时的 DFL 解码、置信度规约、NMS 和结果压缩。

详细输入输出约束和集成边界请参考各模块说明。
