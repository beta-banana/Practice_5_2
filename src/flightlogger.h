#pragma once
#include <QObject>
#include <QDateTime>
#include <QMap>
#include <QVector>
struct LogRecord {
    QDateTime timestamp;
    QString severity;
    quint8 sysid;
    QString message;
};
Q_DECLARE_METATYPE(LogRecord)
class FlightLogger : public QObject {
    Q_OBJECT
public:
    explicit FlightLogger(QObject *parent = nullptr) : QObject(parent) {}
    bool saveToFile(const QString &path) const;
public slots:
    void onTelemetry(quint8 sysid, double lat, double lon, double alt);
    void onAppeared(quint8 sysid);
    void onLost(quint8 sysid);
    void onMode(quint8 sysid, const QString &mode);
    void onFault(quint8 sysid, const QString &reason);
    void writeEvent(quint8 sysid, const QString &severity, const QString &message);
signals:
    void recordAdded(const LogRecord &record);
private:
    QVector<LogRecord> records_;
    struct Position { double lat, lon, alt; };
    QMap<quint8, Position> latest_;
};
