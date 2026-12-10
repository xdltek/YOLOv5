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

The DFL decoder groups complete anchor-grid rows per RPP block based on the scale dimensions. Scales with 64-byte-aligned BF16 rows use aligned SRAM loads. It uses FP32 for Softmax and the weighted sum, then writes BF16 boxes for NMS.

For class-agnostic YOLOv5u detection, OpenRT reduces the planar class scores to one score per anchor. It gathers full class scores for the selected rows so result compaction can recover the original class and confidence. The application queues NMS, result restoration, and the final D2H on the same stream.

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

DFL 解码按各尺度的网格尺寸，将完整的 anchor 行合并到 RPP block 中执行。BF16 行满足 64 字节对齐时使用对齐 SRAM 读取。Softmax 和加权求和使用 FP32，随后写出供 NMS 使用的 BF16 检测框。

YOLOv5u 的类别无关 NMS 路径先在平面布局上规约类别分数，每个 anchor 得到一个分数。OpenRT 为选中的行提取完整类别分数，供结果压缩恢复原始类别和置信度。NMS、结果恢复和最终 D2H 按同一条流的顺序提交。

## 主要 API

- `RppExactYoloPostprocessor::init()` 初始化 RPP decode、置信度规约、NMS 和紧凑结果路径。
- `RppExactYoloPostprocessor::run()` 在 RPP 上执行后处理，并完成一次紧凑结果 D2H 回传。

Host 仅接收已恢复为原图坐标的最终检测记录，并将其解包用于可视化和应用输出。
