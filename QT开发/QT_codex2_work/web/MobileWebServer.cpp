#include "MobileWebServer.h"

#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTcpServer>
#include <QTcpSocket>

namespace {
const int kMaximumHttpRequestBytes = 16 * 1024;
}

MobileWebServer::MobileWebServer(QObject *parent)
    : QObject(parent),
      m_server(new QTcpServer(this)),
      m_displayUnit(PressureProtocol::KPa),
      m_maxHistoryCount(300),
      m_port(0)
{
    connect(m_server, &QTcpServer::newConnection,
            this, &MobileWebServer::handleNewConnection);
}

bool MobileWebServer::start(quint16 port)
{
    if (m_server->isListening())
        return true;

    m_lastError.clear();
    if (!m_server->listen(QHostAddress::AnyIPv4, port)) {
        m_lastError = m_server->errorString();
        emit runningChanged(false, 0,
                            QStringLiteral("网页服务启动失败：%1").arg(m_lastError));
        return false;
    }

    m_port = m_server->serverPort();
    emit runningChanged(true, m_port,
                        QStringLiteral("网页服务运行中，端口 %1").arg(m_port));
    return true;
}

void MobileWebServer::stop()
{
    if (!m_server->isListening())
        return;
    m_server->close();
    m_port = 0;
    emit runningChanged(false, 0, QStringLiteral("网页服务已停止"));
}

bool MobileWebServer::isRunning() const
{
    return m_server->isListening();
}

quint16 MobileWebServer::serverPort() const
{
    return m_port;
}

QString MobileWebServer::lastError() const
{
    return m_lastError;
}

void MobileWebServer::setDisplayUnit(PressureProtocol::Unit unit)
{
    m_displayUnit = unit;
}

void MobileWebServer::updateLatestSample(const MobilePressureSample &sample, bool appendHistory)
{
    m_latest = sample;
    if (!m_latest.timestamp.isValid())
        m_latest.timestamp = QDateTime::currentDateTime();

    if (!appendHistory || !sample.hasData)
        return;

    m_history.append(m_latest);
    if (m_history.size() > m_maxHistoryCount)
        m_history.remove(0, m_history.size() - m_maxHistoryCount);
}

void MobileWebServer::updateRuntimeState(bool acquiring, bool serialOpen,
                                         const QString &statusText)
{
    m_latest.acquiring = acquiring;
    m_latest.serialOpen = serialOpen;
    if (!statusText.isEmpty())
        m_latest.statusText = statusText;
    if (!m_latest.timestamp.isValid())
        m_latest.timestamp = QDateTime::currentDateTime();
}

void MobileWebServer::clearLiveSample(const QString &statusText)
{
    m_latest.pressureKPa = 0.0;
    m_latest.hasData = false;
    m_latest.acquiring = false;
    m_latest.statusText = statusText;
    m_latest.timestamp = QDateTime::currentDateTime();
}

void MobileWebServer::handleNewConnection()
{
    while (m_server->hasPendingConnections()) {
        QTcpSocket *socket = m_server->nextPendingConnection();
        socket->setParent(this);
        socket->setProperty("httpBuffer", QByteArray());
        connect(socket, &QTcpSocket::readyRead,
                this, &MobileWebServer::handleSocketReadyRead);
        connect(socket, &QTcpSocket::disconnected,
                socket, &QTcpSocket::deleteLater);
    }
}

void MobileWebServer::handleSocketReadyRead()
{
    QTcpSocket *socket = qobject_cast<QTcpSocket *>(sender());
    if (!socket)
        return;

    QByteArray buffer = socket->property("httpBuffer").toByteArray();
    buffer.append(socket->readAll());
    if (buffer.size() > kMaximumHttpRequestBytes) {
        sendResponse(socket, 413, "Payload Too Large", "text/plain; charset=utf-8",
                     QByteArrayLiteral("Request too large"));
        return;
    }

    if (!buffer.contains("\r\n\r\n")) {
        socket->setProperty("httpBuffer", buffer);
        return;
    }

    socket->setProperty("httpBuffer", QByteArray());
    processRequest(socket, buffer);
}

