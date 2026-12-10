<a id="english"></a>

# RPP Preprocess Module

Language switch: click [English](#english) or [中文](#chinese) to jump to the corresponding section.

This module prepares YOLOv5 model input tensors on RPP.

## Responsibilities

- Validate host or device input metadata.
- Copy host input through a reusable pinned staging buffer.
- Compute YOLO letterbox scale and padding.
- Convert input format, resize, and normalize into NCHW model layout.
- Reuse the runtime stream and SRAM workspaces across frames.
- Report H2D and preprocessing timings.

## Supported Formats

- `BGR_HWC`
- `RGB_HWC`
- `RGB_CHW`
- `YUV_I420`
The current applications use `BGR_HWC` for RGB image input and `YUV_I420` for raw frame input.

## Main API

- `RppYoloPreprocessor::init()`
  Configures maximum source size, model input shape, and optional BF16 output.
- `RppYoloPreprocessor::run()`
  Runs one preprocessing pass and waits for the model input device buffer to be ready.
- `RppYoloPreprocessor::enqueue()` and `readProfile()`
  Queue preprocessing on the pipeline stream and read the events after that stream completes.
- `RppYoloPreprocessor::releaseSramBuffers()`
  Explicitly releases persistent SRAM workspaces when an integration needs to return the memory early.
- `make_letterbox_info()`
  Computes geometry metadata shared with postprocessing.

## Reuse Notes

Use this module for static linear FP32 or BF16 NCHW input with YOLOv5 letterbox and `[0, 1]` normalization. The output type must match the engine binding. BF16 output uses the same sampling and color arithmetic and packs two zero values per aligned padding store. The stage uses local SDK runtime calls and source kernels.

---

<a id="chinese"></a>

# RPP 前处理模块

语言切换：点击 [English](#english) 或 [中文](#chinese) 跳转到对应语言章节。

本模块在 RPP 上准备 YOLOv5 模型输入 tensor。

## 模块职责

- 校验 host 或 device 输入元数据。
- 通过可复用的页锁定 Host 中转缓冲区复制输入。
- 计算 YOLO letterbox 缩放比例和 padding。
- 完成格式转换、resize、归一化，并写入 NCHW 模型输入布局。
- 跨帧复用 runtime stream 和 SRAM workspace。
- 上报 H2D 和前处理耗时。

## 支持格式

- `BGR_HWC`
- `RGB_HWC`
- `RGB_CHW`
- `YUV_I420`
当前应用使用 `BGR_HWC` 处理 RGB 图片输入，使用 `YUV_I420` 处理原始帧输入。

## 主要 API

- `RppYoloPreprocessor::init()`
  配置最大源图尺寸、模型输入尺寸及可选的 BF16 输出。
- `RppYoloPreprocessor::run()`
  执行一次前处理，等待模型输入设备缓冲区就绪。
- `RppYoloPreprocessor::enqueue()` 和 `readProfile()`
  将前处理提交到流水线执行流，并在该流完成后读取计时事件。
- `RppYoloPreprocessor::releaseSramBuffers()`
  在集成方需要提前归还内存时，显式释放持久化 SRAM workspace。
- `make_letterbox_info()`
  计算与后处理共享的几何信息。

## 复用说明

本模块适用于静态线性 FP32 或 BF16 NCHW 输入，执行 YOLOv5 letterbox 和 `[0, 1]` 归一化。输出类型应与引擎输入绑定一致。BF16 输出沿用相同的采样与颜色运算，每次对齐的补边写入可填充两个零值。前处理通过本地 SDK runtime API 和源码 kernel 执行。
