#!/bin/bash
# Sets this computer up for DPDK, or undoes it: hugepages, driver of the network card, and uhd.conf. See usage() below.
# Everything is printed to stdout, as mantis-tui captures stderr.
#
# MANTIS_DPDK_ROOT is only for tests: a directory to use instead of /, for everything that is read or changed.
set -eu
export LC_ALL=C

ROOT=${MANTIS_DPDK_ROOT:-}
PCI=$ROOT/sys/bus/pci
NET=$ROOT/sys/class/net
STATE_DIR=$ROOT/var/lib/mantis-dpdk
# one line for each card: <pci address> <mac> <original driver, - if none> <ip> <original numa node, - if it wasn't changed>
CARDS_FILE=$STATE_DIR/cards
HUGEPAGES_FILE=$STATE_DIR/hugepages # how many there were before us
CONFIG_FILE=$STATE_DIR/uhd-config   # path of the uhd.conf that was changed
SYSCTL_FILE=$ROOT/etc/sysctl.d/60-mantis-dpdk.conf
NR_HUGEPAGES=$ROOT/proc/sys/vm/nr_hugepages
BEGIN_MARK="# >>> mantis dpdk, written by configure_dpdk.sh. Changes in here will be lost"
END_MARK="# <<< mantis dpdk"

usage() {
  cat <<USAGE
Sets this computer up for using USRPs with DPDK. Shows what it is going to change, and changes nothing unless you type "yes".

usage: configure_dpdk.sh --list
       sudo configure_dpdk.sh --card CARD --ip ADDRESS [--memory MB] [--user]
       sudo configure_dpdk.sh --undo

  --list          show the network cards, and whether they can be used
  --card CARD     network card to use, by name (enp1s0f0) or PCI address (0000:01:00.0). Linux can't use it until it is
                  undone, or until the next reboot. Run this again for a second card, or after a reboot
  --ip ADDRESS    address of this computer on that card, along with its mask: 192.168.40.1/24
  --memory MB     memory to reserve for DPDK, 1024 by default. Other programs can't use it, even after a reboot
  --user          write the uhd.conf of the user that ran sudo instead of root's. DPDK usually has to run as root
  --undo          undo everything this script has done
USAGE
}

die() {
  echo "Error: $1"
  exit 1
}

# $1: file, $2: value. Files in /sys only accept a single write, and fail if they don't like it
write_sys() { (printf '%s\n' "$2" >"$1") 2>/dev/null; }

# name of the driver of a PCI device, nothing if it has none
get_driver() {
  if [ -e "$PCI/devices/$1/driver" ]; then
    basename "$(readlink "$PCI/devices/$1/driver")"
  fi
}

# the kernel may take a moment. $1: PCI address, $2: driver
wait_for_driver() {
  for _ in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20; do
    [ "$(get_driver "$1")" != "$2" ] || return 0
    sleep 0.1
  done
  return 1
}

