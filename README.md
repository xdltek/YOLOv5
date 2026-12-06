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

Linked paths in this section can be clicked to jump to their detailed README.

- `CMakeLists.txt`
  Main build configuration for application executables and shared runtime libraries.
- `src/perf/`
  Optional `rpp_perf` tracing support. It is active only when CMake is configured with `-DYOLO_ENABLE_RPP_PERF=ON`; enabled builds save trace files under `build/trace`.
- `src/utils/`
  Shared logging, ONNX parsing, buffer management, and command-line utilities.
- `src/yolov5/`
  YOLOv5-specific labels, detection types, visualization, and pipeline composition.
- [`rpp/`](rpp/README.md)
  RPP-accelerated inference, preprocessing, and postprocessing components.
- `demos/`
  Application executable sources for RGB image and I420 YUV frame workloads.
- [`docs/`](docs/README.md)
  Public project documentation, logo assets, and API documentation links.
- `scripts/`
  Customer-facing build, inference, and performance measurement commands.
- `assets/`
  Reference RGB image and I420 frame copied into `build/assets/` during configuration.
- `weights/`
  Local model drop-in directory. The directory is kept in Git, but model files are ignored.
- `third_party/argparse/`
  `argparse` header-only dependency used by the application executables.
- `third_party/rpp_nms_opt/`
  Application-local optimized NMS source compiled with the installed SDK. No prebuilt NMS shared library is required.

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

`scripts/benchmark.sh` accepts the same model, workload, input, output, build-directory, and YUV-size options as `scripts/run.sh`. Its measured-loop default is `20`; `run.sh` defaults to `1` for a quick functional run.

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

## Integration Reference

The following components provide the primary C++ integration interfaces:

- [`rpp/inference/rpp_infer_engine.*`](rpp/inference/README.md)
  OpenRT on RPP inference component for model loading, engine initialization, buffer allocation, and execution.
- [`rpp/preprocess/rpp_yolo_preprocessor.*`](rpp/preprocess/README.md)
  RPP preprocessing for RGB, BGR, and I420 inputs.
- [`rpp/postprocess/rpp_yolo_postprocessor.*`](rpp/postprocess/README.md)
  RPP postprocessing for YOLO output decoding and NMS.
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
- Host/device buffer usage through shared helpers in the RPP execution path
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

The SDK 1.6.12.1 runtime accepts both classic row-major detection output and channel-major YOLOv5u output. At 1280×1024 and 1920×1088, the application automatically partitions preprocessing by channel when needed and exports the three detection scales before the model's large final concatenation. YOLOv5u DFL regression and class logits use separate BF16 bindings and exact host decoding. This keeps each accelerator workspace within the available SRAM while preserving the three-stage preprocess, OpenRT inference, and postprocess architecture.

The 1.6.12 implementation closes the following three release requirements:

| Capability | Implementation | Customer impact |
|---|---|---|
| Complete classic model family | Supports YOLOv5 n/s/m/l/x at 640×640, 1280×1024, and 1920×1088. | One application covers all published classic profiles. |
| Correct high-resolution YOLOv5u decoding | Keeps DFL regression and class logits as separate outputs, then performs FP32 DFL decode and exact NMS on the host. | YOLOv5su/mu/lu/xu at 1280×1024 no longer produce malformed DFL boxes. The ONNX file is unchanged. |
| Automatic 24 MiB SRAM adaptation | Partitions preprocessing by channel, classic outputs by detection scale, and YOLOv5u outputs by scale and DFL/class plane; bindings are combined in DDR. | All published 1920×1088 profiles run without manual model editing or a Graph runtime path. |

The application remains an explicit preprocessing → OpenRT inference → postprocessing pipeline. It does not rewrite the ONNX model and does not enable a full Graph execution mode.

| Model | Input | ONNX output | RGB validation | Postprocess path | Status |
|---|---|---|---|---|---|
| YOLOv5n/s/m/l/x | 640×640 | `[1,25200,85]` | 20 measured frames, non-empty detections, rendered output | Exact BF16 fallback | PASS |
| YOLOv5nu/su/mu/lu/xu | 640×640 | `[1,84,8400]` | 20 measured frames, non-empty detections, rendered output | RPP optimized NMS | PASS |
| YOLOv5n/s/m/l/x | 1280×1024 | `[1,80640,85]` | 20 measured frames and FP32 reference spot-check | Adaptive three-scale output | PASS |
| YOLOv5nu/su/mu/lu/xu | 1280×1024 | `[1,84,26880]` | 20 measured frames and FP32 reference spot-check | Split DFL/class output and exact decode | PASS |
| YOLOv5n/s/m/l/x | 1920×1088 | `[1,128520,85]` | 20 measured frames and FP32 reference spot-check | Channel-partitioned preprocess and three-scale output | PASS |
| YOLOv5nu/su/mu/lu/xu | 1920×1088 | `[1,84,42840]` | 20 measured frames and FP32 reference spot-check | Channel-partitioned preprocess, split DFL/class output | PASS |

