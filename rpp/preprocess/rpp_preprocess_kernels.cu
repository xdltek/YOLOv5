#include "rpp_preprocess_kernels.cuh"

#include <__clang_cuda_builtin_vars.h>
#include <drvapi_error_string.h>
#include <rpp_com.h>
#include <rpp_drv_api.h>
#include <rpp_math.h>
#include <rpp_runtime.h>

#include <cstdint>

template <typename Output>
__device__ __attribute__((always_inline)) inline Output model_input_value(float value);

template <>
__device__ __attribute__((always_inline)) inline float model_input_value<float>(float value)
{
    return value;
}

// Match the OpenRT reformat: store the high halfword of the normalized FP32 value.
template <>
__device__ __attribute__((always_inline)) inline uint16_t model_input_value<uint16_t>(float value)
{
    return static_cast<uint16_t>(__builtin_bit_cast(uint32_t, value) >> 16);
}

/**
 * @brief Resize, letterbox, convert I420 to RGB, and normalize into NCHW float output.
 */
template <typename Output>
__global__ void letterbox_resize_norm_i420_kernel(const unsigned char* y_base,
                                                  const unsigned char* u_base,
                                                  const unsigned char* v_base,
                                                  int input_width,
                                                  int input_height,
                                                  Output* output,
                                                  int output_width,
                                                  int output_height,
                                                  int resized_width,
                                                  int resized_height,
                                                  int pad_left,
                                                  int pad_top,
                                                  int content_only,
                                                  int requested_channel)
{
    // Each launch lane writes one output pixel for one NCHW channel.
    int x = blockIdx.x * blockDim.x + threadIdx.x;
    int y = blockIdx.y * blockDim.y + threadIdx.y;
    int c = requested_channel >= 0 ? requested_channel : blockIdx.z;
    int output_plane = requested_channel >= 0 ? 0 : c;

    // Content-only launches already point at the top-left model tensor content offset.
    // This scalar branch removes padding predicates from the common optimized path.
    float scale_x = static_cast<float>(input_width) / static_cast<float>(resized_width);
    float scale_y = static_cast<float>(input_height) / static_cast<float>(resized_height);
    int sample_x = x;
    int sample_y = y;
    short inside = 1;
    if (content_only == 0) {
        int rel_x = x - pad_left;
        int rel_y = y - pad_top;
        inside = static_cast<short>((rel_x >= 0) & (rel_x < resized_width) &
                                    (rel_y >= 0) & (rel_y < resized_height));
        // Clamp sampling coordinates so padding lanes never read outside the source frame.
        sample_x = rpp_min(rpp_max(rel_x, 0), resized_width - 1);
        sample_y = rpp_min(rpp_max(rel_y, 0), resized_height - 1);
    }

    int sx = static_cast<int>((static_cast<float>(sample_x) + 0.5f) * scale_x);
    int sy = static_cast<int>((static_cast<float>(sample_y) + 0.5f) * scale_y);
    sx = rpp_min(rpp_max(sx, 0), input_width - 1);
    sy = rpp_min(rpp_max(sy, 0), input_height - 1);

    int uv_width = input_width / 2;
    int y_offset = sy * input_width + sx;
    int uv_offset = (sy / 2) * uv_width + (sx / 2);

    unsigned char Y = y_base[y_offset];
    unsigned char U = u_base[uv_offset];
    unsigned char V = v_base[uv_offset];

    // Convert sampled I420 value to RGB before selecting the requested output channel.
    int C = static_cast<int>(Y) - 16;
    int D = static_cast<int>(U) - 128;
    int E = static_cast<int>(V) - 128;
    int C298 = 298 * C;
    int R = (C298 + 409 * E + 128) >> 8;
    int G = (C298 - 100 * D - 208 * E + 128) >> 8;
    int B = (C298 + 516 * D + 128) >> 8;

    R = rpp_min(rpp_max(R, 0), 255);
    G = rpp_min(rpp_max(G, 0), 255);
    B = rpp_min(rpp_max(B, 0), 255);

    int rgb_value = rpp_select(B, G, static_cast<short>(c == 1));
    rgb_value = rpp_select(rgb_value, R, static_cast<short>(c == 0));
    float resized_value = static_cast<float>(rgb_value) * (1.0f / 255.0f);
    float normalized = rpp_select(0.0f, resized_value, inside);
    int dst_idx = output_plane * output_width * output_height + y * output_width + x;
    output[dst_idx] = model_input_value<Output>(normalized);
}