# names of the network interfaces of a PCI device, nothing while DPDK has it. They aren't always right below the device,
# i.e. virtio has another one in between
get_interfaces() {
  local device interface
  device=$(readlink -f "$PCI/devices/$1")
  for interface in "$NET"/*; do
    case "$(readlink -f "$interface/device" || true)/" in
    "$device"/*) basename "$interface" ;;
    esac
  done
}

# all ethernet cards, by PCI address
get_cards() {
  local device
  for device in "$PCI"/devices/*; do
    [ -f "$device/class" ] || continue
    case "$(cat "$device/class")" in
    0x0200*) basename "$device" ;; # ethernet. wifi is 0x0280
    esac
  done
}

# mellanox cards are shared between DPDK and Linux, and keep their driver
keeps_driver() {
  case "$1" in
  mlx4_core | mlx5_core) return 0 ;;
  *) return 1 ;;
  esac
}

# print why a card must not be taken from Linux, nothing if it can be. When in doubt it can't
get_blocker() {
  local interface upper address addresses sessions routes driver
  driver=$(get_driver "$1")
  if [ -n "$driver" ] && [ "$driver" != "vfio-pci" ] && [ -z "$(get_interfaces "$1")" ]; then
    echo "is used by $driver, but has no network interface to check"
    return
  fi
  for interface in $(get_interfaces "$1"); do
    if [ -e "$NET/$interface/master" ]; then
      echo "is part of a bridge or bond"
      return
    fi
    for upper in "$NET/$interface"/upper_*; do
      if [ -e "$upper" ]; then
        echo "is used by ${upper##*/upper_}"
        return
      fi
    done
    if ! routes=$(ip -4 route show table all dev "$interface" 2>/dev/null && ip -6 route show table all dev "$interface" 2>/dev/null) ||
      ! addresses=$(ip -o addr show dev "$interface" 2>/dev/null) ||
      ! sessions=$(ss -Htun state established 2>/dev/null); then
      echo "can't tell whether it is in use, 'ip' and 'ss' are needed for that (iproute2)"
      return
    fi
    if echo "$routes" | grep -Eq '(^default| via |nexthop)'; then
      echo "carries your internet or network connection"
      return
    fi
    for address in $(echo "$addresses" | awk '{ sub("/.*", "", $4); print $4 }'); do
      # fields are: protocol, queues, local address:port, peer. ipv6 is in brackets, and may have a %interface
      if echo "$sessions" | awk '{ print $4 }' |
        sed -e 's/:[0-9]*$//' -e 's/^\[//' -e 's/\]$//' -e 's/%.*$//' -e 's/^::ffff://' | grep -qxF -- "$address"; then
        echo "has active connections, i.e. SSH"
        return
      fi
    done
  done
}

get_mac() {
  local interface
  interface=$(get_interfaces "$1" | head -1)
  if [ -n "$interface" ]; then
    tr 'A-F' 'a-f' <"$NET/$interface/address"
  elif [ -f "$CARDS_FILE" ]; then # DPDK has it
    awk -v pci="$1" '$1 == pci { print $2 }' "$CARDS_FILE"
  fi
}

# name of a program that has a card open through DPDK right now, nothing if there is none. Taking the card from it would
# hang until it exits
get_dpdk_user() {
  local fd process
  for fd in "$ROOT"/proc/[0-9]*/fd/*; do
    case "$(readlink "$fd" 2>/dev/null || true)" in
    /dev/vfio/[0-9]*)
      process=${fd%/fd/*}
      echo "$(cat "$process/comm") (process ${process##*/})"
      return
      ;;
    esac
  done
}

# DPDK and vfio both need the iommu, which keeps a card from accessing memory it shouldn't
has_iommu() { [ -n "$(ls "$ROOT/sys/kernel/iommu_groups" 2>/dev/null)" ]; }

# one line for each card, separated by tabs: pci address, interface, driver, state (ready, free, busy), description.
# also read by mantis-tui
list_cards() {
  local card state text driver name
  for card in $(get_cards); do
    driver=$(get_driver "$card")
    name=$(get_interfaces "$card" | tr '\n' ' ')
    text=$(get_blocker "$card")
    if [ "$driver" = "vfio-pci" ]; then
      state=ready
      text="used by DPDK"
    elif [ -n "$text" ]; then
      state=busy
    elif [ -f "$CARDS_FILE" ] && grep -q "^$card " "$CARDS_FILE" && keeps_driver "$driver"; then
      state=ready
      text="shared between DPDK and Linux"
    else
      state=free
      text="can be used"
    fi
    printf '%s\t%s\t%s\t%s\t%s\n' "$card" "${name% }" "${driver:-none}" "$state" "$text"
  done
}

# print a uhd.conf without our part
strip_config() {
  [ ! -f "$1" ] || awk -v b="$BEGIN_MARK" -v e="$END_MARK" '$0 == b { skip = 1 } !skip { print } $0 == e { skip = 0 }' "$1"
}

