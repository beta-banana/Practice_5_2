#include "telemetryhub.h"
#include <QWebSocket>
#include <QJsonDocument>
#include <QJsonObject>
TelemetryHub::TelemetryHub(QObject *parent)
    : QObject(parent), server_("Practice 5 telemetry", QWebSocketServer::NonSecureMode, this) {
    connect(&server_, &QWebSocketServer::newConnection, this, [this] {
        while (server_.hasPendingConnections()) {
            auto *socket = server_.nextPendingConnection();
            socket->setParent(this);
            connect(this, &TelemetryHub::broadcast, socket,
                [socket](quint8 id, double lat, double lon, double alt) {
                    const QJsonObject obj{{"sysid", int(id)}, {"lat", lat}, {"lon", lon}, {"alt", alt}};
                    socket->sendTextMessage(QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact)));
                });
            connect(socket, &QWebSocket::disconnected, socket, &QObject::deleteLater);
        }
    });
}
bool TelemetryHub::start(quint16 port) {
    if (server_.isListening()) return true;
    if (server_.listen(QHostAddress::LocalHost, port)) return true;
    emit errorOccurred(QStringLiteral("Не удалось открыть WebSocket: %1").arg(server_.errorString()));
    return false;
}
void TelemetryHub::publish(quint8 id, double lat, double lon, double alt) {
    emit broadcast(id, lat, lon, alt);
}