/**
 * @brief Clear disjoint padding rows or a side band without touching the resized content.
 */
__global__ void zero_nchw_padding_kernel(float* output, int output_width, int output_height,
                                        int left, int top, int upper_rows, int skipped_rows)
{
    const int row = blockIdx.y;
    const int y = top + row + (row >= upper_rows ? skipped_rows : 0);
    const int index = blockIdx.z * output_width * output_height +
                      y * output_width + left + threadIdx.x;
    output[index] = 0.0f;
}

template <typename Output>
static void launch_zero_nchw_padding(rtStream_t stream, Output* output,
                                    int width, int height, int resized_width, int resized_height,
                                    int left, int top, int channels)
{
    constexpr int elements_per_word = sizeof(float) / sizeof(Output);
    // For aligned BF16 bands, clear two elements with one 32-bit store.
    width /= elements_per_word;
    resized_width /= elements_per_word;
    left /= elements_per_word;
    const auto clear_band = [&](int x, int y, int band_width, int band_height,
                                int upper_rows, int skipped_rows) {
        if (band_width <= 0 || band_height <= 0) return;
        const dim3 threads(band_width, 1, 1);
        const dim3 blocks(1, band_height, channels);
        zero_nchw_padding_kernel<<<blocks, threads, 0, stream>>>(
            reinterpret_cast<float*>(output), width, height, x, y, upper_rows, skipped_rows);
    };
    clear_band(0, 0, width, height - resized_height, top, resized_height);
    clear_band(0, top, left, resized_height, 0, 0);
    const int right = left + resized_width;
    clear_band(right, top, width - right, resized_height, 0, 0);
}

// One lane samples one pixel. The full-tensor path reuses Y/U/V for all three
// planes. A channel-partitioned launch touches only the samples it needs.
template <int Channel, typename Output>
__global__ void resize_i420_content_kernel(const unsigned char* y_base,
                                           const unsigned char* u_base,
                                           const unsigned char* v_base,
                                           int input_width, int input_height,
                                           int resized_width, int resized_height,
                                           Output* output, int output_width, int plane_size)
{
    const int x = threadIdx.x;
    const int y = blockIdx.y * blockDim.y + threadIdx.y;
    // Preserve the SDK's device division and rounding used by the original sampler.
    const float scale_x = static_cast<float>(input_width) / static_cast<float>(resized_width);
    const float scale_y = static_cast<float>(input_height) / static_cast<float>(resized_height);
    const int sx = rpp_min(static_cast<int>((static_cast<float>(x) + 0.5f) * scale_x),
                           input_width - 1);
    const int sy = rpp_min(static_cast<int>((static_cast<float>(y) + 0.5f) * scale_y),
                           input_height - 1);
    const int chroma = (sy >> 1) * (input_width >> 1) + (sx >> 1);
    const int luma = 298 * (static_cast<int>(y_base[sy * input_width + sx]) - 16) + 128;
    int u = 0;
    int v = 0;
    if (Channel != 0) u = static_cast<int>(u_base[chroma]) - 128;
    if (Channel != 2) v = static_cast<int>(v_base[chroma]) - 128;
    const int dest = y * output_width + x;
    constexpr float normalize = 1.0f / 255.0f;
    if (Channel < 0 || Channel == 0) {
        const int r = rpp_min(rpp_max((luma + 409 * v) >> 8, 0), 255);
        output[dest] = model_input_value<Output>(static_cast<float>(r) * normalize);
    }
    if (Channel < 0 || Channel == 1) {
        const int g = rpp_min(rpp_max((luma - 100 * u - 208 * v) >> 8, 0), 255);
        output[(Channel < 0 ? plane_size : 0) + dest] = model_input_value<Output>(static_cast<float>(g) * normalize);
    }
    if (Channel < 0 || Channel == 2) {
        const int b = rpp_min(rpp_max((luma + 516 * u) >> 8, 0), 255);
        output[(Channel < 0 ? 2 * plane_size : 0) + dest] = model_input_value<Output>(static_cast<float>(b) * normalize);
    }
}

