<a id="english"></a>

# RPP Postprocessing Module

Language: **English** | [中文](#chinese)

This module converts supported YOLOv5 detection outputs into compact detection records entirely on RPP.

## Processing Contract

- Classic YOLOv5 `[N,85]` outputs and YOLOv5u `[84,N]` outputs are supported for the qualified profiles listed in the root README.
- Confidence reduction, classic box extraction, YOLOv5u DFL decoding, filtering, NMS, source-coordinate restoration, and selected-result compaction execute on RPP.
- The postprocessor consumes inference bindings directly on the device. It does not copy full detection tensors to the host and does not run CPU decode or CPU NMS.
- A fixed 7,232-byte compact result packet is returned through the pipeline's only D2H operation for each frame.

High-resolution models expose per-scale output bindings so large intermediate tensors do not need to be assembled into a single SRAM allocation. Any DDR-to-SRAM or SRAM-to-DDR movement required by an RPP kernel is internal device traffic; it is not an additional H2D or D2H transfer.

The DFL decoder uses aligned SRAM loads over complete BF16 rows or contiguous anchor tiles when the plane layout permits. Other shapes use indexed loads. Softmax and the weighted sum use FP32 before the decoder writes BF16 boxes for NMS.

For class-agnostic YOLOv5u detection with split DFL output, OpenRT reduces the planar class scores to one score per anchor. For split and integrated BF16 outputs, OpenRT gathers up to 300 selected rows so result compaction can recover the original class and confidence. DFL, NMS, result restoration, and the final D2H run in order on one stream. When the preprocessing workspace has enough capacity, DFL reuses it after the model input is written to DDR. The standalone path releases its temporary DFL workspace after the D2H completion event.

## Main API

- `RppExactYoloPostprocessor::init()` prepares the RPP decode, confidence-reduction, NMS, and compact-result path.
- `RppExactYoloPostprocessor::run()` executes postprocessing on RPP and performs one compact D2H result transfer.

The host receives final source-coordinate detection records and only unpacks them for visualization and application output.

---

<a id="chinese"></a>

# RPP 后处理模块

语言：[English](#english) | **中文**

本模块完全在 RPP 上将已支持的 YOLOv5 检测输出转换为紧凑检测记录。

## 处理约束

- 支持根 README 已验证规格中的经典 YOLOv5 `[N,85]` 输出和 YOLOv5u `[84,N]` 输出。
- 置信度规约、经典检测框提取、YOLOv5u DFL 解码、过滤、NMS、原图坐标恢复和选中结果压缩均在 RPP 上执行。
- 后处理器直接消费 device 侧推理 binding，不会将完整检测 tensor 回传 host，也不执行 CPU decode 或 CPU NMS。
- 每帧仅通过 pipeline 中唯一的一次 D2H 回传固定 7,232 字节的紧凑结果包。

高分辨率模型通过按尺度输出 binding，避免将大中间 tensor 组装进单个 SRAM 分配。RPP kernel 所需的 DDR→SRAM 或 SRAM→DDR 搬运属于 device 内部流量，不是额外的 H2D 或 D2H。

DFL 解码在布局满足对齐要求时，按完整 BF16 行或连续的 anchor 分块执行 SRAM 对齐读取。其余形状使用索引读取。Softmax 和加权求和使用 FP32，随后写出供 NMS 使用的 BF16 检测框。

对于分离 DFL 输出的 YOLOv5u，类别无关 NMS 先在平面布局上将每个 anchor 的类别分数规约为一个分数。对于分离和集成的 BF16 输出，OpenRT 最多提取 300 个选中行，供结果压缩恢复原始类别和置信度。DFL、NMS、结果恢复和最终 D2H 在同一条流上按顺序执行。当前处理工作区容量足够时，DFL 在模型输入写入 DDR 后复用该工作区。独立后处理路径在 D2H 完成后释放临时 DFL 工作区。

## 主要 API

- `RppExactYoloPostprocessor::init()` 初始化 RPP decode、置信度规约、NMS 和紧凑结果路径。
- `RppExactYoloPostprocessor::run()` 在 RPP 上执行后处理，并完成一次紧凑结果 D2H 回传。

Host 仅接收已恢复为原图坐标的最终检测记录，并将其解包用于可视化和应用输出。
