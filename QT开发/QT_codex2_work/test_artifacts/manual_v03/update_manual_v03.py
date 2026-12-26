from pathlib import Path
from lxml import html, etree

ROOT=Path(r'E:\Lenovo\QT开发\QT_codex2_work')
SRC=ROOT/'牛牛速通_数字压力表上位机工程技术介绍_v0.2.html'
OUT=ROOT/'牛牛速通_数字压力表上位机工程技术介绍_v0.3.html'
parser=html.HTMLParser(encoding='utf-8')
doc=html.parse(str(SRC),parser)
root=doc.getroot()

def one(xpath):
    xs=root.xpath(xpath)
    if not xs: raise RuntimeError('not found '+xpath)
    return xs[0]

def frag(markup):
    return html.fromstring(markup)

def replace_section(sid, markup):
    old=one(f'//section[@id="{sid}"]')
    new=frag(markup)
    old.getparent().replace(old,new)
    return new

def append_html(parent, markup):
    for node in html.fragments_fromstring(markup):
        if isinstance(node,str):
            if len(parent): parent[-1].tail=(parent[-1].tail or '')+node
            else: parent.text=(parent.text or '')+node
        else: parent.append(node)

# Metadata and cover
one('//title').text='牛牛速通数字压力表上位机工程技术介绍 | v0.3 新手版'
meta=one('//meta[@name="description"]')
meta.set('content','基于树莓派、Qt5、STM32 串口通信、开机动画、局域网在线查看与离线记录的数字压力表上位机工程技术介绍 v0.3')
lead=one('//header[contains(@class,"hero")]//p[contains(@class,"lead")]')
lead.text='面向新手的完整工程说明：从无闪屏开机动画、树莓派 Qt5 五页面界面、CP2102N 串口自动连接和 STM32 双向协议，到趋势、记录、回放、U 盘导出、WiFi 管理与手机在线查看。'
wordmarks=one('//div[contains(@class,"wordmarks")]')
append_html(wordmarks,'<span class="wordmark">文档版本 v0.3</span>')
hero_meta=one('//div[contains(@class,"hero-meta")]')
append_html(hero_meta,'<span>局域网 Web · 8080</span><span>五页面触摸 UI</span>')

# Overview text and v0.3 summary
ov=one('//section[@id="overview"]')
ov_lede=ov.xpath('.//p[contains(@class,"lede")]')[0]
ov_lede.text='上位机不是单独的一张 UI 页面，而是仪器的人机交互、启动体验、通信控制、数据校验、可视化、记录、导出和局域网在线查看的统一执行端。'
ov_plain=ov.xpath('.//div[contains(@class,"plain-overview")]')[0]
ov_plain.clear(); append_html(ov_plain,'<strong>通俗理解：</strong>整个仪器像一条有来有回、同时带多个出口的生产线。传感器和 STM32 负责把真实压力变成可信的 kPa 数据；树莓派先检查数据是否完整，再把同一个有效值同步送往数显、趋势、数据库和本地网页。操作员的开始、停止命令则沿串口反方向发回 STM32。')
# Add online-output bullet and version note
out_tile=ov.xpath('.//div[contains(@class,"tile")][.//h3[contains(text(),"上位机输出")]]')[0]
ul=out_tile.xpath('.//ul')[0]
append_html(ul,'<li>通过树莓派本地 Web 服务向同一局域网中的手机提供只读实时查看。</li>')
append_html(ov,'<div class="callout good"><strong>v0.3 新增：</strong>加入全屏开机动画、无桌面闪现切换、第五个“网络”页面、WiFi 扫描与连接、本地 HTTP 服务、访问二维码和手机在线压力曲线；原有串口、显示、趋势、记录、回放和 U 盘导出链路保持不变。</div>')

