<a id="english"></a>

# RPP-Accelerated YOLOv5 Application

**Language: English (default) | [切换到中文](#chinese)**

![XDL Logo](docs/logo/logo_color_horizontal.png)

This package runs validated YOLOv5 object-detection models on RPP accelerator hardware. It provides ready-to-use build, inference, and benchmark commands for RGB images and I420 YUV frames, together with reusable C++ integration examples.

Branch `1.6.12` is qualified with SDK 1.6.12.1 for classic YOLOv5 n/s/m/l/x and YOLOv5u nu/su/mu/lu/xu detection models at 640×640, 1280×1024, and 1920×1088. See [Validated Models](#validated-models) for exact contracts, performance, and qualification boundaries.

**Table Of Contents**

Click a section link below to jump within this README:

- [Quick Start](#quick-start)
- [Prerequisites](#prerequisites)
- [How to Build](#how-to-build)
- [How to Run](#how-to-run)
- [Package Contents](#package-contents)
- [Workload Guides](#workload-guides)
- [Documentation](#documentation)
- [Advanced: Direct Executable Usage](#advanced-direct-executable-usage)
- [Processing Workflow](#processing-workflow)
- [Integration Reference](#integration-reference)
- [Integration Capabilities](#integration-capabilities)
- [Application Integration](#application-integration)
- [Known Limitations](#known-limitations)
- [Troubleshooting](#troubleshooting)
- [Validated Models](#validated-models)
- [Appendix: Export ONNX From a PT Model](#appendix-export-onnx-from-a-pt-model)

## Quick Start

Run from the repository root. Building does not require an ONNX model. This repository does not include or download model files; provide a supported model when running inference.

```shell
scripts/build.sh
scripts/run.sh --model /path/to/yolov5_model.onnx
```

Successful execution reports warmup-stabilized latency and FPS for the RGB and YUV workloads and saves annotated result images under `build/output`.

The standard scripts are:

| Script | Purpose |
|---|---|
| `scripts/build.sh` | Cleans previous build outputs, configures CMake, and builds the project; it does not inspect or prepare a model. |
| `scripts/run.sh` | Runs both supported workloads or one selected workload with configurable model, input, output, and measurement count. |
| `scripts/benchmark.sh` | Measures one or both workloads over repeated runs and saves the complete performance log. |

Run a single input format or start a benchmark as follows:

```shell
scripts/run.sh --model /path/to/yolov5_model.onnx --demo rgb
scripts/run.sh --model /path/to/yolov5_model.onnx --demo yuv
scripts/benchmark.sh --model /path/to/yolov5_model.onnx --demo rgb --loop 20
```

`scripts/run.sh` resolves paths from the package root and runs the `rgb` and `yuv` workloads serially unless one is selected explicitly. This repository does not include an ONNX model, so pass the model path with `-m/--model`. If that option is omitted, the script checks the optional local fallback `weights/yolov5s.onnx`; when the file is absent, it prints the required action and exits without starting inference. Reference inputs are read from `build/assets`, and annotated images are written to `build/output`. If `/usr/local/rpp/bin/rpp_server` is installed, the script ensures that the service is available before inference and writes its log to `build/logs/rpp_server.log`.

`scripts/benchmark.sh` saves the full console log to `build/logs/benchmark_<workload>_<timestamp>.log`.

## Package Contents

The customer-facing source package is organized as follows. Generated build outputs, model files, engine caches, logs, and validation artifacts are not part of this tree.

```text
YOLOv5/
├── CMakeLists.txt                 Main CMake build configuration
├── README.md                      Product overview and user guide
├── ReleaseNote.md                 Release scope and qualified performance
├── LICENSE                        Product license
├── demos/                         Customer application entry points
│   ├── rgb_image/                 RGB/BGR image application
│   │   ├── main.cpp
│   │   └── README.md
│   └── yuv_frame/                 I420 YUV frame application
│       ├── main.cpp
│       └── README.md
├── src/                           Shared application layer
│   ├── yolov5/                    Pipeline, labels, reporting, and visualization
│   ├── utils/                     OpenRT utilities, logging, and buffer management
│   └── perf/                      Optional rpp_perf tracing support
├── rpp/                           RPP-accelerated processing layer
│   ├── preprocess/                RGB/I420 preprocessing kernels and wrapper
│   ├── inference/                 OpenRT model engine and binding management
│   └── postprocess/               DFL, NMS, gather, and result-compaction kernels
├── scripts/                       Build, run, and benchmark commands
│   ├── build.sh
│   ├── run.sh
│   └── benchmark.sh
├── assets/                        Reference RGB image and I420 frame
├── docs/                          Public documentation and product assets
│   ├── api/                       Reusable API reference
│   └── logo/                      Product logo
├── weights/                       Optional local ONNX model directory
└── third_party/argparse/          Header-only command-line parser
```

| Area | Purpose | Detailed guide |
|---|---|---|
| Applications | Provides the two supported RGB and I420 executable entry points. | [RGB](demos/rgb_image/README.md), [I420 YUV](demos/yuv_frame/README.md) |
| Shared pipeline | Composes preprocessing, OpenRT inference, postprocessing, reporting, and visualization. | [YOLOv5 application module](src/yolov5/README.md) |
| RPP acceleration | Implements device preprocessing, inference integration, DFL/NMS, and compact result generation. | [RPP components](rpp/README.md) |
| Common utilities | Provides ONNX parsing, logging, runtime buffers, and optional performance tracing. | [Utilities](src/utils/README.md), [performance tracing](src/perf/README.md) |
| Commands | Builds the package and runs functional or performance workloads. | `scripts/build.sh`, `scripts/run.sh`, `scripts/benchmark.sh` |
| Documentation | Provides public documentation, reusable API information, and product assets. | [Documentation index](docs/README.md), [API index](docs/api/README.md) |
| Model location | Accepts an optional customer-supplied ONNX model without tracking it in Git. | `weights/` |

This repository does not include or track ONNX model files in Git. Building is independent of model availability and never downloads or verifies an ONNX file. At runtime, pass a model with `-m/--model`. When that option is omitted, the scripts use `weights/yolov5s.onnx` only if the user has placed it there; otherwise they print a clear model-path error and exit. Class names for overlays are the embedded MS COCO 80-class list in `src/yolov5/labels.cpp` (`coco80_class_labels()`), matching standard YOLOv5 COCO pretrained ordering.

The tracked customer package contains application and third-party source code, build scripts, public documentation and release history, the license, two reference inputs, and the logo asset. Local build directories, model files, engine caches, benchmark logs, generated images, validation datasets, and internal validation reports are excluded through `.gitignore`. This keeps the repository reproducible without publishing machine-specific or licensed model artifacts.

The release exposes exactly two application executables:

| Executable | Input |
|---|---|
| `yolov5_rgb_image_demo` | RGB/BGR image file |
| `yolov5_yuv_frame_demo` | One I420 YUV frame |

## Workload Guides

Each supported workload provides a dedicated guide covering its input format, command-line options, processing flow, and expected output:

Select the guide for the required input format:

- [RGB image workload](demos/rgb_image/README.md): RGB/BGR image inference.
- [I420 YUV frame workload](demos/yuv_frame/README.md): I420 YUV frame inference.

## Documentation

Click the document path to jump to the corresponding documentation:

- [Project documentation](docs/README.md): public documentation entry.
- [API documentation](docs/api/README.md): integration API index.
- [RPP acceleration components](rpp/README.md): accelerated processing reference.
- [Performance tracing](src/perf/README.md): optional trace configuration and output.

## Prerequisites

Before building the application, make sure the following dependencies are available:

- Linux development environment
- CMake `>= 3.16.3`
- A compiler with C++17 support
- OpenCV with the components required by this project
- OpenRT installed under `/usr/local/rpp`
- Runtime libraries required by the target RPP accelerator card environment

If your OpenRT installation path is different, update the corresponding path settings in `CMakeLists.txt`.

## How to Build

Run the following commands from the repository root:

```shell
scripts/build.sh
```

The build does not require an ONNX model. A supported model is required only for inference or performance measurement.

After the build completes successfully, the executable should be available at:

```shell
build/bin/yolov5_rgb_image_demo
build/bin/yolov5_yuv_frame_demo
```

Build outputs are grouped as:

```text
build/bin/      application executables
build/lib/      application runtime and RPP acceleration libraries
build/assets/   reference input files
build/output/   rendered detection images
build/trace/    optional rpp_perf traces
```

## How to Run

Run the application from the package root after building. The release package does not contain an ONNX model, so specify its path with `-m/--model`. For convenience, an omitted model option falls back to `weights/yolov5s.onnx` only when the user has placed that file there; otherwise the script reports the missing model and exits.

| Option | Description | Default |
|---|---|---|
| `-m, --model PATH` | Supported static, simplified YOLOv5 ONNX model | Required; optional fallback: `weights/yolov5s.onnx` |
| `-d, --demo NAME` | Workload: `all`, `rgb`, or `yuv` | `all` |
| `-i, --input PATH` | Input image or I420 YUV file | Reference input for the selected workload |
| `-o, --output PATH` | Rendered result image | `build/output/output_<workload>.jpg` |
| `-b, --build-dir DIR` | Build directory used by `run.sh` | `build` |
| `-l, --loop COUNT` | Number of measured frames after warmup | `1` |
| `--bf16-input` | Use a linear BF16 model input binding | Default |
| `--fp32-input` | Use the original FP32 model input binding | — |
| `--yuv-width N` | I420 source width for the YUV workload | `1280` |
| `--yuv-height N` | I420 source height for the YUV workload | `720` |
| `-h, --help` | Display command help | — |

```shell
scripts/run.sh --model /path/to/yolov5_model.onnx
scripts/run.sh --model /path/to/yolov5_model.onnx --demo rgb \
  -i /path/to/input.jpg \
  -o build/output/result.jpg
```

By default, `scripts/run.sh` runs the RGB and YUV workloads serially. Use `--demo rgb` or `--demo yuv` to select one workload or provide a custom input/output path. The option name `--demo` is retained for command-line compatibility.

Benchmark runs use the same model-path and input handling:

```shell
scripts/benchmark.sh --model /path/to/yolov5_model.onnx --demo rgb --loop 20
scripts/benchmark.sh --model /path/to/yolov5_model.onnx --demo yuv --loop 20
```

`scripts/benchmark.sh` accepts the same options as `scripts/run.sh`. Its measured-loop default is `20`. `run.sh` defaults to `1` for a quick functional run.

Both scripts and executables default to a linear BF16 input binding for static three-channel FP32 ONNX models. Use `--fp32-input` to select the original FP32 binding, including for quantized ONNX models. FP32 and BF16 input bindings use separate engine cache entries.

Each script supports `-h` and `--help`.

On the first run for a model, the runtime builds an engine and stores it under `<model-directory>/.engine_cache/`. Later runs with identical ONNX content, OpenRT version, and engine build settings attempt to reuse that engine. The cache is accepted only when OpenRT restores it without an error; otherwise the application prints the reason and safely rebuilds from ONNX. Runtime logs always state whether the engine was built, reused, or rejected. Replacing the ONNX content produces a different cache key and triggers a new build.

## Advanced: Direct Executable Usage

The scripts provide the recommended customer workflow because they resolve paths and manage `rpp_server` startup. For system integration, the application executables can also be launched directly with explicit paths:

The scripts and C++ executables use the same path options: `-m/--model` for the ONNX model, `-i/--input` for the source image or frame, and `-o/--output` for the annotated result image.

```shell
build/bin/yolov5_rgb_image_demo \
  -m /path/to/yolov5_model.onnx \
  -i build/assets/test_1.png \
  -o build/output/output_rgb.jpg \
  -l 1

build/bin/yolov5_yuv_frame_demo \
  -m /path/to/yolov5_model.onnx \
  -i build/assets/test_0.yuv \
  --yuv-width 1280 \
  --yuv-height 720 \
  -o build/output/output_yuv.jpg \
  -l 1
```

When running binaries directly, make sure `rpp_server` is already running if the installed RPP environment requires it.

For complete command-line options and expected output, see the workload guides:

Select the applicable workload guide:

- [RGB image workload](demos/rgb_image/README.md): RGB/BGR image inference.
- [I420 YUV frame workload](demos/yuv_frame/README.md): I420 YUV frame inference.

## Processing Workflow

```text
+------------------------+
| Parse CLI arguments    |
| and resolve input paths|
+------------------------+
            |
            v
+------------------------+
| Init optional perf     |
| trace session in perf  |
| builds                 |
+------------------------+
            |
            v
+------------------------+
| Init YOLOv5 pipeline   |
| and OpenRT engine      |
+------------------------+
            |
            v
+------------------------+
| Run full pipeline once |
| as explicit warmup     |
+------------------------+
            |
            v
+------------------------+
| Run measured pipeline: |
| preprocess + infer +   |
| postprocess            |
+------------------------+
            |
            v
+------------------------+
| Draw boxes, save image,|
| print end-to-end, model|
| and accelerator FPS    |
+------------------------+
```

Each measured frame follows one fixed transfer path:

```text
Host input -- one H2D --> RPP preprocess -> OpenRT inference -> RPP postprocess/NMS -- one compact D2H --> Host detections
```

Preprocessing, inference, DFL decoding when required, confidence reduction, NMS, source-coordinate restoration, and result compaction all execute on RPP. No intermediate tensor is returned to the CPU. Internal DDR↔SRAM staging used to satisfy the 24 MiB SRAM budget remains device-local and does not add H2D or D2H operations. The only D2H payload is a fixed 7,232-byte compact detection packet.

## Integration Reference

The following components provide the primary C++ integration interfaces:

- [`rpp/inference/rpp_infer_engine.*`](rpp/inference/README.md)
  OpenRT on RPP inference component for model loading, engine initialization, buffer allocation, and execution.
- [`rpp/preprocess/rpp_yolo_preprocessor.*`](rpp/preprocess/README.md)
  RPP preprocessing for RGB, BGR, and I420 inputs.
- [`rpp/postprocess/rpp_exact_yolo_postprocessor.*`](rpp/postprocess/README.md)
  RPP postprocessing for output decoding, confidence reduction, NMS, and compact-result generation.
- [`src/yolov5/yolo_pipeline.*`](src/yolov5/README.md)
  YOLOv5 pipeline composition. Runs RPP preprocessing, inference, and RPP postprocessing once per call without hidden warmup.
- `src/perf/perf_trace_session.*`
  Optional `rpp_perf` tracing support enabled with `-DYOLO_ENABLE_RPP_PERF=ON`.
- `demos/rgb_image/main.cpp`
  RGB/BGR application executable.
- `demos/yuv_frame/main.cpp`
  I420 YUV application executable.

## Integration Capabilities

- Command-line argument flow for model and image selection
- Input preprocessing logic for YOLOv5-style models
- Inference engine initialization and creation flow
- A fixed per-frame transfer contract: one input H2D and one compact-result D2H
- Detection decoding, NMS, and image rendering logic
- Automatic handling of classic `[N,85]` and YOLOv5u `[84,N]` detection heads, including adaptive high-resolution scale partitioning

## Application Integration

- Use `scripts/run.sh -m/--model` to select a supported YOLOv5 ONNX model and `-o/--output` for the rendered result image.
- This release uses the embedded COCO 80 class ordering from `src/yolov5/labels.cpp`.
- Replace the reference input path with the target image or frame source.
- Integrate `rpp/inference/RppInferEngine` and `src/yolov5/YoloV5Pipeline` into the target RPP-based inference workflow.

## Known Limitations

- Release support is limited to the static, simplified COCO80 detection contracts listed under [Validated Models](#validated-models). Dynamic shapes, custom-class outputs, and unlisted model/shape combinations require separate validation.
- The customer runtime remains a three-stage preprocessing, OpenRT inference, and postprocessing pipeline. A full preprocess-model-NMS GraphIR engine was evaluated but is not enabled because the general YOLOv5 models and NMS workspace do not fit reliably in the 24 MiB SRAM budget.
- Functional detection checks and FP32 reference spot-checks do not replace a dataset-level mAP qualification on the customer's target data.

## Troubleshooting

- If `-m/--model` is omitted and the optional fallback model is not present, rerun with an explicit supported ONNX path.
- If an executable is missing, rebuild with `scripts/build.sh`.
- If OpenRT reports an error while restoring an engine cache, the application rejects that cache and prints `Cached engine could not be restored safely; rebuilding from ONNX`. No manual action is required. Depending on the installed SDK and model, this safe fallback can add engine-build time at startup but does not affect measured frame performance.
- If engine construction or inference does not reach `[SUCCESS]`, remove only that model's matching file under `<model-directory>/.engine_cache/` and rerun. Do not remove the ONNX model.

## Validated Models

### SDK 1.6.12.1 validation on branch 1.6.12

The SDK 1.6.12.1 runtime accepts both classic row-major detection output and channel-major YOLOv5u output. At 1280×1024 and 1920×1088, the application automatically partitions preprocessing by channel when needed and exposes detection-scale bindings before the model's large final concatenation. YOLOv5u DFL regression and class data use separate BF16 bindings that are decoded directly on RPP. This keeps each accelerator workspace within the available SRAM while preserving the explicit preprocess, OpenRT inference, and postprocess architecture.

The 1.6.12 implementation closes the following three release requirements:

| Capability | Implementation | Customer impact |
|---|---|---|
| Complete classic model family | Supports YOLOv5 n/s/m/l/x at 640×640, 1280×1024, and 1920×1088. | One application covers all published classic profiles. |
| Correct high-resolution YOLOv5u decoding | Keeps DFL regression and class data as separate bindings, then performs DFL decode, confidence reduction, and NMS on RPP. | YOLOv5su/mu/lu/xu at 1280×1024 no longer produce malformed DFL boxes. The ONNX file is unchanged. |
| Automatic 24 MiB SRAM adaptation | Partitions preprocessing by channel, classic outputs by detection scale, and YOLOv5u outputs by scale and DFL/class plane. RPP consumes the split bindings directly. | All published 1920×1088 profiles run without manual model editing or a Graph runtime path. |
| Single Host/Device boundary | Performs exactly one input H2D and one compact-result D2H per frame; all model processing remains on RPP. | Eliminates intermediate CPU processing and repeated Host↔Device tensor transfers. |
| Bounded YOLOv5u result gather | Uses the SDK Gather layer to export only the configured NMS result prefix from the internally normalized YOLOv5u tensor. | Avoids copying the complete high-resolution candidate tensor into SRAM for result restoration while preserving byte-identical rendered output. |

The application remains an explicit preprocessing → OpenRT inference → postprocessing pipeline. It does not rewrite the ONNX model and does not enable a full Graph execution mode.

| Model | Input | ONNX output | RGB validation | Postprocess path | Status |
|---|---|---|---|---|---|
| YOLOv5n/s/m/l/x | 640×640 | `[1,25200,85]` | 20 measured frames, non-empty detections, rendered output | RPP confidence reduction and NMS | PASS |
| YOLOv5nu/su/mu/lu/xu | 640×640 | `[1,84,8400]` | 20 measured frames, non-empty detections, rendered output | ONNX/OpenRT DFL decode and RPP NMS | PASS |
| YOLOv5n/s/m/l/x | 1280×1024 | `[1,80640,85]` | 20 measured frames and result spot-check | RPP adaptive three-scale output and NMS | PASS |
| YOLOv5nu/su/mu/lu/xu | 1280×1024 | `[1,84,26880]` | 20 measured frames and result spot-check | RPP split-binding DFL decode and NMS | PASS |
| YOLOv5n/s/m/l/x | 1920×1088 | `[1,128520,85]` | 20 measured frames and result spot-check | RPP channel-partitioned preprocess, scale output, and NMS | PASS |
| YOLOv5nu/su/mu/lu/xu | 1920×1088 | `[1,84,42840]` | 20 measured frames and result spot-check | RPP channel-partitioned preprocess, DFL decode, and NMS | PASS |

All 30 supplied model profiles completed 20-frame end-to-end RGB inference. Against the previous synchronous implementation, rendered outputs were byte-identical for representative classic 640×640, YOLOv5su 1280×1024, and YOLOv5su 1920×1088 paths; their detection counts remained 21, 34, and 32. The previous malformed DFL boxes and SRAM allocation failures were not observed. These single-image checks are functional release gates; a customer dataset-level mAP comparison is still required before claiming statistical accuracy equivalence.

All YOLOv5u models contain DFL. For 640×640, the original ONNX/OpenRT graph retains DFL decode, so its cost is included in `OpenRT model`. For 1280×1024 and 1920×1088, the application exposes per-scale regression bindings before the oversized final head and performs exact DFL decode in the RPP postprocess stage; only these profiles report a separate non-zero `DFL decode` time.

#### SDK 1.6.12.1 RGB performance

| Model | Preprocess | Model | Postprocess | End-to-end | End-to-end FPS | OpenRT model FPS | Accelerator compute FPS |
|---|---:|---:|---:|---:|---:|---:|---:|
| YOLOv5n 640×640 | 1.017 ms | 2.995 ms | 3.060 ms | 9.321 ms | 107.288 | 333.840 | 141.402 |
| YOLOv5s 640×640 | 1.019 ms | 4.171 ms | 3.139 ms | 10.525 ms | 95.011 | 239.733 | 120.058 |
| YOLOv5m 640×640 | 1.012 ms | 10.051 ms | 2.979 ms | 16.352 ms | 61.155 | 99.490 | 71.212 |
| YOLOv5l 640×640 | 1.020 ms | 16.024 ms | 3.705 ms | 23.324 ms | 42.874 | 62.405 | 48.196 |
| YOLOv5x 640×640 | 1.017 ms | 30.006 ms | 3.669 ms | 37.158 ms | 26.912 | 33.326 | 28.825 |
| YOLOv5nu 640×640 | 1.009 ms | 3.412 ms | 1.759 ms | 8.372 ms | 119.447 | 293.118 | 161.812 |
| YOLOv5su 640×640 | 1.010 ms | 4.942 ms | 1.714 ms | 9.822 ms | 101.816 | 202.357 | 130.446 |
| YOLOv5mu 640×640 | 1.014 ms | 11.418 ms | 2.187 ms | 17.104 ms | 58.465 | 87.579 | 68.404 |
| YOLOv5lu 640×640 | 1.030 ms | 18.463 ms | 1.911 ms | 23.986 ms | 41.690 | 54.161 | 46.720 |
| YOLOv5xu 640×640 | 1.022 ms | 33.696 ms | 2.132 ms | 39.360 ms | 25.406 | 29.677 | 27.136 |
| YOLOv5n 1280×1024 | 2.839 ms | 12.560 ms | 9.478 ms | 27.907 ms | 35.833 | 79.620 | 40.199 |
| YOLOv5s 1280×1024 | 2.854 ms | 17.479 ms | 9.653 ms | 33.172 ms | 30.146 | 57.210 | 33.349 |
| YOLOv5m 1280×1024 | 2.766 ms | 37.189 ms | 8.936 ms | 51.970 ms | 19.242 | 26.890 | 20.454 |
| YOLOv5l 1280×1024 | 2.867 ms | 57.986 ms | 10.019 ms | 74.001 ms | 13.513 | 17.246 | 14.110 |
| YOLOv5x 1280×1024 | 2.908 ms | 114.756 ms | 10.013 ms | 130.819 ms | 7.644 | 8.714 | 7.832 |
| YOLOv5nu 1280×1024 | 2.796 ms | 8.630 ms | 12.304 ms | 26.298 ms | 38.025 | 115.871 | 42.140 |
| YOLOv5su 1280×1024 | 2.761 ms | 16.243 ms | 12.775 ms | 34.333 ms | 29.127 | 61.564 | 31.468 |
| YOLOv5mu 1280×1024 | 2.757 ms | 38.993 ms | 12.533 ms | 56.628 ms | 17.659 | 25.646 | 18.422 |
| YOLOv5lu 1280×1024 | 2.843 ms | 63.205 ms | 12.316 ms | 80.972 ms | 12.350 | 15.822 | 12.761 |
| YOLOv5xu 1280×1024 | 2.748 ms | 125.175 ms | 12.768 ms | 143.321 ms | 6.977 | 7.989 | 7.108 |
| YOLOv5n 1920×1088 | 4.973 ms | 18.966 ms | 13.716 ms | 40.598 ms | 24.632 | 52.727 | 26.557 |
| YOLOv5s 1920×1088 | 5.057 ms | 28.820 ms | 13.755 ms | 50.607 ms | 19.760 | 34.698 | 20.994 |
| YOLOv5m 1920×1088 | 5.050 ms | 65.425 ms | 14.639 ms | 88.430 ms | 11.308 | 15.285 | 11.749 |
| YOLOv5l 1920×1088 | 5.062 ms | 98.086 ms | 14.529 ms | 120.996 ms | 8.265 | 10.195 | 8.498 |
| YOLOv5x 1920×1088 | 4.971 ms | 175.545 ms | 14.287 ms | 197.987 ms | 5.051 | 5.697 | 5.133 |
| YOLOv5nu 1920×1088 | 4.989 ms | 15.011 ms | 14.455 ms | 36.938 ms | 27.073 | 66.620 | 29.023 |
| YOLOv5su 1920×1088 | 5.035 ms | 27.339 ms | 14.808 ms | 49.802 ms | 20.080 | 36.578 | 21.194 |
| YOLOv5mu 1920×1088 | 4.999 ms | 68.620 ms | 14.960 ms | 91.313 ms | 10.951 | 14.573 | 11.289 |
| YOLOv5lu 1920×1088 | 4.967 ms | 104.631 ms | 13.701 ms | 125.570 ms | 7.964 | 9.557 | 8.110 |
| YOLOv5xu 1920×1088 | 4.984 ms | 190.675 ms | 14.689 ms | 212.832 ms | 4.699 | 5.245 | 4.754 |

Each result is the average of 20 measured RGB frames after one complete-pipeline warmup. Engine construction and visualization are excluded. H2D, preprocessing, model, postprocessing, and D2H stage times use timing-enabled RPP runtime events on the execution stream; they therefore report device elapsed time instead of Host synchronization delay. End-to-end time uses a Host monotonic clock and includes the single H2D, all RPP/OpenRT processing, the single compact D2H, host record unpacking, and runtime submission overhead. The runtime report highlights combined Device I/O and decomposes postprocessing into DFL decode, SDK NMS, and result gather/coordinate restoration. `OpenRT model FPS` is calculated from model execution only. `Accelerator compute FPS` covers RPP preprocessing, model execution, and RPP postprocessing while excluding the Host/Device boundary transfers and host work.

These values are reference measurements from the qualified RPP environment running SDK 1.6.12.1. Revalidate on the target accelerator, driver, firmware, and operating conditions before deployment sizing.


## Appendix: Export ONNX From a PT Model

### Export requirements

This product supports ONNX models with static input dimensions only. Simplify the exported model with `onnxsim`, and do not use the YOLOv5 `--dynamic` export option.

```shell
git clone https://github.com/ultralytics/yolov5.git
cd yolov5
pip install -r requirements.txt
pip install onnx onnxruntime onnxsim

python export.py \
  --weights yolov5s.pt \
  --include onnx \
  --imgsz 640 640 \
  --batch-size 1 \
  --opset 12

python -m onnxsim yolov5s.onnx yolov5s_sim.onnx
```

Replace `yolov5s.pt` with the required classic YOLOv5 weight and update both filenames in the `onnxsim` command. The current 1.6.12 release table also includes separately qualified Ultralytics YOLOv5u exports; only the exact model/shape combinations marked PASS are release-supported. Pass the generated `*_sim.onnx` file with `-m/--model`. As an optional convenience, a YOLOv5s model placed at `weights/yolov5s.onnx` is used when the model option is omitted.

---

<a id="chinese"></a>

# RPP 加速 YOLOv5 应用

**语言：[English](#english) | 中文**

![XDL Logo](docs/logo/logo_color_horizontal.png)

本产品用于在 RPP 加速硬件上运行经过验证的 YOLOv5 目标检测模型，提供可直接使用的 RGB 图片和 I420 YUV 帧编译、推理及性能测试命令，并附带可复用的 C++ 集成示例。

`1.6.12` 分支已在 SDK 1.6.12.1 上完成资格验证，支持 640×640、1280×1024 和 1920×1088 下的经典 YOLOv5 n/s/m/l/x 与 YOLOv5u nu/su/mu/lu/xu 检测模型。准确的输入输出合同、性能数据和验证边界见[已验证模型](#已验证模型)。

**中文目录**

点击下方章节链接可在本文档内跳转：

- [快速开始](#快速开始)
- [环境依赖](#环境依赖)
- [构建方式](#构建方式)
- [运行方式](#运行方式)
- [交付内容](#交付内容)
- [工作负载指南](#工作负载指南)
- [项目文档](#项目文档)
- [高级用法：直接运行可执行程序](#高级用法直接运行可执行程序)
- [处理流程](#处理流程)
- [集成参考](#集成参考)
- [集成能力](#集成能力)
- [应用集成](#应用集成)
- [已知限制](#已知限制)
- [故障排查](#故障排查)
- [已验证模型](#已验证模型)
- [附录：从 PT 模型导出 ONNX](#附录从-pt-模型导出-onnx)

## 快速开始

从仓库根目录执行。编译不需要 ONNX 模型。本仓库不包含也不会下载模型文件；运行推理时需提供受支持的模型。

```shell
scripts/build.sh
scripts/run.sh --model /path/to/yolov5_model.onnx
```

执行成功后，应用会报告 RGB 和 YUV 工作负载在 warmup 后的延迟与 FPS，并在 `build/output` 下保存带检测结果的图片。

标准脚本如下：

| 脚本 | 用途 |
|---|---|
| `scripts/build.sh` | 清理上一次构建产物，执行 CMake 配置并编译工程；不检查、下载或校验模型。 |
| `scripts/run.sh` | 运行全部工作负载，或选择单一工作负载并配置模型、输入、输出和测量次数。 |
| `scripts/benchmark.sh` | 对一个或全部工作负载执行重复测量，并保存完整性能日志。 |

运行单一输入格式或启动性能测试：

```shell
scripts/run.sh --model /path/to/yolov5_model.onnx --demo rgb
scripts/run.sh --model /path/to/yolov5_model.onnx --demo yuv
scripts/benchmark.sh --model /path/to/yolov5_model.onnx --demo rgb --loop 20
```

`scripts/run.sh` 会从应用根目录解析路径；未显式选择工作负载时，会串行运行 `rgb` 和 `yuv`。本仓库不包含 ONNX 模型，因此运行时应通过 `-m/--model` 指定模型路径。如果省略该参数，脚本会检查可选的本地回退路径 `weights/yolov5s.onnx`；文件不存在时，会输出操作提示并在启动推理前退出。参考输入从 `build/assets` 读取，标注结果写入 `build/output`。如果系统安装了 `/usr/local/rpp/bin/rpp_server`，脚本会在推理前确保服务可用，并将日志写入 `build/logs/rpp_server.log`。

`scripts/benchmark.sh` 会将完整控制台日志保存到 `build/logs/benchmark_<workload>_<timestamp>.log`。

## 交付内容

面向客户的源码发布包结构如下。本结构不包含构建产物、模型文件、engine cache、运行日志和内部验证产物。

```text
YOLOv5/
├── CMakeLists.txt                 CMake 主构建配置
├── README.md                      产品概述与使用指南
├── ReleaseNote.md                 发布范围与验证性能
├── LICENSE                        产品许可证
├── demos/                         客户应用入口
│   ├── rgb_image/                 RGB/BGR 图片应用
│   │   ├── main.cpp
│   │   └── README.md
│   └── yuv_frame/                 I420 YUV 帧应用
│       ├── main.cpp
│       └── README.md
├── src/                           公共应用层
│   ├── yolov5/                    Pipeline、标签、报告与可视化
│   ├── utils/                     OpenRT 工具、日志与 buffer 管理
│   └── perf/                      可选的 rpp_perf 性能追踪
├── rpp/                           RPP 加速处理层
│   ├── preprocess/                RGB/I420 前处理 kernel 与封装
│   ├── inference/                 OpenRT 模型 engine 与 binding 管理
│   └── postprocess/               DFL、NMS、Gather 与结果压缩 kernel
├── scripts/                       构建、运行与性能测试命令
│   ├── build.sh
│   ├── run.sh
│   └── benchmark.sh
├── assets/                        参考 RGB 图片与 I420 帧
├── docs/                          公开文档与产品资源
│   ├── api/                       可复用 API 说明
│   └── logo/                      产品 logo
├── weights/                       可选的本地 ONNX 模型目录
└── third_party/argparse/          Header-only 命令行解析依赖
```

| 区域 | 作用 | 详细说明 |
|---|---|---|
| 应用入口 | 提供 RGB 图片和 I420 YUV 帧两个受支持的可执行程序入口。 | [RGB](demos/rgb_image/README.md)、[I420 YUV](demos/yuv_frame/README.md) |
| 公共 Pipeline | 组合前处理、OpenRT 推理、后处理、性能报告与可视化。 | [YOLOv5 应用模块](src/yolov5/README.md) |
| RPP 加速层 | 实现设备前处理、推理集成、DFL/NMS 和紧凑结果生成。 | [RPP 模块](rpp/README.md) |
| 公共工具 | 提供 ONNX 解析、日志、运行时 buffer 和可选性能追踪。 | [公共工具](src/utils/README.md)、[性能追踪](src/perf/README.md) |
| 命令脚本 | 完成工程构建、功能运行和性能测量。 | `scripts/build.sh`、`scripts/run.sh`、`scripts/benchmark.sh` |
| 项目文档 | 提供公开说明、可复用 API 信息与产品资源。 | [文档入口](docs/README.md)、[API 索引](docs/api/README.md) |
| 模型目录 | 接收客户自行提供的 ONNX 模型，且不会将模型提交到 Git。 | `weights/` |

本仓库不包含 ONNX 模型文件，也不在 Git 中跟踪此类文件。编译过程与模型是否存在无关，也不会下载或校验 ONNX。运行时应通过 `-m/--model` 传入模型；如果省略该参数，脚本仅在用户已将模型放置为 `weights/yolov5s.onnx` 时使用该文件，否则会输出明确的模型路径错误并退出。可视化使用的类别名称来自 `src/yolov5/labels.cpp` 中内置的 MS COCO 80 类列表 `coco80_class_labels()`，顺序与标准 YOLOv5 COCO 预训练模型一致。

客户发布包中跟踪的内容包括应用与第三方源码、构建脚本、公开文档与版本记录、许可证、两份参考输入和 logo 资源。`.gitignore` 会排除本地构建目录、模型文件、engine 缓存、性能日志、生成图片、验证数据集和内部验证报告，避免发布与本机相关的产物或受许可约束的模型文件，同时保持工程可复现。

本次发布只提供两个应用可执行程序：

| 可执行程序 | 输入 |
|---|---|
| `yolov5_rgb_image_demo` | RGB/BGR 图片文件 |
| `yolov5_yuv_frame_demo` | 单帧 I420 YUV 数据 |

## 工作负载指南

每种受支持的工作负载都提供独立指南，说明输入格式、命令行参数、处理流程和预期输出：

请根据所需输入格式选择指南：

- [RGB 图片工作负载](demos/rgb_image/README.md)：RGB/BGR 图片推理。
- [I420 YUV 帧工作负载](demos/yuv_frame/README.md)：I420 YUV 帧推理。

## 项目文档

点击文档路径可跳转到对应说明：

- [项目文档入口](docs/README.md)：公开文档入口。
- [API 文档](docs/api/README.md)：可复用 API 索引。
- [RPP 加速模块](rpp/README.md)：RPP 模块说明。
- [性能 trace 辅助模块](src/perf/README.md)：perf trace 说明。

## 环境依赖

构建应用前，请确认环境满足以下要求：

- Linux 开发环境
- CMake `>= 3.16.3`
- 支持 C++17 的编译器
- OpenCV 以及本项目需要的组件
- 安装在 `/usr/local/rpp` 下的 OpenRT
- 目标 RPP 加速卡运行所需的运行时库

如果 OpenRT 安装路径不同，请同步修改 `CMakeLists.txt` 中的相关路径配置。

## 构建方式

在仓库根目录执行：

```shell
scripts/build.sh
```

编译不需要 ONNX 模型；执行推理或性能测量时才需要准备受支持的模型。

构建完成后，可执行文件默认生成在：

```shell
build/bin/yolov5_rgb_image_demo
build/bin/yolov5_yuv_frame_demo
```

构建产物按类型归类：

```text
build/bin/      应用可执行程序
build/lib/      应用运行库和 RPP 加速库
build/assets/   参考输入文件
build/output/   绘制检测框后的输出图片
build/trace/    可选的 rpp_perf trace 文件
```

## 运行方式

构建完成后，在仓库根目录运行。发布包不包含 ONNX 模型，因此应通过 `-m/--model` 指定模型路径。为便于本地使用，省略该参数时仅在用户已放置 `weights/yolov5s.onnx` 的情况下使用该回退文件；否则脚本会报告模型缺失并退出。

| 参数 | 说明 | 默认值 |
|---|---|---|
| `-m, --model PATH` | 受支持的静态维度、已简化 YOLOv5 ONNX 模型 | 必需；可选回退路径为 `weights/yolov5s.onnx` |
| `-d, --demo NAME` | 运行范围：`all`、`rgb` 或 `yuv` | `all` |
| `-i, --input PATH` | 输入图片或 I420 YUV 文件 | 对应工作负载的参考输入 |
| `-o, --output PATH` | 绘制检测结果的输出图片 | `build/output/output_<workload>.jpg` |
| `-b, --build-dir DIR` | `run.sh` 使用的构建目录 | `build` |
| `-l, --loop COUNT` | warmup 后的测量帧数 | `1` |
| `--bf16-input` | 使用线性 BF16 模型输入绑定 | 默认 |
| `--fp32-input` | 使用原始 FP32 模型输入绑定 | — |
| `--yuv-width N` | YUV 工作负载的 I420 源帧宽度 | `1280` |
| `--yuv-height N` | YUV 工作负载的 I420 源帧高度 | `720` |
| `-h, --help` | 显示命令帮助 | — |

```shell
scripts/run.sh --model /path/to/yolov5_model.onnx
scripts/run.sh --model /path/to/yolov5_model.onnx --demo rgb \
  -i /path/to/input.jpg \
  -o build/output/result.jpg
```

默认情况下，`scripts/run.sh` 串行运行 RGB 和 YUV 工作负载。使用 `--demo rgb` 或 `--demo yuv` 可选择单一工作负载或传入自定义输入/输出路径。参数名 `--demo` 为保持命令行兼容性而保留。

Benchmark 使用相同的模型路径和输入处理方式：

```shell
scripts/benchmark.sh --model /path/to/yolov5_model.onnx --demo rgb --loop 20
scripts/benchmark.sh --model /path/to/yolov5_model.onnx --demo yuv --loop 20
```

`scripts/benchmark.sh` 与 `scripts/run.sh` 支持相同的参数。性能测试脚本默认测量 `20` 帧，快速功能运行脚本默认测量 `1` 帧。

两个脚本和两个可执行程序默认对三通道静态 FP32 ONNX 模型使用线性 BF16 输入绑定。通过 `--fp32-input` 可选择原始 FP32 输入绑定，量化 ONNX 模型请使用此参数。FP32 和 BF16 输入绑定分别缓存引擎。

每个脚本都支持 `-h` 和 `--help`。

首次运行某个模型时，runtime 会构建 engine 并保存到 `<模型目录>/.engine_cache/`。后续运行在 ONNX 内容、OpenRT 版本和 engine 构建配置相同时会尝试复用该 engine。只有 OpenRT 无错误恢复时才会接受缓存；否则应用会打印原因并安全地从 ONNX 重建。运行日志会始终明确打印本次是新建、复用还是拒绝缓存。替换 ONNX 内容后会得到不同缓存键，并自动触发重新构建。

## 高级用法：直接运行可执行程序

脚本是推荐的客户使用方式，可统一解析路径并管理 `rpp_server` 启动。系统集成场景也可以直接运行应用可执行程序，并显式传入路径：

脚本和 C++ 可执行程序统一使用 `-m/--model` 指定 ONNX 模型、`-i/--input` 指定输入图片或帧、`-o/--output` 指定标注结果图片。

```shell
build/bin/yolov5_rgb_image_demo \
  -m /path/to/yolov5_model.onnx \
  -i build/assets/test_1.png \
  -o build/output/output_rgb.jpg \
  -l 1

build/bin/yolov5_yuv_frame_demo \
  -m /path/to/yolov5_model.onnx \
  -i build/assets/test_0.yuv \
  --yuv-width 1280 \
  --yuv-height 720 \
  -o build/output/output_yuv.jpg \
  -l 1
```

直接运行二进制时，如果当前 RPP 环境需要 `rpp_server`，请先确认该服务已在后台运行。

完整参数和预期输出请参考工作负载指南：

请选择对应的工作负载指南：

- [RGB 图片工作负载](demos/rgb_image/README.md)：RGB/BGR 图片推理。
- [I420 YUV 帧工作负载](demos/yuv_frame/README.md)：I420 YUV 帧推理。

## 处理流程

```text
+------------------------+
| 解析命令行参数和路径   |
+------------------------+
            |
            v
+------------------------+
| perf 构建中初始化      |
| 可选 trace 会话        |
+------------------------+
            |
            v
+------------------------+
| 初始化 YOLOv5 pipeline |
| 和 OpenRT engine       |
+------------------------+
            |
            v
+------------------------+
| 完整执行一次 pipeline  |
| 作为显式 warmup        |
+------------------------+
            |
            v
+------------------------+
| 执行测量流程：         |
| 前处理 + 推理 + 后处理 |
+------------------------+
            |
            v
+------------------------+
| 绘制检测框、保存图片、 |
| 打印端到端、模型与     |
| 加速计算 FPS           |
+------------------------+
```

每个测量帧遵循固定的数据传输路径：

```text
Host 输入 -- 一次 H2D --> RPP 前处理 -> OpenRT 推理 -> RPP 后处理/NMS -- 一次紧凑结果 D2H --> Host 检测结果
```

前处理、推理、必要时的 DFL 解码、置信度规约、NMS、原图坐标恢复和结果压缩全部在 RPP 上执行，中间 tensor 不回传 CPU。为满足 24 MiB SRAM 限制而进行的 DDR↔SRAM 分段搬运仅发生在 device 内部，不会增加 H2D 或 D2H。唯一的 D2H payload 是固定 7,232 字节的紧凑检测结果包。

## 集成参考

以下组件提供主要的 C++ 集成接口：

- [`rpp/inference/rpp_infer_engine.*`](rpp/inference/README.md)
  OpenRT on RPP 推理组件，负责模型加载、engine 初始化、buffer 分配和推理执行。
- [`rpp/preprocess/rpp_yolo_preprocessor.*`](rpp/preprocess/README.md)
  RGB、BGR 和 I420 输入的 RPP 前处理。
- [`rpp/postprocess/rpp_exact_yolo_postprocessor.*`](rpp/postprocess/README.md)
  负责输出解码、置信度规约、NMS 和紧凑结果生成的 RPP 后处理。
- [`src/yolov5/yolo_pipeline.*`](src/yolov5/README.md)
  YOLOv5 pipeline 组装层。每次调用执行一次 RPP 前处理、推理和 RPP 后处理，不隐藏 warmup。
- `src/perf/perf_trace_session.*`
  使用 `-DYOLO_ENABLE_RPP_PERF=ON` 启用的可选 `rpp_perf` 性能追踪能力。
- `demos/rgb_image/main.cpp`
  RGB/BGR 图片应用可执行程序。
- `demos/yuv_frame/main.cpp`
  I420 YUV 帧应用可执行程序。

## 集成能力

- 模型和图片选择的命令行参数组织方式
- YOLOv5 风格模型的输入前处理逻辑
- 推理 engine 初始化和创建流程
- 固定的单帧传输约束：一次输入 H2D 和一次紧凑结果 D2H
- 检测结果解码、NMS 和图片可视化逻辑
- 自动处理经典 `[N,85]` 与 YOLOv5u `[84,N]` 检测头，包括高分辨率下的自适应多尺度拆分

## 应用集成

- 使用 `scripts/run.sh -m/--model` 指定受支持的 YOLOv5 ONNX 模型，使用 `-o/--output` 指定绘制结果的输出图片路径。
- 本次发布使用 `src/yolov5/labels.cpp` 中内置的 COCO 80 类顺序。
- 将示例图片路径替换为自己的输入源。
- 将 `rpp/inference/RppInferEngine` 和 `src/yolov5/YoloV5Pipeline` 集成到目标 RPP 推理流程。

## 已知限制

- 发布支持范围仅限[已验证模型](#已验证模型)中列出的静态维度、已简化 COCO80 检测合同。动态维度、自定义类别输出及未列出的模型/尺寸组合需要单独验证。
- 客户运行路径仍为“前处理、OpenRT 推理、后处理”三阶段。已评估完整的前处理—模型—NMS GraphIR engine，但通用 YOLOv5 模型与 NMS 工作区无法稳定满足 24 MiB SRAM 预算，因此本版本未启用整图路径。
- 功能检测与 FP32 参考抽样不能替代基于客户目标数据集的完整 mAP 验收。

## 故障排查

- 如果未传入 `-m/--model` 且可选回退模型不存在，请使用明确的 ONNX 模型路径重新运行。
- 可执行程序不存在时，请使用 `scripts/build.sh` 重新构建。
- 如果 OpenRT 在恢复 engine 缓存时报告错误，应用会拒绝该缓存，并打印 `Cached engine could not be restored safely; rebuilding from ONNX`。用户无需手动处理。根据本机 SDK 和模型情况，这一安全回退可能增加启动时的 engine 构建时间，但不影响正式测量帧的性能。
- 如果 engine 构建或推理未到达 `[SUCCESS]`，仅删除 `<模型目录>/.engine_cache/` 下与该模型对应的缓存文件后重新运行；请勿删除 ONNX 模型。

## 已验证模型

### SDK 1.6.12.1 验证（1.6.12 分支）

SDK 1.6.12.1 runtime 同时接受经典行优先输出和 YOLOv5u 通道优先输出。在 1280×1024 与 1920×1088 下，应用会在需要时自动按通道拆分前处理，并在模型末端大张量拼接前暴露检测尺度 binding。YOLOv5u 的 DFL 回归与类别数据使用独立 BF16 binding，由 RPP 直接解码。该机制在保持“前处理、OpenRT 推理、后处理”清晰架构的同时，将各加速器工作区控制在可用 SRAM 范围内。

1.6.12 实现覆盖以下三项发布要求：

| 能力 | 实现方式 | 客户价值 |
|---|---|---|
| 完整经典模型系列 | 支持 640×640、1280×1024 和 1920×1088 下的 YOLOv5 n/s/m/l/x。 | 一套应用覆盖全部已发布的经典模型规格。 |
| 高分辨率 YOLOv5u 正确解码 | DFL 回归与类别数据使用独立 binding，并在 RPP 上执行 DFL 解码、置信度规约与 NMS。 | 1280×1024 YOLOv5su/mu/lu/xu 不再出现 DFL 检测框异常，且无需修改 ONNX。 |
| 24 MiB SRAM 自动适配 | 前处理按通道拆分；经典模型按检测尺度拆分；YOLOv5u 按尺度及 DFL/类别平面拆分；RPP 直接消费拆分后的 binding。 | 所有已发布的 1920×1088 规格无需手动修改模型，也不依赖 Graph 运行路径。 |
| 单一 Host/Device 边界 | 每帧仅执行一次输入 H2D 和一次紧凑结果 D2H，全部模型处理均保留在 RPP。 | 消除中间 CPU 处理和重复 Host↔Device tensor 搬运。 |
| 有界 YOLOv5u 结果 Gather | 使用 SDK Gather 层，仅从内部归一化的 YOLOv5u tensor 导出配置的 NMS 结果前缀。 | 无需再把完整高分辨率候选 tensor 搬入 SRAM 做结果恢复，同时保持渲染输出逐字节一致。 |

应用始终采用清晰的“前处理 → OpenRT 推理 → 后处理”流程，不重写 ONNX，也不启用完整 Graph 执行模式。

| 模型 | 输入 | ONNX 输出 | RGB 验证 | 后处理路径 | 状态 |
|---|---|---|---|---|---|
| YOLOv5n/s/m/l/x | 640×640 | `[1,25200,85]` | 20 帧正式测量、非空检测、成功输出检测图 | RPP 置信度规约与 NMS | 通过 |
| YOLOv5nu/su/mu/lu/xu | 640×640 | `[1,84,8400]` | 20 帧正式测量、非空检测、成功输出检测图 | ONNX/OpenRT DFL 解码与 RPP NMS | 通过 |
| YOLOv5n/s/m/l/x | 1280×1024 | `[1,80640,85]` | 20 帧正式测量与结果抽样 | RPP 自适应三尺度输出与 NMS | 通过 |
| YOLOv5nu/su/mu/lu/xu | 1280×1024 | `[1,84,26880]` | 20 帧正式测量与结果抽样 | RPP 拆分 binding DFL 解码与 NMS | 通过 |
| YOLOv5n/s/m/l/x | 1920×1088 | `[1,128520,85]` | 20 帧正式测量与结果抽样 | RPP 按通道拆分前处理、尺度输出与 NMS | 通过 |
| YOLOv5nu/su/mu/lu/xu | 1920×1088 | `[1,84,42840]` | 20 帧正式测量与结果抽样 | RPP 按通道拆分前处理、DFL 解码与 NMS | 通过 |

用户提供的 30 个模型规格均完成 20 帧端到端 RGB 推理。与此前同步实现对比，经典 640×640、YOLOv5su 1280×1024 和 YOLOv5su 1920×1088 三条代表路径的渲染结果均逐字节一致，检测数量保持 21、34 和 32；此前的 DFL 框异常和 SRAM 分配失败均未再出现。这些单图检查属于功能发布门槛；在宣称统计意义上的精度等价前，仍需使用客户数据集完成 mAP 对比。

所有 YOLOv5u 模型都包含 DFL。640×640 保留原始 ONNX/OpenRT 图内 DFL 解码，因此相应开销计入 `OpenRT 模型`；1280×1024 与 1920×1088 为避免末端检测头超过 SRAM 预算，会在大张量拼接前暴露各尺度回归 binding，并在 RPP 后处理阶段执行精确 DFL 解码。只有后两类规格会单独显示非零的 `DFL 解码` 时间。

#### SDK 1.6.12.1 RGB 性能

| 模型 | 前处理 | 模型 | 后处理 | 端到端 | 端到端 FPS | OpenRT 模型 FPS | 加速计算 FPS |
|---|---:|---:|---:|---:|---:|---:|---:|
| YOLOv5n 640×640 | 1.017 ms | 2.995 ms | 3.060 ms | 9.321 ms | 107.288 | 333.840 | 141.402 |
| YOLOv5s 640×640 | 1.019 ms | 4.171 ms | 3.139 ms | 10.525 ms | 95.011 | 239.733 | 120.058 |
| YOLOv5m 640×640 | 1.012 ms | 10.051 ms | 2.979 ms | 16.352 ms | 61.155 | 99.490 | 71.212 |
| YOLOv5l 640×640 | 1.020 ms | 16.024 ms | 3.705 ms | 23.324 ms | 42.874 | 62.405 | 48.196 |
| YOLOv5x 640×640 | 1.017 ms | 30.006 ms | 3.669 ms | 37.158 ms | 26.912 | 33.326 | 28.825 |
| YOLOv5nu 640×640 | 1.009 ms | 3.412 ms | 1.759 ms | 8.372 ms | 119.447 | 293.118 | 161.812 |
| YOLOv5su 640×640 | 1.010 ms | 4.942 ms | 1.714 ms | 9.822 ms | 101.816 | 202.357 | 130.446 |
| YOLOv5mu 640×640 | 1.014 ms | 11.418 ms | 2.187 ms | 17.104 ms | 58.465 | 87.579 | 68.404 |
| YOLOv5lu 640×640 | 1.030 ms | 18.463 ms | 1.911 ms | 23.986 ms | 41.690 | 54.161 | 46.720 |
| YOLOv5xu 640×640 | 1.022 ms | 33.696 ms | 2.132 ms | 39.360 ms | 25.406 | 29.677 | 27.136 |
| YOLOv5n 1280×1024 | 2.839 ms | 12.560 ms | 9.478 ms | 27.907 ms | 35.833 | 79.620 | 40.199 |
| YOLOv5s 1280×1024 | 2.854 ms | 17.479 ms | 9.653 ms | 33.172 ms | 30.146 | 57.210 | 33.349 |
| YOLOv5m 1280×1024 | 2.766 ms | 37.189 ms | 8.936 ms | 51.970 ms | 19.242 | 26.890 | 20.454 |
| YOLOv5l 1280×1024 | 2.867 ms | 57.986 ms | 10.019 ms | 74.001 ms | 13.513 | 17.246 | 14.110 |
| YOLOv5x 1280×1024 | 2.908 ms | 114.756 ms | 10.013 ms | 130.819 ms | 7.644 | 8.714 | 7.832 |
| YOLOv5nu 1280×1024 | 2.796 ms | 8.630 ms | 12.304 ms | 26.298 ms | 38.025 | 115.871 | 42.140 |
| YOLOv5su 1280×1024 | 2.761 ms | 16.243 ms | 12.775 ms | 34.333 ms | 29.127 | 61.564 | 31.468 |
| YOLOv5mu 1280×1024 | 2.757 ms | 38.993 ms | 12.533 ms | 56.628 ms | 17.659 | 25.646 | 18.422 |
| YOLOv5lu 1280×1024 | 2.843 ms | 63.205 ms | 12.316 ms | 80.972 ms | 12.350 | 15.822 | 12.761 |
| YOLOv5xu 1280×1024 | 2.748 ms | 125.175 ms | 12.768 ms | 143.321 ms | 6.977 | 7.989 | 7.108 |
| YOLOv5n 1920×1088 | 4.973 ms | 18.966 ms | 13.716 ms | 40.598 ms | 24.632 | 52.727 | 26.557 |
| YOLOv5s 1920×1088 | 5.057 ms | 28.820 ms | 13.755 ms | 50.607 ms | 19.760 | 34.698 | 20.994 |
| YOLOv5m 1920×1088 | 5.050 ms | 65.425 ms | 14.639 ms | 88.430 ms | 11.308 | 15.285 | 11.749 |
| YOLOv5l 1920×1088 | 5.062 ms | 98.086 ms | 14.529 ms | 120.996 ms | 8.265 | 10.195 | 8.498 |
| YOLOv5x 1920×1088 | 4.971 ms | 175.545 ms | 14.287 ms | 197.987 ms | 5.051 | 5.697 | 5.133 |
| YOLOv5nu 1920×1088 | 4.989 ms | 15.011 ms | 14.455 ms | 36.938 ms | 27.073 | 66.620 | 29.023 |
| YOLOv5su 1920×1088 | 5.035 ms | 27.339 ms | 14.808 ms | 49.802 ms | 20.080 | 36.578 | 21.194 |
| YOLOv5mu 1920×1088 | 4.999 ms | 68.620 ms | 14.960 ms | 91.313 ms | 10.951 | 14.573 | 11.289 |
| YOLOv5lu 1920×1088 | 4.967 ms | 104.631 ms | 13.701 ms | 125.570 ms | 7.964 | 9.557 | 8.110 |
| YOLOv5xu 1920×1088 | 4.984 ms | 190.675 ms | 14.689 ms | 212.832 ms | 4.699 | 5.245 | 4.754 |

每项结果均为完整 pipeline warmup 1 次后正式测量 20 帧的平均值，不包含 engine 构建和可视化。H2D、前处理、模型、后处理和 D2H 阶段均通过执行流上的 RPP timing event 统计设备实际耗时，不把 Host 同步等待误计入某个阶段。端到端时间使用 Host 单调时钟，包含唯一的一次 H2D、全部 RPP/OpenRT 处理、唯一的一次紧凑 D2H、host 记录解包和 runtime 提交开销。运行报告会突出显示合计 Device I/O，并将后处理拆分为 DFL 解码、SDK NMS 和结果 gather/坐标恢复。`OpenRT 模型 FPS` 仅根据模型执行时间计算；`加速计算 FPS` 包含 RPP 前处理、模型执行和 RPP 后处理，不包含 Host/Device 边界传输及 host 工作。

以上数据来自运行 SDK 1.6.12.1 的已验证 RPP 环境，仅作为性能参考。用于部署容量评估前，请在目标加速器、驱动、固件和实际运行条件下重新验证。


## 附录：从 PT 模型导出 ONNX

### 导出要求

本产品仅支持静态输入维度的 ONNX 模型。导出后必须使用 `onnxsim` 简化模型，并且不要使用 YOLOv5 的 `--dynamic` 导出参数。

```shell
git clone https://github.com/ultralytics/yolov5.git
cd yolov5
pip install -r requirements.txt
pip install onnx onnxruntime onnxsim

python export.py \
  --weights yolov5s.pt \
  --include onnx \
  --imgsz 640 640 \
  --batch-size 1 \
  --opset 12

python -m onnxsim yolov5s.onnx yolov5s_sim.onnx
```

按需将 `yolov5s.pt` 替换为目标经典 YOLOv5 权重，并同步更新 `onnxsim` 命令中的两个文件名。当前 1.6.12 发布表还包含经过单独资格验证的 Ultralytics YOLOv5u 导出模型；只有表中明确标记“通过”的模型与尺寸组合属于发布支持范围。通过 `-m/--model` 传入生成的 `*_sim.onnx`。为便于本地使用，也可将 YOLOv5s 模型放置为 `weights/yolov5s.onnx`，作为未传入模型参数时的可选回退文件。
