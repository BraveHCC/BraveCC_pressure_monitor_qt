from pathlib import Path
from PIL import Image, ImageDraw, ImageFont, ImageFilter
import shutil, textwrap

ROOT=Path(r'E:\Lenovo\QT开发\QT_codex2_work')
SRC=ROOT/'test_artifacts'/'manual_v03'
ASSETS=ROOT/'数字压力表上位机工程技术介绍_assets'
ASSETS.mkdir(exist_ok=True)
FONT_REG=Path(r'C:\Windows\Fonts\msyh.ttc')
FONT_BOLD=Path(r'C:\Windows\Fonts\msyhbd.ttc')

def font(size,bold=False):
    return ImageFont.truetype(str(FONT_BOLD if bold else FONT_REG),size)

def copy(src,name):
    shutil.copy2(SRC/src, ASSETS/name)

copies={
 'QT_codex2_boot_splash.png':'boot-splash-current.png',
 'QT_codex2_display_600kpa.png':'display-page-current.png',
 'QT_codex2_trend_page.png':'trend-page-current.png',
 'QT_codex2_record_page_current.png':'record-page-current.png',
 'QT_codex2_network_page.png':'network-page-current.png',
 'QT_codex2_debug_page.png':'debug-page-current.png',
 'QT_codex2_measurement_range_dialog.png':'range-dialog-current.png',
 'mobile-web-current.png':'mobile-web-current.png',
}
for s,n in copies.items(): copy(s,n)

def rounded(draw,box,r,fill,outline=None,width=1):
    draw.rounded_rectangle(box,radius=r,fill=fill,outline=outline,width=width)

def wrap_text(draw, text, f, max_width):
    lines=[]
    for para in text.split('\n'):
        if not para:
            lines.append(''); continue
        current=''
        for ch in para:
            trial=current+ch
            if draw.textlength(trial,font=f)<=max_width:
                current=trial
            else:
                if current: lines.append(current)
                current=ch
        if current: lines.append(current)
    return lines

