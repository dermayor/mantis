#!/bin/bash
# Builds and installs mantis from the local source, on Ubuntu and macOS. See usage() below.
# install.sh does the same for the version which is on GitHub.
# Must work with bash 3.2, which is what macOS comes with.
set -e

usage() {
  cat <<USAGE
Builds and installs mantis and mantis-tui from the source that this script is a part of,
along with whatever is needed to build them.

usage: install_local.sh [python] [uhd] [dpdk] [test] [build-only]
  python      also install the python bindings
  uhd         also install UHD, for using USRPs. If it's already installed it is used either way
  dpdk        also support DPDK, for networked USRPs (Linux only). It stays off until USE_DPDK is set in the config, and
              needs install_dpdk.sh and configure_dpdk.sh to be run afterwards. Includes uhd
  test        run the tests, and only install if they pass
  build-only  don't install mantis itself (the dependencies are still installed)
USAGE
}

python=""
uhd=""
dpdk=""
test=""
cmake_flags="-DMANTIS_TUI=ON"
build_only=""
for arg in "$@"; do
  case "$arg" in
  python)
    python=1
    cmake_flags="$cmake_flags -DPYTHON=ON"
    ;;
  uhd) uhd=1 ;;
  dpdk)
    uhd=1
    dpdk=1
    cmake_flags="$cmake_flags -DMANTIS_DPDK=ON"
    ;;
  test)
    test=1
    cmake_flags="$cmake_flags -DMANTIS_TESTS=ON"
    ;;
  build-only) build_only=1 ;;
  -h | --help)
    usage
    exit 0
    ;;
  *)
    usage >&2
    exit 1
    ;;
  esac
done

macos=""
[ "$(uname)" != "Darwin" ] || macos=1
if [ -n "$dpdk" ] && [ -n "$macos" ]; then
  echo "DPDK is only available on Linux" >&2
  exit 1
fi

SUDO=""
[ "$(id -u)" -eq 0 ] || SUDO="sudo"

# always build in a temporary directory, so that the user's own build directory is left alone
work_dir=$(mktemp -d)
trap 'rm -rf "$work_dir"' EXIT

source_dir=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)

# installs only the missing packages, and prints how to remove them
install_deps_macos() {
  if ! xcode-select -p >/dev/null 2>&1; then
    echo "The Xcode command line tools are required. Install them using: xcode-select --install" >&2
    exit 1
  fi
  if ! command -v brew >/dev/null; then
    echo "Homebrew is required, see https://brew.sh" >&2
    exit 1
  fi

  packages="cmake nlohmann-json boost"
  [ -z "$python" ] || packages="$packages python pybind11"
  [ -z "$uhd" ] || packages="$packages uhd"
  [ -z "$test" ] || packages="$packages catch2"

  # brew install upgrades what is already installed, so only give it what isn't
  missing=""
  for package in $packages; do
    brew list --versions "$package" >/dev/null 2>&1 || missing="$missing $package"
  done
  if [ -z "$missing" ]; then
    echo "All dependencies are already installed"
    return
  fi

  echo "Installing using Homebrew:$missing"
  # shellcheck disable=SC2086 # split on purpose
  HOMEBREW_NO_INSTALL_UPGRADE=1 brew install $missing
  echo "To remove these later: brew uninstall$missing && brew autoremove"
}

# build using the files of libuhd-dev without installing it. The library is the installed one
use_uhd_headers() {
  echo "$dpdk_uhd is installed, using the headers of libuhd-dev without installing it"
  mkdir "$work_dir/uhd-dev"
  (cd "$work_dir/uhd-dev" && apt-get download libuhd-dev && dpkg-deb -x libuhd-dev_*.deb .)
  library=$(dpkg -L "$dpdk_uhd" | grep '/libuhd\.so\.' | head -1)
  library_dir="$work_dir/uhd-dev$(dirname "$library")"
  ln -sf "$library" "$library_dir/libuhd.so"
  export CPATH="$work_dir/uhd-dev/usr/include${CPATH:+:$CPATH}"
  export LIBRARY_PATH="$library_dir${LIBRARY_PATH:+:$LIBRARY_PATH}"
  cmake_flags="$cmake_flags -DCMAKE_PREFIX_PATH=$work_dir/uhd-dev/usr"
}

install_deps_apt() {
  packages="build-essential cmake git ca-certificates nlohmann-json3-dev libboost-program-options-dev"
  [ -z "$python" ] || packages="$packages python3-dev pybind11-dev python3-pybind11"
  [ -z "$dpdk" ] || packages="$packages libdpdk-dev pkg-config"
  # libuhd-dev insists on the normal UHD, so installing it would undo install_dpdk.sh
  dpdk_uhd=$(dpkg-query -W -f '${db:Status-Abbrev} ${Package}\n' 'libuhd*-dpdk' 2>/dev/null | awk '$1 == "ii" { print $2 }')
  if [ -z "$dpdk_uhd" ] && [ -n "$uhd" ]; then
    packages="$packages libuhd-dev"
  fi
  [ -z "$test" ] || packages="$packages catch2 python3"

  echo "Installing using apt: $packages"
  $SUDO apt-get update
  # shellcheck disable=SC2086 # split on purpose
  $SUDO apt-get install -y $packages
  [ -z "$dpdk_uhd" ] || [ -z "$uhd" ] || use_uhd_headers
}

echo "=== Installing dependencies"
if [ -n "$macos" ]; then
  install_deps_macos
  # there are usually several pythons, use the one that pybind11 was installed for
  python_path="$(brew --prefix)/bin/python3"
  [ ! -x "$python_path" ] || cmake_flags="$cmake_flags -DPython3_EXECUTABLE=$python_path"
else
  install_deps_apt
fi

echo "=== Building"
# shellcheck disable=SC2086 # split on purpose
cmake -S "$source_dir" -B "$work_dir/build" $cmake_flags
cmake --build "$work_dir/build" -j "$(getconf _NPROCESSORS_ONLN)"

if [ -n "$test" ]; then
  echo "=== Testing"
  ctest --test-dir "$work_dir/build" --output-on-failure
fi

if [ -n "$build_only" ]; then
  echo "=== Done, mantis was built but not installed"
  exit 0
fi

echo "=== Installing"
# keep HOME, as the config file is installed to it
$SUDO env HOME="$HOME" cmake --install "$work_dir/build"

if [ -n "$SUDO" ]; then # so that the exit trap can delete it, and the user can edit their config
  $SUDO chown -R "$(id -u):$(id -g)" "$work_dir"
  [ ! -d "$HOME/.config/mantis" ] || $SUDO chown -R "$(id -u):$(id -g)" "$HOME/.config/mantis"
fi

if [ -z "$macos" ]; then # macOS has no library cache
  $SUDO ldconfig
fi

echo "=== Mantis installation complete. Try: mantis --find, or mantis-tui"
if [ -n "$dpdk" ]; then
  echo "To use DPDK, these are left:"
  if [ -z "$dpdk_uhd" ]; then
    echo "  - $source_dir/scripts/install_dpdk.sh: replaces UHD by one that supports DPDK. May remove other programs, but asks"
  fi
  echo "  - $source_dir/scripts/configure_dpdk.sh, or F6 in mantis-tui: sets up a network card for it"
  echo "  - USE_DPDK in the config"
fi
