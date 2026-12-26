# BraveCC_pressure_monitor_qt

牛牛速通 · 数字压力表上位机 —— 基于**树莓派 + Qt5** 的 1024×600 触摸屏仪器端软件。

上位机通过 CP2102N（USB→TTL）与 STM32 双向通信：向下发 `START/STOP` 控制命令，向上收 4 位小数 kPa 压力帧；本机完成五页面触摸交互、0.5 s 统一刷新、七天自动回溯、十组手动记录、历史回放、U 盘离线导出，并通过局域网 HTTP + 二维码让手机浏览器直接查看实时压力。

![显示页面](QT%E5%BC%80%E5%8F%91/QT_codex2_work/%E6%95%B0%E5%AD%97%E5%8E%8B%E5%8A%9B%E8%A1%A8%E4%B8%8A%E4%BD%8D%E6%9C%BA%E5%B7%A5%E7%A8%8B%E6%8A%80%E6%9C%AF%E4%BB%8B%E7%BB%8D_assets/display-page-annotated.png)

> 完整图文工程说明（含 12 张界面截图、协议细节、故障排查）：[`牛牛速通_数字压力表上位机工程技术介绍_v0.3.html`](牛牛速通_数字压力表上位机工程技术介绍_v0.3.html)（单文件，截图已内嵌，离线可看）

---

## 一、这套软件解决什么问题

| 角色 | 负责什么 |
| --- | --- |
| 压力传感器 / 变送器 + STM32 | 采样、滤波、标定、状态判断，输出带序号与 CRC 的 kPa 压力帧 |
| CP2102N USB-UART | TTL 串口 ↔ 树莓派 USB 串口（3.3 V 电平） |
| **本仓库（树莓派 + Qt5）** | 人机界面、启动动画、串口收发与校验、启停事务、可视化、记录、回放、导出、局域网在线查看 |

一条数据的主链路：

```text
STM32 ──@P 压力帧──▶ 分行 → 格式/CRC/序号/状态校验 → 暂存最新值
                                                     │
                                    每 500 ms 统一提交一次
                                                     │
        ┌──────────────┬──────────────┬──────────────┴───────┐
     数显 + FS 压力条   趋势曲线      自动/手动记录器     局域网网页（手机）
                                                     │
STM32 ◀──@C START/STOP── 用户点击 → 等 @A ACK → 才切换本地状态
```

设计上刻意避免“每个字节到达就重绘”：`latestPressureKPa` 先暂存，由 0.5 s 定时器统一刷新，因此数显、曲线、记录与网页永远来自同一批有效样本，不会出现四者对不上的情况。

---

## 二、五个页面

| 页面 | 定位 | 主要内容 |
| --- | --- | --- |
| 显示 | 日常测量主操作台 | 大量程数显、0～100% FS 压力条、量程选择、17 种单位、查找设备、开始/停止、零点清零、状态与报警区 |
| 趋势 | 观察变化过程 | 固定时间窗口实时曲线、纵轴自动缩放、单位同步、仅清空曲线缓存 |
| 记录 | 回溯、试验记录与导出 | 七天自动回溯（按小时分文件）、十个手动槽位、元数据编辑、回放、U 盘导出 |
| 网络 | WiFi 与在线查看 | 扫描/连接 WiFi、无线 IP、Web 服务状态、访问 URL、手机扫码入口 |
| 调试 | 通信配置与问题定位 | 自动识别状态、手动串口与波特率、可编译剥离的模拟数据源 |

右侧页面栏在五页中位置完全固定，触摸任一按钮直接切换；网络与调试控件和日常测量分离，减少现场误操作。

<p align="center">
  <img src="QT%E5%BC%80%E5%8F%91/QT_codex2_work/%E6%95%B0%E5%AD%97%E5%8E%8B%E5%8A%9B%E8%A1%A8%E4%B8%8A%E4%BD%8D%E6%9C%BA%E5%B7%A5%E7%A8%8B%E6%8A%80%E6%9C%AF%E4%BB%8B%E7%BB%8D_assets/network-page-annotated.png" width="100%">
</p>

---

## 三、仓库结构

