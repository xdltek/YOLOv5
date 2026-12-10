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

Each frame submits one H2D, RPP preprocessing, OpenRT inference, RPP postprocessing, and one compact D2H on the same stream. Profiles with a resident preprocessing workspace wait at the final D2H. Large classic profiles also wait for preprocessing to finish before releasing its SRAM.

RPP events measure transfers and stage spans. The OpenRT span brackets `enqueue()` and any split-output assembly on the pipeline stream. The application reads the inference events after the final D2H completes. DFL runs inside the model for 640×640 YOLOv5u, and split YOLOv5u heads report DFL separately in postprocessing. Postprocessing also reports SDK NMS and result restoration.

`end_to_end_ms` measures warmed frame latency with the host monotonic clock. It equals the five RPP event spans plus `host_parse_ms` and the remaining `host_overhead_ms`. The remainder includes staging, runtime calls and gaps outside the measured spans. `inference_ms` feeds OpenRT FPS, while `accelerator_compute_ms` sums preprocessing, inference and postprocessing for Accelerator compute FPS.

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

每帧在同一执行流上提交一次 H2D、RPP 前处理、OpenRT 推理、RPP 后处理和一次紧凑结果 D2H。前处理工作区可以常驻时，流水线只在最终 D2H 等待。大尺寸 Classic 规格还需要等待前处理完成，再释放其 SRAM 工作区。

搬运与各阶段使用 RPP 事件计时。OpenRT 耗时覆盖同流 `enqueue()` 所提交的推理和分尺度输出组装。应用在最终 D2H 完成后读取推理事件。640×640 YOLOv5u 的 DFL 在模型内执行，拆分检测头的 YOLOv5u 会在后处理阶段单列 DFL。后处理还单列 SDK NMS 和结果恢复耗时。

`end_to_end_ms` 使用主机单调时钟测量预热后的单帧耗时，等于五段 RPP 事件耗时、结果解包 `host_parse_ms` 与计时区间之外的剩余时间 `host_overhead_ms` 之和。剩余时间包括输入暂存、运行时调用和阶段间隔。`inference_ms` 用于计算 OpenRT FPS，`accelerator_compute_ms` 将前处理、推理和后处理相加，用于计算 Accelerator compute FPS。
