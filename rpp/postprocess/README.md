<a id="english"></a>

# RPP Postprocess Module

Language switch: click [English](#english) or [中文](#chinese) to jump to the corresponding section.

This module converts YOLOv5 model output into compact detection records.

## Responsibilities

- Consume the row-major BF16 output normalized by the OpenRT model engine.
- Use the application-local RPP optimized NMS for the qualified 8,400-row output contract.
- Apply exact suppression to the returned compact list and preserve real confidence scores.
- Use an exact host fallback for larger or classic output heads that did not qualify with the optimized geometry.
- Restore boxes from letterboxed model coordinates to source coordinates.

## Output Contract

The postprocess layer accepts both supported row contracts:

```text
[x, y, w, h, objectness, class_scores...]
[x, y, w, h, class_scores...]
```

The inference engine transposes channel-major `[84,N]` output before postprocessing. Release support still depends on the exact model/shape qualification published in the root README.

## CPU Boundary

For the qualified 8,400-row path, filtering and NMS run on RPP and only a fixed compact packet is returned. The exact fallback copies the BF16 rows to host and runs deterministic NMS; the console report exposes this transfer and host result-processing cost.

## Main API

- `RppYoloPostprocessor::init()`
  Initializes the optimized RPP NMS path and persistent compact-result buffers.
- `RppYoloPostprocessor::run()`
  Executes device NMS, compact D2H copy, and exact compact-list parsing.
- `RppExactYoloPostprocessor`
  Provides the deterministic fallback for unqualified optimized-NMS output sizes.

---

<a id="chinese"></a>

# RPP 后处理模块

语言切换：点击 [English](#english) 或 [中文](#chinese) 跳转到对应语言章节。

本模块将 YOLOv5 模型输出转换为 compact 检测记录。

## 模块职责

- 消费 OpenRT 模型 engine 已归一化的行优先 BF16 输出。
- 对通过资格验证的 8,400 行输出合同使用应用内 RPP 优化 NMS。
- 对返回的紧凑列表执行精确抑制保护，并保留真实置信度。
- 对未通过优化几何资格验证的更大输出头或经典输出头使用精确 host 回退。
- 将检测框从 letterbox 后的模型坐标恢复到源图坐标。

## 输出约束

后处理层接受以下两种行合同：

```text
[x, y, w, h, objectness, class_scores...]
[x, y, w, h, class_scores...]
```

推理 engine 会在后处理前转置通道优先的 `[84,N]` 输出。发布支持范围仍以根 README 中完成资格验证的具体模型和尺寸为准。

## CPU 边界

对通过资格验证的 8,400 行路径，过滤和 NMS 在 RPP 上执行，仅回传固定的紧凑结果包。精确回退会将 BF16 行数据复制到 host 并执行确定性 NMS；控制台报告会明确展示传输和 host 结果处理开销。

## 主要 API

- `RppYoloPostprocessor::init()`
  初始化优化 RPP NMS 路径和持久紧凑结果 buffer。
- `RppYoloPostprocessor::run()`
  执行设备 NMS、紧凑 D2H copy 和精确紧凑列表解析。
- `RppExactYoloPostprocessor`
  为未通过优化 NMS 输出尺寸资格验证的合同提供确定性回退。
