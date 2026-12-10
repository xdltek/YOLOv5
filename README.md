<a id="english"></a>

# RPP-Accelerated YOLOv5 Application

**Language: English (default) | [切换到中文](#chinese)**

![XDL Logo](docs/logo/logo_color_horizontal.png)

This package runs validated YOLOv5 object-detection models on RPP accelerator hardware. It provides ready-to-use build, inference, and benchmark commands for RGB images and I420 YUV frames, together with reusable C++ integration examples.

The application is validated with SDK 1.6.12.1 for classic YOLOv5 n/s/m/l/x and YOLOv5u nu/su/mu/lu/xu detection models at 640×640, 1280×1024, and 1920×1088. See [Validated Models](#validated-models) for exact contracts, performance, and qualification boundaries.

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
- [RGB and I420 YUV Performance](#performance-en)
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

### Repository Layout

```text
YOLOv5/
├── CMakeLists.txt         Build targets
├── scripts/              Build, run, and benchmark commands
├── demos/                Application entry points
│   ├── rgb_image/        RGB/BGR image application
│   └── yuv_frame/        I420 YUV frame application
├── src/                  Reusable application code
│   ├── yolov5/          Pipeline, COCO labels, rendering, and reporting
│   ├── utils/           ONNX parsing, buffer management, and logging
│   └── perf/            Optional performance tracing
├── rpp/                  RPP processing modules
│   ├── preprocess/     Image conversion, resize, and normalization
│   ├── inference/      OpenRT engine and execution
│   └── postprocess/    Detection decoding, NMS, and result formatting
├── third_party/argparse/  Bundled command-line parser
├── assets/               Reference RGB image and I420 frame
├── docs/                 Project documentation and API index
├── weights/              Optional local ONNX model directory
└── ReleaseNote.md         Release history
```

### Code Architecture

```mermaid
flowchart TB
    Build["CMakeLists.txt · build configuration"] --> Apps
    Script["scripts/ · run and benchmark"] --> Apps
    subgraph Apps["Application entry points"]
        RGB["demos/rgb_image/main.cpp"]
        YUV["demos/yuv_frame/main.cpp"]
    end
    RGB --> Core["src/yolov5/ · YoloV5Pipeline"]
    YUV --> Core
    Core --> Pre["rpp/preprocess/ · input preparation"]
    Core --> Model["rpp/inference/ · OpenRT engine"]
    Core --> Post["rpp/postprocess/ · detection results"]
```

The two executables share one pipeline. The application layer handles the COCO labels, result rendering, and performance reporting. [Application layer](src/yolov5/README.md) · [RPP modules](rpp/README.md)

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

The application supports static, simplified COCO80 detection ONNX models. Model input dimensions are shown as width × height.

| Model family | Variants | 640×640 ONNX output | 1280×1024 ONNX output | 1920×1088 ONNX output |
|---|---|---|---|---|
| Classic YOLOv5 | n, s, m, l, x | `[1,25200,85]` | `[1,80640,85]` | `[1,128520,85]` |
| YOLOv5u | nu, su, mu, lu, xu | `[1,84,8400]` | `[1,84,26880]` | `[1,84,42840]` |

Large static inputs use automatic device-side partitioning within the RPP SRAM budget. YOLOv5u at 1280×1024 and 1920×1088 uses separate BF16 regression and class-score bindings for device-side DFL decoding and NMS.

<a id="performance-en"></a>

### RGB and I420 YUV Performance

#### Per-frame Timing

RGB images and I420 frames share the same five measured stages.

```mermaid
flowchart LR
    H2D["H2D<br/>One input copy"] --> PRE["RPP<br/>Preprocessing"]
    PRE --> MODEL["OpenRT<br/>Inference"]
    MODEL --> POST["RPP<br/>Postprocessing"]
    POST --> D2H["D2H<br/>One result copy"]
```

**OpenRT FPS** uses the inference block, including any split-output assembly. **End-to-end FPS** uses host wall time from input staging to unpacked detections. The five RPP event intervals plus **Runtime and gaps** add up to end-to-end latency. The remainder includes host staging, runtime work between events, and result unpacking. Engine setup, file I/O, and result rendering are outside the measurement.

#### Classic YOLOv5 vs. YOLOv5u

```mermaid
flowchart TB
    INFER["OpenRT detection head"] --> CLASSIC["Classic YOLOv5 · anchor-based<br/>ONNX output: N × 85"]
    INFER --> V5U["YOLOv5u · anchor-free<br/>ONNX output: 84 × N"]
    CLASSIC --> SCORE["Box coordinates + objectness + class scores<br/>Confidence = objectness × class score"]
    V5U --> SMALL["640×640<br/>DFL decode inside OpenRT"]
    V5U --> LARGE["1280×1024 or 1920×1088<br/>Split box and class outputs by scale<br/>DFL decode in RPP postprocessing"]
    SCORE --> NMS["RPP NMS and result restoration"]
    SMALL --> NMS
    LARGE --> NMS
```

YOLOv5u uses class scores without a separate objectness value. Where the application measures DFL depends on the model input size, as shown above. The widths in the diagram describe exported COCO80 ONNX tensors with the batch dimension omitted. Large YOLOv5u engines expose separate runtime regression and class bindings.

**RPP postprocessing latency by model family**

Each range spans the mean latencies from the five weight variants and both input formats at that resolution. D2H is measured separately.

| Model input | Classic YOLOv5 | YOLOv5u |
|---|---:|---:|
| 640×640 | 1.929–2.039 ms | **0.749–0.981 ms** |
| 1280×1024 | 5.720–5.778 ms | **1.690–1.842 ms** |
| 1920×1088 | 9.928–9.953 ms | **4.131–4.240 ms** |

All ten 640×640 YOLOv5u combinations averaged below 1 ms. Nine also had a 95th-percentile latency below 1 ms.

#### Detailed Results

SDK 1.6.12.1, one RPP accelerator at 920 MHz, batch size 1, and BF16 OpenRT input and output bindings. Each combination uses four warmup frames and 30 measured frames. RGB uses the 960×540 `assets/test_1.png`. I420 uses the 1280×720 `assets/test_0.yuv`. FPS is 1,000 divided by the corresponding mean latency in milliseconds.

<details>
<summary>RGB Image Performance · Classic YOLOv5</summary>

| Model | Model Input | H2D (ms) | Preprocess (ms) | OpenRT (ms) | Postprocess (ms) | D2H (ms) | Runtime and gaps (ms) | End-to-End (ms) | OpenRT FPS | End-to-End FPS |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| YOLOv5n | 640×640 | 1.051 | 0.189 | 2.655 | 2.023 | 0.022 | 0.701 | 6.642 | 376.59 | 150.57 |
| YOLOv5s | 640×640 | 1.042 | 0.184 | 3.791 | 2.028 | 0.024 | 0.663 | 7.732 | 263.76 | 129.33 |
| YOLOv5m | 640×640 | 1.044 | 0.218 | 9.738 | 2.039 | 0.009 | 0.792 | 13.841 | 102.69 | 72.25 |
| YOLOv5l | 640×640 | 1.047 | 0.206 | 15.850 | 2.003 | 0.016 | 0.771 | 19.893 | 63.09 | 50.27 |
| YOLOv5x | 640×640 | 1.056 | 0.192 | 29.762 | 1.929 | 0.020 | 0.846 | 33.806 | 33.60 | 29.58 |
| YOLOv5n | 1280×1024 | 1.068 | 0.680 | 12.291 | 5.761 | 0.014 | 1.568 | 21.382 | 81.36 | 46.77 |
| YOLOv5s | 1280×1024 | 1.047 | 0.580 | 17.251 | 5.759 | 0.022 | 1.710 | 26.369 | 57.97 | 37.92 |
| YOLOv5m | 1280×1024 | 1.060 | 0.759 | 36.737 | 5.742 | 0.016 | 1.815 | 46.129 | 27.22 | 21.68 |
| YOLOv5l | 1280×1024 | 1.059 | 0.619 | 57.613 | 5.756 | 0.017 | 1.731 | 66.796 | 17.36 | 14.97 |
| YOLOv5x | 1280×1024 | 1.030 | 0.453 | 114.617 | 5.752 | 0.024 | 1.326 | 123.201 | 8.72 | 8.12 |
| YOLOv5n | 1920×1088 | 1.039 | 1.102 | 18.331 | 9.932 | 0.018 | 1.960 | 32.381 | 54.55 | 30.88 |
| YOLOv5s | 1920×1088 | 1.052 | 1.067 | 28.195 | 9.928 | 0.013 | 1.931 | 42.186 | 35.47 | 23.70 |
| YOLOv5m | 1920×1088 | 1.043 | 1.070 | 64.123 | 9.937 | 0.025 | 1.830 | 78.029 | 15.60 | 12.82 |
| YOLOv5l | 1920×1088 | 1.050 | 1.140 | 96.856 | 9.933 | 0.019 | 1.882 | 110.880 | 10.32 | 9.02 |
| YOLOv5x | 1920×1088 | 1.050 | 1.062 | 173.900 | 9.953 | 0.009 | 1.778 | 187.752 | 5.75 | 5.33 |

</details>

<details>
<summary>RGB Image Performance · YOLOv5u</summary>

| Model | Model Input | H2D (ms) | Preprocess (ms) | OpenRT (ms) | Postprocess (ms) | D2H (ms) | Runtime and gaps (ms) | End-to-End (ms) | OpenRT FPS | End-to-End FPS |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| YOLOv5nu | 640×640 | 1.006 | 0.199 | 2.959 | 0.973 | 0.023 | 0.516 | 5.676 | 337.90 | 176.17 |
| YOLOv5su | 640×640 | 1.039 | 0.195 | 4.561 | 0.969 | 0.026 | 0.690 | 7.479 | 219.23 | 133.70 |
| YOLOv5mu | 640×640 | 1.005 | 0.214 | 11.137 | 0.910 | 0.026 | 0.771 | 14.062 | 89.79 | 71.11 |
| YOLOv5lu | 640×640 | 0.997 | 0.191 | 18.217 | 0.856 | 0.025 | 0.936 | 21.223 | 54.89 | 47.12 |
| YOLOv5xu | 640×640 | 1.035 | 0.204 | 33.603 | 0.765 | 0.022 | 0.839 | 36.469 | 29.76 | 27.42 |
| YOLOv5nu | 1280×1024 | 1.041 | 0.465 | 8.514 | 1.842 | 0.026 | 0.817 | 12.705 | 117.46 | 78.71 |
| YOLOv5su | 1280×1024 | 1.066 | 0.581 | 16.213 | 1.797 | 0.015 | 0.849 | 20.521 | 61.68 | 48.73 |
| YOLOv5mu | 1280×1024 | 1.060 | 0.504 | 38.682 | 1.701 | 0.023 | 0.872 | 42.843 | 25.85 | 23.34 |
| YOLOv5lu | 1280×1024 | 1.040 | 0.579 | 62.535 | 1.829 | 0.019 | 0.994 | 66.996 | 15.99 | 14.93 |
| YOLOv5xu | 1280×1024 | 1.049 | 0.566 | 124.139 | 1.814 | 0.025 | 1.071 | 128.664 | 8.06 | 7.77 |
| YOLOv5nu | 1920×1088 | 1.039 | 0.957 | 14.726 | 4.210 | 0.020 | 0.890 | 21.842 | 67.91 | 45.78 |
| YOLOv5su | 1920×1088 | 1.046 | 1.018 | 26.812 | 4.211 | 0.022 | 0.867 | 33.976 | 37.30 | 29.43 |
| YOLOv5mu | 1920×1088 | 1.048 | 1.038 | 67.165 | 4.207 | 0.014 | 0.936 | 74.408 | 14.89 | 13.44 |
| YOLOv5lu | 1920×1088 | 1.051 | 0.982 | 103.602 | 4.166 | 0.018 | 0.983 | 110.802 | 9.65 | 9.03 |
| YOLOv5xu | 1920×1088 | 1.041 | 1.006 | 188.592 | 4.192 | 0.013 | 1.002 | 195.846 | 5.30 | 5.11 |

</details>

<details>
<summary>I420 YUV Frame Performance · Classic YOLOv5</summary>

| Model | Model Input | H2D (ms) | Preprocess (ms) | OpenRT (ms) | Postprocess (ms) | D2H (ms) | Runtime and gaps (ms) | End-to-End (ms) | OpenRT FPS | End-to-End FPS |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| YOLOv5n | 640×640 | 0.954 | 0.311 | 2.639 | 2.034 | 0.019 | 0.674 | 6.630 | 378.99 | 150.82 |
| YOLOv5s | 640×640 | 0.934 | 0.328 | 3.778 | 2.020 | 0.026 | 0.673 | 7.759 | 264.66 | 128.89 |
| YOLOv5m | 640×640 | 0.954 | 0.302 | 9.652 | 2.024 | 0.013 | 0.741 | 13.686 | 103.60 | 73.07 |
| YOLOv5l | 640×640 | 0.933 | 0.318 | 15.881 | 1.981 | 0.010 | 0.750 | 19.875 | 62.97 | 50.31 |
| YOLOv5x | 640×640 | 0.943 | 0.319 | 29.640 | 1.954 | 0.026 | 0.830 | 33.714 | 33.74 | 29.66 |
| YOLOv5n | 1280×1024 | 0.948 | 0.923 | 12.254 | 5.778 | 0.014 | 1.839 | 21.757 | 81.61 | 45.96 |
| YOLOv5s | 1280×1024 | 0.952 | 0.917 | 17.205 | 5.730 | 0.019 | 1.660 | 26.482 | 58.12 | 37.76 |
| YOLOv5m | 1280×1024 | 0.949 | 0.904 | 36.661 | 5.766 | 0.018 | 1.811 | 46.109 | 27.28 | 21.69 |
| YOLOv5l | 1280×1024 | 0.947 | 0.919 | 57.622 | 5.720 | 0.025 | 1.987 | 67.219 | 17.35 | 14.88 |
| YOLOv5x | 1280×1024 | 0.962 | 0.897 | 113.400 | 5.766 | 0.012 | 1.910 | 122.947 | 8.82 | 8.13 |
| YOLOv5n | 1920×1088 | 0.971 | 1.725 | 18.241 | 9.935 | 0.013 | 1.869 | 32.754 | 54.82 | 30.53 |
| YOLOv5s | 1920×1088 | 0.938 | 1.674 | 28.097 | 9.932 | 0.012 | 1.789 | 42.442 | 35.59 | 23.56 |
| YOLOv5m | 1920×1088 | 0.955 | 1.701 | 64.013 | 9.936 | 0.019 | 1.960 | 78.585 | 15.62 | 12.73 |
| YOLOv5l | 1920×1088 | 0.954 | 1.667 | 96.669 | 9.933 | 0.013 | 1.945 | 111.182 | 10.34 | 8.99 |
| YOLOv5x | 1920×1088 | 0.949 | 1.682 | 173.807 | 9.945 | 0.017 | 1.777 | 188.177 | 5.75 | 5.31 |

</details>

<details>
<summary>I420 YUV Frame Performance · YOLOv5u</summary>

| Model | Model Input | H2D (ms) | Preprocess (ms) | OpenRT (ms) | Postprocess (ms) | D2H (ms) | Runtime and gaps (ms) | End-to-End (ms) | OpenRT FPS | End-to-End FPS |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| YOLOv5nu | 640×640 | 0.902 | 0.313 | 2.968 | 0.981 | 0.018 | 0.446 | 5.627 | 336.88 | 177.70 |
| YOLOv5su | 640×640 | 0.935 | 0.311 | 4.579 | 0.965 | 0.027 | 0.724 | 7.541 | 218.38 | 132.60 |
| YOLOv5mu | 640×640 | 0.951 | 0.319 | 11.312 | 0.889 | 0.021 | 0.862 | 14.354 | 88.40 | 69.66 |
| YOLOv5lu | 640×640 | 0.915 | 0.340 | 18.295 | 0.810 | 0.023 | 0.995 | 21.377 | 54.66 | 46.78 |
| YOLOv5xu | 640×640 | 0.934 | 0.311 | 33.604 | 0.749 | 0.024 | 0.878 | 36.500 | 29.76 | 27.40 |
| YOLOv5nu | 1280×1024 | 0.934 | 0.917 | 8.249 | 1.833 | 0.026 | 0.784 | 12.744 | 121.23 | 78.47 |
| YOLOv5su | 1280×1024 | 0.935 | 0.914 | 15.858 | 1.783 | 0.026 | 0.989 | 20.505 | 63.06 | 48.77 |
| YOLOv5mu | 1280×1024 | 0.961 | 0.970 | 38.337 | 1.690 | 0.020 | 0.880 | 42.858 | 26.08 | 23.33 |
| YOLOv5lu | 1280×1024 | 0.933 | 0.908 | 62.322 | 1.769 | 0.025 | 0.953 | 66.910 | 16.05 | 14.95 |
| YOLOv5xu | 1280×1024 | 0.945 | 0.920 | 123.530 | 1.764 | 0.021 | 0.985 | 128.165 | 8.10 | 7.80 |
| YOLOv5nu | 1920×1088 | 0.932 | 1.655 | 14.338 | 4.240 | 0.017 | 0.902 | 22.083 | 69.75 | 45.28 |
| YOLOv5su | 1920×1088 | 0.921 | 1.680 | 26.415 | 4.181 | 0.017 | 0.915 | 34.129 | 37.86 | 29.30 |
| YOLOv5mu | 1920×1088 | 0.931 | 1.657 | 66.477 | 4.188 | 0.015 | 0.911 | 74.179 | 15.04 | 13.48 |
| YOLOv5lu | 1920×1088 | 0.955 | 1.651 | 102.708 | 4.236 | 0.011 | 0.947 | 110.507 | 9.74 | 9.05 |
| YOLOv5xu | 1920×1088 | 0.962 | 1.666 | 188.183 | 4.131 | 0.015 | 0.879 | 195.836 | 5.31 | 5.11 |

</details>

#### Detection Verification

All 30 model profiles passed the package sample checks in both formats. Across all 60 combinations, the optimized BF16 path reproduced the frozen baseline (`12e77de`) exactly, including detected classes, confidence scores, bounding boxes, result order, and rendered images. Preprocessing tensors and replayed BF16 DFL box coordinates also matched bit for bit.

The sample checks cover pedestrians in the RGB image and at least one visible target in the I420 frame. The player and racket each matched in 29 of the 30 I420 runs. YOLOv5s at 1920×1088 missed the racket, and YOLOv5x at 1920×1088 missed the player. An independent FP32 ONNX reference using the same preprocessed inputs also missed those two targets. Dataset-level mAP has yet to be measured.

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

Replace `yolov5s.pt` with the required classic YOLOv5 weight and update both filenames in the `onnxsim` command. The validated model matrix also covers the listed Ultralytics YOLOv5u exports. Pass the generated `*_sim.onnx` file with `-m/--model`. As an optional convenience, a YOLOv5s model placed at `weights/yolov5s.onnx` is used when the model option is omitted.

---

<a id="chinese"></a>

# RPP 加速 YOLOv5 应用

**语言：[English](#english) | 中文**

![XDL Logo](docs/logo/logo_color_horizontal.png)

本产品用于在 RPP 加速硬件上运行经过验证的 YOLOv5 目标检测模型，提供可直接使用的 RGB 图片和 I420 YUV 帧编译、推理及性能测试命令，并附带可复用的 C++ 集成示例。

应用已在 SDK 1.6.12.1 上验证，覆盖 640×640、1280×1024 和 1920×1088 下的经典 YOLOv5 n/s/m/l/x 与 YOLOv5u nu/su/mu/lu/xu 检测模型。准确的输入输出合同、性能数据和验证边界见[已验证模型](#已验证模型)。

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
- [RGB 与 I420 YUV 性能](#performance-zh)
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

### 工程目录

```text
YOLOv5/
├── CMakeLists.txt         构建目标
├── scripts/              构建、运行和性能测试命令
├── demos/                应用入口
│   ├── rgb_image/        RGB/BGR 图片应用
│   └── yuv_frame/        I420 YUV 帧应用
├── src/                  可复用应用代码
│   ├── yolov5/          流水线、COCO 标签、结果绘制和性能报告
│   ├── utils/           ONNX 解析、缓冲区管理和日志
│   └── perf/            可选性能追踪
├── rpp/                  RPP 处理模块
│   ├── preprocess/     图像转换、缩放和归一化
│   ├── inference/      OpenRT 引擎与推理执行
│   └── postprocess/    检测解码、NMS 和结果整理
├── third_party/argparse/  随附的命令行解析库
├── assets/               RGB 样图和 I420 样例帧
├── docs/                 项目文档和 API 索引
├── weights/              可选的本地 ONNX 模型目录
└── ReleaseNote.md         版本记录
```

### 代码架构

```mermaid
flowchart TB
    Build["CMakeLists.txt · 构建配置"] --> Apps
    Script["scripts/ · 运行与性能测试"] --> Apps
    subgraph Apps["应用入口"]
        RGB["demos/rgb_image/main.cpp"]
        YUV["demos/yuv_frame/main.cpp"]
    end
    RGB --> Core["src/yolov5/ · YoloV5Pipeline"]
    YUV --> Core
    Core --> Pre["rpp/preprocess/ · 输入前处理"]
    Core --> Model["rpp/inference/ · OpenRT 引擎"]
    Core --> Post["rpp/postprocess/ · 检测结果"]
```

两个可执行程序共用同一套流水线。应用层负责 COCO 类别标签、结果可视化和性能报告。 [应用层](src/yolov5/README.md) · [RPP 模块](rpp/README.md)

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

应用支持静态、经简化的 COCO80 目标检测 ONNX。模型输入尺寸以宽 × 高表示。

| 模型系列 | 权重规格 | 640×640 ONNX 输出 | 1280×1024 ONNX 输出 | 1920×1088 ONNX 输出 |
|---|---|---|---|---|
| Classic YOLOv5 | n、s、m、l、x | `[1,25200,85]` | `[1,80640,85]` | `[1,128520,85]` |
| YOLOv5u | nu、su、mu、lu、xu | `[1,84,8400]` | `[1,84,26880]` | `[1,84,42840]` |

大尺寸静态输入由应用在 RPP 上自动拆分，以适配 SRAM 容量。1280×1024 和 1920×1088 的 YOLOv5u 使用独立的 BF16 回归与类别分数绑定，在 RPP 上执行 DFL 解码和 NMS。

<a id="performance-zh"></a>

### RGB 与 I420 YUV 性能

#### 单帧计时流程

RGB 图片和 I420 帧均经过以下五个计时阶段。

```mermaid
flowchart LR
    H2D["H2D<br/>一次输入传输"] --> PRE["RPP 前处理"]
    PRE --> MODEL["OpenRT 推理"]
    MODEL --> POST["RPP 后处理"]
    POST --> D2H["D2H<br/>一次结果回传"]
```

**OpenRT FPS** 按推理阶段计算，包括分尺度输出组装。**端到端 FPS** 按主机壁钟计算，从输入暂存到检测结果解包。五段 RPP 事件耗时加上**运行时与间隔**即为端到端耗时。该列包含主机暂存、阶段事件之间的运行时操作和结果解包。引擎初始化、文件读写与结果绘制在计时区间之外。

#### Classic YOLOv5 与 YOLOv5u 对比

```mermaid
flowchart TB
    INFER["OpenRT 检测头"] --> CLASSIC["Classic YOLOv5 · 基于预设锚框<br/>ONNX 输出：N × 85"]
    INFER --> V5U["YOLOv5u · 无预设锚框<br/>ONNX 输出：84 × N"]
    CLASSIC --> SCORE["框坐标 + 目标置信度 + 类别分数<br/>检测置信度 = 目标置信度 × 类别分数"]
    V5U --> SMALL["640×640<br/>DFL 解码在 OpenRT 推理内完成"]
    V5U --> LARGE["1280×1024 或 1920×1088<br/>按尺度拆分回归和类别输出<br/>DFL 解码在 RPP 后处理内完成"]
    SCORE --> NMS["RPP NMS 与原图坐标恢复"]
    SMALL --> NMS
    LARGE --> NMS
```

YOLOv5u 直接使用类别分数。图中按模型输入尺寸标出了 DFL 计入推理或后处理的位置。输出维度为导出的 COCO80 ONNX 张量，省略批次维。大尺寸 YOLOv5u 引擎使用独立的回归与类别绑定。

**两类模型的 RPP 后处理耗时**

每个范围覆盖该尺寸下五种权重规格、两种输入格式的帧均值。D2H 单独计时。

| 模型输入 | Classic YOLOv5 | YOLOv5u |
|---|---:|---:|
| 640×640 | 1.929–2.039 ms | **0.749–0.981 ms** |
| 1280×1024 | 5.720–5.778 ms | **1.690–1.842 ms** |
| 1920×1088 | 9.928–9.953 ms | **4.131–4.240 ms** |

640×640 YOLOv5u 的十组测试均低于 1 ms 均值，其中九组的 P95 低于 1 ms。

#### 详细性能数据

测试使用 SDK 1.6.12.1、单个 920 MHz RPP、批大小 1 和 BF16 OpenRT 输入输出绑定。每组预热 4 帧并测量 30 帧。RGB 使用 960×540 的 `assets/test_1.png`，I420 使用 1280×720 的 `assets/test_0.yuv`。FPS 为 1,000 除以对应的毫秒均值。

<details>
<summary>RGB 图片性能 · Classic YOLOv5</summary>

| 模型 | 模型输入 | H2D（ms） | 前处理（ms） | OpenRT 推理（ms） | 后处理（ms） | D2H（ms） | 运行时与间隔（ms） | 端到端（ms） | OpenRT FPS | 端到端 FPS |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| YOLOv5n | 640×640 | 1.051 | 0.189 | 2.655 | 2.023 | 0.022 | 0.701 | 6.642 | 376.59 | 150.57 |
| YOLOv5s | 640×640 | 1.042 | 0.184 | 3.791 | 2.028 | 0.024 | 0.663 | 7.732 | 263.76 | 129.33 |
| YOLOv5m | 640×640 | 1.044 | 0.218 | 9.738 | 2.039 | 0.009 | 0.792 | 13.841 | 102.69 | 72.25 |
| YOLOv5l | 640×640 | 1.047 | 0.206 | 15.850 | 2.003 | 0.016 | 0.771 | 19.893 | 63.09 | 50.27 |
| YOLOv5x | 640×640 | 1.056 | 0.192 | 29.762 | 1.929 | 0.020 | 0.846 | 33.806 | 33.60 | 29.58 |
| YOLOv5n | 1280×1024 | 1.068 | 0.680 | 12.291 | 5.761 | 0.014 | 1.568 | 21.382 | 81.36 | 46.77 |
| YOLOv5s | 1280×1024 | 1.047 | 0.580 | 17.251 | 5.759 | 0.022 | 1.710 | 26.369 | 57.97 | 37.92 |
| YOLOv5m | 1280×1024 | 1.060 | 0.759 | 36.737 | 5.742 | 0.016 | 1.815 | 46.129 | 27.22 | 21.68 |
| YOLOv5l | 1280×1024 | 1.059 | 0.619 | 57.613 | 5.756 | 0.017 | 1.731 | 66.796 | 17.36 | 14.97 |
| YOLOv5x | 1280×1024 | 1.030 | 0.453 | 114.617 | 5.752 | 0.024 | 1.326 | 123.201 | 8.72 | 8.12 |
| YOLOv5n | 1920×1088 | 1.039 | 1.102 | 18.331 | 9.932 | 0.018 | 1.960 | 32.381 | 54.55 | 30.88 |
| YOLOv5s | 1920×1088 | 1.052 | 1.067 | 28.195 | 9.928 | 0.013 | 1.931 | 42.186 | 35.47 | 23.70 |
| YOLOv5m | 1920×1088 | 1.043 | 1.070 | 64.123 | 9.937 | 0.025 | 1.830 | 78.029 | 15.60 | 12.82 |
| YOLOv5l | 1920×1088 | 1.050 | 1.140 | 96.856 | 9.933 | 0.019 | 1.882 | 110.880 | 10.32 | 9.02 |
| YOLOv5x | 1920×1088 | 1.050 | 1.062 | 173.900 | 9.953 | 0.009 | 1.778 | 187.752 | 5.75 | 5.33 |

</details>

<details>
<summary>RGB 图片性能 · YOLOv5u</summary>

| 模型 | 模型输入 | H2D（ms） | 前处理（ms） | OpenRT 推理（ms） | 后处理（ms） | D2H（ms） | 运行时与间隔（ms） | 端到端（ms） | OpenRT FPS | 端到端 FPS |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| YOLOv5nu | 640×640 | 1.006 | 0.199 | 2.959 | 0.973 | 0.023 | 0.516 | 5.676 | 337.90 | 176.17 |
| YOLOv5su | 640×640 | 1.039 | 0.195 | 4.561 | 0.969 | 0.026 | 0.690 | 7.479 | 219.23 | 133.70 |
| YOLOv5mu | 640×640 | 1.005 | 0.214 | 11.137 | 0.910 | 0.026 | 0.771 | 14.062 | 89.79 | 71.11 |
| YOLOv5lu | 640×640 | 0.997 | 0.191 | 18.217 | 0.856 | 0.025 | 0.936 | 21.223 | 54.89 | 47.12 |
| YOLOv5xu | 640×640 | 1.035 | 0.204 | 33.603 | 0.765 | 0.022 | 0.839 | 36.469 | 29.76 | 27.42 |
| YOLOv5nu | 1280×1024 | 1.041 | 0.465 | 8.514 | 1.842 | 0.026 | 0.817 | 12.705 | 117.46 | 78.71 |
| YOLOv5su | 1280×1024 | 1.066 | 0.581 | 16.213 | 1.797 | 0.015 | 0.849 | 20.521 | 61.68 | 48.73 |
| YOLOv5mu | 1280×1024 | 1.060 | 0.504 | 38.682 | 1.701 | 0.023 | 0.872 | 42.843 | 25.85 | 23.34 |
| YOLOv5lu | 1280×1024 | 1.040 | 0.579 | 62.535 | 1.829 | 0.019 | 0.994 | 66.996 | 15.99 | 14.93 |
| YOLOv5xu | 1280×1024 | 1.049 | 0.566 | 124.139 | 1.814 | 0.025 | 1.071 | 128.664 | 8.06 | 7.77 |
| YOLOv5nu | 1920×1088 | 1.039 | 0.957 | 14.726 | 4.210 | 0.020 | 0.890 | 21.842 | 67.91 | 45.78 |
| YOLOv5su | 1920×1088 | 1.046 | 1.018 | 26.812 | 4.211 | 0.022 | 0.867 | 33.976 | 37.30 | 29.43 |
| YOLOv5mu | 1920×1088 | 1.048 | 1.038 | 67.165 | 4.207 | 0.014 | 0.936 | 74.408 | 14.89 | 13.44 |
| YOLOv5lu | 1920×1088 | 1.051 | 0.982 | 103.602 | 4.166 | 0.018 | 0.983 | 110.802 | 9.65 | 9.03 |
| YOLOv5xu | 1920×1088 | 1.041 | 1.006 | 188.592 | 4.192 | 0.013 | 1.002 | 195.846 | 5.30 | 5.11 |

</details>

<details>
<summary>I420 YUV 帧性能 · Classic YOLOv5</summary>

| 模型 | 模型输入 | H2D（ms） | 前处理（ms） | OpenRT 推理（ms） | 后处理（ms） | D2H（ms） | 运行时与间隔（ms） | 端到端（ms） | OpenRT FPS | 端到端 FPS |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| YOLOv5n | 640×640 | 0.954 | 0.311 | 2.639 | 2.034 | 0.019 | 0.674 | 6.630 | 378.99 | 150.82 |
| YOLOv5s | 640×640 | 0.934 | 0.328 | 3.778 | 2.020 | 0.026 | 0.673 | 7.759 | 264.66 | 128.89 |
| YOLOv5m | 640×640 | 0.954 | 0.302 | 9.652 | 2.024 | 0.013 | 0.741 | 13.686 | 103.60 | 73.07 |
| YOLOv5l | 640×640 | 0.933 | 0.318 | 15.881 | 1.981 | 0.010 | 0.750 | 19.875 | 62.97 | 50.31 |
| YOLOv5x | 640×640 | 0.943 | 0.319 | 29.640 | 1.954 | 0.026 | 0.830 | 33.714 | 33.74 | 29.66 |
| YOLOv5n | 1280×1024 | 0.948 | 0.923 | 12.254 | 5.778 | 0.014 | 1.839 | 21.757 | 81.61 | 45.96 |
| YOLOv5s | 1280×1024 | 0.952 | 0.917 | 17.205 | 5.730 | 0.019 | 1.660 | 26.482 | 58.12 | 37.76 |
| YOLOv5m | 1280×1024 | 0.949 | 0.904 | 36.661 | 5.766 | 0.018 | 1.811 | 46.109 | 27.28 | 21.69 |
| YOLOv5l | 1280×1024 | 0.947 | 0.919 | 57.622 | 5.720 | 0.025 | 1.987 | 67.219 | 17.35 | 14.88 |
| YOLOv5x | 1280×1024 | 0.962 | 0.897 | 113.400 | 5.766 | 0.012 | 1.910 | 122.947 | 8.82 | 8.13 |
| YOLOv5n | 1920×1088 | 0.971 | 1.725 | 18.241 | 9.935 | 0.013 | 1.869 | 32.754 | 54.82 | 30.53 |
| YOLOv5s | 1920×1088 | 0.938 | 1.674 | 28.097 | 9.932 | 0.012 | 1.789 | 42.442 | 35.59 | 23.56 |
| YOLOv5m | 1920×1088 | 0.955 | 1.701 | 64.013 | 9.936 | 0.019 | 1.960 | 78.585 | 15.62 | 12.73 |
| YOLOv5l | 1920×1088 | 0.954 | 1.667 | 96.669 | 9.933 | 0.013 | 1.945 | 111.182 | 10.34 | 8.99 |
| YOLOv5x | 1920×1088 | 0.949 | 1.682 | 173.807 | 9.945 | 0.017 | 1.777 | 188.177 | 5.75 | 5.31 |

</details>

<details>
<summary>I420 YUV 帧性能 · YOLOv5u</summary>

| 模型 | 模型输入 | H2D（ms） | 前处理（ms） | OpenRT 推理（ms） | 后处理（ms） | D2H（ms） | 运行时与间隔（ms） | 端到端（ms） | OpenRT FPS | 端到端 FPS |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| YOLOv5nu | 640×640 | 0.902 | 0.313 | 2.968 | 0.981 | 0.018 | 0.446 | 5.627 | 336.88 | 177.70 |
| YOLOv5su | 640×640 | 0.935 | 0.311 | 4.579 | 0.965 | 0.027 | 0.724 | 7.541 | 218.38 | 132.60 |
| YOLOv5mu | 640×640 | 0.951 | 0.319 | 11.312 | 0.889 | 0.021 | 0.862 | 14.354 | 88.40 | 69.66 |
| YOLOv5lu | 640×640 | 0.915 | 0.340 | 18.295 | 0.810 | 0.023 | 0.995 | 21.377 | 54.66 | 46.78 |
| YOLOv5xu | 640×640 | 0.934 | 0.311 | 33.604 | 0.749 | 0.024 | 0.878 | 36.500 | 29.76 | 27.40 |
| YOLOv5nu | 1280×1024 | 0.934 | 0.917 | 8.249 | 1.833 | 0.026 | 0.784 | 12.744 | 121.23 | 78.47 |
| YOLOv5su | 1280×1024 | 0.935 | 0.914 | 15.858 | 1.783 | 0.026 | 0.989 | 20.505 | 63.06 | 48.77 |
| YOLOv5mu | 1280×1024 | 0.961 | 0.970 | 38.337 | 1.690 | 0.020 | 0.880 | 42.858 | 26.08 | 23.33 |
| YOLOv5lu | 1280×1024 | 0.933 | 0.908 | 62.322 | 1.769 | 0.025 | 0.953 | 66.910 | 16.05 | 14.95 |
| YOLOv5xu | 1280×1024 | 0.945 | 0.920 | 123.530 | 1.764 | 0.021 | 0.985 | 128.165 | 8.10 | 7.80 |
| YOLOv5nu | 1920×1088 | 0.932 | 1.655 | 14.338 | 4.240 | 0.017 | 0.902 | 22.083 | 69.75 | 45.28 |
| YOLOv5su | 1920×1088 | 0.921 | 1.680 | 26.415 | 4.181 | 0.017 | 0.915 | 34.129 | 37.86 | 29.30 |
| YOLOv5mu | 1920×1088 | 0.931 | 1.657 | 66.477 | 4.188 | 0.015 | 0.911 | 74.179 | 15.04 | 13.48 |
| YOLOv5lu | 1920×1088 | 0.955 | 1.651 | 102.708 | 4.236 | 0.011 | 0.947 | 110.507 | 9.74 | 9.05 |
| YOLOv5xu | 1920×1088 | 0.962 | 1.666 | 188.183 | 4.131 | 0.015 | 0.879 | 195.836 | 5.31 | 5.11 |

</details>

#### 检测验证

全部 30 个模型规格均通过 RGB 和 I420 工程样图检查。优化后的 BF16 路径在全部 60 组测试中与冻结基线（`12e77de`）一致，检测类别、置信度、框坐标、结果顺序和渲染图均相同。前处理张量和回放的 BF16 DFL 框坐标也逐位一致。

RGB 样图检查行人，I420 样图要求至少识别一个可见目标。30 组 I420 测试中，运动员和球拍各匹配 29 组。1920×1088 的 YOLOv5s 未匹配球拍，YOLOv5x 未匹配运动员。使用相同前处理张量的独立 FP32 ONNX 参考也未匹配这两个目标。数据集 mAP 尚未测量。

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

按需将 `yolov5s.pt` 替换为目标经典 YOLOv5 权重，并同步更新 `onnxsim` 命令中的两个文件名。已验证模型表也覆盖其中列出的 Ultralytics YOLOv5u 导出规格。通过 `-m/--model` 传入生成的 `*_sim.onnx`。为便于本地使用，也可将 YOLOv5s 模型放置为 `weights/yolov5s.onnx`，作为未传入模型参数时的可选回退文件。
