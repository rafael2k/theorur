#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
set -eu
unset DISPLAY WAYLAND_DISPLAY
export LC_ALL=C
tmp=$(mktemp -d)
trap 'rm -r "$tmp"' EXIT

expect_status() {
    expected=$1
    shift
    result=0
    ./theorur-cli "$@" >"$tmp/stdout" 2>"$tmp/stderr" || result=$?
    if test "$result" -ne "$expected"; then
        cat "$tmp/stderr" >&2
        echo "Expected exit $expected, got $result for $*" >&2
        exit 1
    fi
}

expect_status 0 --help
grep -q -- '--list-devices' "$tmp/stdout"
expect_status 0 --version
expect_status 2 --duration 0 --record "$tmp/out"
expect_status 2 --format invalid --record "$tmp/out"
expect_status 2 --local --server localhost
expect_status 2 --audio-device default --input test --record "$tmp/out"
expect_status 1 --config "$tmp/missing.cfg"
expect_status 1 --record "$tmp/out" --format av1 --sample-rate 44100
grep -q 'Opus' "$tmp/stderr"
test ! -e "$tmp/out"

# Saved GUI profiles may have preview and broadcasting enabled.
expect_status 0 "$G_TEST_SRCDIR/trial-config.cfg" --local --duration 1 \
    --record "$tmp/out with spaces.ogv" --raw "$tmp/raw" \
    --channels 2 --audio-bitrate 32 --sample-rate 24000
test "$(head -c 4 "$tmp/out with spaces.ogv")" = OggS
test -s "$tmp/raw"
test ! -s "$tmp/stdout"
expect_status 1 --record "$tmp/out with spaces.ogv" --duration 1
test "$(head -c 4 "$tmp/out with spaces.ogv")" = OggS

# Check that a service manager can stop a foreground recording cleanly.
./theorur-cli -i test -f webm -o "$tmp/live.webm" --duration 20 2>"$tmp/log" &
pid=$!
for i in 1 2 3 4 5 6 7 8 9 10; do
    if grep -q 'Running locally' "$tmp/log"; then break; fi
    sleep 1
done
kill -TERM "$pid"
wait "$pid"
grep -q 'Stopped' "$tmp/log"
test -s "$tmp/live.webm"