```text
├─ 牛牛速通_数字压力表上位机工程技术介绍_v0.3.html   ← 技术手册（24 章，12 张截图 base64 内嵌，单文件可分发）
├─ 数字压力表上位机工程技术介绍_assets_配图/          ← v0.2 时期的旧配图（备查，可删）
└─ QT开发/
   └─ QT_codex2_work/     ★ 唯一工程目录：完整源码 + 测试 + 资源 + 手册图源
      ├─ 根目录           ← main.cpp、MainWindow、SerialManager、PressureProtocol、
      │                      三个 Widget、BootSplashWidget、input_simulate、PressureMonitor.pro
      ├─ ui/              ← 五页面与全部弹窗控件（量程、单位、虚拟键盘、回放、导出、二维码）
      ├─ recording/       ← 记录器、SQLite 读写、自动回溯目录清单
      ├─ export/          ← U 盘检测、手动槽位导出、自动记录导出
      ├─ network/ web/    ← nmcli WiFi 管理、本地 HTTP 服务与 JSON API
      ├─ third_party/qrcodegen/   ← 离线二维码生成（Project Nayuki, MIT）
      ├─ tests/           ← 协议、串口控制、导出、网络、Web、UI 布局用例（24 个文件）
      ├─ resources/       ← .qrc 与开机动画 H/L/s.jpg（编译进程序）
      ├─ 数字压力表上位机工程技术介绍_assets/  ← 手册截图源（22 张，README 与手册脚本引用）
      ├─ test_artifacts/manual_v03/            ← 手册生成脚本与抓图源 capture_src/
      ├─ reference_stm32_manual.html           ← STM32 侧参考资料
      ├─ README.md                             ← 开发过程说明（英文，页面数/单位数以本 README 为准）
      └─ start / stop / run_pressure_monitor.sh ← 树莓派启停脚本
```

编译入口就是 `QT开发/QT_codex2_work/PressureMonitor.pro`，仓库内只有一个可编译工程。开发早期的迭代副本（`QT_test_work`、`QT_codex1_work`、`QT_codex1_remote`、`horizontal_preview`）、散落的界面截图与 `*.tar` 补丁包已于 2026-12-26 清理，仅保留最终版本。

---

## 四、软件架构（`QT_codex2_work`）

| 层次 | 文件 | 职责 |
| --- | --- | --- |
| 启动 | `main.cpp`、`BootSplashWidget.*` | 全屏启动页自绘动画（默认 3000 ms、16 ms 相位定时器），后台构造主窗口；动画结束**且**主界面首帧绘制完成才撤幕，另有 1500 ms 兜底，避免树莓派桌面闪现 |
| 界面 | `MainWindow.*`、`PressureGaugeWidget`、`PressureBarWidget`、`PressureTrendWidget` | 五页面容器、测状态机、统一 0.5 s 刷新、FS 压力条与过载配色、趋势绘制 |
| 交互 | `ui/`（RecordPage、NetworkPage、MeasurementRangeDialog、UnitComboBox、VirtualKeyboard、RecordReplayDialog、UsbExportDialog、DateHourSelector、AutomaticExportDialog、QrCodeWidget） | 触摸友好控件：量程弹窗、单位下拉、虚拟键盘（英文 + 简体拼音）、日期/小时树、二维码 |
| 通信 | `SerialManager.*`、`PressureProtocol.*` | 按 VID/PID 自动发现 CP2102N、1 s 周期扫描、热插拔、分行与缓冲保护；帧解析、CRC、序号跟踪、单位换算 |
| 记录 | `recording/`（AutomaticRecorder、ManualRecorder、RecordManager、RecordDatabase、AutomaticRecordCatalog） | 小时文件轮转与保留策略、十组手动槽位、SQLite 读写与元数据 |
| 导出 | `export/`（UsbStorageManager、RecordExporter、AutomaticRecordExporter） | U 盘检测与可写性校验、一致性快照、行数与 SHA-256 校验、原子重命名 |
| 网络 | `network/NetworkManager.*`、`web/MobileWebServer.*` | nmcli 扫描/连接 WiFi 并读回 wlan0 IPv4；QHttpServer 式本地 Web 与 JSON API |
| 第三方 | `third_party/qrcodegen/` | 离线二维码生成（Project Nayuki，MIT） |
| 调试 | `input_simulate.*` | 0/1 kPa 阶跃模拟源，仅在 `pressure_simulator` 配置下编译 |
| 测试 | `tests/` | 协议、串口控制、导出、自动导出、网络、Web、UI 布局与文档截图校验 |

