#!/bin/bash
# end to end tests of the mantis binary, using virtual sdrs
set -eu

# macOS has no timeout
command -v timeout >/dev/null || timeout() {
  perl -e 'alarm shift; exec @ARGV' "$@"
}

BIN=$1
DIR=$(mktemp -d)
trap 'kill $(jobs -p) 2>/dev/null || true; rm -rf "$DIR"' EXIT

fail() {
  echo "FAILED: $1"
  exit 1
}

export MANTIS_CONFIG_FILE=$DIR/config.json
cat >"$MANTIS_CONFIG_FILE" <<JSON
{"ALLOW_VIRTUAL": true, "FORCE_VIRTUAL": true, "SOCKET_TYPE": 1, "DEFAULT_VIRTUAL_HOST": "127.0.0.1",
 "BASE_FILENAME": "$DIR/base"}
JSON

"$BIN" --version >/dev/null || fail "version"
"$BIN" --help >/dev/null || fail "help"
! "$BIN" >/dev/null || fail "no mode should fail"
! "$BIN" --nope 2>/dev/null || fail "bad option should fail"
! "$BIN" -t -r -F x 2>/dev/null || fail "two modes should fail"
! "$BIN" -t 2>/dev/null || fail "missing filename should fail"
! "$BIN" -f -a "type" 2>/dev/null || fail "bad args should fail"

# file to file. size isn't a multiple of the internal buffer, the tail must be sent as is
head -c 200008 /dev/urandom >"$DIR/in"
"$BIN" -t -F "$DIR/in" -a "filename=$DIR/out" -n 2
cat "$DIR/in" "$DIR/in" | cmp - "$DIR/out" || fail "tx from file"

touch "$DIR/empty"
! timeout 10 "$BIN" -t -R -F "$DIR/empty" -a "filename=$DIR/out" 2>/dev/null || fail "empty file should fail"

"$BIN" -r -F "$DIR/rx" -a "filename=$DIR/in" -N 25001
cmp "$DIR/in" "$DIR/rx" || fail "rx to file"

# over tcp, between 2 processes. tx is started first and has to wait for rx
PORT=$((20000 + $$ % 10000))
"$BIN" -t -F "$DIR/in" -a "host=127.0.0.1;port=$PORT;rx_channel_count=0" &
TX=$!
sleep 0.5
timeout 30 "$BIN" -r -F "$DIR/rx_tcp" -a "host=127.0.0.1;port=$PORT;tx_channel_count=0" -N 25001
wait $TX || fail "tcp tx"
cmp "$DIR/in" "$DIR/rx_tcp" || fail "tcp data"

# ctrl-c exits cleanly
"$BIN" -w -a "filename=$DIR/cw" &
CW=$!
sleep 0.3
kill -INT $CW 2>/dev/null
kill -TERM $CW 2>/dev/null
wait $CW || fail "cw exit code"
[ $(($(wc -c <"$DIR/cw") % 8)) -eq 0 ] || fail "cw size"

echo "PASSED"