def annotated(src_name,out_name,title,items,left_width=1024,canvas_h=700):
    src=Image.open(SRC/src_name).convert('RGB')
    canvas_w=1488
    bg=Image.new('RGB',(canvas_w,canvas_h),'#f3f8fa')
    d=ImageDraw.Draw(bg)
    rounded(d,(7,7,canvas_w-8,canvas_h-8),13,'#f6fafb','#a8ced8',1)
    d.text((18,17),title,font=font(29,True),fill='#17344f')
    d.text((canvas_w-420,38),'编号与界面标记一一对应',font=font(13),fill='#657f89')
    top=70
    avail_h=canvas_h-top-18
    scale=min((left_width-28)/src.width, avail_h/src.height)
    sw,sh=int(src.width*scale),int(src.height*scale)
    img=src.resize((sw,sh),Image.Resampling.LANCZOS)
    x=18; y=top+(avail_h-sh)//2
    bg.paste(img,(x,y))
    panel_x=max(left_width+25,x+sw+24)
    panel_w=canvas_w-panel_x-24
    count=len(items)
    gap=7
    box_h=max(52,min(64,(avail_h-gap*(count-1))//count))
    total=box_h*count+gap*(count-1)
    sy=top+max(0,(avail_h-total)//2)
    for i,(head,desc) in enumerate(items,1):
        by=sy+(i-1)*(box_h+gap)
        shadow=Image.new('RGBA',bg.size,(0,0,0,0)); sd=ImageDraw.Draw(shadow)
        sd.rounded_rectangle((panel_x+2,by+3,panel_x+panel_w+2,by+box_h+3),radius=9,fill=(20,50,70,36))
        shadow=shadow.filter(ImageFilter.GaussianBlur(4)); bg.paste(shadow,(0,0),shadow)
        d=ImageDraw.Draw(bg)
        rounded(d,(panel_x,by,panel_x+panel_w,by+box_h),9,'#ffffff','#b8d0d7',1)
        cx=panel_x+24; cy=by+box_h//2
        d.ellipse((cx-15,cy-15,cx+15,cy+15),fill='#0b7a8d')
        num=str(i); bb=d.textbbox((0,0),num,font=font(16,True)); d.text((cx-(bb[2]-bb[0])/2,cy-(bb[3]-bb[1])/2-2),num,font=font(16,True),fill='white')
        tx=panel_x+52
        d.text((tx,by+7),head,font=font(16,True),fill='#17344f')
        desc_font=font(11)
        lines=wrap_text(d,desc,desc_font,panel_w-62)
        for j,line in enumerate(lines[:2]):
            d.text((tx,by+30+j*16),line,font=desc_font,fill='#607985')
    bg.save(ASSETS/out_name,optimize=True)

annotated('QT_codex2_boot_splash.png','boot-splash-annotated.png','开机动画：品牌展示与无闪屏切换',[
 ('品牌与产品定位','主标题“牛牛速通”和副标题“精密压力测量仪表”'),
 ('白灰工业背景','与主界面保持协调，避免深蓝启动页造成视觉跳变'),
 ('压力波形动画','中心波形、波纹和亮点随进度持续刷新'),
 ('平滑进度条','约 3 秒完成，不显示百分比数字和多余提示'),
 ('三张产品图片','H、L、s 三张方形图片通过 Qt 资源文件加载'),
 ('版本与署名','右下角显示 Design: CC 和 V0.1'),
 ('无桌面闪现切换','主窗口先完成构造并置于启动页下方，再无缝接管全屏')
],left_width=1028,canvas_h=700)

annotated('QT_codex2_display_600kpa.png','display-page-annotated.png','显示页面：测量操作与实时数值总览',[
 ('FS 压力百分比条','按所选量程换算 0～100% FS，过载时联动报警颜色'),
 ('三列单位选择','17 种压力单位；超出九位数显容量的单位禁用'),
 ('大型压力数显','显示值与趋势、记录和在线页面来自同一批有效样本'),
 ('量程入口','停止测量时可通过触摸数字键盘调整 0～600 kPa'),
 ('设备查找状态','CP2102N 自动识别；需要时也可重新查找设备'),
 ('开始/停止测量','通过 START/STOP 命令和 ACK 事务控制 STM32'),
 ('零点清零','以当前有效压力为偏移基准；停止后自动取消'),
 ('状态与报警区','展示测量状态、CRC、序号、状态字和压力诊断'),
 ('五页面导航','显示、趋势、记录、网络、调试固定切换')
],left_width=1038,canvas_h=700)

annotated('QT_codex2_trend_page.png','trend-page-annotated.png','趋势页面：固定时间窗口与自适应纵轴',[
 ('时间窗口','选择固定观察时长；未填满时从左向右绘制'),
 ('当前单位','与显示页面同步，纵轴和最近值同时换算'),
 ('清空曲线','只清除当前趋势缓存，不删除 SQLite 历史记录'),
 ('实时绘图区','0.5 秒接收同一批压力样本并连续绘线'),
 ('纵轴自动缩放','新值超出范围时自动扩展，兼顾零点和上下边距'),
 ('窗口裁剪','达到窗口长度后舍弃最旧点并追加新点'),
 ('最近值与绘制进度','显示最后一个有效值以及当前点数/窗口容量'),
 ('页面导航','可直接切换到显示、记录、网络或调试页面')
],left_width=1038,canvas_h=700)

annotated('QT_codex2_record_page_current.png','record-page-annotated.png','记录页面：七天回溯与十组手动记录',[
 ('自动回溯记录','开始测量后自动写入，按小时分文件并保留最近 7 天'),
 ('自动记录导出','按日期和小时多选，导出到 U 盘指定目录'),
 ('十个固定分组','每组显示状态、开始时间、时长、点数、大小和名称'),
 ('分组详情','查看停止原因、记录名称和备注等元数据'),
 ('触摸文本输入','名称和备注使用底部虚拟键盘，支持简体拼音'),
 ('开始/停止手动记录','先选槽位；已有数据时必须确认覆盖'),
 ('回放与导出','回放绘制历史曲线；导出 CSV/SQLite 到 U 盘'),
 ('信息维护','记录完成后仍可修改名称和备注，或删除某一组'),
 ('五页面导航','网络页面已加入固定导航栏')
],left_width=1038,canvas_h=700)

annotated('QT_codex2_network_page.png','network-page-annotated.png','网络与在线查看：WiFi、二维码和本地网页',[
 ('WiFi 网络列表','使用 nmcli 扫描附近网络并显示可选 SSID'),
 ('刷新 WiFi','重新扫描无线网络，不影响串口测量链路'),
 ('触摸密码输入','点击密码框弹出屏幕键盘；开放网络可留空'),
 ('连接所选 WiFi','由 NetworkManager 调用 nmcli 发起连接'),
 ('状态信息','显示当前 SSID、wlan0 IPv4 和操作结果'),
 ('本地 Web 服务','MobileWebServer 监听 0.0.0.0:8080'),
 ('访问二维码','二维码由程序离线生成，不依赖互联网服务'),
 ('局域网访问地址','同一 WiFi 下手机输入 URL 或扫码访问'),
 ('固定网络入口','右侧“网络”按钮在五个页面中保持一致')
],left_width=1038,canvas_h=700)

annotated('QT_codex2_debug_page.png','debug-page-annotated.png','调试页面：串口配置与模拟数据源',[
 ('自动识别模式','产品模式优先识别 CP2102N USB-UART'),
 ('串口选择','关闭自动识别时可手动选择 ttyUSB/ttyACM 设备'),
 ('刷新串口','重新枚举当前系统中的可用串口'),
 ('固定波特率','生产通信默认 115200、8N1、无流控'),
 ('打开/关闭串口','手动模式下控制串口生命周期'),
 ('模拟数据源','调试构建提供 0/1 kPa、1 秒周期阶跃输入'),
 ('调试状态栏','提示模拟器、串口和数据更新状态'),
 ('页面导航','显示、趋势、记录、网络和调试五页切换')
],left_width=1038,canvas_h=700)

annotated('mobile-web-current.png','mobile-web-annotated.png','手机在线查看：无需安装 App 的局域网监测页',[
 ('产品标题','浏览器显示“牛牛速通—精密压力测量仪表”'),
 ('当前压力','单位跟随树莓派显示页面并自动换算'),
 ('测量状态','区分等待测量、测量中、设备或协议异常'),
 ('串口与采集状态','在线页面同步反映串口连接和数据采集状态'),
 ('更新时间','显示最近一次状态更新的本地时间'),
 ('实时压力曲线','读取 /api/history，保留最近 300 个网页点'),
 ('离线网页服务','HTML/CSS/JavaScript 由树莓派本地提供，不依赖 CDN')
],left_width=1010,canvas_h=720)

print('generated',len(copies)+7,'assets')
