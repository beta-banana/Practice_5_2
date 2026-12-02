#pragma once
#include <QObject>
#include <QMap>
#include <QElapsedTimer>
#include <QDateTime>
class FleetRegistry : public QObject {
    Q_OBJECT
public:
    explicit FleetRegistry(QObject *parent = nullptr);
    QList<quint8> ids() const { return fleet_.keys(); }
    bool online(quint8 id) const { return fleet_.value(id).online; }
    quint64 received(quint8 id) const { return fleet_.value(id).received; }
    quint64 lost(quint8 id) const { return fleet_.value(id).lost; }
    QDateTime lastPacket(quint8 id) const { return fleet_.value(id).lastPacket; }
    double latitude(quint8 id) const { return fleet_.value(id).lat; }
    double longitude(quint8 id) const { return fleet_.value(id).lon; }
    double altitude(quint8 id) const { return fleet_.value(id).alt; }
    bool hasPosition(quint8 id) const { return fleet_.value(id).hasPosition; }
public slots:
    void onPacket(quint8 sysid, quint8 seq, bool heartbeat);
    void onTelemetry(quint8 sysid, double lat, double lon, double alt);
    void onMode(quint8 sysid, const QString &mode);
    void checkTimeouts();
    void disconnectAll();
signals:
    void vehicleAppeared(quint8 sysid);
    void vehicleUpdated(quint8 sysid, double lat, double lon, double alt);
    void vehicleLost(quint8 sysid);
    void flightModeChanged(quint8 sysid, const QString &mode);
    void changed();
private:
    struct VehicleState {
        bool online = false, hasPosition = false;
        qint64 heartbeatAt = -1;
        QDateTime lastPacket;
        double lat = 0, lon = 0, alt = 0;
        int seq = -1;
        quint64 received = 0, lost = 0;
        QString mode;
    };
    QMap<quint8, VehicleState> fleet_;
    QElapsedTimer clock_;
};
