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
PressureGaugeWidget.h / PressureGaugeWidget.cpp
PressureTrendWidget.h / PressureTrendWidget.cpp
input_simulate.h / input_simulate.cpp
recording/
export/
ui/
tests/
```

`input_simulate.*` is enabled only by the `pressure_simulator` qmake configuration. Remove that configuration for a production build without the simulator.

## Current 1024 x 600 UI layout

The application has four pages selected by the vertical menu on the right:

1. **Display**: thin horizontal `0...100% FS` pressure bar, borderless large numeric pressure display, upper-right unit selector, start-time measurement-range selection, measurement start/stop button, one-button zero toggle, alarm and status information.
2. **Trend**: full-page real-time pressure curve, fixed time-window selector, current unit and clear-chart action.
3. **Record**: ten manual record slots, history replay, manual USB export and automatic seven-day archive export.
4. **Debug**: serial port selection, refresh, baud rate, open/close serial and optional simulator control.

The measurement range defaults to `0...600 kPa`. Pressing **Start Measurement** opens a touch-friendly modal selector; the lower limit can be selected from `-100...0 kPa` and the upper limit from `0.01...5000 kPa`. The selected range is locked while measurement is active.

- Positive pressure percentage is calculated against the selected positive upper limit. If a negative lower limit is selected, negative pressure percentage is calculated against that direction's FS (for example, `-50 kPa` is `50% FS` in a `-100 kPa` negative range).
- Tick marks are drawn every `10%`, with percentage labels every `20%`.
- The actual bar track is approximately half the previous thickness. The unit selector is placed at the upper right on the same `54 px`-high row, and the bar contracts to leave room for it.
- The visual bar saturates at `100%`; overrange changes to orange/red, while the numeric readout and alarm state continue to show actual severity. At or above `200% FS`, the existing critical deep-red flashing indication is used.
- The numeric readout is right aligned close to the fixed page-navigation column and automatically selects the largest font that fits the available area.
- Available display units are `Pa`, `kPa`, `MPa`, `bar`, `psi`, `mmH₂O`, `mmHg`, `Torr`, and `inHg`. All displayed values are converted from the canonical kPa value and retain two decimal places.

The display uses the modern industrial instrument font scheme:

- Numeric pressure readout: `Piboto Condensed Bold`;
- Units, percentages, axes and technical data: `Piboto` / `Piboto Condensed`;
- Chinese user-interface text: `文泉驿正黑`.

The single zero button changes between **零点清零** and **取消清零**. Zeroing is available only while measurement is running and valid pressure data has been received. Stopping measurement cancels the zero offset automatically.
## Serial settings

```text
Baud rate: 115200 by default
Data bits: 8
Parity: None
Stop bits: 1
Flow control: None
Frame terminator: CRLF (\r\n)
```


### Product automatic CP2102N connection

The production default is automatic USB serial discovery. At application startup the serial manager scans once immediately and then every 1 second for the single target adapter:

```text
USB vendor ID:  0x10C4 (Silicon Labs)
USB product ID: 0xEA60 (CP210x / CP2102N)
Serial mode:    115200 bps, 8 data bits, no parity, 1 stop bit, no flow control
```

- The device is identified by VID/PID rather than a fixed `/dev/ttyUSB0` name, so the current `/dev/ttyUSB1` assignment may later change without affecting automatic connection. If multiple matching bridges are present, the commissioned CP2102N serial number `0e7fbcad81ceed11bcd9e437cda106c3` is preferred; otherwise automatic selection is refused.
- Exactly one matching CP2102N is opened automatically. No `START` command is sent merely because the port opened.
- The display shows **设备已连接**, and the operator must press **开始测量**. Measurement and automatic history recording begin only after the matching STM32 `START ACK` is received.
- If the adapter is unplugged, pending commands are cancelled and local measurement plus automatic recording stop immediately. Scanning continues every second.
- Re-inserting the adapter reconnects the serial port automatically, but measurement is deliberately not resumed; the operator must press **开始测量** again.
- After a confirmed/local stop, the numeric readout and pressure bar immediately return to zero. The trend history is retained, and late queued pressure frames are ignored until the next confirmed `START`.
- If more than one matching CP2102N is detected, automatic selection is refused to avoid connecting the wrong instrument. The Debug page can switch to manual maintenance mode.
- Manual port and baud-rate controls remain available only for commissioning and maintenance. The recommended product mode is **自动识别并连接 USB 串口**.
- Automated UI tests set `PRESSURE_MONITOR_DISABLE_AUTO_SERIAL=1` so tests cannot occupy a real instrument port.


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
cd /home/pi/code_cc/test_project/QT_codex2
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

## USB flash-drive export

The Record page can export a stopped manual slot in either of these modes:

- Standard: complete CSV + original SQLite copy + `manifest.json` + `README.txt`
- CSV only: complete CSV + `manifest.json` + `README.txt`

The application never formats the flash drive and only writes below:

```text
PressureMonitorExport/
└── yyyyMMdd/
    └── slot_XX_yyyyMMdd_HHmmss/
        ├── pressure_data.csv
        ├── pressure_record.sqlite
        ├── manifest.json
        └── README.txt
