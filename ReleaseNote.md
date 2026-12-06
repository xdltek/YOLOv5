<a id="english"></a>

# Release Notes

Language: **English** | [中文](#chinese)

## SDK 1.6.12.1 Application Release

This release qualifies the RPP-accelerated YOLOv5 application on SDK 1.6.12.1. It supports the listed classic YOLOv5 and YOLOv5u COCO80 detection profiles while retaining a clear three-stage application architecture.

### Execution and transfer contract

Each frame follows one fixed path:

```text
Host input -- one H2D --> RPP preprocess -> OpenRT inference -> RPP postprocess/NMS -- one compact D2H --> Host detections
```

- Preprocessing, inference, classic-output extraction, YOLOv5u DFL decoding, confidence reduction, NMS, source-coordinate restoration, and result compaction execute on RPP.
- The host does not receive intermediate tensors and does not execute model preprocessing, decode, or NMS.
- The only output transfer is one fixed 7,232-byte compact detection packet per frame.
- Internal DDR↔SRAM staging is device-local traffic and does not add H2D or D2H operations.
- The application does not use a full Graph execution mode and does not rewrite the ONNX file.

### High-resolution support

- Channel-partitioned RPP preprocessing keeps large static inputs within the 24 MiB SRAM budget.
- Classic detection heads expose scale outputs before a large final concatenation.
- YOLOv5u heads expose DFL and class bindings per scale; RPP consumes them directly for DFL decode and NMS.
- No CPU fallback or external NMS shared library is required.

### Qualified models and reference performance

| Model | Input | End-to-end latency | End-to-end FPS | OpenRT model FPS | Accelerator compute FPS | Status |
|---|---|---:|---:|---:|---:|---|
| YOLOv5n | 640×640 | 10.742 ms | 93.089 | 301.935 | 116.971 | PASS |
| YOLOv5s | 640×640 | 11.097 ms | 90.118 | 233.854 | 110.523 | PASS |
| YOLOv5m | 640×640 | 18.811 ms | 53.160 | 94.996 | 60.947 | PASS |
| YOLOv5l | 640×640 | 26.381 ms | 37.906 | 58.974 | 42.153 | PASS |
| YOLOv5x | 640×640 | 39.996 ms | 25.002 | 32.478 | 26.758 | PASS |
| YOLOv5nu | 640×640 | 9.510 ms | 105.152 | 283.650 | 134.829 | PASS |
| YOLOv5su | 640×640 | 11.236 ms | 89.002 | 195.752 | 112.427 | PASS |
| YOLOv5mu | 640×640 | 20.458 ms | 48.880 | 81.246 | 56.262 | PASS |
| YOLOv5lu | 640×640 | 26.857 ms | 37.234 | 52.036 | 41.256 | PASS |
| YOLOv5xu | 640×640 | 42.879 ms | 23.322 | 28.863 | 24.898 | PASS |
| YOLOv5n | 1280×1024 | 29.984 ms | 33.351 | 67.754 | 36.736 | PASS |
| YOLOv5s | 1280×1024 | 34.918 ms | 28.639 | 50.867 | 31.178 | PASS |
| YOLOv5m | 1280×1024 | 54.443 ms | 18.368 | 25.406 | 19.330 | PASS |
| YOLOv5l | 1280×1024 | 76.922 ms | 13.000 | 16.462 | 13.527 | PASS |
| YOLOv5x | 1280×1024 | 132.925 ms | 7.523 | 8.506 | 7.685 | PASS |
| YOLOv5nu | 1280×1024 | 28.226 ms | 35.428 | 111.302 | 38.834 | PASS |
| YOLOv5su | 1280×1024 | 37.327 ms | 26.790 | 58.784 | 28.760 | PASS |
| YOLOv5mu | 1280×1024 | 60.242 ms | 16.600 | 25.242 | 17.353 | PASS |
| YOLOv5lu | 1280×1024 | 84.332 ms | 11.858 | 15.685 | 12.239 | PASS |
| YOLOv5xu | 1280×1024 | 146.340 ms | 6.833 | 7.942 | 6.960 | PASS |
| YOLOv5n | 1920×1088 | 44.417 ms | 22.514 | 46.853 | 24.174 | PASS |
| YOLOv5s | 1920×1088 | 53.850 ms | 18.570 | 32.388 | 19.629 | PASS |
| YOLOv5m | 1920×1088 | 91.218 ms | 10.963 | 14.668 | 11.341 | PASS |
| YOLOv5l | 1920×1088 | 123.766 ms | 8.080 | 9.918 | 8.282 | PASS |
| YOLOv5x | 1920×1088 | 201.009 ms | 4.975 | 5.611 | 5.051 | PASS |
| YOLOv5nu | 1920×1088 | 40.449 ms | 24.723 | 64.342 | 26.407 | PASS |
| YOLOv5su | 1920×1088 | 52.295 ms | 19.122 | 36.301 | 20.124 | PASS |
| YOLOv5mu | 1920×1088 | 94.053 ms | 10.632 | 14.450 | 10.936 | PASS |
| YOLOv5lu | 1920×1088 | 130.146 ms | 7.684 | 9.511 | 7.841 | PASS |
| YOLOv5xu | 1920×1088 | 216.438 ms | 4.620 | 5.234 | 4.677 | PASS |

Each result is the average of 20 measured RGB frames after one complete-pipeline warmup. Engine construction and visualization are excluded. End-to-end time includes one H2D, all RPP/OpenRT processing, one compact D2H, and host record unpacking. Model files are validation inputs and are not included in the repository or release package.

### Qualification boundaries

- All 30 static COCO80 profiles completed end-to-end inference with non-empty results.
- The classic 640×640 reference result remained byte-identical to the previous exact result.
- On the supplied image, YOLOv5su retained the previous exact selected-detection counts at 1280×1024 (34) and 1920×1088 (32), with visually aligned boxes.
- These checks validate functional compatibility on the supplied image. Dataset-level mAP qualification remains required before claiming statistical accuracy equivalence on customer data.
- Performance varies with accelerator, SDK, driver, firmware, input content, and operating conditions; remeasure on the deployment target.

---

<a id="chinese"></a>

# 发布说明

语言：[English](#english) | **中文**

## SDK 1.6.12.1 应用发布

本版本完成 RPP 加速 YOLOv5 应用在 SDK 1.6.12.1 上的资格验证，支持下表列出的经典 YOLOv5 与 YOLOv5u COCO80 检测规格，并保持清晰的三阶段应用架构。

### 执行与传输约束

每帧遵循固定路径：

```text
Host 输入 -- 一次 H2D --> RPP 前处理 -> OpenRT 推理 -> RPP 后处理/NMS -- 一次紧凑 D2H --> Host 检测结果
```

- 前处理、推理、经典输出提取、YOLOv5u DFL 解码、置信度规约、NMS、原图坐标恢复和结果压缩全部在 RPP 上执行。
- Host 不接收中间 tensor，也不执行模型前处理、解码或 NMS。
- 每帧唯一的输出传输是一次固定 7,232 字节的紧凑检测结果 D2H。
- DDR↔SRAM 分段搬运属于 device 内部流量，不会增加 H2D 或 D2H。
- 应用不使用完整 Graph 执行模式，也不重写 ONNX 文件。

### 高分辨率支持

- RPP 按通道拆分前处理，使大尺寸静态输入满足 24 MiB SRAM 预算。
- 经典检测头在末端大张量拼接前暴露各尺度输出。
- YOLOv5u 检测头按尺度暴露 DFL 与类别 binding，RPP 直接完成 DFL 解码与 NMS。
- 不需要 CPU fallback 或额外 NMS 共享库。

### 已验证模型与参考性能

| 模型 | 输入 | 端到端延迟 | 端到端 FPS | OpenRT 模型 FPS | 加速计算 FPS | 状态 |
|---|---|---:|---:|---:|---:|---|
| YOLOv5n | 640×640 | 10.742 ms | 93.089 | 301.935 | 116.971 | 通过 |
| YOLOv5s | 640×640 | 11.097 ms | 90.118 | 233.854 | 110.523 | 通过 |
| YOLOv5m | 640×640 | 18.811 ms | 53.160 | 94.996 | 60.947 | 通过 |
| YOLOv5l | 640×640 | 26.381 ms | 37.906 | 58.974 | 42.153 | 通过 |
| YOLOv5x | 640×640 | 39.996 ms | 25.002 | 32.478 | 26.758 | 通过 |
| YOLOv5nu | 640×640 | 9.510 ms | 105.152 | 283.650 | 134.829 | 通过 |
| YOLOv5su | 640×640 | 11.236 ms | 89.002 | 195.752 | 112.427 | 通过 |
| YOLOv5mu | 640×640 | 20.458 ms | 48.880 | 81.246 | 56.262 | 通过 |
| YOLOv5lu | 640×640 | 26.857 ms | 37.234 | 52.036 | 41.256 | 通过 |
| YOLOv5xu | 640×640 | 42.879 ms | 23.322 | 28.863 | 24.898 | 通过 |
| YOLOv5n | 1280×1024 | 29.984 ms | 33.351 | 67.754 | 36.736 | 通过 |
| YOLOv5s | 1280×1024 | 34.918 ms | 28.639 | 50.867 | 31.178 | 通过 |
| YOLOv5m | 1280×1024 | 54.443 ms | 18.368 | 25.406 | 19.330 | 通过 |
| YOLOv5l | 1280×1024 | 76.922 ms | 13.000 | 16.462 | 13.527 | 通过 |
| YOLOv5x | 1280×1024 | 132.925 ms | 7.523 | 8.506 | 7.685 | 通过 |
| YOLOv5nu | 1280×1024 | 28.226 ms | 35.428 | 111.302 | 38.834 | 通过 |
| YOLOv5su | 1280×1024 | 37.327 ms | 26.790 | 58.784 | 28.760 | 通过 |
| YOLOv5mu | 1280×1024 | 60.242 ms | 16.600 | 25.242 | 17.353 | 通过 |
| YOLOv5lu | 1280×1024 | 84.332 ms | 11.858 | 15.685 | 12.239 | 通过 |
| YOLOv5xu | 1280×1024 | 146.340 ms | 6.833 | 7.942 | 6.960 | 通过 |
| YOLOv5n | 1920×1088 | 44.417 ms | 22.514 | 46.853 | 24.174 | 通过 |
| YOLOv5s | 1920×1088 | 53.850 ms | 18.570 | 32.388 | 19.629 | 通过 |
| YOLOv5m | 1920×1088 | 91.218 ms | 10.963 | 14.668 | 11.341 | 通过 |
| YOLOv5l | 1920×1088 | 123.766 ms | 8.080 | 9.918 | 8.282 | 通过 |
| YOLOv5x | 1920×1088 | 201.009 ms | 4.975 | 5.611 | 5.051 | 通过 |
| YOLOv5nu | 1920×1088 | 40.449 ms | 24.723 | 64.342 | 26.407 | 通过 |
| YOLOv5su | 1920×1088 | 52.295 ms | 19.122 | 36.301 | 20.124 | 通过 |
| YOLOv5mu | 1920×1088 | 94.053 ms | 10.632 | 14.450 | 10.936 | 通过 |
| YOLOv5lu | 1920×1088 | 130.146 ms | 7.684 | 9.511 | 7.841 | 通过 |
| YOLOv5xu | 1920×1088 | 216.438 ms | 4.620 | 5.234 | 4.677 | 通过 |

每项结果均为完整 pipeline warmup 1 次后正式测量 20 帧 RGB 的平均值，不包含 engine 构建和可视化。端到端时间包含一次 H2D、全部 RPP/OpenRT 处理、一次紧凑 D2H 和 host 记录解包。模型文件仅作为验证输入，不包含在仓库或发布包中。

### 资格验证边界

- 30 个静态 COCO80 规格均完成端到端推理并获得非空结果。
- 经典 640×640 参考图结果与此前精确结果保持逐字节一致。
- 在用户提供的图片上，YOLOv5su 在 1280×1024（34 个）和 1920×1088（32 个）的选中检测数量与此前精确结果一致，检测框目视对齐。
- 以上检查验证了用户提供图片上的功能兼容性；在宣称客户数据上的统计精度等价前，仍需完成数据集级 mAP 验收。
- 性能会随加速器、SDK、驱动、固件、输入内容和运行条件变化，部署前应在目标环境重新测量。