# Architecture update
arch=one('//section[@id="architecture"]')
arch.xpath('.//p[contains(@class,"lede")]')[0].text='项目使用 Qt5 Widgets、Qt Network、Qt SerialPort、Qt SQL 和 C++11。主窗口负责状态协调，专用类分别处理启动动画、串口、协议、绘图、记录、导出、WiFi、本地 Web 服务、二维码和触摸输入。'
pre=arch.xpath('.//pre[contains(@class,"code")]')[0]
pre.text='''PressureMonitor.pro
├─ main.cpp / BootSplashWidget.*        启动动画、主窗口预构造和无闪屏切换
├─ MainWindow.*                         五页 UI、测量状态机、统一 0.5 s 刷新
├─ SerialManager.*                      串口枚举、CP2102N 自动识别、收发缓冲
├─ PressureProtocol.*                   帧解析、CRC、状态字、17 种单位换算
├─ PressureBarWidget.*                  0～100% FS 横向压力条
├─ PressureTrendWidget.*                实时趋势和自动纵轴
├─ network/NetworkManager.*             nmcli WiFi 扫描、连接、SSID 与 wlan0 IP
├─ web/MobileWebServer.*                QTcpServer、网页和 JSON API
├─ third_party/qrcodegen/               离线二维码编码
├─ resources/splash/                    H/L/s 启动画面图片资源
├─ input_simulate.*                     调试用 0/1 kPa 阶跃源
├─ recording/                           SQLite、自动与手动记录
├─ export/                              U盘检测、手动/自动记录导出
├─ ui/                                  五页面、键盘、回放、量程、单位、网络与二维码
└─ tests/                               UI、网络、Web、协议、串口控制和导出测试'''
infra=arch.xpath('.//div[contains(@class,"tile")][.//h3[contains(text(),"基础设施层")]]')[0]
p=infra.xpath('.//p')[0]
p.clear(); append_html(p,'<code>QSerialPort</code>、<code>QSqlDatabase</code>、<code>QStorageInfo</code>、<code>QProcess</code> 和 <code>QTcpServer</code> 分别提供串口、SQLite、U盘、nmcli 调用与局域网 HTTP 服务。')

# New startup section
startup_markup='''<section id="startup" data-search="开机动画 BootSplashWidget splash 无闪屏 全屏 进度条 H L s Design CC V0.1">
<div class="section-head"><span class="section-number">04</span><h2>开机动画：品牌展示、资源加载与无桌面闪现切换</h2></div>
<p class="lede">程序启动后先显示与白灰主界面协调的全屏启动页，在后台构造主窗口；动画完成且主界面首帧已绘制后，才关闭启动页。</p>
<div class="plain-overview"><strong>通俗理解：</strong>开机动画不仅是“好看的一张图”。它像舞台幕布：串口扫描、记录器初始化、五页控件创建等工作在幕布后完成；只有主界面已经准备好并画出第一帧，幕布才撤下，因此用户不会在动画结束后看到树莓派桌面闪现。</div>
<div class="page-guide"><figure><img class="diagram" src="数字压力表上位机工程技术介绍_assets/boot-splash-annotated.png" alt="带标注的开机动画"><figcaption class="caption">图：1024×600 开机动画。白灰背景、压力波形、进度条、三张资源图片、署名和版本号均由 BootSplashWidget 自绘。</figcaption></figure></div>
<div class="grid-3"><div class="tile"><h3>显示内容</h3><ul><li>牛牛速通 / 精密压力测量仪表</li><li>动态压力波形和同心波纹</li><li>不显示数字的平滑进度条</li><li>H.jpg、L.jpg、s.jpg 三张方形图片</li><li>Design: CC 与 V0.1</li></ul></div><div class="tile good"><h3>实现方式</h3><ul><li><code>BootSplashWidget</code> 继承 QWidget</li><li><code>paintEvent()</code> 按 1024×600 设计坐标自绘</li><li>16 ms 定时器刷新动画相位</li><li>默认持续约 3000 ms</li><li>图片通过 <code>.qrc</code> 编入程序</li></ul></div><div class="tile gold"><h3>交互与兼容</h3><ul><li>全屏、无边框、置顶显示</li><li>鼠标点击或按键可以立即跳过</li><li>按窗口比例缩放到实际分辨率</li><li>资源缺失时仍保留占位背景</li><li>不依赖外部图片路径</li></ul></div></div>
<div class="flowchart"><h3>无桌面闪现启动流程</h3><div class="flow-lane"><div class="fc-node source"><b>创建 QApplication</b><small>设置全局中文字体</small></div><div class="fc-arrow">→</div><div class="fc-node output"><b>启动页全屏显示</b><small>动画开始，保持最上层</small></div><div class="fc-arrow">→</div><div class="fc-node process"><b>100 ms 后构造 MainWindow</b><small>初始化串口、记录、网络和五页控件</small></div><div class="fc-arrow">→</div><div class="fc-decision"><b>动画结束且首帧完成？</b><small>finished + firstFrameReady</small></div><div class="fc-arrow">→</div><div class="fc-node control"><b>主窗口先置于启动页下方</b><small>showFullScreen / raise / activate</small></div><div class="fc-arrow">→</div><div class="fc-node output"><b>最后关闭启动页</b><small>主界面无缝接管屏幕</small></div></div><p class="flow-caption">若平台插件没有正常发出首帧信号，还设置 1500 ms 安全兜底，避免程序永久停留在启动页。</p></div>
<div class="callout"><strong>字体大小修复：</strong>主窗口在最终全屏几何确定后重新计算大型数显字体，避免启动动画改变窗口显示时序后，数显回退到较小的初始字号。</div>
</section>'''
pages_old=one('//section[@id="pages"]')
pages_old.addprevious(frag(startup_markup))