---

## 五、关键参数（均可对照源码）

| 项目 | 值 | 位置 |
| --- | --- | --- |
| 目标屏幕 | 1024 × 600 全屏 | `MainWindow.cpp` `kScreenWidth/kScreenHeight` |
| 统一刷新周期 | 500 ms | `kUpdateIntervalMs` |
| 串口 | 115200 bps / 8 / N / 1 / 无流控，帧以 `\r\n` 结束 | `SerialManager` |
| 自动识别 | VID `0x10C4`、PID `0xEA60`；多设备时优先串号 `0e7fbcad81ceed11bcd9e437cda106c3`，否则拒绝自动连接 | `SerialManager` |
| 量程 | 默认 0～600 kPa，可选上限至 600 kPa；测量中锁定 | `kMinimumSelectablePressureKPa` / `kMaximumSelectablePressureKPa` |
| 单位 | 17 种：Pa、hPa、kPa、MPa、mbar、bar、psi、atm、kgf/cm²、mmH₂O、cmH₂O、inH₂O、mmHg、inHg、Torr、mTorr、μTorr | `PressureProtocol::Unit` |
| 过载指示 | ≥ 200% FS 进入深红闪烁（400 ms 周期） | `kOverloadBlinkRatio` / `kOverloadBlinkIntervalMs` |
| 命令事务 | 等 ACK 1000 ms，最多 3 次尝试，重试沿用同一命令序号 | `kCommandAckTimeoutMs` / `kCommandMaxAttempts` |
| 自动记录保留 | 168 h（7 天）滚动，配额 512 MiB | `AutomaticRecorder` `kRetentionHours` |
| 自动记录文件 | `auto_yyyyMMdd_HH.sqlite`（按小时） | `filePathForHour()` |
| 手动记录 | 固定 10 组槽位 | `ManualRecorder` `kSlotCount` |
| 回放降采样 | 超过 3000 点时降采样绘图，原始库不改写 | `RecordManager` / `RecordReplayDialog` |
| 局域网 Web | 端口 8080，`/api/latest` 500 ms 刷新，`/api/history` 每 1000 ms 更新且服务端最多保留 300 点 | `MobileWebServer` |

---

## 六、通信协议

```text
STM32 → 树莓派   @P,<压力>,kPa,<序号6位>,<状态2位HEX>*<CRC4位HEX>\r\n
                 例：@P,123.4567,kPa,000123,00*3B85

树莓派 → STM32   @C,START,<序号6位>*<CRC>\r\n
STM32 → 树莓派   @A,START,OK,<序号6位>,<状态2位HEX>*<CRC>\r\n
树莓派 → STM32   @C,STOP,<序号6位>*<CRC>\r\n
STM32 → 树莓派   @A,STOP,OK,<序号6位>,<状态2位HEX>*<CRC>\r\n
```

- 压力固定 4 位小数、单位固定 `kPa`；序号 6 位十进制递增；CRC 为 4 位大写十六进制。
- **CRC-16/CCITT-FALSE**：多项式 `0x1021`、初值 `0xFFFF`、输入/输出均不反射、结果异或 `0x0000`；计算范围是 `@` 与 `*` 之间（不含这两个分隔符）的 ASCII 字节，**不含 `\r\n`**。
- 接收端丢弃重复序号、按序号缺口估算丢帧、序号大幅回跳判为 STM32 重启并重新同步。
- 状态字：`0x00` 正常 / `0x01` 传感器通信故障 / `0x02` ADC 故障 / `0x04` 超满量程（数值仍可用）/ `0x08` 数据无效 / `0x10` 内部故障；未知位按故障处理。

**启停必须等 ACK**：只有收到命令名、序号、状态与 CRC 全部匹配的 `OK` 确认，才切换本地测量状态并联动自动记录；否则保持原状态并向操作员报错，避免“界面显示在测、STM32 其实没启动”的假状态。

---

## 七、记录与导出