All 30 supplied model profiles completed end-to-end RGB inference. Against the FP32 ONNX Runtime reference at a `0.2` confidence threshold, the 1280×1024 and 1920×1088 BF16 selected-detection counts differed by no more than three in the tested image; the previous malformed DFL boxes and SRAM allocation failures were not observed.

#### SDK 1.6.12.1 RGB performance

| Model | Preprocess | Model | Postprocess | End-to-end | End-to-end FPS | OpenRT model FPS | Accelerator compute FPS |
|---|---:|---:|---:|---:|---:|---:|---:|
| YOLOv5n 640×640 | 1.619 ms | 3.092 ms | 5.652 ms | 12.166 ms | 82.196 | 323.389 | 212.278 |
| YOLOv5s 640×640 | 1.787 ms | 4.333 ms | 6.399 ms | 14.703 ms | 68.011 | 230.783 | 163.389 |
| YOLOv5m 640×640 | 1.818 ms | 10.603 ms | 6.478 ms | 21.422 ms | 46.682 | 94.311 | 80.506 |
| YOLOv5l 640×640 | 1.569 ms | 16.681 ms | 5.964 ms | 26.598 ms | 37.597 | 59.950 | 54.795 |
| YOLOv5x 640×640 | 1.693 ms | 30.629 ms | 6.279 ms | 41.097 ms | 24.333 | 32.648 | 30.938 |
| YOLOv5nu 640×640 | 1.626 ms | 3.439 ms | 3.161 ms | 10.270 ms | 97.370 | 290.782 | 124.416 |
| YOLOv5su 640×640 | 1.661 ms | 4.964 ms | 3.206 ms | 11.938 ms | 83.763 | 201.450 | 103.928 |
| YOLOv5mu 640×640 | 1.815 ms | 12.056 ms | 4.115 ms | 20.427 ms | 48.955 | 82.946 | 55.857 |
| YOLOv5lu 640×640 | 1.986 ms | 19.093 ms | 4.155 ms | 27.726 ms | 36.068 | 52.375 | 39.794 |
| YOLOv5xu 640×640 | 1.763 ms | 34.440 ms | 3.987 ms | 42.672 ms | 23.434 | 29.036 | 24.981 |
| YOLOv5n 1280×1024 | 3.151 ms | 13.843 ms | 18.886 ms | 38.033 ms | 26.293 | 72.236 | 58.844 |
| YOLOv5s 1280×1024 | 3.322 ms | 19.197 ms | 18.879 ms | 43.823 ms | 22.819 | 52.092 | 44.407 |
| YOLOv5m 1280×1024 | 3.394 ms | 39.358 ms | 18.827 ms | 64.032 ms | 15.617 | 25.408 | 23.391 |
| YOLOv5l 1280×1024 | 3.361 ms | 60.521 ms | 19.451 ms | 86.017 ms | 11.626 | 16.523 | 15.654 |
| YOLOv5x 1280×1024 | 3.218 ms | 116.984 ms | 19.128 ms | 141.931 ms | 7.046 | 8.548 | 8.319 |
| YOLOv5nu 1280×1024 | 3.387 ms | 10.552 ms | 25.280 ms | 41.544 ms | 24.071 | 94.772 | 71.741 |
| YOLOv5su 1280×1024 | 3.390 ms | 18.273 ms | 21.890 ms | 45.786 ms | 21.841 | 54.725 | 46.162 |
| YOLOv5mu 1280×1024 | 3.367 ms | 41.049 ms | 22.213 ms | 69.010 ms | 14.491 | 24.361 | 22.514 |
| YOLOv5lu 1280×1024 | 3.435 ms | 65.885 ms | 24.115 ms | 95.961 ms | 10.421 | 15.178 | 14.426 |
| YOLOv5xu 1280×1024 | 3.351 ms | 127.660 ms | 23.144 ms | 156.801 ms | 6.378 | 7.833 | 7.633 |
| YOLOv5n 1920×1088 | 5.621 ms | 21.066 ms | 26.614 ms | 55.969 ms | 17.867 | 47.470 | 37.471 |
| YOLOv5s 1920×1088 | 5.644 ms | 30.657 ms | 26.632 ms | 65.505 ms | 15.266 | 32.619 | 27.547 |
| YOLOv5m 1920×1088 | 5.753 ms | 68.439 ms | 26.989 ms | 104.026 ms | 9.613 | 14.611 | 13.479 |
| YOLOv5l 1920×1088 | 5.696 ms | 100.996 ms | 26.586 ms | 136.039 ms | 7.351 | 9.901 | 9.373 |
| YOLOv5x 1920×1088 | 5.691 ms | 178.492 ms | 26.131 ms | 213.059 ms | 4.694 | 5.602 | 5.429 |
| YOLOv5nu 1920×1088 | 5.734 ms | 17.915 ms | 30.701 ms | 57.095 ms | 17.515 | 55.819 | 42.285 |
| YOLOv5su 1920×1088 | 5.611 ms | 30.072 ms | 30.930 ms | 69.150 ms | 14.461 | 33.254 | 28.025 |
| YOLOv5mu 1920×1088 | 5.728 ms | 71.795 ms | 29.771 ms | 110.073 ms | 9.085 | 13.929 | 12.899 |
| YOLOv5lu 1920×1088 | 5.507 ms | 108.301 ms | 31.463 ms | 147.891 ms | 6.762 | 9.234 | 8.787 |
| YOLOv5xu 1920×1088 | 5.782 ms | 193.915 ms | 31.148 ms | 233.638 ms | 4.280 | 5.157 | 5.008 |