# Replace pages section
pages_markup='''<section id="pages" data-search="五个页面 显示 趋势 记录 网络 调试 右侧 菜单 触摸屏 截图 标注">
<div class="section-head"><span class="section-number">05</span><h2>五个页面：操作入口按任务分组</h2></div>
<div class="plain-overview"><strong>通俗理解：</strong>五个页面分别回答五类问题——“现在压力是多少”“刚才如何变化”“数据保存在哪里”“手机怎样查看”“串口是否正常”。右侧导航始终固定，触摸任一按钮即可切换，不需要返回上一级菜单。</div>
<div class="grid-3"><div class="tile good"><h3>显示</h3><p>日常测量主操作台：量程、单位、数显、FS 压力条、开始/停止与零点清零。</p></div><div class="tile"><h3>趋势</h3><p>按固定时间窗口观察实时曲线、最近值、单位和纵轴自动缩放。</p></div><div class="tile gold"><h3>记录</h3><p>管理近七天自动回溯、十个手动槽位、回放、元数据和 U 盘导出。</p></div><div class="tile good"><h3>网络</h3><p>扫描并连接 WiFi，显示 SSID/IP/Web 状态，通过二维码向手机提供在线查看。</p></div><div class="tile"><h3>调试</h3><p>配置自动识别或手动串口、115200 波特率以及可移除的模拟数据源。</p></div></div>
<div class="callout"><strong>布局理由：</strong>右侧页面栏在五页中位置完全固定，适合 1024×600 横屏触摸操作；网络、调试控件与日常测量控件分离，减少产品现场误操作。</div>
<div class="page-guide"><h3>页面一：显示——日常测量主操作台</h3><figure><img class="diagram" src="数字压力表上位机工程技术介绍_assets/display-page-annotated.png" alt="带标注的显示页面"><figcaption class="caption">数显、FS 压力条、量程、单位、查找设备、开始/停止、清零、状态栏和五页导航。</figcaption></figure><div class="workflow"><strong>典型操作：</strong>确认串口自动连接 → 设置量程与单位 → 点击开始并等待 ACK → 观察压力 → 需要时清零 → 点击停止。</div></div>
<div class="page-guide"><h3>页面二：趋势——观察变化过程</h3><figure><img class="diagram" src="数字压力表上位机工程技术介绍_assets/trend-page-annotated.png" alt="带标注的趋势页面"><figcaption class="caption">趋势使用显示页相同单位和同一批 0.5 s 有效样本；窗口未满从左向右绘制，填满后滚动。</figcaption></figure><div class="workflow"><strong>典型操作：</strong>选择时间窗口 → 开始测量 → 观察纵轴自动缩放 → 必要时仅清空当前趋势缓存。</div></div>
<div class="page-guide"><h3>页面三：记录——回溯、试验记录与导出</h3><figure><img class="diagram" src="数字压力表上位机工程技术介绍_assets/record-page-annotated.png" alt="带标注的记录页面"><figcaption class="caption">自动记录与手动十组相互独立；记录名称、备注、回放和导出均从此页进入。</figcaption></figure><div class="workflow"><strong>典型操作：</strong>选择槽位 → 编辑名称/备注 → 开始或停止手动记录 → 回放 → 插入 U 盘并导出。</div></div>
<div class="page-guide"><h3>页面四：网络——WiFi 与在线查看</h3><figure><img class="diagram" src="数字压力表上位机工程技术介绍_assets/network-page-annotated.png" alt="带标注的网络与在线查看页面"><figcaption class="caption">网络页面集中管理 WiFi、树莓派无线 IP、本地 Web 服务、访问 URL 和二维码。</figcaption></figure><div class="workflow"><strong>典型操作：</strong>刷新 WiFi → 选择 SSID → 触摸输入密码 → 连接 → 手机接入同一网络 → 扫码查看。</div></div>
<div class="page-guide"><h3>页面五：调试——通信配置与问题定位</h3><figure><img class="diagram" src="数字压力表上位机工程技术介绍_assets/debug-page-annotated.png" alt="带标注的调试页面"><figcaption class="caption">生产使用自动识别 CP2102N；调试时可手动选择串口或启用阶跃模拟器。</figcaption></figure><div class="workflow"><strong>典型操作：</strong>查看自动识别状态；若设备无法匹配，再关闭自动模式并手动刷新、选择和打开串口。</div></div>
</section>'''
replace_section('pages',pages_markup)

