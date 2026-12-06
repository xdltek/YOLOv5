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
- The performance report highlights combined H2D/D2H latency and separates DFL decode, SDK NMS, and result gather/restore time.
- 640×640 profiles retain their already-compatible preprocessing and postprocessing SRAM allocations across frames. High-resolution YOLOv5u keeps only its bounded result-compaction workspace resident and uses device-side Gather for the selected NMS prefix; temporary DFL decode SRAM is still released before the next frame.
- The application does not use a full Graph execution mode and does not rewrite the ONNX file.

### High-resolution support

- Channel-partitioned RPP preprocessing keeps large static inputs within the 24 MiB SRAM budget.
- Classic detection heads expose scale outputs before a large final concatenation.
- YOLOv5u heads expose DFL and class bindings per scale; RPP consumes them directly for DFL decode and NMS.
- High-resolution YOLOv5u gathers only the bounded NMS result rows inside OpenRT instead of copying the complete normalized candidate tensor into SRAM.
- No CPU fallback or external NMS shared library is required.

### Qualified models and reference performance

| Model | Input | End-to-end latency | End-to-end FPS | OpenRT model FPS | Accelerator compute FPS | Status |
|---|---|---:|---:|---:|---:|---|
| YOLOv5n | 640×640 | 9.321 ms | 107.288 | 333.840 | 141.402 | PASS |
| YOLOv5s | 640×640 | 10.525 ms | 95.011 | 239.733 | 120.058 | PASS |
| YOLOv5m | 640×640 | 16.352 ms | 61.155 | 99.490 | 71.212 | PASS |
| YOLOv5l | 640×640 | 23.324 ms | 42.874 | 62.405 | 48.196 | PASS |
| YOLOv5x | 640×640 | 37.158 ms | 26.912 | 33.326 | 28.825 | PASS |
| YOLOv5nu | 640×640 | 8.372 ms | 119.447 | 293.118 | 161.812 | PASS |
| YOLOv5su | 640×640 | 9.822 ms | 101.816 | 202.357 | 130.446 | PASS |
| YOLOv5mu | 640×640 | 17.104 ms | 58.465 | 87.579 | 68.404 | PASS |
| YOLOv5lu | 640×640 | 23.986 ms | 41.690 | 54.161 | 46.720 | PASS |
| YOLOv5xu | 640×640 | 39.360 ms | 25.406 | 29.677 | 27.136 | PASS |
| YOLOv5n | 1280×1024 | 27.907 ms | 35.833 | 79.620 | 40.199 | PASS |
| YOLOv5s | 1280×1024 | 33.172 ms | 30.146 | 57.210 | 33.349 | PASS |
| YOLOv5m | 1280×1024 | 51.970 ms | 19.242 | 26.890 | 20.454 | PASS |
| YOLOv5l | 1280×1024 | 74.001 ms | 13.513 | 17.246 | 14.110 | PASS |
| YOLOv5x | 1280×1024 | 130.819 ms | 7.644 | 8.714 | 7.832 | PASS |
| YOLOv5nu | 1280×1024 | 26.298 ms | 38.025 | 115.871 | 42.140 | PASS |
| YOLOv5su | 1280×1024 | 34.333 ms | 29.127 | 61.564 | 31.468 | PASS |
| YOLOv5mu | 1280×1024 | 56.628 ms | 17.659 | 25.646 | 18.422 | PASS |
| YOLOv5lu | 1280×1024 | 80.972 ms | 12.350 | 15.822 | 12.761 | PASS |
| YOLOv5xu | 1280×1024 | 143.321 ms | 6.977 | 7.989 | 7.108 | PASS |
| YOLOv5n | 1920×1088 | 40.598 ms | 24.632 | 52.727 | 26.557 | PASS |
| YOLOv5s | 1920×1088 | 50.607 ms | 19.760 | 34.698 | 20.994 | PASS |
| YOLOv5m | 1920×1088 | 88.430 ms | 11.308 | 15.285 | 11.749 | PASS |
| YOLOv5l | 1920×1088 | 120.996 ms | 8.265 | 10.195 | 8.498 | PASS |
| YOLOv5x | 1920×1088 | 197.987 ms | 5.051 | 5.697 | 5.133 | PASS |
| YOLOv5nu | 1920×1088 | 36.938 ms | 27.073 | 66.620 | 29.023 | PASS |
| YOLOv5su | 1920×1088 | 49.802 ms | 20.080 | 36.578 | 21.194 | PASS |
| YOLOv5mu | 1920×1088 | 91.313 ms | 10.951 | 14.573 | 11.289 | PASS |
| YOLOv5lu | 1920×1088 | 125.570 ms | 7.964 | 9.557 | 8.110 | PASS |
| YOLOv5xu | 1920×1088 | 212.832 ms | 4.699 | 5.245 | 4.754 | PASS |

Each result is the average of 20 measured RGB frames after one complete-pipeline warmup. Engine construction and visualization are excluded. Accelerator stage times use timing-enabled RPP runtime events, while end-to-end time uses a Host monotonic clock and includes one H2D, all RPP/OpenRT processing, one compact D2H, host record unpacking, and runtime submission overhead. Model files are validation inputs and are not included in the repository or release package.

### Qualification boundaries

- All 30 static COCO80 profiles completed end-to-end inference with non-empty results.
- Representative classic 640×640, YOLOv5su 1280×1024, and YOLOv5su 1920×1088 rendered outputs remained byte-identical to the previous synchronous implementation; detection counts remained 21, 34, and 32.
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
- 性能报告突出显示 H2D/D2H 合计延迟，并分别报告 DFL 解码、SDK NMS 和结果 gather/坐标恢复耗时。
- 640×640 规格在帧间保留已验证可共存的前后处理 SRAM。高分辨率 YOLOv5u 仅常驻有界结果压缩工作区，并在 device 侧 Gather NMS 选中前缀；临时 DFL 解码 SRAM 仍会在下一帧前释放。
- 应用不使用完整 Graph 执行模式，也不重写 ONNX 文件。