Each result is the average of 20 measured RGB frames after one complete-pipeline warmup. Engine construction and visualization are excluded. `OpenRT model FPS` is calculated from model execution time only. `Accelerator compute FPS` covers preprocessing, model execution, and device NMS where used; it excludes host result processing and transfers.

These values are reference measurements from the qualified RPP environment running SDK 1.6.12.1. Revalidate on the target accelerator, driver, firmware, and operating conditions before deployment sizing.

### 1.6.11 and 1.6.12 reference comparison

The two releases validate different exported model families, so the table below is a release-reference comparison rather than a controlled same-ONNX speedup claim. YOLOv5u contains a different detection architecture from classic YOLOv5.

| Profile | 1.6.11 reference FPS | 1.6.12 reference FPS | Interpretation |
|---|---:|---:|---|
| Classic YOLOv5n 640×640 | 121.850 | 82.196 | 1.6.12 exact fallback preserves the classic output contract; no uplift is claimed. |
| Classic YOLOv5s 640×640 | 104.840 | 68.011 | 1.6.12 exact fallback preserves the classic output contract; no uplift is claimed. |
| YOLOv5nu 640×640 | Not qualified | 97.370 | New qualified `[84,N]` contract in 1.6.12. |
| YOLOv5su 640×640 | Not qualified | 83.763 | New qualified `[84,N]` contract in 1.6.12. |

### SDK 1.6.11 validated baseline

The 1.6.11 application was validated with the four static FP32 COCO80 detection contracts below. Model files were local validation inputs only and are not repository or release artifacts.

| Model family | Input | Output | Classes | Opset | Status |
|---|---|---|---:|---:|---|
| YOLOv5n/s/m/l/x P5 | `[1,3,640,640]` | `[1,25200,85]` | 80 | 12 | PASS |
| YOLOv5n6/s6/m6/l6/x6 P6 | `[1,3,640,640]` | `[1,25500,85]` | 80 | 12 | PASS |
| YOLOv5n/s/m/l/x P5 | `[1,3,1280,1024]` | `[1,80640,85]` | 80 | 19 | PASS |
| YOLOv5n6/s6/m6/l6/x6 P6 | `[1,3,1280,1024]` | `[1,81600,85]` | 80 | 19 | PASS |

P5 identifies the standard `yolov5n`, `yolov5s`, `yolov5m`, `yolov5l`, and `yolov5x` models. Classic P6 identifies the corresponding models with a `6` suffix: `yolov5n6`, `yolov5s6`, `yolov5m6`, `yolov5l6`, and `yolov5x6`.

The 1.6.11 validation covered ONNX checker, OpenRT/RPP engine initialization, one complete-pipeline warmup, 20 measured RGB frames, RPP postprocessing, non-empty detections, and rendered result images. All 20 profiles also passed the I420 YUV application with one warmup and one measured frame.