# our part of uhd.conf, from the cards in the state file. Every card gets a core of its own, 0 is left for the main one
make_config() {
  local pci mac driver ip numa core=0 cores=0
  while read -r pci mac driver ip numa; do
    core=$((core + 1))
    cores="$cores,$core"
  done <"$CARDS_FILE"
  echo "$BEGIN_MARK"
  printf '[use_dpdk=1]\ndpdk_mtu=9000\ndpdk_corelist=%s\n' "$cores"
  core=0
  while read -r pci mac driver ip numa; do
    core=$((core + 1))
    printf '[dpdk_mac=%s]\ndpdk_lcore=%s\ndpdk_ipv4=%s\n' "$mac" "$core" "$ip"
  done <"$CARDS_FILE"
  echo "$END_MARK"
}

# replace a file, keeping its owner and permissions. $1: path, content comes from stdin
replace_file() {
  local content
  content=$(cat)
  printf '%s\n' "$content" >"$1"
}

# give a card back to the driver it had. $1: PCI address, $2: driver, - if it had none
restore_driver() {
  local current
  [ -d "$PCI/devices/$1" ] || return 0 # was taken out
  write_sys "$PCI/devices/$1/driver_override" "" || true
  current=$(get_driver "$1")
  if [ "$current" != "vfio-pci" ]; then # already has its own, i.e. since a reboot
    return 0
  fi
  write_sys "$PCI/devices/$1/driver/unbind" "$1" || return 1
  [ "$2" != "-" ] || return 0
  write_sys "$PCI/drivers_probe" "$1" || true
  wait_for_driver "$1" "$2"
}

# only "yes" is accepted, so that enter or a stray y isn't enough
confirm() {
  local answer=""
  printf 'Type "yes" to continue: '
  read -r answer || true
  if [ "$answer" != "yes" ]; then
    echo "Nothing was changed"
    exit 1
  fi
}

undo() {
  local config="" before="" pci mac driver ip numa user failed=""
  if [ ! -f "$CARDS_FILE" ] && [ ! -f "$HUGEPAGES_FILE" ] && [ ! -f "$CONFIG_FILE" ]; then
    die "nothing to undo"
  fi
  user=$(get_dpdk_user)
  [ -z "$user" ] || die "DPDK is in use by $user. Close it first. Nothing was changed"
  echo "This will undo:"
  if [ -f "$CARDS_FILE" ]; then
    while read -r pci mac driver ip numa; do
      echo "  - network card $pci: give it back to Linux (driver: $driver)"
    done <"$CARDS_FILE"
  fi
  if [ -f "$HUGEPAGES_FILE" ]; then
    before=$(cat "$HUGEPAGES_FILE")
    echo "  - memory: back to $before hugepages, now and after a reboot"
  fi
  if [ -f "$CONFIG_FILE" ]; then
    config=$(cat "$CONFIG_FILE")
    echo "  - $config: remove the part that was added. Anything else in it is kept"
  fi
  confirm
  user=$(get_dpdk_user) # again, the user may have taken a while
  [ -z "$user" ] || die "DPDK is in use by $user. Close it first. Nothing was changed"

  if [ -f "$CARDS_FILE" ]; then
    while read -r pci mac driver ip numa; do
      if [ "$numa" != "-" ]; then
        write_sys "$PCI/devices/$pci/numa_node" "$numa" || true # a reboot does the same
      fi
      if restore_driver "$pci" "$driver"; then
        echo "Network card $pci is back"
      else
        echo "Couldn't give $pci back to $driver, it will be back after a reboot"
        failed=1
      fi
    done <"$CARDS_FILE"
    rm -f "$CARDS_FILE"
  fi
  if [ -n "$before" ]; then
    rm -f "$SYSCTL_FILE"
    # DPDK leaves files behind which keep the memory, and only cleans them up when it is started again
    if ! grep -qs "/dev/hugepages/rtemap_" "$ROOT"/proc/[0-9]*/maps; then
      rm -f "$ROOT"/dev/hugepages/rtemap_*
    fi
    write_sys "$NR_HUGEPAGES" "$before" || failed=1
    rm -f "$HUGEPAGES_FILE"
    echo "Memory was released"
  fi
  if [ -n "$config" ]; then
    if [ -f "$ROOT$config" ]; then
      strip_config "$ROOT$config" | replace_file "$ROOT$config"
      if [ -z "$(tr -d '[:space:]' <"$ROOT$config")" ]; then # there was nothing else in it
        rm -f "$ROOT$config"
      fi
      echo "Restored $config"
    fi
    rm -f "$CONFIG_FILE"
  fi
  [ -z "$failed" ] || exit 1
  echo "Done. Network settings of the card, like its address, may have to be set again."
}

