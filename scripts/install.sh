#!/bin/bash
set -x
set -e

function pdep() {
  echo "Installing dependency: $1"
}

install_python_flag="" # zero this in case system set for some reason

# Use sudo only if not root
if [ "$(id -u)" -eq 0 ]; then
  SUDO=""
else
  SUDO="sudo"
fi

echo "Installing mantis..."
build_dir=$(mktemp -d)
trap '$SUDO rm -rf "$build_dir"' EXIT
git clone https://github.com/dermayor/mantis.git "$build_dir/mantis"
cd "$build_dir/mantis"

bash ./scripts/install_deps.sh

if [ "${1}" == "python" ] && [ "$(uname)" == "Darwin" ]; then
  pdep "pybind11"
  brew install python pybind11
  install_python_flag="-DPYTHON=ON"
elif [ "${1}" == "python" ]; then
  pdep "pybind11"
  $SUDO apt-get install -y python3-dev pybind11-dev python3-pybind11
  install_python_flag="-DPYTHON=ON"
fi

# only install as root, so that the build doesn't run as root
cmake -S . -B build -DMANTIS_TUI=ON ${install_python_flag}
cmake --build build -j "$(getconf _NPROCESSORS_ONLN)"
$SUDO cmake --install build

# the config is a user file, but was just installed by root
if [ -n "$SUDO" ] && [ -d "$HOME/.config/mantis" ]; then
  $SUDO chown -R "$(id -u):$(id -g)" "$HOME/.config/mantis"
fi

if [ "$(uname)" != "Darwin" ]; then # macOS has no library cache
  $SUDO ldconfig
fi

echo "Mantis installation complete"