#### P5 640×640 performance

| Model profile | Preprocess | Inference | Postprocess | End-to-end | FPS | Status |
|---|---:|---:|---:|---:|---:|---|
| YOLOv5n 640×640 | 1.546 ms | 3.156 ms | 3.505 ms | 8.207 ms | 121.850 | PASS |
| YOLOv5s 640×640 | 1.583 ms | 4.393 ms | 3.562 ms | 9.538 ms | 104.840 | PASS |
| YOLOv5m 640×640 | 1.877 ms | 11.278 ms | 4.595 ms | 17.751 ms | 56.336 | PASS |
| YOLOv5l 640×640 | 1.816 ms | 17.599 ms | 4.978 ms | 24.393 ms | 40.996 | PASS |
| YOLOv5x 640×640 | 1.847 ms | 31.235 ms | 4.725 ms | 37.808 ms | 26.449 | PASS |

#### P6 640×640 performance

| Model profile | Preprocess | Inference | Postprocess | End-to-end | FPS | Status |
|---|---:|---:|---:|---:|---:|---|
| YOLOv5n6 640×640 | 1.547 ms | 3.271 ms | 3.471 ms | 8.289 ms | 120.635 | PASS |
| YOLOv5s6 640×640 | 1.581 ms | 4.555 ms | 3.566 ms | 9.701 ms | 103.077 | PASS |
| YOLOv5m6 640×640 | 1.771 ms | 11.361 ms | 4.165 ms | 17.298 ms | 57.812 | PASS |
| YOLOv5l6 640×640 | 1.806 ms | 18.446 ms | 4.852 ms | 25.104 ms | 39.834 | PASS |
| YOLOv5x6 640×640 | 1.902 ms | 33.006 ms | 4.900 ms | 39.808 ms | 25.121 | PASS |

#### P5 1280×1024 performance

| Model profile | Preprocess | Inference | Postprocess | End-to-end | FPS | Status |
|---|---:|---:|---:|---:|---:|---|
| YOLOv5n 1280×1024 | 2.861 ms | 13.401 ms | 9.982 ms | 26.244 ms | 38.104 | PASS |
| YOLOv5s 1280×1024 | 2.936 ms | 18.476 ms | 10.283 ms | 31.695 ms | 31.551 | PASS |
| YOLOv5m 1280×1024 | 3.115 ms | 38.957 ms | 10.318 ms | 52.390 ms | 19.088 | PASS |
| YOLOv5l 1280×1024 | 2.821 ms | 60.542 ms | 10.106 ms | 73.469 ms | 13.611 | PASS |
| YOLOv5x 1280×1024 | 2.805 ms | 115.032 ms | 10.302 ms | 128.139 ms | 7.804 | PASS |

#### P6 1280×1024 performance

| Model profile | Preprocess | Inference | Postprocess | End-to-end | FPS | Status |
|---|---:|---:|---:|---:|---:|---|
| YOLOv5n6 1280×1024 | 3.096 ms | 13.737 ms | 10.406 ms | 27.240 ms | 36.711 | PASS |
| YOLOv5s6 1280×1024 | 3.145 ms | 18.483 ms | 10.249 ms | 31.877 ms | 31.371 | PASS |
| YOLOv5m6 1280×1024 | 2.993 ms | 39.542 ms | 10.427 ms | 52.962 ms | 18.882 | PASS |
| YOLOv5l6 1280×1024 | 3.021 ms | 61.985 ms | 10.422 ms | 75.428 ms | 13.258 | PASS |
| YOLOv5x6 1280×1024 | 2.977 ms | 116.766 ms | 10.521 ms | 130.264 ms | 7.677 | PASS |

Each result is the average of 20 measured complete-pipeline frames after one warmup. End-to-end latency is `preprocess + inference + postprocess`; it excludes engine initialization and visualization. These measurements are reference results from the validated RPP environment and are not cross-platform performance guarantees.

> **Note:** Revalidate performance on the target accelerator and software stack before capacity planning or deployment sizing.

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

本节中带链接的路径可点击跳转到对应 README。

- `CMakeLists.txt`
  应用可执行程序和公共运行库的主构建配置。
- `src/perf/`
  可选的 `rpp_perf` 性能追踪能力。使用 `-DYOLO_ENABLE_RPP_PERF=ON` 构建时启用，并将 trace 文件保存到 `build/trace`。
