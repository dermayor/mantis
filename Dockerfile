# Use a stable Ubuntu base
FROM ubuntu:24.04

# Set a working directory
WORKDIR /work

# What to include, ON or OFF. scripts/build_docker.sh sets these
ARG UHD=ON

# Install basic tools and dependencies
RUN apt-get update && apt-get install -y --no-install-recommends \
    git \
    build-essential \
    cmake \
    ca-certificates \
    nlohmann-json3-dev \
    python3-pybind11 pybind11-dev \
    libboost-program-options-dev \
    $([ "$UHD" = OFF ] || echo libuhd-dev) && rm -rf /var/lib/apt/lists/* 

# below the packages, so that images with and without it share them
ARG TUI=ON

ADD . "mantis"

RUN cd mantis && mkdir -p build \
&& cd build && cmake .. -DMANTIS_NATIVE=OFF -DMANTIS_TUI=$TUI && make -j $(nproc) install \
&& cd ../.. && rm -rf mantis

RUN ldconfig

# Default shell when container starts
ENTRYPOINT ["/bin/bash"]
