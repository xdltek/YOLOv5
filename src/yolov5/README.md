<a id="english"></a>

# YOLOv5 Application Module

Language switch: click [English](#english) or [中文](#chinese) to jump to the corresponding section.

This module contains the reusable YOLOv5 application layer.

## Responsibilities

- Define detection and letterbox data structures.
- Provide the COCO 80-class label table.
- Compose preprocessing, inference, and postprocessing through `YoloV5Pipeline`.
- Draw detections and save rendered images.

## Main API

- `YoloV5Pipeline::init()`
  Initializes OpenRT on RPP inference and RPP postprocessing.
- `YoloV5Pipeline::runRgb()`
  Runs one RGB/BGR image through the full pipeline.
- `YoloV5Pipeline::runI420()`
  Runs one packed I420 frame through the full pipeline.
- `draw_detections()`
  Draws detection boxes on an OpenCV image.

## Timing Contract

`YoloV5StageTimes` reports the only H2D and D2H operations separately. Each frame performs one input H2D, then RPP preprocessing, same-stream OpenRT inference, and RPP postprocessing, followed by one compact-result D2H. Transfer and accelerator stage times use timing-enabled RPP runtime events. Postprocessing additionally reports SDK NMS and result gather/restore time. DFL is marked as not applicable for classic heads, included in the OpenRT model for 640×640 YOLOv5u, or measured explicitly in RPP postprocessing for split high-resolution YOLOv5u heads. `end_to_end_ms` uses a Host monotonic clock for the complete pipeline; `host_overhead_ms` is the residual after device stages and host result unpacking. `inference_ms` drives model-only `OpenRT model FPS`, while `accelerator_compute_ms` covers preprocessing, inference, and postprocessing for `Accelerator compute FPS`.

---

<a id="chinese"></a>

# YOLOv5 应用模块

语言切换：点击 [English](#english) 或 [中文](#chinese) 跳转到对应语言章节。

本模块包含可复用的 YOLOv5 应用层。

## 模块职责

- 定义检测结果和 letterbox 数据结构。
- 提供 COCO 80 类 label 表。
- 通过 `YoloV5Pipeline` 组合前处理、推理和后处理。
- 绘制检测框并保存结果图片。

## 主要 API

- `YoloV5Pipeline::init()`
  初始化 OpenRT on RPP 推理和 RPP 后处理。
- `YoloV5Pipeline::runRgb()`
  执行一张 RGB/BGR 图片的完整 pipeline。
- `YoloV5Pipeline::runI420()`
  执行一帧 packed I420 数据的完整 pipeline。
- `draw_detections()`
  在 OpenCV 图片上绘制检测框。

## 计时约束

`YoloV5StageTimes` 单独上报唯一的一次 H2D 和 D2H。每帧先执行一次输入 H2D，随后在同一执行流上完成 RPP 前处理、OpenRT 推理和 RPP 后处理，最后执行一次紧凑结果 D2H。传输与加速器阶段时间使用 RPP timing event；后处理进一步报告 SDK NMS 和结果 gather/坐标恢复。DFL 对经典检测头标记为“不适用”，对 640×640 YOLOv5u 标记为“已计入 OpenRT 模型”，对拆分后的高分辨率 YOLOv5u 则单独统计 RPP 后处理时间。`end_to_end_ms` 使用 Host 单调时钟统计完整 pipeline，`host_overhead_ms` 表示扣除设备阶段与 host 结果解包后的剩余开销。`inference_ms` 用于计算仅包含模型执行的 `OpenRT model FPS`，`accelerator_compute_ms` 用于计算包含前处理、推理和后处理的 `Accelerator compute FPS`。
