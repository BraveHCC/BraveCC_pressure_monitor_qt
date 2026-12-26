#include "UsbStorageManager.h"

#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QStorageInfo>

namespace PressureExport {

namespace {

bool looksLikeUsbVolume(const QStorageInfo &storage)
{
    const QString root = QDir::cleanPath(storage.rootPath());
    const QString device = QString::fromLocal8Bit(storage.device());

    if (root == QStringLiteral("/") || root.isEmpty())
        return false;
    if (root.startsWith(QStringLiteral("/media/"))
        || root.startsWith(QStringLiteral("/run/media/")))
        return true;

    static const QRegularExpression usbBlockDevice(
        QStringLiteral("^/dev/sd[a-z](?:[0-9]+)?$"));
    return usbBlockDevice.match(device).hasMatch();
}

QString processErrorText(QProcess &process)
{
    QString text = QString::fromLocal8Bit(process.readAllStandardError()).trimmed();
    if (text.isEmpty())
        text = QString::fromLocal8Bit(process.readAllStandardOutput()).trimmed();
    return text;
}

} // namespace

QVector<UsbVolumeInfo> UsbStorageManager::mountedUsbVolumes()
{
    QVector<UsbVolumeInfo> volumes;
    const QList<QStorageInfo> mounted = QStorageInfo::mountedVolumes();
    for (QStorageInfo storage : mounted) {
        storage.refresh();
        if (!storage.isValid() || !storage.isReady() || !looksLikeUsbVolume(storage))
            continue;

        UsbVolumeInfo info;
        info.devicePath = QString::fromLocal8Bit(storage.device());
        info.mountPath = QDir::cleanPath(storage.rootPath());
        info.label = storage.name();
        if (info.label.trimmed().isEmpty())
            info.label = QFileInfo(info.mountPath).fileName();
        if (info.label.trimmed().isEmpty())
            info.label = info.devicePath;
        info.fileSystem = QString::fromLocal8Bit(storage.fileSystemType());
        info.bytesTotal = storage.bytesTotal();
        info.bytesAvailable = storage.bytesAvailable();
        info.readOnly = storage.isReadOnly();
        volumes.append(info);
    }
    return volumes;
}

bool UsbStorageManager::safelyUnmount(const UsbVolumeInfo &volume, QString *error)
{
    if (volume.devicePath.isEmpty() || !volume.devicePath.startsWith(QStringLiteral("/dev/"))) {
        if (error)
            *error = QStringLiteral("U盘设备路径无效，无法安全移除。");
        return false;
    }

    QProcess::execute(QStringLiteral("sync"), QStringList());

    QProcess process;
    process.start(QStringLiteral("udisksctl"),
                  QStringList() << QStringLiteral("unmount")
                                << QStringLiteral("-b")
                                << volume.devicePath);
    if (!process.waitForStarted(3000)) {
        if (error)
            *error = QStringLiteral("无法启动 udisksctl，请确认系统已安装 UDisks2。");
        return false;
    }
    if (!process.waitForFinished(15000)) {
        process.kill();
        process.waitForFinished();
        if (error)
            *error = QStringLiteral("安全移除超时，请稍后重试。");
        return false;
    }
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
        if (error) {
            const QString details = processErrorText(process);
            *error = details.isEmpty()
                         ? QStringLiteral("U盘卸载失败。")
                         : QStringLiteral("U盘卸载失败：%1").arg(details);
        }
        return false;
    }
    return true;
}

QString UsbStorageManager::formatBytes(qint64 bytes)
{
    const double value = qMax<qint64>(0, bytes);
    const double gib = value / (1024.0 * 1024.0 * 1024.0);
    if (gib >= 1.0)
        return QStringLiteral("%1 GB").arg(QString::number(gib, 'f', 1));
    const double mib = value / (1024.0 * 1024.0);
    return QStringLiteral("%1 MB").arg(QString::number(mib, 'f', 1));
}

} // namespace PressureExport