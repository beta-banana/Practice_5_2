#include "flightlogger.h"
#include <QSaveFile>
#include <QTextStream>
namespace {
QString csvField(QString s) {
    if (s.contains(';') || s.contains('"') || s.contains('\n') || s.contains('\r')) {
        s.replace("\"", "\"\"");
        return '"' + s + '"';
    }
    return s;
}
}
void FlightLogger::onTelemetry(quint8 id, double lat, double lon, double alt) {
    latest_[id] = {lat, lon, alt}; // История журнала содержит события, а не каждый пакет 10 Гц.
}
void FlightLogger::onAppeared(quint8 id) { writeEvent(id, "info", QStringLiteral("БПЛА подключён")); }
void FlightLogger::onLost(quint8 id) { writeEvent(id, "critical", QStringLiteral("Связь потеряна: Offline")); }
void FlightLogger::onMode(quint8 id, const QString &mode) { writeEvent(id, "info", QStringLiteral("Режим: %1").arg(mode)); }
void FlightLogger::onFault(quint8 id, const QString &reason) { writeEvent(id, "warning", reason); }
void FlightLogger::writeEvent(quint8 id, const QString &severity, const QString &message) {
    const LogRecord record{QDateTime::currentDateTime(), severity, id, message};
    records_.append(record);
    emit recordAdded(record);
}
bool FlightLogger::saveToFile(const QString &path) const {
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) return false;
    QTextStream stream(&file);
    stream.setEncoding(QStringConverter::Utf8);
    stream << QStringLiteral("время;серьёзность;sysid;сообщение\n");
    for (const auto &record : records_) {
        stream << record.timestamp.toString(Qt::ISODateWithMs) << ';'
               << csvField(record.severity) << ';' << record.sysid << ';'
               << csvField(record.message) << '\n';
    }
    stream.flush();
    return stream.status() == QTextStream::Ok && file.commit();
}
