#ifndef XDLTEK_YOLOV5_RPP_POSTPROCESS_KERNELS_CUH
#define XDLTEK_YOLOV5_RPP_POSTPROCESS_KERNELS_CUH

#include <rpp_runtime.h>

void launch_decode_yolov5u_dfl(rtStream_t stream,
                               const void* regression_sram,
                               void* boxes_sram,
                               int output_rows,
                               int input_width,
                               int input_height);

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
                                     int source_height);

#endif
