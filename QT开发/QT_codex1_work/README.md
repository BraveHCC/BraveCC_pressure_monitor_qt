# PressureMonitor - Qt5 Raspberry Pi Pressure Instrument

This project is the active development copy of the pressure-monitor UI for a 1024 x 600 Raspberry Pi display.

## Data path

```text
Pressure sensor -> transmitter / STM32 -> USB-to-TTL -> Raspberry Pi -> Qt5 UI and recorders
```

## Project structure

```text
PressureMonitor.pro
main.cpp
MainWindow.h / MainWindow.cpp
SerialManager.h / SerialManager.cpp
PressureProtocol.h / PressureProtocol.cpp
PressureBarWidget.h / PressureBarWidget.cpp
PressureTrendWidget.h / PressureTrendWidget.cpp
input_simulate.h / input_simulate.cpp
recording/
ui/
```

`input_simulate.*` is enabled only by the `pressure_simulator` qmake configuration. Remove that configuration for a production build without the simulator.

## Serial settings

```text
Baud rate: 115200 by default
Data bits: 8
Parity: None
Stop bits: 1
Flow control: None
Frame terminator: CRLF (\r\n)
```

## Strict STM32 receive protocol

```text
@P,<pressure>,kPa,<sequence>,<status>*<CRC16>\r\n
```

Example:

```text
@P,123.4567,kPa,000123,00*3B85\r\n
```

Field rules:

- `@P,` is the fixed frame header.
- Pressure is sent in kPa with exactly four decimal places.
- Sequence is six decimal digits (`000000` to `999999`) and increments every frame.
- Status is a two-digit hexadecimal bit field.
- CRC is four uppercase hexadecimal digits.
- CRC input is the ASCII payload between `@` and `*`, excluding both delimiters.
- CRC algorithm is CRC-16/CCITT-FALSE: polynomial `0x1021`, initial value `0xFFFF`, no reflection, XOR-out `0x0000`.

Status bits:

```text
0x00  Normal
0x01  Sensor communication fault
0x02  ADC acquisition fault
0x04  Above rated full scale (pressure is still usable)
0x08  Data invalid
0x10  STM32 internal fault
```

The receiver rejects malformed frames, CRC failures and duplicate sequence numbers. It reports likely missing frames from sequence gaps. A large backward sequence jump is treated as an STM32 restart and causes sequence resynchronization.

## Build on Raspberry Pi

```bash
cd /home/pi/code_cc/test_project/QT_codex1
qmake PressureMonitor.pro
make -j4
```

## Run on the Raspberry Pi display

```bash
./start_pressure_monitor.sh
```

Stop:

```bash
./stop_pressure_monitor.sh
```