card="" ip="" memory=1024 user="" action=configure
while [ $# -gt 0 ]; do
  case "$1" in
  --list) action=list ;;
  --undo) action=undo ;;
  --user) user=1 ;;
  --card | --ip | --memory)
    [ $# -ge 2 ] || die "$1 needs a value"
    case "$1" in
    --card) card=$2 ;;
    --ip) ip=$2 ;;
    --memory) memory=$2 ;;
    esac
    shift
    ;;
  -h | --help)
    usage
    exit 0
    ;;
  *)
    usage
    exit 1
    ;;
  esac
  shift
done

[ "$(uname)" = "Linux" ] || die "DPDK is only available on Linux"
if [ "$action" = "list" ]; then
  list_cards
  exit 0
fi
[ "$(id -u)" -eq 0 ] || [ -n "$ROOT" ] || die "this has to run as root, use sudo"
if [ "$action" = "undo" ]; then
  undo
  exit 0
fi

# ---------------------------------------------------------------- checks. Nothing is changed until all of them passed
if [ -z "$card" ] || [ -z "$ip" ]; then
  usage
  exit 1
fi
for pci in $(get_cards); do # allow interface names
  if get_interfaces "$pci" | grep -qxF -- "$card"; then
    card=$pci
  fi
done
get_cards | grep -qxF -- "$card" || die "no network card called $card, see --list"
echo "$ip" | grep -Eq '^([0-9]{1,3}\.){3}[0-9]{1,3}/([0-9]|[12][0-9]|3[0-2])$' ||
  die "--ip must be an address and a mask, like 192.168.40.1/24"
echo "$memory" | grep -Eq '^[1-9][0-9]{0,6}$' || die "--memory must be a number of MB"

driver=$(get_driver "$card")
if ! has_iommu; then
  die "the IOMMU is off, and DPDK needs it. This script doesn't change how your computer boots, so turn it on yourself:
  1. In the BIOS: enable VT-d (Intel) or AMD-Vi / IOMMU (AMD)
  2. On Intel, add intel_iommu=on iommu=pt to GRUB_CMDLINE_LINUX_DEFAULT in /etc/default/grub, and run: sudo update-grub
  3. Reboot, and run this again
Nothing was changed"
fi
blocker=$(get_blocker "$card")
[ -z "$blocker" ] || die "not using $card, as it $blocker. Nothing was changed"
mac=$(get_mac "$card")
[ -n "$mac" ] || die "can't find the MAC address of $card. Is it used by another program, or DPDK?"

original=${driver:--}
if [ -f "$CARDS_FILE" ] && grep -q "^$card " "$CARDS_FILE"; then # run again, i.e. after a reboot
  original=$(awk -v pci="$card" '$1 == pci { print $3 }' "$CARDS_FILE")
fi

# UHD 4.6 (fixed later) can't open a card that doesn't know which numa node it is on, as in most desktops: UHD uses the node
# as an index. It is 0 if there is only one
numa=-
if [ "$(cat "$PCI/devices/$card/numa_node" 2>/dev/null)" = "-1" ]; then
  numa=-1
elif [ -f "$CARDS_FILE" ]; then
  numa=$(awk -v pci="$card" '$1 == pci { print $5 }' "$CARDS_FILE")
  numa=${numa:--}
fi

