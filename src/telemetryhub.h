#pragma once
#include <QObject>
#include <QWebSocketServer>
class TelemetryHub : public QObject {
    Q_OBJECT
public:
    explicit TelemetryHub(QObject *parent = nullptr);
    bool start(quint16 port = 8765);
    quint16 port() const { return server_.serverPort(); }
public slots:
    void publish(quint8 sysid, double lat, double lon, double alt);
signals:
    void broadcast(quint8 sysid, double lat, double lon, double alt);
    void errorOccurred(const QString &reason);
private:
    QWebSocketServer server_;
};