/**
 * @brief Resize and normalize RGB/BGR HWC input into NCHW float output.
 */
template <typename Output, bool ContentOnly, bool AllChannels = false>
__global__ void letterbox_resize_norm_hwc_kernel(const unsigned char* input,
                                                 int input_width,
                                                 int input_height,
                                                 int channel_base,
                                                 int channel_step,
                                                 Output* output,
                                                 int output_width,
                                                 int output_height,
                                                 int resized_width,
                                                 int resized_height,
                                                 float scale_x,
                                                 float scale_y,
                                                 int pad_left,
                                                 int pad_top,
                                                 int requested_channel)
{
    int x = blockIdx.x * blockDim.x + threadIdx.x;
    int y = blockIdx.y * blockDim.y + threadIdx.y;
    int sample_x = x;
    int sample_y = y;
    short inside = 1;
    if (!ContentOnly) {
        const int rel_x = x - pad_left;
        const int rel_y = y - pad_top;
        inside = static_cast<short>((rel_x >= 0) & (rel_x < resized_width) &
                                    (rel_y >= 0) & (rel_y < resized_height));
        sample_x = rpp_min(rpp_max(rel_x, 0), resized_width - 1);
        sample_y = rpp_min(rpp_max(rel_y, 0), resized_height - 1);
    }
    const int sx = rpp_min(static_cast<int>((static_cast<float>(sample_x) + 0.5f) * scale_x),
                           input_width - 1);
    const int sy = rpp_min(static_cast<int>((static_cast<float>(sample_y) + 0.5f) * scale_y),
                           input_height - 1);
    const int source = (sy * input_width + sx) * 3;
    const int pixel = y * output_width + x;
    const int plane = output_width * output_height;
    constexpr float normalize = 1.0f / 255.0f;
    if (AllChannels) {
        output[pixel] = model_input_value<Output>(static_cast<float>(input[source + channel_base]) * normalize);
        output[plane + pixel] = model_input_value<Output>(static_cast<float>(input[source + 1]) * normalize);
        output[2 * plane + pixel] =
            model_input_value<Output>(static_cast<float>(input[source + channel_base + 2 * channel_step]) * normalize);
    } else {
        const int channel = requested_channel >= 0 ? requested_channel : blockIdx.z;
        const int output_plane = requested_channel >= 0 ? 0 : channel;
        const float value = static_cast<float>(input[source + channel_base + channel * channel_step]) * normalize;
        output[output_plane * plane + pixel] = model_input_value<Output>(ContentOnly ? value : rpp_select(0.0f, value, inside));
    }
}

/**
 * @brief Resize and normalize planar RGB CHW input into NCHW float output.
 */
template <typename Output>
__global__ void letterbox_resize_norm_chw_kernel(const unsigned char* input,
                                                 int input_width,
                                                 int input_height,
                                                 Output* output,
                                                 int output_width,
                                                 int output_height,
                                                 int resized_width,
                                                 int resized_height,
                                                 int pad_left,
                                                 int pad_top,
                                                 int requested_channel)
{
    // The source and destination are both planar, so channel selects the source plane directly.
    int x = blockIdx.x * blockDim.x + threadIdx.x;
    int y = blockIdx.y * blockDim.y + threadIdx.y;
    int c = requested_channel >= 0 ? requested_channel : blockIdx.z;
    int output_plane = requested_channel >= 0 ? 0 : c;
    int rel_x = x - pad_left;
    int rel_y = y - pad_top;
    short inside = static_cast<short>((rel_x >= 0) & (rel_x < resized_width) &
                                      (rel_y >= 0) & (rel_y < resized_height));

    float scale_x = static_cast<float>(input_width) / static_cast<float>(resized_width);
    float scale_y = static_cast<float>(input_height) / static_cast<float>(resized_height);
    int sample_x = rpp_min(rpp_max(rel_x, 0), resized_width - 1);
    int sample_y = rpp_min(rpp_max(rel_y, 0), resized_height - 1);
    int sx = static_cast<int>((static_cast<float>(sample_x) + 0.5f) * scale_x);
    int sy = static_cast<int>((static_cast<float>(sample_y) + 0.5f) * scale_y);
    sx = rpp_min(rpp_max(sx, 0), input_width - 1);
    sy = rpp_min(rpp_max(sy, 0), input_height - 1);

    int input_plane = c * input_width * input_height;
    float resized_value = static_cast<float>(input[input_plane + sy * input_width + sx]) * (1.0f / 255.0f);
    float normalized = rpp_select(0.0f, resized_value, inside);
    int dst_idx = output_plane * output_width * output_height + y * output_width + x;
    output[dst_idx] = model_input_value<Output>(normalized);
}