# Pipeline updates and online branch
pipe=one('//section[@id="pipeline"]')
pipe.xpath('.//h2')[0].text='一条有效样本怎样走到显示、趋势、记录和在线页面'
text_repls={
'数显、百分比条、曲线与记录器':'数显、百分比条、曲线、记录器与在线页面',
'数显、趋势和记录':'数显、趋势、记录和在线页面',
'趋势和两个记录器':'趋势、两个记录器和 MobileWebServer'
}
for el in pipe.iter():
    if el.text:
        for a,b in text_repls.items(): el.text=el.text.replace(a,b)
    if el.tail:
        for a,b in text_repls.items(): el.tail=el.tail.replace(a,b)
append_html(pipe,'''<div class="flowchart"><h3>同一批样本向本机与手机同步分发</h3><div class="flow-lane"><div class="fc-node source"><b>500 ms 统一提交</b><small>获得 correctedPressureKPa</small></div><div class="fc-arrow">→</div><div class="fc-node output"><b>本机显示与趋势</b><small>数显、FS、曲线</small></div><div class="fc-arrow">＋</div><div class="fc-node storage"><b>SQLite 记录</b><small>自动与手动记录器</small></div><div class="fc-arrow">＋</div><div class="fc-node process"><b>MobileWebServer</b><small>latest + 最多 300 个历史点</small></div><div class="fc-arrow">→</div><div class="fc-node output"><b>手机浏览器</b><small>JSON API 驱动数值和曲线</small></div></div></div>''')

