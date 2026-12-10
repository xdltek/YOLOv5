#include "rpp_postprocess_kernels.cuh"

#include <__clang_cuda_builtin_vars.h>
#include <drvapi_error_string.h>
#include <rpp_com.h>
#include <rpp_drv_api.h>
#include <rpp_math.h>
#include <rpp_runtime.h>

#include <cstdint>

namespace
{
union FloatBits
{
    std::uint32_t bits;
    float value;
};

__device__ float bf16_to_float(std::uint16_t value)
{
    FloatBits converted;
    converted.bits = static_cast<std::uint32_t>(value) << 16U;
    return converted.value;
}

__device__ std::uint16_t float_to_bf16(float value)
{
    FloatBits converted;
    converted.value = value;
    return static_cast<std::uint16_t>(converted.bits >> 16U);
}

__device__ __attribute__((always_inline)) inline float dfl_expectation(
    const std::uint16_t* logits,
    int direction,
    int anchors,
    int index)
{
    float maximum = bf16_to_float(logits[direction * 16 * anchors + index]);
    for (int bin = 1; bin < 16; ++bin) {
        maximum = rpp_max(
            maximum,
            bf16_to_float(logits[(direction * 16 + bin) * anchors + index]));
    }
    float total = 0.0F;
    float weighted = 0.0F;
    float weight = 0.0F;
    for (int bin = 0; bin < 16; ++bin) {
        const float value = rpp_expf(rpp_max(
            bf16_to_float(logits[(direction * 16 + bin) * anchors + index]) - maximum,
            -80.0F));
        total += value;
        weighted += value * weight;
        weight += 1.0F;
    }
    return rpp_div(weighted, total);
}

__global__ void decode_planar_dfl_boxes_kernel(
    const std::uint16_t* logits,
    std::uint16_t* boxes,
    int output_start,
    int columns,
    float scale,
    int scale_anchors,
    int total_anchors)
{
    const int x = rpp_min(static_cast<int>(threadIdx.x), columns - 1);
    const int y = blockIdx.y * blockDim.y + threadIdx.y;
    const int local_index = y * columns + x;
    const int output_index = output_start + local_index;
    const float left = dfl_expectation(logits, 0, scale_anchors, local_index);
    const float top = dfl_expectation(logits, 1, scale_anchors, local_index);
    const float right = dfl_expectation(logits, 2, scale_anchors, local_index);
    const float bottom = dfl_expectation(logits, 3, scale_anchors, local_index);
    boxes[output_index] = float_to_bf16(
        (static_cast<float>(x) + 0.5F + (right - left) * 0.5F) * scale);
    boxes[total_anchors + output_index] = float_to_bf16(
        (static_cast<float>(y) + 0.5F + (bottom - top) * 0.5F) * scale);
    boxes[2 * total_anchors + output_index] = float_to_bf16((left + right) * scale);
    boxes[3 * total_anchors + output_index] = float_to_bf16((top + bottom) * scale);
}

__device__ __attribute__((always_inline)) inline float load_dfl_logit(
    const std::uint16_t* plane, int block_start, int columns)
{
    std::uint16_t word;
    rpp_loadaln(const_cast<std::uint16_t*>(plane + block_start),
                static_cast<std::uint16_t>(columns), 0, word);
    return bf16_to_float(word);
}

__device__ __attribute__((always_inline)) inline float dfl_expectation_aligned(
    const std::uint16_t* logits,
    int direction,
    int anchors,
    int block_start,
    int columns)
{
    float maximum = load_dfl_logit(logits + direction * 16 * anchors, block_start, columns);
    for (int bin = 1; bin < 16; ++bin) {
        maximum = rpp_max(
            maximum,
            load_dfl_logit(logits + (direction * 16 + bin) * anchors, block_start, columns));
    }
    float total = 0.0F;
    float weighted = 0.0F;
    float weight = 0.0F;
    for (int bin = 0; bin < 16; ++bin) {
        const float value = rpp_expf(rpp_max(
            load_dfl_logit(logits + (direction * 16 + bin) * anchors, block_start, columns) - maximum,
            -80.0F));
        total += value;
        weighted += value * weight;
        weight += 1.0F;
    }
    return rpp_div(weighted, total);
}

__global__ void decode_aligned_dfl_boxes_kernel(
    const std::uint16_t* logits,
    std::uint16_t* boxes,
    int output_start,
    int columns,
    float scale,
    int scale_anchors,
    int total_anchors)
{
    const int x = rpp_min(static_cast<int>(threadIdx.x), columns - 1);
    const int y = blockIdx.y * blockDim.y + threadIdx.y;
    const int local_index = y * columns + x;
    const int output_index = output_start + local_index;
    const int block_start = blockIdx.y * blockDim.y * columns;
    const float left = dfl_expectation_aligned(logits, 0, scale_anchors, block_start, columns);
    const float top = dfl_expectation_aligned(logits, 1, scale_anchors, block_start, columns);
    const float right = dfl_expectation_aligned(logits, 2, scale_anchors, block_start, columns);
    const float bottom = dfl_expectation_aligned(logits, 3, scale_anchors, block_start, columns);
    boxes[output_index] = float_to_bf16(
        (static_cast<float>(x) + 0.5F + (right - left) * 0.5F) * scale);
    boxes[total_anchors + output_index] = float_to_bf16(
        (static_cast<float>(y) + 0.5F + (bottom - top) * 0.5F) * scale);
    boxes[2 * total_anchors + output_index] = float_to_bf16((left + right) * scale);
    boxes[3 * total_anchors + output_index] = float_to_bf16((top + bottom) * scale);
}

__global__ void decode_linear_dfl_boxes_kernel(
    const std::uint16_t* logits,
    std::uint16_t* boxes,
    int output_start,
    int columns,
    float scale,
    int scale_anchors,
    int total_anchors)
{
    const int local_index = blockIdx.x * blockDim.x + threadIdx.x;
    const int y = rpp_div(local_index, columns);
    const int x = local_index - y * columns;
    const int output_index = output_start + local_index;
    const int block_start = blockIdx.x * blockDim.x;
    const float left = dfl_expectation_aligned(logits, 0, scale_anchors, block_start, 0);
    const float top = dfl_expectation_aligned(logits, 1, scale_anchors, block_start, 0);
    const float right = dfl_expectation_aligned(logits, 2, scale_anchors, block_start, 0);
    const float bottom = dfl_expectation_aligned(logits, 3, scale_anchors, block_start, 0);
    boxes[output_index] = float_to_bf16(
        (static_cast<float>(x) + 0.5F + (right - left) * 0.5F) * scale);
    boxes[total_anchors + output_index] = float_to_bf16(
        (static_cast<float>(y) + 0.5F + (bottom - top) * 0.5F) * scale);
    boxes[2 * total_anchors + output_index] = float_to_bf16((left + right) * scale);
    boxes[3 * total_anchors + output_index] = float_to_bf16((top + bottom) * scale);
}

__global__ void compact_yolo_nms_results_kernel(
    const std::uint16_t* rows,
    const std::int32_t* indices,
    const std::int32_t* selected_count,
    std::uint32_t* compact_count,
    float* compact_records,
    int output_rows,
    int output_dimensions,
    int class_count,
    int has_box_confidence,
    int select_best_class,
    int rows_are_gathered,
    int index_tuple_size,
    int output_capacity,
    float letterbox_scale,
    float letterbox_pad_x,
    float letterbox_pad_y,
    int source_width,
    int source_height)
{
    const int output_index = blockIdx.x * blockDim.x + threadIdx.x;
    int count = selected_count[0];
    count = rpp_min(rpp_max(count, 0), output_capacity);
    compact_count[0] = static_cast<std::uint32_t>(count);

    const short active = static_cast<short>(output_index < count);
    const int safe_output_index = rpp_select(0, output_index, active);
    const int tuple_offset = safe_output_index * index_tuple_size;
    const int indexed_class_id = indices[tuple_offset + index_tuple_size - 2];
    const int row_index = indices[tuple_offset + index_tuple_size - 1];
    float* record = compact_records + output_index * 6;
    const short valid_class = static_cast<short>((indexed_class_id >= 0) &
                                                  (indexed_class_id < class_count));
    const short valid_row = static_cast<short>((row_index >= 0) &
                                                (row_index < output_rows));
    const short valid = static_cast<short>(active & valid_class & valid_row);
    int safe_class_id = rpp_min(rpp_max(indexed_class_id, 0), class_count - 1);
    const int safe_row_index = rpp_min(rpp_max(row_index, 0), output_rows - 1);
    const int row_slot = rpp_select(
        safe_row_index, safe_output_index,
        static_cast<short>(rows_are_gathered != 0));
    const std::uint16_t* row = rows + row_slot * output_dimensions;
    FloatBits converted;
    converted.bits = static_cast<std::uint32_t>(row[0]) << 16U;
    const float center_x = converted.value;
    converted.bits = static_cast<std::uint32_t>(row[1]) << 16U;
    const float center_y = converted.value;
    converted.bits = static_cast<std::uint32_t>(row[2]) << 16U;
    const float width = converted.value;
    converted.bits = static_cast<std::uint32_t>(row[3]) << 16U;
    const float height = converted.value;
    const int class_offset = has_box_confidence != 0 ? 5 : 4;
    converted.bits = static_cast<std::uint32_t>(row[class_offset]) << 16U;
    float best_score = converted.value;
    int best_class = 0;
#pragma clang loop unroll(disable)
    for (int candidate_class = 1; candidate_class < class_count; ++candidate_class) {
        converted.bits = static_cast<std::uint32_t>(
            row[class_offset + candidate_class]) << 16U;
        const short better = static_cast<short>(converted.value > best_score);
        best_score = rpp_select(best_score, converted.value, better);
        best_class = rpp_select(best_class, candidate_class, better);
    }
    safe_class_id = rpp_select(
        safe_class_id, best_class, static_cast<short>(select_best_class != 0));
    converted.bits = static_cast<std::uint32_t>(row[class_offset + safe_class_id]) << 16U;
    float confidence = converted.value;
    converted.bits = static_cast<std::uint32_t>(row[4]) << 16U;
    const float objectness = rpp_select(
        1.0F, converted.value, static_cast<short>(has_box_confidence != 0));
    confidence *= objectness;
    const float safe_scale = rpp_max(letterbox_scale, 1.0e-12F);
    float left = (center_x - width * 0.5F - letterbox_pad_x) / safe_scale;
    float top = (center_y - height * 0.5F - letterbox_pad_y) / safe_scale;
    float right = (center_x + width * 0.5F - letterbox_pad_x) / safe_scale;
    float bottom = (center_y + height * 0.5F - letterbox_pad_y) / safe_scale;
    const float max_x = static_cast<float>(rpp_max(source_width - 1, 0));
    const float max_y = static_cast<float>(rpp_max(source_height - 1, 0));
    left = rpp_min(rpp_max(left, 0.0F), max_x);
    top = rpp_min(rpp_max(top, 0.0F), max_y);
    right = rpp_min(rpp_max(right, 0.0F), max_x);
    bottom = rpp_min(rpp_max(bottom, 0.0F), max_y);
    const int x0 = static_cast<int>(left);
    const int y0 = static_cast<int>(top);
    const int x1 = static_cast<int>(right);
    const int y1 = static_cast<int>(bottom);
    const int restored_width = rpp_max(x1 - x0, 0);
    const int restored_height = rpp_max(y1 - y0, 0);
    const short valid_box = static_cast<short>(
        valid & (width > 0.0F) & (height > 0.0F) &
        (restored_width > 0) & (restored_height > 0));
    record[0] = rpp_select(0.0F, static_cast<float>(x0), valid_box);
    record[1] = rpp_select(0.0F, static_cast<float>(y0), valid_box);
    record[2] = rpp_select(0.0F, static_cast<float>(restored_width), valid_box);
    record[3] = rpp_select(0.0F, static_cast<float>(restored_height), valid_box);
    record[4] = rpp_select(-1.0F, confidence, valid_box);
    record[5] = rpp_select(-1.0F, static_cast<float>(safe_class_id), valid);
}
}