```

Exports use a hidden temporary directory and `.part` files. The final directory appears only after row-count and SHA-256 verification succeeds. CSV is UTF-8 with BOM and CRLF line endings. After export, use the **安全移除U盘** button before unplugging the drive.

The initial implementation detects already-mounted USB volumes through `QStorageInfo`. On Raspberry Pi OS Desktop, ordinary USB flash drives are normally mounted under `/media/pi/`.

## Export integration test

`tests/run_export_integration_test.sh` creates a temporary 64 MiB RAM-backed mount, verifies USB-volume detection, exports an existing stopped slot, checks all CSV rows, checks the copied SQLite database and validates SHA-256 values. It automatically unmounts the temporary volume on exit.


## Automatic history export

The record page now provides an **Export automatic records** entry for the rolling seven-day archive.

- Records are discovered from hourly files named `auto_yyyyMMdd_HH.sqlite`.
- The selector is a two-level date/hour tree with parent-day selection, partial selection, multi-day selection, clear selection, and select-all-history actions.
- Export supports `CSV + SQLite` and CSV-only modes.
- Output is written under `PressureMonitorExport/Automatic/export_yyyyMMdd_HHmmss/yyyyMMdd/HH/`.
- Every selected hour is exported from a consistent SQLite snapshot. This also protects the currently active hour while recording continues.
- Selected source files are protected from the seven-day cleanup task until the export completes.
- Batch output stays in a hidden `.exporting` directory and becomes visible only after all selected hours pass row-count and SHA-256 validation.

Automatic export integration test:

```bash
cd /home/pi/code_cc/test_project/QT_codex2/tests
qmake -o Makefile.auto AutomaticExporterIntegrationTest.pro
make -f Makefile.auto -j4
./automatic_exporter_integration_test
```

## STM32 bidirectional measurement control

The production serial link is opened in read/write mode. The display page's measurement button now controls the STM32 and automatic recorder as one confirmed transaction:

```text
Raspberry Pi -> STM32: @C,START,000001*CRC16\r\n
STM32 -> Raspberry Pi: @A,START,OK,000001,00*CRC16\r\n
STM32 -> Raspberry Pi: @P,123.4567,kPa,000001,00*CRC16\r\n
Raspberry Pi -> STM32: @C,STOP,000002*CRC16\r\n
STM32 -> Raspberry Pi: @A,STOP,OK,000002,00*CRC16\r\n
```

CRC is CRC-16/CCITT-FALSE over the ASCII payload between `@` and `*`. The UI starts or stops automatic recording only after a matching ACK with the same command and six-digit command sequence is received. A command waits 1 second and is retried up to three total attempts using the same sequence. Late, duplicate, mismatched, malformed, and bad-CRC ACK frames are ignored with a status message.

For simulator builds, the same measurement button retains a local-only path while simulation is active, so removing `CONFIG += pressure_simulator` for a production build also removes this debug exception.

### Full-duplex serial control integration test

When STM32 hardware is not connected, the Raspberry Pi can verify real QSerialPort byte transmission over a paired PTY created by `socat`:

```bash
cd /home/pi/code_cc/test_project/QT_codex2/tests
./run_serial_control_integration_test.sh
```

The test performs `START -> matching ACK -> STOP -> matching ACK`, validates the command and ACK CRC values, and exits non-zero on malformed frames, sequence mismatches, serial errors, or timeout.

