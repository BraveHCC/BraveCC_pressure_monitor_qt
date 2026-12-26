#!/bin/bash
cd /home/pi/code_cc/test_project/QT_codex2
export XDG_RUNTIME_DIR=/run/user/1000
export WAYLAND_DISPLAY=wayland-0
export QT_QPA_PLATFORM=wayland
exec ./PressureMonitor
