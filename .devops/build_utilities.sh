#!/bin/bash

dependency_install()
{
    local packages=(nlohmann-json3-dev libfmt-dev libuhd-dev cmake pybind11-dev libboost-program-options1.74-dev)
    local sudo=""
    [ "$EUID" -ne 0 ] && sudo="sudo"
    for pkg in "${packages[@]}"; do
        if ! dpkg -s $pkg &>/dev/null; then
            echo "updating apt resources..."
            $sudo apt update

            echo "Installing $pkg..."
            $sudo apt install -y $pkg
        else
            echo "$pkg is already installed"
        fi
    done
}

build_mantis()
{
    # Sets variables
    local target="${1:-mantis}"
    local mantis_dir=$(dirname $(dirname $(realpath "$0")))
    local build_dir="$mantis_dir/build"

    local sudo=""
    [ "$target" = "install" ] && [ "$EUID" -ne 0 ] && sudo="sudo"

    # Installs apt packages needed for mantis
    dependency_install

    #Compiles and builds
    cmake -B $build_dir -S $mantis_dir -DCMAKE_BUILD_TYPE=Release
    $sudo cmake --build $build_dir --target $target -- -j$(nproc)
}