#!/bin/bash
# Builds a docker image with mantis installed, for trying it out or testing. See usage() below. Also used by CI.
set -eu

usage() {
  cat <<USAGE
Builds a docker image from the source that this script is a part of. Its containers start in bash.

usage: build_docker.sh [tui] [uhd] [--name IMAGE]
  tui           include mantis-tui
  uhd           include UHD, for using USRPs
  --name IMAGE  what to call the image. Otherwise mantis:base, mantis:tui, mantis:uhd or mantis:uhd-tui, so that they
                don't replace each other
USAGE
}

tui=OFF
uhd=OFF
name=""
while [ $# -gt 0 ]; do
  case "$1" in
  tui) tui=ON ;;
  uhd) uhd=ON ;;
  --name)
    if [ -z "${2:-}" ]; then
      echo "--name needs a value" >&2
      exit 1
    fi
    name=$2
    shift
    ;;
  -h | --help)
    usage
    exit 0
    ;;
  *)
    usage >&2
    exit 1
    ;;
  esac
  shift
done

if [ -z "$name" ]; then
  case "$uhd $tui" in
  "ON ON") name=mantis:uhd-tui ;;
  "ON OFF") name=mantis:uhd ;;
  "OFF ON") name=mantis:tui ;;
  *) name=mantis:base ;;
  esac
fi

source_dir=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
docker build --build-arg "UHD=$uhd" --build-arg "TUI=$tui" -t "$name" "$source_dir"

# cmake silently skips UHD if it isn't found, so make sure that the image is what was asked for
expected="Virtual Only"
[ "$uhd" = OFF ] || expected=uhd
drivers=$(docker run --rm --entrypoint mantis "$name" --drivers_list)
has_tui=$(docker run --rm "$name" -c 'if command -v mantis-tui >/dev/null; then echo ON; else echo OFF; fi')
if [ "$drivers" != "$expected" ] || [ "$has_tui" != "$tui" ]; then
  echo "$name isn't what was asked for. Drivers: $drivers, TUI: $has_tui" >&2
  exit 1
fi

echo "Built $name (UHD: $uhd, TUI: $tui). Start it using: docker run --rm -it $name"
