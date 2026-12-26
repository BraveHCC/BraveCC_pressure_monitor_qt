#!/bin/sh
set -eu
cd "$(dirname "$0")"
qmake PressureProtocolControlTest.pro
make -j2
./pressure_protocol_control_test
