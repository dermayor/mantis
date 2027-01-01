#!/bin/bash
# end to end tests of executables which use the uhd driver, on a fake usrp which is preloaded into them. Linux only
# usage: test_uhd_binaries.sh <mantis> <fake usrp library> [multi_channel_check pipe_scheduled]
set -eu

BIN=$1
export LD_PRELOAD=$2
CHECK=${3:-}
PIPE=${4:-}
DIR=$(mktemp -d)
trap 'kill $(jobs -p) 2>/dev/null || true; rm -rf "$DIR"' EXIT

fail() {
  echo "FAILED: $1"
  exit 1
}

export MANTIS_CONFIG_FILE=$DIR/config.json
echo '{"ALLOW_VIRTUAL": false}' >"$MANTIS_CONFIG_FILE"

# one check for each kind of device, at the same time as they take a while
if [ -n "$CHECK" ]; then
  MANTIS_FAKE_USRP=b200 "$CHECK" --tx >"$DIR/b200.log" 2>&1 &
  b200=$!
  MANTIS_FAKE_USRP=x300 "$CHECK" --tx >"$DIR/x300.log" 2>&1 &
  x300=$!
fi

"$BIN" -f | grep -q "No Devices" || fail "found a device even though there is none"
export MANTIS_FAKE_USRP=b200
"$BIN" -f | grep -q FAKE01 || fail "find"

"$BIN" -r -F "$DIR/rx" -c 1 --rate 1e6 -N 500000 || fail "rx"
LD_PRELOAD='' python3 - "$DIR/rx" <<'PY' || fail "rx has gaps, or is of the wrong channel"
import array, sys
data = array.array("f", open(sys.argv[1], "rb").read())
times, channels = data[::2], data[1::2]
assert len(times) == 500000
assert all((b - a) % 65536 == 1 for a, b in zip(times, times[1:]))
assert set(channels) == {1}
PY

"$BIN" -t -F "$DIR/rx" -c 1 --rate 5e6 || fail "tx"

if [ -n "$PIPE" ]; then # without args, it would look for a virtual sdr
  "$PIPE" "" || fail "pipe_scheduled"
fi

if [ -n "$CHECK" ]; then
  wait $b200 || { cat "$DIR/b200.log"; fail "multi_channel_check on a b200"; }
  wait $x300 || { cat "$DIR/x300.log"; fail "multi_channel_check on an x300"; }
fi
echo "PASSED"
