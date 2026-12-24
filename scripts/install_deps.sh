#!/bin/bash
set -x
set -e

function pdep() {
  echo "Installing dependency: $1"
}

if [ "$(uname)" == "Darwin" ]; then
  if ! command -v brew >/dev/null; then
    echo "Homebrew is required, see https://brew.sh"
    exit 1
  fi
  pdep "cmake, nlohmann_json, boost"
  brew install cmake nlohmann-json boost
  exit 0
fi

# Use sudo only if not root
if [ "$(id -u)" -eq 0 ]; then
  SUDO=""
else
  SUDO="sudo"
fi

echo "installing basic dependencies..."
$SUDO apt-get update && $SUDO apt-get install -y \
  build-essential \
  cmake

#nlohmann_json
pdep "nlohmann_json"
$SUDO apt-get install -y nlohmann-json3-dev

# boost po
pdep "boost program options"
$SUDO apt-get install -y libboost-program-options-dev
