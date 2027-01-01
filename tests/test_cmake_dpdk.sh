#!/bin/bash
# -DMANTIS_DPDK=ON must be refused on macOS. usage: test_cmake_dpdk.sh <cmake> <source dir>
#
# Only pretends to be macOS: cmake is told to build for it, and not to try the compiler, which can't.
set -eu
dir=$(mktemp -d)
trap 'rm -rf "$dir"' EXIT

configure() { # $1: cmake, $2: source, $3: ON or OFF
  "$1" -S "$2" -B "$dir/$3" -DMANTIS_DPDK="$3" -DCMAKE_SYSTEM_NAME=Darwin -DCMAKE_SYSTEM_PROCESSOR=arm64 \
    -DCMAKE_C_COMPILER_FORCED=ON -DCMAKE_CXX_COMPILER_FORCED=ON -DCMAKE_INSTALL_NAME_TOOL=/bin/true 2>&1 || true
}

output=$(configure "$1" "$2" ON)
if ! echo "$output" | tr -s ' \n' ' ' | grep -q "MANTIS_DPDK can't be used on Darwin"; then
  echo "DPDK wasn't refused on macOS: $output"
  exit 1
fi
output=$(configure "$1" "$2" OFF)
if echo "$output" | grep -q "MANTIS_DPDK"; then
  echo "refused without DPDK: $output"
  exit 1
fi