- `src/utils/`
  公共日志、ONNX 解析、buffer 管理、命令行和路径工具。
- `src/yolov5/`
  YOLOv5 业务相关代码，包括标签、检测结果类型、可视化和 pipeline 组装。
- [`rpp/`](rpp/README.md)
  基于 RPP 加速的推理、前处理和后处理组件。
- `demos/`
  RGB 图片和 I420 YUV 帧工作负载的应用程序源码。
- [`docs/`](docs/README.md)
  公开项目文档、logo 资源和 API 文档入口。
- `scripts/`
  面向客户的构建、推理和性能测量命令。
- `assets/`
  参考 RGB 图片和 I420 帧，配置时复制到 `build/assets/`。
- `weights/`
  本地模型放置目录。目录本身保留在 Git 中，但模型文件不会提交。
- `third_party/argparse/`
  应用可执行程序使用的 `argparse` header-only 依赖。
- `third_party/rpp_nms_opt/`
  使用本机 SDK 编译的应用内优化 NMS 源码；无需预编译 NMS 共享库。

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

`scripts/benchmark.sh` 与 `scripts/run.sh` 支持相同的模型、工作负载、输入、输出、构建目录和 YUV 尺寸参数。性能测试脚本的测量 loop 默认值为 `20`，快速功能运行脚本的默认值为 `1`。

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

## 集成参考

以下组件提供主要的 C++ 集成接口：

- [`rpp/inference/rpp_infer_engine.*`](rpp/inference/README.md)
  OpenRT on RPP 推理组件，负责模型加载、engine 初始化、buffer 分配和推理执行。
- [`rpp/preprocess/rpp_yolo_preprocessor.*`](rpp/preprocess/README.md)
  RGB、BGR 和 I420 输入的 RPP 前处理。
- [`rpp/postprocess/rpp_yolo_postprocessor.*`](rpp/postprocess/README.md)
  YOLO 输出解码和 NMS 的 RPP 后处理。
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
- RPP 执行路径中的 host/device buffer 使用方式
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

SDK 1.6.12.1 runtime 同时接受经典行优先输出和 YOLOv5u 通道优先输出。在 1280×1024 与 1920×1088 下，应用会在需要时自动按通道拆分前处理，并在模型末端大张量拼接前导出三个检测尺度。YOLOv5u 的 DFL 回归与类别 logits 使用独立 BF16 binding，并在 host 端执行精确解码。该机制在保持“前处理、OpenRT 推理、后处理”三阶段架构的同时，将各加速器工作区控制在可用 SRAM 范围内。

1.6.12 实现覆盖以下三项发布要求：

| 能力 | 实现方式 | 客户价值 |
|---|---|---|
| 完整经典模型系列 | 支持 640×640、1280×1024 和 1920×1088 下的 YOLOv5 n/s/m/l/x。 | 一套应用覆盖全部已发布的经典模型规格。 |
| 高分辨率 YOLOv5u 正确解码 | DFL 回归与类别 logits 独立输出，在 host 端执行 FP32 DFL 解码与精确 NMS。 | 1280×1024 YOLOv5su/mu/lu/xu 不再出现 DFL 检测框异常，且无需修改 ONNX。 |
| 24 MiB SRAM 自动适配 | 前处理按通道拆分；经典模型按检测尺度拆分；YOLOv5u 按尺度及 DFL/类别平面拆分；最终在 DDR 合并 binding。 | 所有已发布的 1920×1088 规格无需手动修改模型，也不依赖 Graph 运行路径。 |

应用始终采用清晰的“前处理 → OpenRT 推理 → 后处理”流程，不重写 ONNX，也不启用完整 Graph 执行模式。

| 模型 | 输入 | ONNX 输出 | RGB 验证 | 后处理路径 | 状态 |
|---|---|---|---|---|---|
| YOLOv5n/s/m/l/x | 640×640 | `[1,25200,85]` | 20 帧正式测量、非空检测、成功输出检测图 | BF16 精确回退 | 通过 |
| YOLOv5nu/su/mu/lu/xu | 640×640 | `[1,84,8400]` | 20 帧正式测量、非空检测、成功输出检测图 | RPP 优化 NMS | 通过 |
| YOLOv5n/s/m/l/x | 1280×1024 | `[1,80640,85]` | 20 帧正式测量与 FP32 参考抽样 | 自适应三尺度输出 | 通过 |
| YOLOv5nu/su/mu/lu/xu | 1280×1024 | `[1,84,26880]` | 20 帧正式测量与 FP32 参考抽样 | DFL/类别拆分输出与精确解码 | 通过 |
| YOLOv5n/s/m/l/x | 1920×1088 | `[1,128520,85]` | 20 帧正式测量与 FP32 参考抽样 | 按通道拆分前处理与三尺度输出 | 通过 |
| YOLOv5nu/su/mu/lu/xu | 1920×1088 | `[1,84,42840]` | 20 帧正式测量与 FP32 参考抽样 | 按通道拆分前处理与 DFL/类别拆分输出 | 通过 |