page_kb=$(awk '$1 == "Hugepagesize:" { print $2 }' "$ROOT/proc/meminfo")
[ -n "$page_kb" ] || die "this kernel doesn't support hugepages"
pages_before=$(cat "$NR_HUGEPAGES")
pages=$(((memory * 1024 + page_kb - 1) / page_kb))
if [ "$pages" -lt "$pages_before" ]; then # someone else may need them
  pages=$pages_before
fi
free_kb=$(awk '$1 == "MemAvailable:" { print $2 }' "$ROOT/proc/meminfo")
if [ $(((pages - pages_before) * page_kb)) -gt $((free_kb / 2)) ]; then
  die "$memory MB is more than half of the memory which is currently free. Nothing was changed"
fi

# uhd prefers ~/.config, and ignores the old ~/.uhd if both exist
config_user=root
if [ -n "$user" ]; then
  config_user=${SUDO_USER:-}
  [ -n "$config_user" ] || die "--user only works when using sudo"
fi
home=$(getent passwd "$config_user" | cut -d: -f6)
[ -n "$home" ] || die "$config_user has no home directory"
config=$home/.config/uhd.conf
if [ ! -f "$ROOT$config" ] && [ -f "$ROOT$home/.uhd/uhd.conf" ]; then
  config=$home/.uhd/uhd.conf
fi
if [ -f "$CONFIG_FILE" ] && [ "$(cat "$CONFIG_FILE")" != "$config" ]; then
  die "$(cat "$CONFIG_FILE") was already set up. Use --undo first in order to change $config instead"
fi
if strip_config "$ROOT$config" | grep -Eiq '^[[:space:]]*\[[[:space:]]*(use_dpdk|dpdk_mac)'; then
  die "$config already has settings for DPDK which weren't written by this script. Remove them first. Nothing was changed"
fi

# ---------------------------------------------------------------- tell the user
echo "This will change:"
echo "  - memory: reserve $((pages * page_kb / 1024)) MB for DPDK, now and after every reboot. Other programs can't use it"
if [ "$driver" = "vfio-pci" ]; then
  echo "  - network card $card ($mac): nothing, it already belongs to DPDK"
elif keeps_driver "$driver"; then
  echo "  - network card $card ($mac): nothing, DPDK shares cards by Mellanox with Linux"
else
  echo "  - network card $card ($(get_interfaces "$card" | tr '\n' ' ')$mac): driver from ${driver:-none} to vfio-pci."
  echo "    It is no longer a network connection of Linux, until --undo or the next reboot"
fi
if [ "$numa" = "-1" ]; then
  echo "    Its NUMA node, which this computer doesn't tell, is set to 0. UHD 4.6 can't use it otherwise"
fi
echo "  - $config: add this card, using $ip"
if [ -f "$ROOT$config" ] && [ ! -f "$ROOT$config.before-dpdk" ]; then
  echo "    The current one is copied to $config.before-dpdk first"