void launch_decode_yolov5u_dfl(rtStream_t stream,
                               const void* regression_sram,
                               void* boxes_sram,
                               int output_rows,
                               int input_width,
                               int input_height)
{
    const auto* regression = static_cast<const std::uint16_t*>(regression_sram);
    auto* boxes = static_cast<std::uint16_t*>(boxes_sram);
    const bool base_aligned = reinterpret_cast<std::uintptr_t>(regression) % 64U == 0;
    int output_start = 0;
    int regression_start = 0;
    for (int stride = 8; stride <= 32; stride *= 2) {
        const int columns = input_width / stride;
        const int rows = input_height / stride;
        const int scale_anchors = columns * rows;
        dim3 block = {0};
        dim3 grid = {0};
        block.x = ((columns + 31) / 32) * 32;
        // Batch complete rows to amortize dispatch across anchors. Keep the
        // warp-aligned X dimension and stay within the RPP thread-block limit.
        constexpr int max_rows_per_block = 32;
        constexpr int max_threads_per_block = 8191;
        int rows_per_block = max_rows_per_block;
        while (rows_per_block > 1 &&
               (rows % rows_per_block != 0 || block.x * rows_per_block > max_threads_per_block)) {
            rows_per_block /= 2;
        }
        block.y = rows_per_block;
        block.z = grid.x = grid.z = 1;
        grid.y = rows / rows_per_block;
        const bool planes_aligned = base_aligned &&
            regression_start % 32 == 0 && scale_anchors % 32 == 0;
        // Use X/Y indexing for aligned rows. For an aligned plane with
        // unaligned rows, use whole warps in tiles that divide the plane.
        if (planes_aligned && columns % 32 == 0) {
            decode_aligned_dfl_boxes_kernel<<<grid, block, 0, stream>>>(
                regression + regression_start, boxes, output_start, columns,
                static_cast<float>(stride), scale_anchors, output_rows);
        } else if (base_aligned && scale_anchors % 64 == 0 && regression_start % 32 == 0) {
            int linear_threads = 4096;
            while (scale_anchors % linear_threads != 0) linear_threads -= 32;
            decode_linear_dfl_boxes_kernel<<<scale_anchors / linear_threads, linear_threads, 0, stream>>>(
                regression + regression_start, boxes, output_start, columns,
                static_cast<float>(stride), scale_anchors, output_rows);
        } else {
            decode_planar_dfl_boxes_kernel<<<grid, block, 0, stream>>>(
                regression + regression_start, boxes, output_start, columns,
                static_cast<float>(stride), scale_anchors, output_rows);
        }
        output_start += scale_anchors;
        regression_start += 64 * scale_anchors;
    }
}