/**
 * @brief Launch the I420-to-NCHW preprocessing kernel for one frame.
 */
template <typename Output>
static void launch_letterbox_resize_norm_i420_to_nchw_typed(rtStream_t stream,
                                                   const void* yuv,
                                                   int input_width,
                                                   int input_height,
                                                   Output* output,
                                                   int output_width,
                                                   int output_height,
                                                   int resized_width,
                                                   int resized_height,
                                                   float pad_x,
                                                   float pad_y,
                                                   int output_channel)
{
    // Convert letterbox padding from metadata floats to kernel integer offsets.
    int pad_left = static_cast<int>(pad_x);
    int pad_top = static_cast<int>(pad_y);

    // Split packed I420 into its luma and chroma planes.
    const unsigned char* y_base = static_cast<const unsigned char*>(yuv);
    const unsigned char* u_base = y_base + input_width * input_height;
    const unsigned char* v_base = u_base + input_width * input_height / 4;

    // The guarded path writes one output row per block and one z-slice per channel.
    dim3 threadsPerBlock = {0};
    dim3 blocksPerGrid = {0};
    threadsPerBlock.x = output_width;
    threadsPerBlock.y = 1;
    threadsPerBlock.z = 1;
    blocksPerGrid.x = 1;
    blocksPerGrid.y = output_height;
    blocksPerGrid.z = output_channel >= 0 ? 1 : 3;

    const bool aligned_padding = sizeof(Output) == sizeof(float) ||
                                 (output_width | resized_width | pad_left) % 2 == 0;
    if (aligned_padding && resized_width > 32 && resized_height > 0 &&
        output_width <= 8191 && resized_width <= 8191) {
        launch_zero_nchw_padding(stream, output, output_width, output_height,
                                 resized_width, resized_height, pad_left, pad_top, blocksPerGrid.z);
        int rows = 1;
        // Group complete, warp-aligned rows without introducing partial blocks.
        if (resized_width % 32 == 0) {
            if (resized_width <= 8191 / 8 && resized_height % 8 == 0) {
                rows = 8;
            } else if (resized_width <= 8191 / 4 && resized_height % 4 == 0) {
                rows = 4;
            }
        }
        const dim3 threads(resized_width, rows, 1);
        const dim3 blocks(1, resized_height / rows, 1);
        Output* content_output = output +
                                static_cast<size_t>(pad_top) * static_cast<size_t>(output_width) +
                                static_cast<size_t>(pad_left);
        const int plane = output_width * output_height;
        if (output_channel < 0) {
            resize_i420_content_kernel<-1, Output><<<blocks, threads, 0, stream>>>(
                y_base, u_base, v_base, input_width, input_height, resized_width, resized_height,
                content_output, output_width, plane);
        } else if (output_channel == 0) {
            resize_i420_content_kernel<0, Output><<<blocks, threads, 0, stream>>>(
                y_base, u_base, v_base, input_width, input_height, resized_width, resized_height,
                content_output, output_width, plane);
        } else if (output_channel == 1) {
            resize_i420_content_kernel<1, Output><<<blocks, threads, 0, stream>>>(
                y_base, u_base, v_base, input_width, input_height, resized_width, resized_height,
                content_output, output_width, plane);
        } else {
            resize_i420_content_kernel<2, Output><<<blocks, threads, 0, stream>>>(
                y_base, u_base, v_base, input_width, input_height, resized_width, resized_height,
                content_output, output_width, plane);
        }
        return;
    }

    letterbox_resize_norm_i420_kernel<Output><<<blocksPerGrid, threadsPerBlock, 0, stream>>>(
        y_base,
        u_base,
        v_base,
        input_width,
        input_height,
        output,
        output_width,
        output_height,
        resized_width,
        resized_height,
        pad_left,
        pad_top,
        0,
        output_channel);
}