QByteArray MobileWebServer::homePageHtml() const
{
    return QByteArrayLiteral(R"HTML(<!doctype html>
<html lang="zh-CN">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,maximum-scale=1,user-scalable=no">
<title>牛牛速通 - 压力监测</title>
<style>
:root{color-scheme:light;--bg:#eef2f6;--card:#fff;--ink:#0f172a;--muted:#64748b;--blue:#2563eb;--green:#16a34a;--red:#dc2626;--line:#cbd5e1}
*{box-sizing:border-box}body{margin:0;background:linear-gradient(180deg,#f8fafc,#e2e8f0);font-family:-apple-system,BlinkMacSystemFont,"Segoe UI","Microsoft YaHei",sans-serif;color:var(--ink)}
.wrap{max-width:760px;margin:auto;padding:18px}.head{display:flex;justify-content:space-between;align-items:end;margin-bottom:14px}.brand{font-size:25px;font-weight:800;color:#1e3a5f}.sub{font-size:13px;color:var(--muted)}
.card{background:var(--card);border:1px solid var(--line);border-radius:16px;box-shadow:0 8px 24px rgba(15,23,42,.08);padding:18px;margin-bottom:14px}.label{font-size:14px;color:var(--muted)}
.valueRow{display:flex;align-items:baseline;justify-content:center;gap:10px;padding:10px 0 14px}.value{font-size:clamp(46px,14vw,82px);font-weight:800;letter-spacing:-2px;color:#1e3a5f}.unit{font-size:24px;font-weight:700;color:#334155}
.grid{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:10px}.item{background:#f8fafc;border:1px solid #e2e8f0;border-radius:10px;padding:10px}.item b{display:block;margin-top:3px;font-size:16px}.ok{color:var(--green)}.warn{color:var(--red)}
.chartTitle{display:flex;justify-content:space-between;align-items:center;margin-bottom:8px}.chartTitle b{font-size:18px}.chartTitle span{font-size:12px;color:var(--muted)}canvas{display:block;width:100%;height:230px;background:#f8fafc;border:1px solid var(--line);border-radius:10px}
.foot{text-align:center;color:var(--muted);font-size:12px;padding:4px}.offline{color:var(--red)}
@media(max-width:480px){.wrap{padding:10px}.card{padding:14px}.grid{grid-template-columns:1fr}.value{font-size:52px}}
</style>
</head>
<body><div class="wrap">
<div class="head"><div><div class="brand">牛牛速通</div><div class="sub">精密压力测量仪表 · 手机查看</div></div><div id="linkState" class="sub">正在连接...</div></div>
<div class="card"><div class="label">当前压力</div><div class="valueRow"><span id="value" class="value">0.00</span><span id="unit" class="unit">kPa</span></div>
<div class="grid"><div class="item"><span class="label">测量状态</span><b id="status">无数据</b></div><div class="item"><span class="label">数据采集</span><b id="acquiring">已停止</b></div><div class="item"><span class="label">串口连接</span><b id="serial">未连接</b></div><div class="item"><span class="label">更新时间</span><b id="updated">--</b></div></div></div>
<div class="card"><div class="chartTitle"><b>实时压力曲线</b><span>最近 300 个采样点</span></div><canvas id="chart"></canvas></div>
<div class="foot">手机与树莓派需处于同一局域网 · 页面每 0.5 秒更新</div></div>
<script>
const valueEl=document.getElementById('value'),unitEl=document.getElementById('unit'),statusEl=document.getElementById('status'),acqEl=document.getElementById('acquiring'),serialEl=document.getElementById('serial'),updatedEl=document.getElementById('updated'),linkEl=document.getElementById('linkState');
let points=[],unit='kPa';
function stateClass(el,ok){el.className=ok?'ok':'warn'}
async function latest(){try{const r=await fetch('/api/latest',{cache:'no-store'});const d=await r.json();valueEl.textContent=d.hasData?d.displayText:'0.00';unitEl.textContent=d.unit;statusEl.textContent=d.status;acqEl.textContent=d.acquiring?'运行中':'已停止';serialEl.textContent=d.serialOpen?'已连接':'未连接';updatedEl.textContent=d.lastUpdate||'--';stateClass(acqEl,d.acquiring);stateClass(serialEl,d.serialOpen);linkEl.textContent='连接正常';linkEl.className='sub ok'}catch(e){linkEl.textContent='连接中断';linkEl.className='sub offline'}}
async function history(){try{const r=await fetch('/api/history',{cache:'no-store'});const d=await r.json();points=d.points||[];unit=d.unit||'kPa';draw()}catch(e){}}
function draw(){const c=document.getElementById('chart'),dpr=window.devicePixelRatio||1,w=c.clientWidth,h=c.clientHeight;c.width=Math.max(1,w*dpr);c.height=Math.max(1,h*dpr);const x=c.getContext('2d');x.scale(dpr,dpr);x.clearRect(0,0,w,h);x.fillStyle='#f8fafc';x.fillRect(0,0,w,h);const pad={l:48,r:12,t:15,b:28};x.strokeStyle='#dbe3ec';x.lineWidth=1;for(let i=0;i<=4;i++){const y=pad.t+(h-pad.t-pad.b)*i/4;x.beginPath();x.moveTo(pad.l,y);x.lineTo(w-pad.r,y);x.stroke()}if(!points.length){x.fillStyle='#94a3b8';x.font='15px sans-serif';x.textAlign='center';x.fillText('等待压力数据',w/2,h/2);return}let lo=Math.min(...points.map(p=>p.v)),hi=Math.max(...points.map(p=>p.v));if(Math.abs(hi-lo)<1e-9){const d=Math.max(Math.abs(hi)*.1,1);lo-=d;hi+=d}else{const d=(hi-lo)*.12;lo-=d;hi+=d}x.fillStyle='#64748b';x.font='11px sans-serif';x.textAlign='right';for(let i=0;i<=4;i++){const v=hi-(hi-lo)*i/4,y=pad.t+(h-pad.t-pad.b)*i/4;x.fillText(v.toFixed(2),pad.l-5,y+4)}x.fillText(unit,pad.l-5,11);x.strokeStyle='#2563eb';x.lineWidth=2;x.beginPath();points.forEach((p,i)=>{const px=pad.l+(w-pad.l-pad.r)*(points.length===1?0:i/(points.length-1));const py=pad.t+(h-pad.t-pad.b)*(hi-p.v)/(hi-lo);i?x.lineTo(px,py):x.moveTo(px,py)});x.stroke();x.fillStyle='#64748b';x.textAlign='left';x.fillText(points[0].t||'',pad.l,h-8);x.textAlign='right';x.fillText(points[points.length-1].t||'',w-pad.r,h-8)}
window.addEventListener('resize',draw);latest();history();setInterval(latest,500);setInterval(history,1000);
</script></body></html>)HTML");
}

QByteArray MobileWebServer::latestJson() const
{
    QJsonObject object;
    object.insert(QStringLiteral("ok"), true);
    object.insert(QStringLiteral("hasData"), m_latest.hasData);
    object.insert(QStringLiteral("pressureKPa"), m_latest.pressureKPa);
    object.insert(QStringLiteral("displayValue"), displayValue(m_latest.pressureKPa));
    object.insert(QStringLiteral("displayText"), displayText(m_latest.pressureKPa));
    object.insert(QStringLiteral("unit"), PressureProtocol::unitText(m_displayUnit));
    object.insert(QStringLiteral("status"), m_latest.statusText);
    object.insert(QStringLiteral("sequence"), static_cast<qint64>(m_latest.sequence));
    object.insert(QStringLiteral("acquiring"), m_latest.acquiring);
    object.insert(QStringLiteral("serialOpen"), m_latest.serialOpen);
    object.insert(QStringLiteral("lastUpdate"),
                  m_latest.timestamp.isValid()
                      ? m_latest.timestamp.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss.zzz"))
                      : QString());
    return QJsonDocument(object).toJson(QJsonDocument::Compact);
}

QByteArray MobileWebServer::historyJson() const
{
    QJsonArray points;
    for (const MobilePressureSample &sample : m_history) {
        QJsonObject point;
        point.insert(QStringLiteral("t"), sample.timestamp.toString(QStringLiteral("HH:mm:ss")));
        point.insert(QStringLiteral("timestamp"), sample.timestamp.toMSecsSinceEpoch());
        point.insert(QStringLiteral("v"), displayValue(sample.pressureKPa));
        point.insert(QStringLiteral("sequence"), static_cast<qint64>(sample.sequence));
        points.append(point);
    }

    QJsonObject object;
    object.insert(QStringLiteral("ok"), true);
    object.insert(QStringLiteral("unit"), PressureProtocol::unitText(m_displayUnit));
    object.insert(QStringLiteral("count"), points.size());
    object.insert(QStringLiteral("points"), points);
    return QJsonDocument(object).toJson(QJsonDocument::Compact);
}

void MobileWebServer::processRequest(QTcpSocket *socket, const QByteArray &request)
{
    const int lineEnd = request.indexOf("\r\n");
    const QByteArray requestLine = lineEnd >= 0 ? request.left(lineEnd) : request;
    const QList<QByteArray> parts = requestLine.split(' ');
    if (parts.size() < 2 || parts.at(0) != QByteArrayLiteral("GET")) {
        sendResponse(socket, 405, "Method Not Allowed", "text/plain; charset=utf-8",
                     QByteArrayLiteral("Only GET is supported"));
        return;
    }

    QByteArray path = parts.at(1);
    const int queryIndex = path.indexOf('?');
    if (queryIndex >= 0)
        path.truncate(queryIndex);

    if (path == QByteArrayLiteral("/")) {
        sendResponse(socket, 200, "OK", "text/html; charset=utf-8", homePageHtml());
    } else if (path == QByteArrayLiteral("/api/latest")) {
        sendResponse(socket, 200, "OK", "application/json; charset=utf-8", latestJson());
    } else if (path == QByteArrayLiteral("/api/history")) {
        sendResponse(socket, 200, "OK", "application/json; charset=utf-8", historyJson());
    } else if (path == QByteArrayLiteral("/favicon.ico")) {
        sendResponse(socket, 204, "No Content", "image/x-icon", QByteArray());
    } else {
        sendResponse(socket, 404, "Not Found", "text/plain; charset=utf-8",
                     QByteArrayLiteral("Not found"));
    }
}

void MobileWebServer::sendResponse(QTcpSocket *socket, int statusCode,
                                   const QByteArray &reason,
                                   const QByteArray &contentType,
                                   const QByteArray &body) const
{
    if (!socket)
        return;

    QByteArray response;
    response += QByteArrayLiteral("HTTP/1.1 ") + QByteArray::number(statusCode)
                + QByteArrayLiteral(" ") + reason + QByteArrayLiteral("\r\n");
    response += QByteArrayLiteral("Content-Type: ") + contentType + QByteArrayLiteral("\r\n");
    response += QByteArrayLiteral("Content-Length: ") + QByteArray::number(body.size())
                + QByteArrayLiteral("\r\n");
    response += QByteArrayLiteral("Cache-Control: no-store, no-cache, must-revalidate\r\n");
    response += QByteArrayLiteral("Connection: close\r\n");
    response += QByteArrayLiteral("X-Content-Type-Options: nosniff\r\n");
    response += QByteArrayLiteral("\r\n");
    response += body;
    socket->write(response);
    socket->disconnectFromHost();
}

QString MobileWebServer::displayText(double pressureKPa) const
{
    return PressureProtocol::formatFromKPa(pressureKPa, m_displayUnit);
}

double MobileWebServer::displayValue(double pressureKPa) const
{
    return PressureProtocol::convertFromKPa(pressureKPa, m_displayUnit);
}