void launch_compact_yolo_nms_results(rtStream_t stream,
                                     const void* rows_sram,
                                     const void* indices_sram,
                                     const void* count_sram,
                                     void* compact_sram,
                                     int output_rows,
                                     int output_dimensions,
                                     int class_count,
                                     bool has_box_confidence,
                                     bool select_best_class,
                                     bool rows_are_gathered,
                                     int index_tuple_size,
                                     int output_capacity,
                                     float letterbox_scale,
                                     float letterbox_pad_x,
                                     float letterbox_pad_y,
                                     int source_width,
                                     int source_height)
{
    const int threads = output_capacity;
    auto* compact_count = static_cast<std::uint32_t*>(compact_sram);
    auto* compact_records = reinterpret_cast<float*>(compact_count + 1);
    compact_yolo_nms_results_kernel<<<1, threads, 0, stream>>>(
        static_cast<const std::uint16_t*>(rows_sram),
        static_cast<const std::int32_t*>(indices_sram),
        static_cast<const std::int32_t*>(count_sram),
        compact_count,
        compact_records,
        output_rows,
        output_dimensions,
        class_count,
        has_box_confidence ? 1 : 0,
        select_best_class ? 1 : 0,
        rows_are_gathered ? 1 : 0,
        index_tuple_size,
        output_capacity,
        letterbox_scale,
        letterbox_pad_x,
        letterbox_pad_y,
        source_width,
        source_height);
}