/**
 * @brief Launch the HWC RGB/BGR-to-NCHW preprocessing kernel for one image.
 */
template <typename Output>
static void launch_letterbox_resize_norm_hwc_u8_to_nchw_typed(rtStream_t stream,
                                                     const void* input,
                                                     int input_width,
                                                     int input_height,
                                                     bool input_is_bgr,
                                                     Output* output,
                                                     int output_width,
                                                     int output_height,
                                                     int resized_width,
                                                     int resized_height,
                                                     float pad_x,
                                                     float pad_y,
                                                     int output_channel)
{
    const int pad_left = static_cast<int>(pad_x);
    const int pad_top = static_cast<int>(pad_y);
    const float scale_x = static_cast<float>(input_width) / static_cast<float>(resized_width);
    const float scale_y = static_cast<float>(input_height) / static_cast<float>(resized_height);
    const int channel_base = input_is_bgr ? 2 : 0;
    const int channel_step = input_is_bgr ? -1 : 1;

    // Launch one output row per block and switch channel order for BGR inputs.
    dim3 threadsPerBlock = {0};
    dim3 blocksPerGrid = {0};
    threadsPerBlock.x = output_width;
    threadsPerBlock.y = 1;
    threadsPerBlock.z = 1;
    blocksPerGrid.x = 1;
    blocksPerGrid.y = output_height;
    blocksPerGrid.z = output_channel >= 0 ? 1 : 3;

    const bool aligned_padding = sizeof(Output) == sizeof(float) ||
                                 (output_width | resized_width | pad_left) % 2 == 0;
    if (aligned_padding && resized_width > 0 && resized_height > 0 &&
        output_width <= 8191 && resized_width <= 8191) {
        launch_zero_nchw_padding(stream, output, output_width, output_height,
                                 resized_width, resized_height, pad_left, pad_top, blocksPerGrid.z);

        threadsPerBlock.x = resized_width;
        blocksPerGrid.y = resized_height;
        Output* content_output = output +
                                static_cast<size_t>(pad_top) * static_cast<size_t>(output_width) +
                                static_cast<size_t>(pad_left);

        if (output_channel < 0) {
            blocksPerGrid.z = 1;
            // Four complete, warp-aligned rows share one block when geometry permits.
            if (resized_width % 32 == 0 && resized_width <= 8191 / 4 &&
                resized_height % 4 == 0) {
                threadsPerBlock.y = 4;
                blocksPerGrid.y /= 4;
            }
            letterbox_resize_norm_hwc_kernel<Output, true, true><<<blocksPerGrid, threadsPerBlock, 0, stream>>>(
                static_cast<const unsigned char*>(input), input_width, input_height,
                channel_base, channel_step, content_output, output_width, output_height,
                resized_width, resized_height, scale_x, scale_y, 0, 0, output_channel);
        } else {
            letterbox_resize_norm_hwc_kernel<Output, true><<<blocksPerGrid, threadsPerBlock, 0, stream>>>(
                static_cast<const unsigned char*>(input), input_width, input_height,
                channel_base, channel_step, content_output, output_width, output_height,
                resized_width, resized_height, scale_x, scale_y, 0, 0, output_channel);
        }
        return;
    }

    letterbox_resize_norm_hwc_kernel<Output, false><<<blocksPerGrid, threadsPerBlock, 0, stream>>>(
        static_cast<const unsigned char*>(input),
        input_width,
        input_height,
        channel_base,
        channel_step,
        output,
        output_width,
        output_height,
        resized_width,
        resized_height,
        scale_x,
        scale_y,
        pad_left,
        pad_top,
        output_channel);
}

/**
 * @brief Launch the planar RGB CHW-to-NCHW preprocessing kernel for one image.
 */