```text
自动回溯（测量即写，按小时落盘，7 天滚动）
auto_yyyyMMdd_HH.sqlite

U 盘导出（不格式化、不在 U 盘建别的东西）
PressureMonitorExport/
├─ yyyyMMdd/slot_XX_yyyyMMdd_HHmmss/        ← 手动槽位
│   ├─ pressure_data.csv
│   ├─ pressure_record.sqlite
│   ├─ manifest.json
│   └─ README.txt
└─ Automatic/export_yyyyMMdd_HHmmss/        ← 自动记录按日期/小时
    └─ yyyyMMdd/HH/
```

- 导出先写入隐藏的 `.exporting` 临时目录与 `.part` 文件，逐文件核对行数并计算 SHA-256，全部通过后才原子重命名为正式目录。
- CSV 为 UTF-8 **带 BOM**、CRLF 换行，Excel 打开中文不乱码；SQLite 采用一致性快照，正在写入的小时文件也能安全导出。
- 导出期间被选中的小时文件受保护，不会被 7 天清理任务删掉；导出完成后点“安全卸载”再拔盘。

---

## 八、编译与运行（树莓派）

```bash
# 依赖：Qt5（core gui widgets serialport sql network）+ qmake + g++
sudo apt install qtbase5-dev qtbase5-dev-tools qt5-qmake qtdeclarative5-dev \
                 libqt5serialport5-dev libqt5sql5-sqlite network-manager

cd QT开发/QT_codex2_work
qmake PressureMonitor.pro
make -j4

./start_pressure_monitor.sh    # 后台启动，日志 /tmp/PressureMonitor_codex2.log
./stop_pressure_monitor.sh
```

- `start_pressure_monitor.sh` 里写死的是原开发机路径 `/home/pi/code_cc/test_project/QT_codex2`，**换机后需改成你的实际路径**；脚本用 `QT_QPA_PLATFORM=wayland` 启动，X11 环境请改为 `xcb`。
- **生产构建请删掉 `PressureMonitor.pro` 里的 `CONFIG += pressure_simulator`**，模拟数据源会随之完全不编译。
- 自动化测试可设 `PRESSURE_MONITOR_DISABLE_AUTO_SERIAL=1`，避免测试抢占真实仪器串口。
- 界面字体为 `Piboto / Piboto Condensed`（数值与标注）与 `文泉驿正黑`（中文），需在系统安装，否则回退到默认字体。

---

## 九、测试

```bash
cd QT开发/QT_codex2_work/tests
./run_pressure_protocol_control_test.sh     # 协议解析与 CRC 固定向量
./run_serial_control_integration_test.sh    # 用 socat 虚拟串口跑 START→ACK→STOP→ACK
./run_export_integration_test.sh            # 64 MiB 临时挂载点验证 U 盘导出
./run_automatic_export_integration_test.sh  # 自动记录按小时导出
```

涉及 UI 的用例会抓取窗口做布局断言（页面切换、量程弹窗、虚拟键盘、回放窗口、网络页），可直接产出文档截图。

---

## 十、边界与注意事项

- **在线查看是只读的**：当前 `MobileWebServer` 只提供局域网内的读取接口，不含远程启停、参数修改；也**没有 HTTPS、账号与访问令牌**，请只在仪器专用 WiFi 或可信内网使用，不要直接暴露到公网。
- 网页后端完全由树莓派本地提供（HTML/CSS/JS 与二维码均为离线生成），不依赖 CDN 与外网。
- 停止测量后数显与压力条立即归零、趋势历史保留；零点偏移在停止时自动取消。
- U 盘导出依赖 `QStorageInfo` 识别的已挂载可移动卷（树莓派桌面版通常在 `/media/pi/`）。
- 第三方 `third_party/qrcodegen` 为 Project Nayuki 的 MIT 实现，保留原始版权头；其余源码的授权方式由项目组决定，仓库暂未附带 LICENSE 文件。

---

## 十一、文档

- 技术手册（推荐先看）：`牛牛速通_数字压力表上位机工程技术介绍_v0.3.html` —— 24 章，覆盖工程全貌、硬件接线、软件架构、开机动画、五页面、数据链路、单位与精度、清零与过载、趋势、串口自动识别、网络与在线查看、协议、ACK 事务、接收校验、自动/手动记录、回放、U 盘导出、模拟源、部署、联调测试、异常处理与工程边界，所有界面截图已内嵌。
- 开发过程说明：`QT开发/QT_codex2_work/README.md`（英文，记录到“四页面 + 双向控制”阶段，页面数与单位数量以本 README 与实际代码为准）。