用户提供的 30 个模型规格均完成端到端 RGB 推理。在置信度阈值为 `0.2` 时，1280×1024 与 1920×1088 的 BF16 结果相对 FP32 ONNX Runtime 参考最多相差 3 个选中检测；此前的 DFL 框异常和 SRAM 分配失败均未再出现。

#### SDK 1.6.12.1 RGB 性能

| 模型 | 前处理 | 模型 | 后处理 | 端到端 | 端到端 FPS | OpenRT 模型 FPS | 加速计算 FPS |
|---|---:|---:|---:|---:|---:|---:|---:|
| YOLOv5n 640×640 | 1.619 ms | 3.092 ms | 5.652 ms | 12.166 ms | 82.196 | 323.389 | 212.278 |
| YOLOv5s 640×640 | 1.787 ms | 4.333 ms | 6.399 ms | 14.703 ms | 68.011 | 230.783 | 163.389 |
| YOLOv5m 640×640 | 1.818 ms | 10.603 ms | 6.478 ms | 21.422 ms | 46.682 | 94.311 | 80.506 |
| YOLOv5l 640×640 | 1.569 ms | 16.681 ms | 5.964 ms | 26.598 ms | 37.597 | 59.950 | 54.795 |
| YOLOv5x 640×640 | 1.693 ms | 30.629 ms | 6.279 ms | 41.097 ms | 24.333 | 32.648 | 30.938 |
| YOLOv5nu 640×640 | 1.626 ms | 3.439 ms | 3.161 ms | 10.270 ms | 97.370 | 290.782 | 124.416 |
| YOLOv5su 640×640 | 1.661 ms | 4.964 ms | 3.206 ms | 11.938 ms | 83.763 | 201.450 | 103.928 |
| YOLOv5mu 640×640 | 1.815 ms | 12.056 ms | 4.115 ms | 20.427 ms | 48.955 | 82.946 | 55.857 |
| YOLOv5lu 640×640 | 1.986 ms | 19.093 ms | 4.155 ms | 27.726 ms | 36.068 | 52.375 | 39.794 |
| YOLOv5xu 640×640 | 1.763 ms | 34.440 ms | 3.987 ms | 42.672 ms | 23.434 | 29.036 | 24.981 |
| YOLOv5n 1280×1024 | 3.151 ms | 13.843 ms | 18.886 ms | 38.033 ms | 26.293 | 72.236 | 58.844 |
| YOLOv5s 1280×1024 | 3.322 ms | 19.197 ms | 18.879 ms | 43.823 ms | 22.819 | 52.092 | 44.407 |
| YOLOv5m 1280×1024 | 3.394 ms | 39.358 ms | 18.827 ms | 64.032 ms | 15.617 | 25.408 | 23.391 |
| YOLOv5l 1280×1024 | 3.361 ms | 60.521 ms | 19.451 ms | 86.017 ms | 11.626 | 16.523 | 15.654 |
| YOLOv5x 1280×1024 | 3.218 ms | 116.984 ms | 19.128 ms | 141.931 ms | 7.046 | 8.548 | 8.319 |
| YOLOv5nu 1280×1024 | 3.387 ms | 10.552 ms | 25.280 ms | 41.544 ms | 24.071 | 94.772 | 71.741 |
| YOLOv5su 1280×1024 | 3.390 ms | 18.273 ms | 21.890 ms | 45.786 ms | 21.841 | 54.725 | 46.162 |
| YOLOv5mu 1280×1024 | 3.367 ms | 41.049 ms | 22.213 ms | 69.010 ms | 14.491 | 24.361 | 22.514 |
| YOLOv5lu 1280×1024 | 3.435 ms | 65.885 ms | 24.115 ms | 95.961 ms | 10.421 | 15.178 | 14.426 |
| YOLOv5xu 1280×1024 | 3.351 ms | 127.660 ms | 23.144 ms | 156.801 ms | 6.378 | 7.833 | 7.633 |
| YOLOv5n 1920×1088 | 5.621 ms | 21.066 ms | 26.614 ms | 55.969 ms | 17.867 | 47.470 | 37.471 |
| YOLOv5s 1920×1088 | 5.644 ms | 30.657 ms | 26.632 ms | 65.505 ms | 15.266 | 32.619 | 27.547 |
| YOLOv5m 1920×1088 | 5.753 ms | 68.439 ms | 26.989 ms | 104.026 ms | 9.613 | 14.611 | 13.479 |
| YOLOv5l 1920×1088 | 5.696 ms | 100.996 ms | 26.586 ms | 136.039 ms | 7.351 | 9.901 | 9.373 |
| YOLOv5x 1920×1088 | 5.691 ms | 178.492 ms | 26.131 ms | 213.059 ms | 4.694 | 5.602 | 5.429 |
| YOLOv5nu 1920×1088 | 5.734 ms | 17.915 ms | 30.701 ms | 57.095 ms | 17.515 | 55.819 | 42.285 |
| YOLOv5su 1920×1088 | 5.611 ms | 30.072 ms | 30.930 ms | 69.150 ms | 14.461 | 33.254 | 28.025 |
| YOLOv5mu 1920×1088 | 5.728 ms | 71.795 ms | 29.771 ms | 110.073 ms | 9.085 | 13.929 | 12.899 |
| YOLOv5lu 1920×1088 | 5.507 ms | 108.301 ms | 31.463 ms | 147.891 ms | 6.762 | 9.234 | 8.787 |
| YOLOv5xu 1920×1088 | 5.782 ms | 193.915 ms | 31.148 ms | 233.638 ms | 4.280 | 5.157 | 5.008 |