fi
group=$(readlink "$PCI/devices/$card/iommu_group" || true)
if [ -n "$group" ]; then
  for other in "$PCI/devices/$card/iommu_group/devices"/*; do
    other=$(basename "$other")
    if [ -e "$PCI/devices/$other" ] && [ "$other" != "$card" ] && [ -n "$(get_driver "$other")" ] &&
      [ "$(get_driver "$other")" != "vfio-pci" ] && [ "$(get_driver "$other")" != "pcieport" ]; then
      echo "  ! $other ($(get_driver "$other")) is in the same IOMMU group. DPDK won't work unless it uses vfio-pci as well"
    fi
  done
fi
echo "Undo it using: sudo $0 --undo"
confirm

# ---------------------------------------------------------------- do it
# the user may have taken a while, or lost their other connection
blocker=$(get_blocker "$card")
[ -z "$blocker" ] || die "not using $card, as it $blocker. Nothing was changed"

mkdir -p "$STATE_DIR"
if ! keeps_driver "$driver" && [ "$driver" != "vfio-pci" ]; then
  if [ -z "$ROOT" ]; then
    modprobe vfio-pci || die "couldn't load the vfio-pci driver. Nothing was changed"
  fi
  for interface in $(get_interfaces "$card"); do
    [ -n "$ROOT" ] || ip link set dev "$interface" down || true
  done
  ok=1
  write_sys "$PCI/devices/$card/driver_override" "vfio-pci" || ok=""
  if [ -n "$ok" ] && [ -n "$driver" ]; then
    write_sys "$PCI/devices/$card/driver/unbind" "$card" || ok=""
  fi
  if [ -n "$ok" ]; then
    write_sys "$PCI/drivers_probe" "$card" || true
    wait_for_driver "$card" vfio-pci || ok=""
  fi
  if [ -z "$ok" ]; then
    write_sys "$PCI/devices/$card/driver_override" "" || true
    write_sys "$PCI/drivers_probe" "$card" || true
    if [ -z "$driver" ] || wait_for_driver "$card" "$driver"; then
      die "couldn't switch $card to vfio-pci, it has its old driver again. Nothing else was changed"
    fi
    die "couldn't switch $card to vfio-pci, nor give it back to $driver. Reboot to get it back"
  fi
  echo "Network card $card now belongs to DPDK"
fi
if [ "$numa" = "-1" ]; then
  write_sys "$PCI/devices/$card/numa_node" 0 || echo "Couldn't set the NUMA node of $card, UHD 4.6 won't be able to use it"
fi
# in the order in which they were added, so that cards keep their cores
if [ -f "$CARDS_FILE" ] && grep -q "^$card " "$CARDS_FILE"; then
  awk -v pci="$card" -v line="$card $mac $original $ip $numa" '$1 == pci { print line; next } { print }' "$CARDS_FILE" |
    replace_file "$CARDS_FILE"
else
  echo "$card $mac $original $ip $numa" >>"$CARDS_FILE"
fi

[ -f "$HUGEPAGES_FILE" ] || echo "$pages_before" >"$HUGEPAGES_FILE"
mkdir -p "$(dirname "$SYSCTL_FILE")"
printf '# written by configure_dpdk.sh of mantis, removed by its --undo\nvm.nr_hugepages = %s\n' "$pages" >"$SYSCTL_FILE"
write_sys "$NR_HUGEPAGES" "$pages" || true
actual=$(cat "$NR_HUGEPAGES")
if [ "$actual" -lt "$pages" ]; then
  echo "Only got $((actual * page_kb / 1024)) MB, as the memory is fragmented. All of it will be there after a reboot"
else
  echo "Reserved $((actual * page_kb / 1024)) MB"
fi

echo "$config" >"$CONFIG_FILE"
if [ ! -d "$(dirname "$ROOT$config")" ]; then
  mkdir -p "$(dirname "$ROOT$config")"
  [ -n "$ROOT" ] || chown "$config_user:" "$(dirname "$ROOT$config")"
fi
if [ -f "$ROOT$config" ] && [ ! -f "$ROOT$config.before-dpdk" ]; then
  cp -p "$ROOT$config" "$ROOT$config.before-dpdk"
fi
new_file=""
[ -f "$ROOT$config" ] || new_file=1
{
  strip_config "$ROOT$config"
  make_config
} | replace_file "$ROOT$config"
[ -z "$new_file" ] || [ -n "$ROOT" ] || chown "$config_user:" "$ROOT$config"
echo "Wrote $config"

echo
echo "Done. Set USE_DPDK to true in the config of mantis, and give the address of the radio (addr=...)."
if [ -z "$user" ]; then
  echo "Run mantis as root, as that is whose uhd.conf was written. To keep using your own mantis config:"
  # shellcheck disable=SC2016 # for the user's shell to expand
  echo '  sudo MANTIS_CONFIG_FILE="$HOME/.config/mantis/mantis-config.json" mantis-tui'
fi
echo "After a reboot the card belongs to Linux again, run this again to use it."