### 高分辨率支持

- RPP 按通道拆分前处理，使大尺寸静态输入满足 24 MiB SRAM 预算。
- 经典检测头在末端大张量拼接前暴露各尺度输出。
- YOLOv5u 检测头按尺度暴露 DFL 与类别 binding，RPP 直接完成 DFL 解码与 NMS。
- 高分辨率 YOLOv5u 在 OpenRT 内只 Gather 有界 NMS 结果行，不再把完整归一化候选 tensor 搬入 SRAM。
- 不需要 CPU fallback 或额外 NMS 共享库。

### 已验证模型与参考性能

| 模型 | 输入 | 端到端延迟 | 端到端 FPS | OpenRT 模型 FPS | 加速计算 FPS | 状态 |
|---|---|---:|---:|---:|---:|---|
| YOLOv5n | 640×640 | 9.321 ms | 107.288 | 333.840 | 141.402 | 通过 |
| YOLOv5s | 640×640 | 10.525 ms | 95.011 | 239.733 | 120.058 | 通过 |
| YOLOv5m | 640×640 | 16.352 ms | 61.155 | 99.490 | 71.212 | 通过 |
| YOLOv5l | 640×640 | 23.324 ms | 42.874 | 62.405 | 48.196 | 通过 |
| YOLOv5x | 640×640 | 37.158 ms | 26.912 | 33.326 | 28.825 | 通过 |
| YOLOv5nu | 640×640 | 8.372 ms | 119.447 | 293.118 | 161.812 | 通过 |
| YOLOv5su | 640×640 | 9.822 ms | 101.816 | 202.357 | 130.446 | 通过 |
| YOLOv5mu | 640×640 | 17.104 ms | 58.465 | 87.579 | 68.404 | 通过 |
| YOLOv5lu | 640×640 | 23.986 ms | 41.690 | 54.161 | 46.720 | 通过 |
| YOLOv5xu | 640×640 | 39.360 ms | 25.406 | 29.677 | 27.136 | 通过 |
| YOLOv5n | 1280×1024 | 27.907 ms | 35.833 | 79.620 | 40.199 | 通过 |
| YOLOv5s | 1280×1024 | 33.172 ms | 30.146 | 57.210 | 33.349 | 通过 |
| YOLOv5m | 1280×1024 | 51.970 ms | 19.242 | 26.890 | 20.454 | 通过 |
| YOLOv5l | 1280×1024 | 74.001 ms | 13.513 | 17.246 | 14.110 | 通过 |
| YOLOv5x | 1280×1024 | 130.819 ms | 7.644 | 8.714 | 7.832 | 通过 |
| YOLOv5nu | 1280×1024 | 26.298 ms | 38.025 | 115.871 | 42.140 | 通过 |
| YOLOv5su | 1280×1024 | 34.333 ms | 29.127 | 61.564 | 31.468 | 通过 |
| YOLOv5mu | 1280×1024 | 56.628 ms | 17.659 | 25.646 | 18.422 | 通过 |
| YOLOv5lu | 1280×1024 | 80.972 ms | 12.350 | 15.822 | 12.761 | 通过 |
| YOLOv5xu | 1280×1024 | 143.321 ms | 6.977 | 7.989 | 7.108 | 通过 |
| YOLOv5n | 1920×1088 | 40.598 ms | 24.632 | 52.727 | 26.557 | 通过 |
| YOLOv5s | 1920×1088 | 50.607 ms | 19.760 | 34.698 | 20.994 | 通过 |
| YOLOv5m | 1920×1088 | 88.430 ms | 11.308 | 15.285 | 11.749 | 通过 |
| YOLOv5l | 1920×1088 | 120.996 ms | 8.265 | 10.195 | 8.498 | 通过 |
| YOLOv5x | 1920×1088 | 197.987 ms | 5.051 | 5.697 | 5.133 | 通过 |
| YOLOv5nu | 1920×1088 | 36.938 ms | 27.073 | 66.620 | 29.023 | 通过 |
| YOLOv5su | 1920×1088 | 49.802 ms | 20.080 | 36.578 | 21.194 | 通过 |
| YOLOv5mu | 1920×1088 | 91.313 ms | 10.951 | 14.573 | 11.289 | 通过 |
| YOLOv5lu | 1920×1088 | 125.570 ms | 7.964 | 9.557 | 8.110 | 通过 |
| YOLOv5xu | 1920×1088 | 212.832 ms | 4.699 | 5.245 | 4.754 | 通过 |

每项结果均为完整 pipeline warmup 1 次后正式测量 20 帧 RGB 的平均值，不包含 engine 构建和可视化。加速器各阶段使用 RPP timing event 统计设备时间；端到端时间使用 Host 单调时钟，包含一次 H2D、全部 RPP/OpenRT 处理、一次紧凑 D2H、host 记录解包和 runtime 提交开销。模型文件仅作为验证输入，不包含在仓库或发布包中。

### 资格验证边界

- 30 个静态 COCO80 规格均完成端到端推理并获得非空结果。
- 经典 640×640、YOLOv5su 1280×1024 和 YOLOv5su 1920×1088 三条代表路径的渲染结果与此前同步实现保持逐字节一致，检测数量保持 21、34 和 32。
- 以上检查验证了用户提供图片上的功能兼容性；在宣称客户数据上的统计精度等价前，仍需完成数据集级 mAP 验收。
- 性能会随加速器、SDK、驱动、固件、输入内容和运行条件变化，部署前应在目标环境重新测量。