# New network section after serial
network_markup='''<section id="network-online" data-search="网络 在线查看 WiFi nmcli wlan0 IP Web HTTP QTcpServer 8080 QR 二维码 手机 api latest history">
<div class="section-head"><span class="section-number">12</span><h2>网络与在线查看：WiFi 管理、本地 Web 服务和二维码访问</h2></div>
<p class="lede">树莓派在保留全部本机测量功能的同时，启动一个只读的局域网网页服务。手机无需安装 App，只要与树莓派处于同一 WiFi，就能查看当前压力、状态和最近曲线。</p>
<div class="plain-overview"><strong>通俗理解：</strong>网络页面先帮助仪器接入 WiFi，再把树莓派的地址变成二维码。手机扫码后打开的不是互联网网站，而是树莓派自己提供的网页，因此断开外网也能工作；串口测量、SQLite 记录和 U 盘导出仍在树莓派本机独立运行。</div>
<div class="grid-3"><div class="tile"><h3>NetworkManager</h3><p>通过 <code>QProcess</code> 调用 <code>nmcli</code> 扫描和连接 WiFi，每 2 秒刷新 SSID/IP。强制设置 <code>LC_ALL=C</code> 和 <code>LANG=C</code>，避免中文系统把活动状态输出为“是”而导致解析失败。</p></div><div class="tile good"><h3>MobileWebServer</h3><p>基于 <code>QTcpServer</code> 监听 <code>0.0.0.0:8080</code>，直接返回内置 HTML、CSS、JavaScript 和 JSON，不依赖 CDN 或互联网资源。</p></div><div class="tile gold"><h3>QrCodeWidget</h3><p>使用内置 Nayuki QR Code generator 将 <code>http://无线IP:8080</code> 编码为二维码，自绘显示，不需要调用在线二维码网站。</p></div></div>
<div class="flowchart"><h3>从 WiFi 连接到手机看到压力的完整流程</h3><div class="flow-lane"><div class="fc-node source"><b>网络页刷新 WiFi</b><small>nmcli 扫描 SSID</small></div><div class="fc-arrow">→</div><div class="fc-node process"><b>选择网络并输入密码</b><small>触摸虚拟键盘</small></div><div class="fc-arrow">→</div><div class="fc-decision"><b>连接成功？</b><small>读取 SSID 与 wlan0 IPv4</small></div><div class="fc-arrow">→</div><div class="fc-node output"><b>生成 URL 与二维码</b><small>http://IP:8080</small></div><div class="fc-arrow">→</div><div class="fc-node control"><b>手机接入同一 WiFi</b><small>扫码或输入地址</small></div><div class="fc-arrow">→</div><div class="fc-node output"><b>网页实时查看</b><small>压力、状态、更新时间和曲线</small></div></div></div>
<div class="page-guide"><figure><img class="diagram" src="数字压力表上位机工程技术介绍_assets/network-page-annotated.png" alt="网络与在线查看页面功能标注"><figcaption class="caption">网络页：WiFi 扫描、密码输入、连接状态、无线 IP、服务状态、访问 URL 和二维码。</figcaption></figure></div>
<h3>本地 HTTP 接口</h3><table><thead><tr><th>请求</th><th>返回</th><th>用途</th></tr></thead><tbody><tr><td><code>GET /</code></td><td>内置 HTML/CSS/JavaScript</td><td>手机查看页面，不依赖 CDN</td></tr><tr><td><code>GET /api/latest</code></td><td>当前压力、单位、测量/串口/采集状态、更新时间</td><td>网页每 500 ms 刷新当前状态</td></tr><tr><td><code>GET /api/history</code></td><td>最近压力点数组和当前单位</td><td>网页每 1000 ms 更新曲线，服务端最多保留 300 点</td></tr><tr><td><code>GET /favicon.ico</code></td><td>空响应</td><td>避免浏览器重复产生无意义错误</td></tr></tbody></table>
<div class="page-guide"><figure><img class="diagram" src="数字压力表上位机工程技术介绍_assets/mobile-web-annotated.png" alt="手机在线查看页面功能标注"><figcaption class="caption">手机网页：当前压力、测量状态、串口/采集状态、更新时间与实时压力曲线。</figcaption></figure></div>
<div class="grid-2"><div class="band"><h3>单位与停止测量行为</h3><ul><li>网页单位跟随本机显示页的 17 种单位选择。</li><li>历史数据内部仍保存 kPa；切换单位后，已有网页历史点动态换算。</li><li>停止测量后网页当前值清零，并明确显示已停止。</li><li>停止前的网页历史曲线保留，便于观察最后过程。</li><li>无效 STM32 帧、CRC 错误或没有新数据时不伪造历史点。</li></ul></div><div class="band"><h3>当前边界与安全建议</h3><ul><li>当前服务是局域网只读查看，不提供远程启停和参数修改。</li><li>当前未实现 HTTPS、账号登录和访问令牌，避免直接暴露到公网。</li><li>推荐使用仪器专用 WiFi/热点或可信局域网。</li><li>若以后需要远程控制，必须增加身份认证、权限分级、操作审计和防重放机制。</li><li>IP 由路由器 DHCP 分配，网络变化后二维码和 URL 会自动更新。</li></ul></div></div>
<div class="callout good"><strong>离线含义：</strong>“在线查看”指手机与树莓派之间建立局域网连接，不代表必须连接互联网。只要手机能够访问树莓派的无线 IP，网页和 API 就可以工作。</div>
</section>'''
serial=one('//section[@id="serial"]')
serial.addnext(frag(network_markup))

