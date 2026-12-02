#pragma once

#include "mavlinkmessageparser.h"
#include "fleetregistry.h"
#include "altitudefilter.h"
#include "kalmanfilter1d.h"
#include "complementaryfilter.h"

#include <QDateTime>
#include <QElapsedTimer>
#include <QTimer>
#include <QMap>
#include <QQueue>
#include <QUdpSocket>

class TelemetryModel final : public QObject {
    Q_OBJECT
public:
    explicit TelemetryModel(QObject *parent = nullptr);
    bool connected() const { return connected_; }
    bool fault() const { return fault_; }
    double latitude() const { return lat_; }
    double longitude() const { return lon_; }
    double altitude() const { return altitude_; }
    QString mode() const { return mode_; }
    QDateTime lastPacket() const { return lastPacket_; }
    QHostAddress peerAddress() const { return peerAddress_; }
    quint16 peerPort() const { return peerPort_; }

    enum FilterType { NoFilter, Exponential, Kalman };
    FleetRegistry &fleet() { return fleet_; }
    FilterType filterType() const { return filterType_; }
    void setFilterType(FilterType type);
    void setAlpha(double alpha);
    void selectSystem(quint8 sysid) { selectedSystem_ = sysid; }
    void receivePosition(quint8 sysid, quint32 timestampMs, double lat, double lon, double raw);
    void receiveTruth(quint8 sysid, double altitude);
    void receiveAttitude(quint8 sysid, quint32 timestampMs, double gyroRate, double accelAngle);
    void markPacket(const QHostAddress &peerAddress, quint16 peerPort, const QDateTime &receivedAt);
    void setConnected(bool connected);
    void updateHeartbeat(QString mode, bool fault);
    void updatePosition(double latitude, double longitude, double altitude);

signals:
    void linkChanged(bool connected);
    void heartbeatChanged();
    void positionChanged();
    void filteredSample(quint8 sysid, double raw, double exponential, double kalman,
                        double rawRms, double exponentialRms, double kalmanRms);
    void rollSample(quint8 sysid, double gyroAngle, double accelAngle, double filteredAngle);
    void telemetryChanged(quint8 sysid, double lat, double lon, double alt);
    void flightModeChanged(quint8 sysid, const QString &mode);
    void filterChanged();

private:
    struct Filters {
        AltitudeFilter exponential;
        KalmanFilter1D kalman;
        ComplementaryFilter complementary;
        quint32 positionTime = 0, attitudeTime = 0;
        bool hasPositionTime = false, hasAttitudeTime = false, hasTruth = false;
        double raw = 0, exp = 0, kal = 0, truth = 0, gyroAngle = 0;
        double rawSq = 0, expSq = 0, kalSq = 0;
        quint64 count = 0;
    };
    FleetRegistry fleet_;
    QMap<quint8, Filters> filters_;
    FilterType filterType_ = Exponential;
    double alpha_ = .2;
    quint8 selectedSystem_ = 0;
    bool connected_ = false;
    bool fault_ = false;
    double lat_ = 0;
    double lon_ = 0;
    double altitude_ = 0;
    QString mode_ = QStringLiteral("—");
    QDateTime lastPacket_;
    QHostAddress peerAddress_;
    quint16 peerPort_ = 0;
};

struct AircraftLink {
    QHostAddress address;
    quint16 port = 0;
    QDateTime lastPacket;
    qint64 heartbeatAt = -1;
    int sequence = -1;
    bool online = false;
    bool fault = false;
    QString mode;
    bool hasPosition = false;
    double latitude = 0;
    double longitude = 0;
    double altitude = 0;
};

