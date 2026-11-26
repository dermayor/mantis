# Use a stable Ubuntu base
FROM ubuntu:noble AS base

# Set a working directory
WORKDIR /work

# Install basic tools and dependencies
RUN apt-get update && apt-get install -y \
    git \
    gcc \
    g++ \
    clang-tidy \
    libgtest-dev \
    clang-format \
    cmake \
    nlohmann-json3-dev \
    python3-pybind11 pybind11-dev \
    dpdk-dev \
    python3-mako \
    libusb-1.0-0-dev \
    libboost1.74-all-dev && \
    rm -rf /var/lib/apt/lists/*

ARG NUM_PROCS=1

COPY patches /tmp/patches

ARG UHD_TAG="v4.6.0.0"
ARG ENABLE_UHD_UTILS=OFF
ARG ENABLE_UHD_EXAMPLES=OFF
RUN git clone -b ${UHD_TAG} "https://github.com/EttusResearch/uhd.git" && cd uhd && \
    for patch in /tmp/patches/uhd/*.patch; do \
      [ -f "$patch" ] || continue; \
      if ! git apply --3way --ignore-whitespace "$patch"; then \
        echo "✗ $patch has conflicts or errors"; \
        exit 1; \
      fi; \
    done && \
    echo "✓ All patches applied." && \
    cmake -B host/build -S host \
                -DCMAKE_BUILD_TYPE=Release \
                -DENABLE_PYTHON_API=OFF \
                -DENABLE_C_API=OFF \
                -DENABLE_TESTS=OFF \
                -DENABLE_UTILS=${ENABLE_UHD_UTILS} \
                -DENABLE_EXAMPLES=${ENABLE_UHD_EXAMPLES} && \
    cmake --build host/build --target install -- -j${NUM_PROCS} && \
    cp host/utils/uhd-usrp.rules /etc/udev/rules.d/10-uhd-usrp.rules && \
    cd .. && rm -rf uhd

RUN rm -rf /tmp/patches && \
    ldconfig

# Default shell when container starts
ENTRYPOINT ["/bin/bash"]

FROM base AS lib

RUN mkdir -p /source /build

WORKDIR /source

COPY cmake cmake
COPY cmake_templates cmake_templates
COPY include include
COPY python python
COPY src src
COPY CMakeLists.txt CMakeLists.txt
COPY mantis-config.json mantis-config.json

RUN cmake -B /build -DMANTIS_BUILD_TESTS=OFF -DCMAKE_BUILD_TYPE=Release && \
    cmake --build /build -- -j${NUM_PROCS} && \
    cmake --install /build && \
    ldconfig

WORKDIR /
RUN rm -rf /source /build

FROM lib AS cli

ENTRYPOINT ["/usr/local/bin/mantis-cli"]