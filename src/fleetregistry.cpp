#include "fleetregistry.h"
FleetRegistry::FleetRegistry(QObject *parent) : QObject(parent) { clock_.start(); }
void FleetRegistry::onPacket(quint8 id, quint8 seq, bool heartbeat) {
    if (!fleet_.contains(id) && !heartbeat) return;
    auto &s = fleet_[id];
    if (!s.online && !heartbeat) return;
    const bool appeared = !s.online;
    if (appeared) { s.online = true; s.seq = -1; s.hasPosition = false; }
    if (heartbeat) s.heartbeatAt = clock_.elapsed();
    ++s.received;
    s.lastPacket = QDateTime::currentDateTime();
    if (s.seq >= 0) {
        const int forward = (int(seq) - s.seq + 256) % 256;
        if (forward > 1 && forward < 128) s.lost += forward - 1;
        if (forward > 0 && forward < 128) s.seq = seq;
    } else s.seq = seq;
    if (appeared) emit vehicleAppeared(id);
    emit changed();
}
void FleetRegistry::onTelemetry(quint8 id, double lat, double lon, double alt) {
    auto it = fleet_.find(id);
    if (it == fleet_.end() || !it->online) return;
    it->lat = lat; it->lon = lon; it->alt = alt; it->hasPosition = true;
    emit vehicleUpdated(id, lat, lon, alt);
    emit changed();
}
void FleetRegistry::onMode(quint8 id, const QString &mode) {
    auto it = fleet_.find(id);
    if (it == fleet_.end() || it->mode == mode) return;
    it->mode = mode;
    emit flightModeChanged(id, mode);
}
void FleetRegistry::checkTimeouts() {
    for (auto it = fleet_.begin(); it != fleet_.end(); ++it) {
        if (it->online && clock_.elapsed() - it->heartbeatAt >= 3000) {
            it->online = false; it->seq = -1;
            emit vehicleLost(it.key());
            emit changed();
        }
    }
}
void FleetRegistry::disconnectAll() {
    for (auto it = fleet_.begin(); it != fleet_.end(); ++it) {
        if (!it->online) continue;
        it->online = false; it->seq = -1;
        emit vehicleLost(it.key());
    }
    emit changed();
}