class MavlinkManager final : public QObject {
    Q_OBJECT
public:
    explicit MavlinkManager(TelemetryModel &model, QObject *parent = nullptr);
    bool start(quint16 port = 14540, bool allowEphemeralPort = false);
    void stop();
    bool isOpen() const { return socket_.state() == QAbstractSocket::BoundState; }
    quint16 localPort() const { return socket_.localPort(); }
    bool waiting() const { return pendingCommand_ != 0; }
    quint64 received() const { return received_; }
    quint64 lost() const { return lost_; }
    quint64 errors() const { return errors_; }
    int packetsPerSecond() const { return int(packetTimes_.size()); }
    qint64 packetAgeMs() const;
    const QMap<quint16, AircraftLink> &aircraft() const { return aircraft_; }
    quint16 selectedAircraft() const { return selected_; }

public slots:
    void sendTakeoff(double altitude);
    void sendLand();
    void selectAircraft(quint16 key);

signals:
    void portChanged(bool open);
    void countersChanged();
    void packetDecoded(quint8 sysid, quint8 seq, bool heartbeat);
    void telemetryReceived(quint8 sysid, quint32 timestampMs, double lat, double lon, double altitude);
    void truthReceived(quint8 sysid, double altitude);
    void attitudeReceived(quint8 sysid, quint32 timestampMs, double gyroRate, double accelAngle);
    void modeReceived(quint8 sysid, const QString &mode);
    void faultReceived(quint8 sysid, const QString &reason);
    void structuredEvent(quint8 sysid, const QString &severity, const QString &message);
    void fleetChanged();
    void aircraftSelected();
    void event(const QString &category, const QString &message);
    void commandChanged(const QString &message, const QString &tone);

private:
    void read();
    void handle(quint16 key, AircraftLink &aircraft, const mavlink_message_t &message);
    void updateSelected();
    void transmitCommand();
    void trimPacketTimes(qint64 now);
    void sendCommand(quint16 command, float altitude);
    void finishCommand(const QString &message, const QString &tone);
    void checkLink();

    TelemetryModel &model_;
    QUdpSocket socket_;
    QTimer linkTimer_;
    QTimer ackTimer_;
    QElapsedTimer clock_;
    QMap<quint16, AircraftLink> aircraft_;
    QQueue<qint64> packetTimes_;
    qint64 lastPacketAt_ = -1;
    quint16 selected_ = 0;
    mavlink_status_t encoder_{};
    quint16 pendingCommand_ = 0;
    float pendingAltitude_ = 0;
    int attempts_ = 0;
    bool commandInProgress_ = false;
    quint64 received_ = 0;
    quint64 lost_ = 0;
    quint64 errors_ = 0;
};

class UavSimulator final : public QObject {
    Q_OBJECT
public:
    explicit UavSimulator(quint8 systemId = 1, QObject *parent = nullptr);
    bool start(quint16 port = 14540);
    void stop();
    void setDestinationPort(quint16 port) { stationPort_ = port; }
    quint16 destinationPort() const { return stationPort_; }
    void setSilentAck(bool silent) { silentAck_ = silent; }
    void setFault(bool fault) { fault_ = fault; }
    void corruptNext() { corrupt_ = true; }
    void skipTwo() { skip_ = true; }
    double altitude() const { return altitude_; }
    quint16 localPort() const { return socket_.localPort(); }
    bool running() const { return timer_.isActive(); }

signals:
    void stateChanged();
    void telemetrySent(double altitude, quint64 count);
    void commandReceived(double altitude);
    void event(const QString &message);

private:
    void tick();
    void sendHeartbeat();
    void read();
    bool transmit(const mavlink_message_t &message, bool position = false);

    QUdpSocket socket_;
    QTimer timer_;
    QElapsedTimer uptime_;
    mavlink_status_t encoder_{};
    quint16 stationPort_ = 14540;
    quint8 systemId_;
    quint64 sent_ = 0;
    int tick_ = 0;
    bool fault_ = false;
    bool silentAck_ = false;
    bool corrupt_ = false;
    bool skip_ = false;
    double altitude_ = 0;
    double targetAltitude_ = 36;
    double drift_ = 0;
};