template <typename Output>
static void launch_letterbox_resize_norm_chw_u8_to_nchw_typed(rtStream_t stream,
                                                     const void* input,
                                                     int input_width,
                                                     int input_height,
                                                     Output* output,
                                                     int output_width,
                                                     int output_height,
                                                     int resized_width,
                                                     int resized_height,
                                                     float pad_x,
                                                     float pad_y,
                                                     int output_channel)
{
    // Convert letterbox padding from metadata floats to kernel integer offsets.
    int pad_left = static_cast<int>(pad_x);
    int pad_top = static_cast<int>(pad_y);

    // Launch one output row per block and one grid z-slice per source channel plane.
    dim3 threadsPerBlock = {0};
    dim3 blocksPerGrid = {0};
    threadsPerBlock.x = output_width;
    threadsPerBlock.y = 1;
    threadsPerBlock.z = 1;
    blocksPerGrid.x = 1;
    blocksPerGrid.y = output_height;
    blocksPerGrid.z = output_channel >= 0 ? 1 : 3;

    letterbox_resize_norm_chw_kernel<Output><<<blocksPerGrid, threadsPerBlock, 0, stream>>>(
        static_cast<const unsigned char*>(input),
        input_width,
        input_height,
        output,
        output_width,
        output_height,
        resized_width,
        resized_height,
        pad_left,
        pad_top,
        output_channel);
}

void launch_letterbox_resize_norm_i420_to_nchw(rtStream_t stream,
                                                   const void* yuv,
                                                   int input_width,
                                                   int input_height,
                                                   void* output,
                                                   int output_width,
                                                   int output_height,
                                                   int resized_width,
                                                   int resized_height,
                                                   float pad_x,
                                                   float pad_y,
                                                   int output_channel, bool bf16_output)
{
    if (bf16_output) {
        launch_letterbox_resize_norm_i420_to_nchw_typed(stream, yuv, input_width, input_height,
            static_cast<uint16_t*>(output), output_width, output_height,
            resized_width, resized_height, pad_x, pad_y, output_channel);
    } else {
        launch_letterbox_resize_norm_i420_to_nchw_typed(stream, yuv, input_width, input_height,
            static_cast<float*>(output), output_width, output_height,
            resized_width, resized_height, pad_x, pad_y, output_channel);
    }
}

void launch_letterbox_resize_norm_hwc_u8_to_nchw(rtStream_t stream,
                                                     const void* input,
                                                     int input_width,
                                                     int input_height,
                                                     bool input_is_bgr,
                                                     void* output,
                                                     int output_width,
                                                     int output_height,
                                                     int resized_width,
                                                     int resized_height,
                                                     float pad_x,
                                                     float pad_y,
                                                     int output_channel, bool bf16_output)
{
    if (bf16_output) {
        launch_letterbox_resize_norm_hwc_u8_to_nchw_typed(stream, input, input_width, input_height,
            input_is_bgr, static_cast<uint16_t*>(output), output_width, output_height,
            resized_width, resized_height, pad_x, pad_y, output_channel);
    } else {
        launch_letterbox_resize_norm_hwc_u8_to_nchw_typed(stream, input, input_width, input_height,
            input_is_bgr, static_cast<float*>(output), output_width, output_height,
            resized_width, resized_height, pad_x, pad_y, output_channel);
    }
}

void launch_letterbox_resize_norm_chw_u8_to_nchw(rtStream_t stream,
                                                     const void* input,
                                                     int input_width,
                                                     int input_height,
                                                     void* output,
                                                     int output_width,
                                                     int output_height,
                                                     int resized_width,
                                                     int resized_height,
                                                     float pad_x,
                                                     float pad_y,
                                                     int output_channel, bool bf16_output)
{
    if (bf16_output) {
        launch_letterbox_resize_norm_chw_u8_to_nchw_typed(stream, input, input_width, input_height,
            static_cast<uint16_t*>(output), output_width, output_height,
            resized_width, resized_height, pad_x, pad_y, output_channel);
    } else {
        launch_letterbox_resize_norm_chw_u8_to_nchw_typed(stream, input, input_width, input_height,
            static_cast<float*>(output), output_width, output_height,
            resized_width, resized_height, pad_x, pad_y, output_channel);
    }
}