# Deployment updates
deploy=one('//section[@id="deploy"]')
for el in deploy.iter():
    if el.text:
        el.text=el.text.replace('Qt5 Widgets、Qt SerialPort 和 Qt SQL','Qt5 Widgets、Qt SerialPort、Qt SQL 和 Qt Network')
        el.text=el.text.replace('QT += core gui widgets serialport sql','QT += core gui widgets serialport sql network')
append_html(deploy,'''<div class="band"><h3>网络功能运行依赖</h3><ul><li>树莓派需要安装并启用 NetworkManager，命令行可执行 <code>nmcli</code>。</li><li>网页服务由程序自身提供，不需要安装 Apache、Nginx 或 Node.js。</li><li>端口默认为 8080；若端口被占用，网络页会显示服务启动失败原因。</li><li>手机与树莓派需要位于可互相访问的同一局域网，部分公共 WiFi 会启用客户端隔离。</li></ul></div>''')

# Fault table network rows
fault=one('//section[@id="fault"]')
tbody=fault.xpath('.//table/tbody')[0]
for row in [
 ('网络页扫描不到 WiFi','NetworkManager/nmcli 未启用、无线网卡关闭或扫描尚未完成','执行 nmcli device status 与 nmcli device wifi list'),
 ('WiFi 已连接但手机打不开网页','手机不在同一局域网、客户端隔离、IP 已变化、8080 未监听','查看网络页 IP/服务状态并测试 ss -ltnp | grep 8080'),
 ('二维码能扫但地址失效','DHCP 重新分配无线 IP','返回网络页刷新状态，使用新二维码/URL'),
 ('网页有状态但曲线不更新','测量未开始、没有新有效压力帧或 CRC/状态校验失败','先检查本机显示和趋势是否同步获得新样本'),
 ('启动动画结束后闪桌面','启动页先关闭，主窗口首帧尚未完成','保持启动页置顶，等待 firstFrameReady 后再关闭')]:
    tr=etree.Element('tr')
    for cell in row:
        td=etree.SubElement(tr,'td'); td.text=cell
    tbody.append(tr)

# Boundary updates
boundary=one('//section[@id="boundary"]')
upper=boundary.xpath('.//div[contains(@class,"tile")][.//h3[contains(text(),"上位机负责")]]//ul')[0]
append_html(upper,'<li>开机体验、WiFi 管理、本地 Web 服务、二维码和手机在线只读查看</li>')
prod=boundary.xpath('.//div[contains(@class,"band")][.//h3[contains(text(),"产品化")]]//ul')[0]
append_html(prod,'<li><strong>网络安全：</strong>若未来允许手机远程控制，必须增加认证、权限、TLS、审计与命令防重放；当前 8080 服务只建议用于可信局域网只读查看。</li><li><strong>网络自恢复：</strong>记录 WiFi 断开与重连事件，必要时提供产品专用热点模式和固定访问域名。</li>')

# Appendix table rows
appendix=one('//section[@id="appendix"]')
tbody=appendix.xpath('.//h3[contains(text(),"上位机关键文件")]/following::table[1]/tbody')[0]
rows=[
 ('main.cpp / BootSplashWidget.*','全屏启动动画、后台构造主窗口、首帧同步和无桌面闪现切换'),
 ('network/NetworkManager.*','nmcli WiFi 扫描/连接、当前 SSID、wlan0 IPv4 和访问 URL'),
 ('web/MobileWebServer.*','监听 8080、提供网页、latest/history JSON API 与 300 点网页历史'),
 ('ui/NetworkPage.* / QrCodeWidget.*','网络页面、WiFi 密码触摸输入、服务状态、URL 与离线二维码'),
 ('third_party/qrcodegen/','内置二维码编码算法，不依赖互联网或外部 qrencode')]