每项结果均为完整 pipeline warmup 1 次后正式测量 20 帧的平均值，不包含 engine 构建和可视化。`OpenRT 模型 FPS` 仅根据模型执行时间计算。`加速计算 FPS` 包含前处理、模型执行及使用设备 NMS 时的 NMS 设备时间，不包含 host 结果处理和数据传输。

以上数据来自运行 SDK 1.6.12.1 的已验证 RPP 环境，仅作为性能参考。用于部署容量评估前，请在目标加速器、驱动、固件和实际运行条件下重新验证。

### 1.6.11 与 1.6.12 参考对比

两个版本验证的导出模型系列不同，因此下表是版本参考数据对比，不代表同一 ONNX 的受控性能提升。YOLOv5u 与经典 YOLOv5 使用不同的检测架构。

| 规格 | 1.6.11 参考 FPS | 1.6.12 参考 FPS | 说明 |
|---|---:|---:|---|
| 经典 YOLOv5n 640×640 | 121.850 | 82.196 | 1.6.12 使用精确回退保持经典输出合同，不宣称性能提升。 |
| 经典 YOLOv5s 640×640 | 104.840 | 68.011 | 1.6.12 使用精确回退保持经典输出合同，不宣称性能提升。 |
| YOLOv5nu 640×640 | 未验证 | 97.370 | 1.6.12 新增通过资格验证的 `[84,N]` 合同。 |
| YOLOv5su 640×640 | 未验证 | 83.763 | 1.6.12 新增通过资格验证的 `[84,N]` 合同。 |

### SDK 1.6.11 已验证基线

1.6.11 应用已验证下列四组静态 FP32 COCO80 检测合同。模型文件仅作为本地验证输入，不属于仓库或发布物。

| 模型系列 | 输入 | 输出 | 类别数 | Opset | 状态 |
|---|---|---|---:|---:|---|
| YOLOv5n/s/m/l/x P5 | `[1,3,640,640]` | `[1,25200,85]` | 80 | 12 | PASS |
| YOLOv5n6/s6/m6/l6/x6 P6 | `[1,3,640,640]` | `[1,25500,85]` | 80 | 12 | PASS |
| YOLOv5n/s/m/l/x P5 | `[1,3,1280,1024]` | `[1,80640,85]` | 80 | 19 | PASS |
| YOLOv5n6/s6/m6/l6/x6 P6 | `[1,3,1280,1024]` | `[1,81600,85]` | 80 | 19 | PASS |

P5 表示标准 `yolov5n`、`yolov5s`、`yolov5m`、`yolov5l` 和 `yolov5x` 模型。经典 P6 表示名称带 `6` 后缀的对应模型：`yolov5n6`、`yolov5s6`、`yolov5m6`、`yolov5l6` 和 `yolov5x6`。

