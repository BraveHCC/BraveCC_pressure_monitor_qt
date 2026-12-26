#ifndef PRESSURESAMPLE_H
#define PRESSURESAMPLE_H

#include <QtGlobal>

namespace PressureRecord {

enum SourceType {
    SourceSerial = 0,
    SourceSimulator = 1
};

enum AlarmLevel {
    AlarmNone = 0,
    AlarmOverrange = 1,
    AlarmCritical = 2,
    AlarmInvalid = 3
};

struct PressureSample
{
    qint64 timestampMs = 0;
    quint64 sequence = 0;

    double rawPressureKPa = 0.0;
    double pressureKPa = 0.0;
    double fullScaleKPa = 0.0;
    double percentageFS = 0.0;
    double tareOffsetKPa = 0.0;

    int displayUnit = 1;
    int alarmLevel = AlarmNone;
    int dataQuality = 0;
    int sourceType = SourceSerial;
    int serialConnected = 0;
    int overload = 0;
};

} // namespace PressureRecord

#endif // PRESSURESAMPLE_H
