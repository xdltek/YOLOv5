#ifndef XDLTEK_SAMPLES_RPP_PREPROCESS_KERNELS_CUH
#define XDLTEK_SAMPLES_RPP_PREPROCESS_KERNELS_CUH

#include <rpp_runtime.h>

/**
 * @brief Letterbox-resize I420 input and normalize it into linear NCHW FP32 or BF16 model layout.
 */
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
                                                   int output_channel, bool bf16_output);

/**
 * @brief Letterbox-resize interleaved RGB/BGR HWC input and normalize it into linear NCHW FP32 or BF16 model layout.
 */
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
                                                     int output_channel, bool bf16_output);

/**
 * @brief Letterbox-resize planar RGB CHW input and normalize it into linear NCHW FP32 or BF16 model layout.
 */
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
                                                     int output_channel, bool bf16_output);

#endif // XDLTEK_SAMPLES_RPP_PREPROCESS_KERNELS_CUH