1.6.11 验证内容包括 ONNX checker、OpenRT/RPP engine 初始化、1 次完整 pipeline warmup、20 帧 RGB 正式测量、RPP 后处理、非空检测结果和检测图输出。全部 20 个规格还通过了 I420 YUV 应用验证，每项执行 1 次 warmup 和 1 帧正式测量。

#### P5 640×640 性能

| 模型规格 | 前处理 | 推理 | 后处理 | 端到端 | FPS | 状态 |
|---|---:|---:|---:|---:|---:|---|
| YOLOv5n 640×640 | 1.546 ms | 3.156 ms | 3.505 ms | 8.207 ms | 121.850 | PASS |
| YOLOv5s 640×640 | 1.583 ms | 4.393 ms | 3.562 ms | 9.538 ms | 104.840 | PASS |
| YOLOv5m 640×640 | 1.877 ms | 11.278 ms | 4.595 ms | 17.751 ms | 56.336 | PASS |
| YOLOv5l 640×640 | 1.816 ms | 17.599 ms | 4.978 ms | 24.393 ms | 40.996 | PASS |
| YOLOv5x 640×640 | 1.847 ms | 31.235 ms | 4.725 ms | 37.808 ms | 26.449 | PASS |

#### P6 640×640 性能

| 模型规格 | 前处理 | 推理 | 后处理 | 端到端 | FPS | 状态 |
|---|---:|---:|---:|---:|---:|---|
| YOLOv5n6 640×640 | 1.547 ms | 3.271 ms | 3.471 ms | 8.289 ms | 120.635 | PASS |
| YOLOv5s6 640×640 | 1.581 ms | 4.555 ms | 3.566 ms | 9.701 ms | 103.077 | PASS |
| YOLOv5m6 640×640 | 1.771 ms | 11.361 ms | 4.165 ms | 17.298 ms | 57.812 | PASS |
| YOLOv5l6 640×640 | 1.806 ms | 18.446 ms | 4.852 ms | 25.104 ms | 39.834 | PASS |
| YOLOv5x6 640×640 | 1.902 ms | 33.006 ms | 4.900 ms | 39.808 ms | 25.121 | PASS |

#### P5 1280×1024 性能

| 模型规格 | 前处理 | 推理 | 后处理 | 端到端 | FPS | 状态 |
|---|---:|---:|---:|---:|---:|---|
| YOLOv5n 1280×1024 | 2.861 ms | 13.401 ms | 9.982 ms | 26.244 ms | 38.104 | PASS |
| YOLOv5s 1280×1024 | 2.936 ms | 18.476 ms | 10.283 ms | 31.695 ms | 31.551 | PASS |
| YOLOv5m 1280×1024 | 3.115 ms | 38.957 ms | 10.318 ms | 52.390 ms | 19.088 | PASS |
| YOLOv5l 1280×1024 | 2.821 ms | 60.542 ms | 10.106 ms | 73.469 ms | 13.611 | PASS |
| YOLOv5x 1280×1024 | 2.805 ms | 115.032 ms | 10.302 ms | 128.139 ms | 7.804 | PASS |

#### P6 1280×1024 性能

| 模型规格 | 前处理 | 推理 | 后处理 | 端到端 | FPS | 状态 |
|---|---:|---:|---:|---:|---:|---|
| YOLOv5n6 1280×1024 | 3.096 ms | 13.737 ms | 10.406 ms | 27.240 ms | 36.711 | PASS |
| YOLOv5s6 1280×1024 | 3.145 ms | 18.483 ms | 10.249 ms | 31.877 ms | 31.371 | PASS |
| YOLOv5m6 1280×1024 | 2.993 ms | 39.542 ms | 10.427 ms | 52.962 ms | 18.882 | PASS |
| YOLOv5l6 1280×1024 | 3.021 ms | 61.985 ms | 10.422 ms | 75.428 ms | 13.258 | PASS |
| YOLOv5x6 1280×1024 | 2.977 ms | 116.766 ms | 10.521 ms | 130.264 ms | 7.677 | PASS |

每项结果均为完整 pipeline warmup 1 次后正式测量 20 帧的平均值。端到端耗时为 `前处理 + 推理 + 后处理`，不包含 engine 初始化和可视化。这些数据是已验证 RPP 环境下的参考结果，不构成跨平台性能保证。

> **说明：** 进行容量规划或部署规格评估前，请在目标加速卡和软件栈上重新验证性能。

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
