# AGENTS.md

This file provides guidance to AI coding agents when working with code in this repository.

## graphify

This project has a knowledge graph at graphify-out/ with god nodes, community structure, and cross-file relationships.

Rules:
- For codebase questions, first run `graphify query "<question>"` when graphify-out/graph.json exists. Use `graphify path "<A>" "<B>"` for relationships and `graphify explain "<concept>"` for focused concepts. These return a scoped subgraph, usually much smaller than GRAPH_REPORT.md or raw grep output.
- If graphify-out/wiki/index.md exists, use it for broad navigation instead of raw source browsing.
- Read graphify-out/GRAPH_REPORT.md only for broad architecture review or when query/path/explain do not surface enough context.
- After modifying code, run `graphify update .` to keep the graph current (AST-only, no API cost).

## Project Overview

Mantis is a C++23 SDR (Software Defined Radio) driver abstraction library with optional Python bindings (pybind11). It presents one uniform API (`msdr`, `mrx_channel`/`mtx_channel`) over multiple hardware backends — currently UHD (Ettus/USRP hardware, compiled in only when the UHD package is found) and a "virtual" backend (file- or socket-simulated SDR, always compiled) used for testing without physical hardware.

## Build, Install & Package Commands

```bash
# Configure + build (Release is the default build type if unset)
cmake -B build -S . -DCMAKE_BUILD_TYPE=Release
cmake --build build -- -j$(nproc)

# Install (installs lib, headers, mantis-config.json, and the mantis-cli binary)
sudo cmake --build build --target install -- -j$(nproc)
```

`.devops/build.sh` / `.devops/install.sh` wrap the above and also install system package dependencies (`nlohmann-json3-dev`, `libfmt-dev`, `libuhd-dev`, `cmake`, `pybind11-dev`, `libboost-program-options1.74-dev`) via apt before building.

- **Debian package**: `cd build && cpack` (produces a `.deb`; see the `CPACK_*` settings at the bottom of `CMakeLists.txt`).
- **Python bindings**: built automatically when both `pybind11` and `Python3` are found by CMake (`MANTIS_BUILD_PYTHON`); packaged via `scikit-build-core` using `cmake_templates/pyproject.toml.in`.
- **Docker**: `docker build -t mantis .` builds an Ubuntu-noble image with all C++ dependencies preinstalled (see `Dockerfile`).
- **No unit test suite exists in this repo.** CI (`.gitlab-ci.yml`, `.github/workflows/build.yaml`) only builds the project (with and without UHD) and, on tag, packages/installs the `.deb` and runs `mantis-cli -h` as a smoke test.
- **SonarQube analysis** (`.gitlab/ci/workflows/sonarqube.yml`) exists but is currently **disabled** — its `include:` in `.gitlab-ci.yml` is commented out.
- **Formatting**: C++ style is enforced via `.clang-format` (LLVM-based, 4-space indent, 100-col limit).

## Architecture

**Driver abstraction via CRTP.** The core interfaces (`i_channel<T>`, `i_device_finder<T>` in `include/mantis/lib/driver_specific/interfaces/`) are CRTP templates. Each backend (`uhd`, `virtual`) provides a concrete class that instantiates these templates (e.g. `uhd_rx_channel`, `virtual_tx_channel_file`). Adding a new hardware backend means implementing these interfaces plus the metadata conversion functions — the process is documented step-by-step in `README.md` ("Steps for adding support for another driver") and mirrors the existing UHD implementation. The `MANTIS_SUPPORTED_DRIVERS`/`MANTIS_DRIVER_LIBS` CMake variables and the `__uhd` compile-time flag gate whether UHD support is compiled in at all.

**Ownership chain**: `device_manager` (`include/mantis/lib/device_manager`) discovers connected devices per-backend via each backend's `device_finder`, and owns/monitors `msdr` instances (with a background healthcheck thread). Each `msdr` (`include/mantis/lib/classes/msdr`) is one physical or virtual device and owns its `mrx_channel`/`mtx_channel` objects, which wrap `i_channel<T>`.

**Virtual backend has two modes** (`include/mantis/driver_impl/virtual/`): `FILE` (reads/writes to disk) and `SOCKET` (TCP/UDP), selectable per-channel or via `mantis-config.json`'s `DEFAULT_VIRTUAL_TX_MODE`/`DEFAULT_VIRTUAL_RX_MODE`. File mode takes priority over socket mode if both are configured. Custom virtual SDRs can be declared statically in the config's `VIRTUAL_MSDRS` array.

**Time and metadata**: `time_tag` (`include/mantis/lib/classes/time_tag.h`) is the shared timestamp type used both for hardware sync (`i_channel::sync()`, `uhd_channel::set_command_time()`) and for tagging RX/TX sample metadata (`mrx_metadata`/`mtx_metadata::set_time_spec()`). Metadata conversion to/from UHD's native metadata types lives in `src/lib/classes/metadata/` (the `mantis::go::*` conversion functions). `async_mtx_metadata` carries async TX completion status separately from the synchronous TX metadata.

**Config**: `mantis-config.json` (installed to `/usr/local/share/mantis/`, overridable via the `MANTIS_CONFIG_FILE` env var) controls virtual-driver behavior (`ALLOW_VIRTUAL`/`FORCE_VIRTUAL`), sample formats, socket defaults, and the `VIRTUAL_MSDRS` list. Full option reference is in `README.md`.

**Python bindings** (`python/pybind/`, entry point `python/pymantis.cpp`) mirror the C++ CRTP structure: `bind_common_channel_methods<T>()` (`python/pybind/mchannel/mchannel.hpp`) is a single template binding function shared by both the RX and TX channel Python classes, rather than duplicating bindings per direction.

**`mantis-cli`** (`src/mantis.cpp`) is the single installed executable; it dispatches between TX-from-file, RX-to-file, and CW-TX modes via command-line flags (`-t`/`-r`/`--cw`), mutually exclusive. Note: `README.md`'s "Installed Binaries" section (`mantis_find_devices`, `mantis_rx_to_file`, `mantis_tx_from_file`, `mantis_cw_tx`) does not match the current build — `CMakeLists.txt` only builds and installs `mantis-cli`. The `examples/` directory (C++ and Python) has similarly-named standalone example programs, but none of them are wired into the CMake build.
