#ifndef USBSTORAGEMANAGER_H
#define USBSTORAGEMANAGER_H

#include "ExportTypes.h"

#include <QVector>

namespace PressureExport {

class UsbStorageManager
{
public:
    static QVector<UsbVolumeInfo> mountedUsbVolumes();
    static bool safelyUnmount(const UsbVolumeInfo &volume, QString *error = nullptr);
    static QString formatBytes(qint64 bytes);
};

} // namespace PressureExport

#endif // USBSTORAGEMANAGER_H