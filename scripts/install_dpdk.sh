#!/bin/bash
# Replaces the normal UHD by the one that Ubuntu builds with DPDK, or puts the normal one back. See usage() below.
#
# Ubuntu has the same UHD library in two packages, libuhdX and libuhdX-dpdk, which can't be installed together. Programs
# which are already built (mantis included) work with either, but packages that insist on the normal one get removed.
# Everything is printed to stdout, as mantis-tui captures stderr.
set -eu
export LC_ALL=C

STATE_DIR=/var/lib/mantis-dpdk
REMOVED_FILE=$STATE_DIR/removed-packages
AUTO_FILE=$STATE_DIR/removed-auto # the ones that apt installed by itself, for something else

usage() {
  cat <<USAGE
Installs DPDK, and the version of UHD that supports it. Ubuntu and Debian only.
Lists every package that has to be removed for it, and changes nothing unless you type "yes".

usage: install_dpdk.sh [--undo]
  --undo  put the normal UHD back, along with the packages that were removed
USAGE
}

die() {
  echo "Error: $1"
  exit 1
}

undo=""
case "${1:-}" in
"") ;;
--undo) undo=1 ;;
-h | --help)
  usage
  exit 0
  ;;
*)
  usage
  exit 1
  ;;
esac

[ "$(uname)" = "Linux" ] || die "DPDK is only available on Linux"
command -v apt-get >/dev/null || die "this only works with apt. Elsewhere, build UHD from source with DPDK installed"

SUDO=""
[ "$(id -u)" -eq 0 ] || SUDO="sudo"

# what apt would remove in order to install the given packages, one per line
get_removals() {
  local plan
  # shellcheck disable=SC2068 # already separate words
  plan=$(apt-get install -s $@ 2>&1) || {
    echo "$plan" >&2
    return 1
  }
  echo "$plan" | awk '$1 == "Remv" { print $2 }' | sort
}

# $1: what will happen. Only "yes" is accepted, so that enter or a stray y isn't enough
confirm() {
  local answer=""
  printf '%s\nType "yes" to continue: ' "$1"
  read -r answer || true
  if [ "$answer" != "yes" ]; then
    echo "Nothing was changed"
    exit 1
  fi
}

# installs $1, after showing which packages it removes. The list of packages is in $removals afterwards
install_packages() {
  removals=$(get_removals "$1" 2>&1) || die "apt can't install these packages:
$removals"
  echo
  echo "Will be installed: $1"
  if [ -n "$removals" ]; then
    echo "WILL BE REMOVED:"
    # shellcheck disable=SC2001
    echo "$removals" | sed 's/^/  - /'
  else
    echo "Nothing has to be removed"
  fi
  echo
  confirm "$2"
  # the user agreed to this list, and not to whatever it may have become since
  [ "$(get_removals "$1")" = "$removals" ] || die "the packages changed in the meantime, nothing was done. Try again"
}

echo "Updating the package lists"
$SUDO apt-get update -qq >/dev/null || die "apt-get update failed"

if [ -n "$undo" ]; then
  [ -f "$REMOVED_FILE" ] || die "nothing to undo, $REMOVED_FILE doesn't exist"
  packages=$(tr '\n' ' ' <"$REMOVED_FILE")
  install_packages "$packages" "This goes back to the normal UHD, without DPDK."
  # shellcheck disable=SC2086 # split on purpose
  $SUDO env DEBIAN_FRONTEND=noninteractive apt-get install -y $packages
  if [ -s "$AUTO_FILE" ]; then # otherwise they would stay forever
    # shellcheck disable=SC2046 # split on purpose
    $SUDO apt-mark auto $(cat "$AUTO_FILE") >/dev/null
  fi
  $SUDO rm -f "$REMOVED_FILE" "$AUTO_FILE"
  echo
  echo "Done, the normal UHD is back. DPDK itself is still installed, but nothing uses it."
  echo "To remove it as well: sudo apt-get remove dpdk librte-meta-net librte-meta-mempool"
  exit 0
fi

if dpkg-query -W -f '${db:Status-Abbrev} ${Package}\n' 'libuhd*-dpdk' 2>/dev/null | grep -q '^ii'; then
  echo "The UHD with DPDK support is already installed"
  exit 0
fi

# it has to be the same version as the one that is installed, or programs which use UHD stop working
installed=$(dpkg-query -W -f '${db:Status-Abbrev} ${Package}\n' 'libuhd[0-9]*' 2>/dev/null |
  awk '$1 == "ii" { print $2 }' | head -1)
uhd=""
for candidate in $(apt-cache search --names-only '^libuhd[0-9.]+-dpdk$' | awk '{ print $1 }' | sort -V); do
  if [ -z "$installed" ] || apt-cache show "$candidate" | grep '^Provides:' | grep -qw -- "$installed"; then
    uhd=$candidate # the last one is the newest
  fi
done
if [ -z "$uhd" ]; then
  die "no UHD with DPDK support is available${installed:+ which can replace $installed}.
You can still build UHD from source, which supports DPDK if libdpdk-dev is installed"
fi

install_packages "$uhd dpdk librte-meta-net librte-meta-mempool" \
  "This replaces the normal UHD. Undo it using: install_dpdk.sh --undo"

auto=""
if [ -n "$removals" ]; then
  # shellcheck disable=SC2086 # split on purpose
  auto=$(apt-mark showauto $removals)
fi

# before doing anything, so that it can be undone even if we fail half way
$SUDO mkdir -p "$STATE_DIR"
echo "$removals" | sed '/^$/d' | $SUDO tee "$REMOVED_FILE" >/dev/null
echo "$auto" | $SUDO tee "$AUTO_FILE" >/dev/null
if [ ! -s "$REMOVED_FILE" ]; then # UHD wasn't installed at all, there is nothing to put back
  $SUDO rm -f "$REMOVED_FILE" "$AUTO_FILE"
fi

# shellcheck disable=SC2086 # split on purpose
$SUDO env DEBIAN_FRONTEND=noninteractive apt-get install -y "$uhd" dpdk librte-meta-net librte-meta-mempool

echo
echo "Done, UHD now supports DPDK. Undo using: install_dpdk.sh --undo"
if [ -n "$removals" ]; then
  echo "Until then, don't run 'apt autoremove': it would also remove what the removed packages were using."
fi
echo "Next: set up the network card using configure_dpdk.sh, or F6 in mantis-tui"
