#!/bin/sh
set -eu
cd "$(dirname "$0")"
workdir="$(mktemp -d /tmp/pressure_serial_control_test-XXXXXX)"
socat_log="$workdir/socat.log"
socat -d -d \
  pty,raw,echo=0,link="$workdir/ui" \
  pty,raw,echo=0,link="$workdir/stm32" \
  >"$socat_log" 2>&1 &
socat_pid=$!
cleanup() {
  kill "$socat_pid" 2>/dev/null || true
  wait "$socat_pid" 2>/dev/null || true
  rm -rf "$workdir"
}
trap cleanup EXIT INT TERM

attempt=0
while [ ! -e "$workdir/ui" ] || [ ! -e "$workdir/stm32" ]; do
  attempt=$((attempt + 1))
  if [ "$attempt" -gt 50 ]; then
    cat "$socat_log" >&2
    echo "PTY creation timeout" >&2
    exit 1
  fi
  sleep 0.1
done

qmake SerialControlIntegrationTest.pro
make -j2
./serial_control_integration_test "$workdir/ui" "$workdir/stm32"
