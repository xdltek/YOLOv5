# Application-local optimized NMS source

This directory is a source dependency of the standalone OpenRT application. The application
build compiles it as a static library and assembles its RPP kernel bundle with
the standard SDK's `rpp_assembler`. It does not install or modify SDK files and
does not use a prebuilt `librpp_nms_opt.so`.

Source provenance:

- NMS C++ and RPP assembly sources: qualified internal source snapshot from
  2026-09-16, maintained in this application directory.
- Public API header: matching 2026-09-17 `rpp_nms_opt.h` revision.
- `kernel_utils` compatibility implementation: adapted from the local RPP
  toolchain helper and completed with the NMS verbose-launch entry point.

Only the minimal native runtime closure is vendored. Python bindings, build
artifacts, and copies of unrelated test frameworks are intentionally excluded.
