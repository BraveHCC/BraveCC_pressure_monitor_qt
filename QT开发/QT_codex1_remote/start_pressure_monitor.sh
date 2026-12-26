#!/bin/bash
cd /home/pi/code_cc/test_project/QT_codex1
pkill -x PressureMonitor 2>/dev/null || true
sleep 0.5
setsid env XDG_RUNTIME_DIR=/run/user/1000 WAYLAND_DISPLAY=wayland-0 QT_QPA_PLATFORM=wayland ./PressureMonitor >/tmp/PressureMonitor_codex1.log 2>&1 < /dev/null &
echo PressureMonitor started. Log: /tmp/PressureMonitor_codex1.log