for f,d in rows:
    tr=etree.Element('tr'); td1=etree.SubElement(tr,'td'); code=etree.SubElement(td1,'code'); code.text=f; td2=etree.SubElement(tr,'td'); td2.text=d; tbody.append(tr)
# Replace four-page wording globally
for el in root.iter():
    if el.text:
        el.text=el.text.replace('四页布局','五页布局').replace('四页 UI','五页 UI').replace('四个页面','五个页面').replace('四页中','五页中')
    if el.tail:
        el.tail=el.tail.replace('四页布局','五页布局').replace('四页 UI','五页 UI').replace('四个页面','五个页面').replace('四页中','五页中')

# Update appendix normal flow with network branch and caption
normal=appendix.xpath('.//h3[contains(text(),"正常操作流程")]/following::div[contains(@class,"state-row")][1]')[0]
normal.clear(); append_html(normal,'<span class="state connect">开机动画 → 主界面无缝显示</span><span>→</span><span class="state connect">插入 CP2102N → 自动连接</span><span>→</span><span class="state">设置量程与单位</span><span>→</span><span class="state run">点击开始 → 等待 ACK</span><span>→</span><span class="state">显示/趋势/记录/Web 同步</span><span>→</span><span class="state stop">点击停止 → 等待 ACK</span>')
cap=appendix.xpath('.//p[contains(@class,"caption")]')
if cap: cap[0].text='文档依据 2026-07-18 的 QT_codex2_work v0.3 当前实现整理，已加入开机动画、五页面导航、WiFi 与局域网在线查看。若协议、量程、网络接口或数据表结构变更，应同步更新本文档和固定测试向量。'

# Rebuild TOC and renumber sections
order=[
 ('overview','01','工程全貌'),('hardware','02','硬件与连接'),('architecture','03','软件架构'),('startup','04','开机动画'),('pages','05','五个页面'),('pipeline','06','数据主链路'),('display','07','显示与量程'),('units','08','单位与精度'),('zero-overload','09','清零与过载'),('trend','10','实时趋势'),('serial','11','串口自动识别'),('network-online','12','网络与在线查看'),('protocol','13','通信协议'),('control','14','启停确认机制'),('receive','15','接收校验'),('automatic-record','16','自动回溯记录'),('manual-record','17','手动记录'),('replay','18','历史回放'),('usb-export','19','U盘导出'),('simulator','20','模拟数据源'),('deploy','21','编译与部署'),('debug','22','联调与测试'),('fault','23','异常处理'),('boundary','24','工程边界'),('appendix','附录','速查表')]
nav=one('//aside[contains(@class,"toc")]//nav')
nav.clear()
for sid,num,label in order:
    a=etree.SubElement(nav,'a',href=f'#{sid}'); a.text=f'{num} {label}'
for sid,num,label in order:
    sec=one(f'//section[@id="{sid}"]')
    sn=sec.xpath('./div[contains(@class,"section-head")]/span[contains(@class,"section-number")]')
    if sn: sn[0].text=num

# Footer and version text
footer=one('//footer[contains(@class,"footer")]')
footer.clear(); append_html(footer,'<div><strong>牛牛速通 · 数字压力表上位机工程技术介绍 · v0.3 新手版</strong><br><span>基于 Raspberry Pi、C++/Qt5、STM32 双向串口协议、SQLite 离线记录与局域网在线查看</span><br><span>更新日期：2026-07-18</span></div>')

# Add a visible update summary before appendix end
appendix.insert(1,frag('<div class="callout good"><strong>v0.3 更新范围：</strong>新增 BootSplashWidget 开机动画、三张启动图片资源、主窗口首帧无闪屏切换、网络页面、NetworkManager、MobileWebServer、QrCodeWidget、WiFi/手机在线查看流程和相关测试说明；原有通信协议和记录格式未改变。</div>'))

# Serialize UTF-8 without BOM
out='<!doctype html>\n'+html.tostring(root,encoding='unicode',method='html',pretty_print=True)
OUT.write_text(out,encoding='utf-8',newline='\n')
print(OUT)
print('bytes',OUT.stat().st_size)
