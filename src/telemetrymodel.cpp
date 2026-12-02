#include "network.h"
#include <cmath>
#include <limits>
TelemetryModel::TelemetryModel(QObject *parent) : QObject(parent) {
    connect(this, &TelemetryModel::telemetryChanged, &fleet_, &FleetRegistry::onTelemetry);
    connect(&fleet_, &FleetRegistry::flightModeChanged, this, &TelemetryModel::flightModeChanged);
    connect(&fleet_, &FleetRegistry::vehicleAppeared, this, [this](quint8 id) {
        filters_.remove(id);
    });
}
void TelemetryModel::setFilterType(FilterType type) {
    if (type < NoFilter || type > Kalman || type == filterType_) return;
    filterType_ = type;
    emit filterChanged();
}
void TelemetryModel::setAlpha(double alpha) {
    if (!std::isfinite(alpha) || alpha < .05 || alpha > 1) return;
    alpha_ = alpha;
    for (auto &f : filters_) f.exponential.setAlpha(alpha);
}
void TelemetryModel::receiveTruth(quint8 id, double altitude) {
    auto &f = filters_[id]; f.truth = altitude; f.hasTruth = true;
}
void TelemetryModel::receivePosition(quint8 id, quint32 timestamp, double lat, double lon, double raw) {
    auto &f = filters_[id];
    double dt = f.hasPositionTime ? quint32(timestamp - f.positionTime) / 1000.0 : .1;
    if (dt <= 0 || dt > 2) dt = .1;
    f.hasPositionTime = true; f.positionTime = timestamp;
    f.exponential.setAlpha(alpha_);
    f.raw = raw; f.exp = f.exponential.update(raw); f.kal = f.kalman.update(raw, dt);
    if (f.hasTruth) {
        f.rawSq += std::pow(raw - f.truth, 2);
        f.expSq += std::pow(f.exp - f.truth, 2);
        f.kalSq += std::pow(f.kal - f.truth, 2);
        ++f.count;
    }
    double rawRms = std::numeric_limits<double>::quiet_NaN();
    double expRms = rawRms, kalRms = rawRms;
    if (f.count) {
        rawRms = std::sqrt(f.rawSq / f.count);
        expRms = std::sqrt(f.expSq / f.count);
        kalRms = std::sqrt(f.kalSq / f.count);
    }
    emit filteredSample(id, raw, f.exp, f.kal, rawRms, expRms, kalRms);
    const double filtered = filterType_ == NoFilter ? raw : filterType_ == Exponential ? f.exp : f.kal;
    emit telemetryChanged(id, lat, lon, filtered);
    if (id == selectedSystem_) updatePosition(lat, lon, filtered);
}
void TelemetryModel::receiveAttitude(quint8 id, quint32 timestamp, double gyroRate, double accelAngle) {
    auto &f = filters_[id];
    double dt = f.hasAttitudeTime ? quint32(timestamp - f.attitudeTime) / 1000.0 : .1;
    if (dt <= 0 || dt > 2) dt = .1;
    f.attitudeTime = timestamp; f.hasAttitudeTime = true;
    f.gyroAngle += gyroRate * dt;
    const double angle = f.complementary.update(gyroRate, accelAngle, dt);
    emit rollSample(id, f.gyroAngle, accelAngle, angle);
}
