#include "network.h"

#include <QNetworkDatagram>
#include <QRandomGenerator>
#include <QtMath>
#include <algorithm>
#include <cmath>
#include <limits>

namespace {
constexpr quint8 StationId = 255;
constexpr quint8 Component = 1;
constexpr int TimeoutMs = 3000;
constexpr char TrueAltitudeName[10] = "TRUE_ALT";

QString ackText(quint8 result)
{
    switch (result) {
    case MAV_RESULT_ACCEPTED: return QStringLiteral("Команда принята");
    case MAV_RESULT_DENIED: return QStringLiteral("Команда отклонена");
    case MAV_RESULT_TEMPORARILY_REJECTED: return QStringLiteral("Команда временно отклонена");
    case MAV_RESULT_UNSUPPORTED: return QStringLiteral("Команда не поддерживается");
    case MAV_RESULT_FAILED: return QStringLiteral("Ошибка выполнения команды");
    case MAV_RESULT_CANCELLED: return QStringLiteral("Команда отменена");
    default: return QStringLiteral("Неизвестный ответ эмулятора");
    }
}
}

void TelemetryModel::markPacket(const QHostAddress &peerAddress, quint16 peerPort, const QDateTime &receivedAt)
{
    peerAddress_ = peerAddress;
    peerPort_ = peerPort;
    lastPacket_ = receivedAt;
}

void TelemetryModel::setConnected(bool connected)
{
    if (connected_ == connected)
        return;
    connected_ = connected;
    emit linkChanged(connected);
}

void TelemetryModel::updateHeartbeat(QString mode, bool fault)
{
    if (fault_ == fault && mode_ == mode)
        return;
    mode_ = std::move(mode);
    fault_ = fault;
    emit heartbeatChanged();
}

void TelemetryModel::updatePosition(double latitude, double longitude, double altitude)
{
    lat_ = latitude;
    lon_ = longitude;
    altitude_ = altitude;
    emit positionChanged();
}

MavlinkManager::MavlinkManager(TelemetryModel &model, QObject *parent)
    : QObject(parent), model_(model)
{
    clock_.start();
    linkTimer_.setInterval(1000);
    connect(this, &MavlinkManager::packetDecoded, &model_.fleet(), &FleetRegistry::onPacket);
    connect(this, &MavlinkManager::telemetryReceived, &model_, &TelemetryModel::receivePosition);
    connect(this, &MavlinkManager::attitudeReceived, &model_, &TelemetryModel::receiveAttitude);
    connect(this, &MavlinkManager::truthReceived, &model_, &TelemetryModel::receiveTruth);
    connect(this, &MavlinkManager::modeReceived, &model_.fleet(), &FleetRegistry::onMode);
    connect(&linkTimer_, &QTimer::timeout, &model_.fleet(), &FleetRegistry::checkTimeouts);
    ackTimer_.setSingleShot(true);
    ackTimer_.setTimerType(Qt::PreciseTimer);
    connect(&socket_, &QUdpSocket::readyRead, this, &MavlinkManager::read);
    connect(&linkTimer_, &QTimer::timeout, this, &MavlinkManager::checkLink);
    connect(&ackTimer_, &QTimer::timeout, this, [this] {
        if (attempts_ < 3 && !commandInProgress_) {
            transmitCommand();
        } else {
            finishCommand(QStringLiteral("Подтверждение не получено"), "error");
        }
    });
}

bool MavlinkManager::start(quint16 port, bool allowEphemeralPort)
{
    if (isOpen())
        return true;
    if (!socket_.bind(QHostAddress::LocalHost, port, QUdpSocket::DontShareAddress)
        && (!allowEphemeralPort || !socket_.bind(QHostAddress::LocalHost, 0, QUdpSocket::DontShareAddress))) {
        const auto reason = QStringLiteral("Не удалось открыть UDP-порт %1: %2").arg(port).arg(socket_.errorString());
        emit event("error", reason);
        emit structuredEvent(0, "warning", reason);
        return false;
    }
    received_ = lost_ = errors_ = 0;
    aircraft_.clear();
    packetTimes_.clear();
    lastPacketAt_ = -1;
    selected_ = 0;
    linkTimer_.start();
    emit portChanged(true);
    emit countersChanged();
    emit fleetChanged();
    emit event("link", QStringLiteral("Открыт UDP-канал 127.0.0.1:%1").arg(socket_.localPort()));
    emit structuredEvent(0, "info", QStringLiteral("Открыт UDP-порт %1").arg(socket_.localPort()));
    return true;
}

void MavlinkManager::stop()
{
    if (!isOpen())
        return;
    socket_.close();
    linkTimer_.stop();
    packetTimes_.clear();
    for (auto &aircraft : aircraft_) {
        aircraft.online = false;
        aircraft.sequence = -1;
    }
    model_.fleet().disconnectAll();
    model_.setConnected(false);
    if (waiting())
        finishCommand(QStringLiteral("Канал закрыт во время ожидания ACK"), "error");
    emit portChanged(false);
    emit countersChanged();
    emit fleetChanged();
    emit event("link", QStringLiteral("UDP-канал закрыт оператором"));
    emit structuredEvent(0, "info", QStringLiteral("UDP-канал закрыт оператором"));
}

qint64 MavlinkManager::packetAgeMs() const
{
    return lastPacketAt_ < 0 ? -1 : clock_.elapsed() - lastPacketAt_;
}

void MavlinkManager::trimPacketTimes(qint64 now)
{
    while (!packetTimes_.isEmpty() && now - packetTimes_.head() >= 1000)
        packetTimes_.dequeue();
}

void MavlinkManager::checkLink()
{
    const qint64 now = clock_.elapsed();
    trimPacketTimes(now);
    bool changed = false;
    for (auto it = aircraft_.begin(); it != aircraft_.end(); ++it) {
        if (!it->online || now - it->heartbeatAt < TimeoutMs)
            continue;
        it->online = false;
        it->sequence = -1;
        changed = true;
        emit event("error", QStringLiteral("Связь потеряна с БПЛА %1/%2: 3 с без HEARTBEAT")
                           .arg(it.key() >> 8).arg(it.key() & 0xff));
        if (it.key() == selected_) {
            model_.setConnected(false);
            if (waiting())
                finishCommand(QStringLiteral("Связь потеряна во время ожидания ACK"), "error");
        }
    }
    if (changed)
        emit fleetChanged();
    emit countersChanged();
}

void MavlinkManager::selectAircraft(quint16 key)
{
    if (key == selected_ || !aircraft_.contains(key))
        return;
    if (waiting())
        finishCommand(QStringLiteral("Ожидание ACK завершено при выборе другого БПЛА"), "warn");
    selected_ = key;
    emit aircraftSelected();
    updateSelected();
    emit fleetChanged();
}

void MavlinkManager::updateSelected()
{
    const auto it = aircraft_.constFind(selected_);
    if (it == aircraft_.cend())
        return;
    model_.selectSystem(quint8(selected_ >> 8));
    model_.markPacket(it->address, it->port, it->lastPacket);
    model_.updateHeartbeat(it->mode, it->fault);
    model_.setConnected(it->online);
    if (it->hasPosition)
        model_.updatePosition(it->latitude, it->longitude, it->altitude);
}

void MavlinkManager::read()
{
    bool changed = false;
    while (socket_.hasPendingDatagrams()) {
        const auto datagram = socket_.receiveDatagram();
        if (!datagram.isValid())
            continue;
        mavlink_message_t message{};
        const auto error = MavlinkMessageParser::decode(datagram.data(), message);
        if (!error.isEmpty()) {
            ++errors_;
            emit event("error", error);
            emit structuredEvent(0, "warning", error);
            continue;
        }

        const qint64 now = clock_.elapsed();
        ++received_;
        lastPacketAt_ = now;
        packetTimes_.enqueue(now);
        const quint16 key = (quint16(message.sysid) << 8) | message.compid;
        const bool heartbeat = message.msgid == MAVLINK_MSG_ID_HEARTBEAT;
        auto it = aircraft_.find(key);
        if (it == aircraft_.end() && !heartbeat)
            continue;
        if (it == aircraft_.end())
            it = aircraft_.insert(key, {});
        auto &aircraft = it.value();
        if (!aircraft.online && !heartbeat)
            continue;
        if (aircraft.online && (aircraft.port != datagram.senderPort()
                             || aircraft.address != datagram.senderAddress()))
            continue;

        changed = true;
        if (heartbeat)
            aircraft.heartbeatAt = now;
        aircraft.lastPacket = QDateTime::currentDateTime();
        if (!aircraft.online) {
            aircraft.address = datagram.senderAddress();
            aircraft.port = datagram.senderPort();
            aircraft.online = true;
            aircraft.hasPosition = false;
            emit event("connected", QStringLiteral("На связи БПЛА %1/%2, %3:%4")
                           .arg(message.sysid).arg(message.compid)
                           .arg(aircraft.address.toString()).arg(aircraft.port));
        }

        emit packetDecoded(message.sysid, message.seq, heartbeat);
        const int sequence = message.seq;
        if (aircraft.sequence < 0) {
            aircraft.sequence = sequence;
        } else {
            const int forward = (sequence - aircraft.sequence + 256) % 256;
            if (forward > 1 && forward < 128) {
                lost_ += forward - 1;
                emit event("warn", QStringLiteral("БПЛА %1/%2: пропуск %3 пакетов")
                               .arg(message.sysid).arg(message.compid).arg(forward - 1));
            }
            if (forward > 0 && forward < 128)
                aircraft.sequence = sequence;
        }

        if (!selected_) {
            selected_ = key;
            model_.selectSystem(message.sysid);
            emit aircraftSelected();
        }
        if (key == selected_) {
            model_.markPacket(aircraft.address, aircraft.port, aircraft.lastPacket);
            model_.setConnected(true);
        }
        handle(key, aircraft, message);
    }
    trimPacketTimes(clock_.elapsed());
    if (changed)
        emit fleetChanged();
    emit countersChanged();
}

void MavlinkManager::handle(quint16 key, AircraftLink &aircraft, const mavlink_message_t &message)
{
    switch (message.msgid) {
    case MAVLINK_MSG_ID_HEARTBEAT: {
        mavlink_heartbeat_t heartbeat{};
        mavlink_msg_heartbeat_decode(&message, &heartbeat);
        const bool fault = heartbeat.system_status == MAV_STATE_CRITICAL;
        if (fault != aircraft.fault)
            emit event(fault ? "error" : "connected",
                       QStringLiteral("БПЛА %1/%2: %3").arg(key >> 8).arg(key & 0xff)
                           .arg(fault ? QStringLiteral("отказ датчика высоты")
                                      : QStringLiteral("датчик высоты восстановлен")));
        if (fault != aircraft.fault)
            emit faultReceived(message.sysid, fault ? QStringLiteral("Отказ датчика высоты")
                                                   : QStringLiteral("Датчик высоты восстановлен"));
        aircraft.fault = fault;
        aircraft.mode = heartbeat.base_mode & MAV_MODE_FLAG_GUIDED_ENABLED ? "GUIDED" : "STANDBY";
        emit modeReceived(message.sysid, aircraft.mode);
        if (key == selected_)
            model_.updateHeartbeat(aircraft.mode, fault);
        break;
    }
    case MAVLINK_MSG_ID_GLOBAL_POSITION_INT: {
        mavlink_global_position_int_t position{};
        mavlink_msg_global_position_int_decode(&message, &position);
        aircraft.latitude = position.lat / 1e7;
        aircraft.longitude = position.lon / 1e7;
        aircraft.altitude = position.relative_alt / 1000.0;
        aircraft.hasPosition = true;
        emit telemetryReceived(message.sysid, position.time_boot_ms,
                               aircraft.latitude, aircraft.longitude, aircraft.altitude);
        break;
    }
    case MAVLINK_MSG_ID_NAMED_VALUE_FLOAT: {
        mavlink_named_value_float_t value{};
        mavlink_msg_named_value_float_decode(&message, &value);
        if (QByteArray(value.name, 8) == "TRUE_ALT") emit truthReceived(message.sysid, value.value);
        break;
    }
    case MAVLINK_MSG_ID_ATTITUDE: {
        mavlink_attitude_t attitude{};
        mavlink_msg_attitude_decode(&message, &attitude);
        emit attitudeReceived(message.sysid, attitude.time_boot_ms,
                              qRadiansToDegrees(double(attitude.rollspeed)),
                              qRadiansToDegrees(double(attitude.roll)));
        break;
    }
    case MAVLINK_MSG_ID_COMMAND_ACK: {
        mavlink_command_ack_t ack{};
        mavlink_msg_command_ack_decode(&message, &ack);
        if (key != selected_ || !waiting() || ack.command != pendingCommand_
            || (ack.target_system && ack.target_system != StationId)
            || (ack.target_component && ack.target_component != Component))
            return;
        if (ack.result == MAV_RESULT_IN_PROGRESS) {
            commandInProgress_ = true;
            ackTimer_.start(TimeoutMs);
            emit commandChanged(QStringLiteral("Команда выполняется"), "warn");
            emit event("cmd", QStringLiteral("Команда выполняется"));
            return;
        }
        finishCommand(ackText(ack.result), ack.result == MAV_RESULT_ACCEPTED ? "ok" : "error");
        break;
    }
    }
}

void MavlinkManager::sendTakeoff(double altitude)
{
    if (waiting())
        return;
    if (!std::isfinite(altitude) || altitude < 10 || altitude > 500) {
        finishCommand(QStringLiteral("Высота должна быть от 10 до 500 м"), "error");
        return;
    }
    sendCommand(MAV_CMD_NAV_TAKEOFF, float(altitude));
}

void MavlinkManager::sendLand()
{
    sendCommand(MAV_CMD_NAV_LAND, 0);
}

void MavlinkManager::sendCommand(quint16 command, float altitude)
{
    if (waiting())
        return;
    if (!isOpen() || !model_.connected()) {
        finishCommand(QStringLiteral("Команда недоступна: нет связи"), "error");
        return;
    }
    pendingCommand_ = command;
    pendingAltitude_ = altitude;
    attempts_ = 0;
    commandInProgress_ = false;
    transmitCommand();
}

void MavlinkManager::transmitCommand()
{
    if (!model_.connected()) {
        finishCommand(QStringLiteral("Команда недоступна: нет связи"), "error");
        return;
    }
    mavlink_message_t packet{};
    const float current = std::numeric_limits<float>::quiet_NaN();
    mavlink_msg_command_long_pack_status(StationId, Component, &encoder_, &packet,
        selected_ >> 8, selected_ & 0xff, pendingCommand_, attempts_,
        0, 0, 0, current, current, current, pendingAltitude_);
    const auto bytes = MavlinkMessageParser::encode(packet);
    if (socket_.writeDatagram(bytes, model_.peerAddress(), model_.peerPort()) != bytes.size()) {
        finishCommand(QStringLiteral("Ошибка отправки UDP-датаграммы"), "error");
        return;
    }

    ++attempts_;
    ackTimer_.start(1000);
    emit commandChanged(QStringLiteral("Ожидание ACK · попытка %1/3").arg(attempts_), "warn");
    const auto command = pendingCommand_ == MAV_CMD_NAV_TAKEOFF
        ? QStringLiteral("MAV_CMD_NAV_TAKEOFF, %1 м").arg(pendingAltitude_)
        : QStringLiteral("MAV_CMD_NAV_LAND");
    emit structuredEvent(quint8(selected_ >> 8), "info", QStringLiteral("%1; попытка %2/3").arg(command).arg(attempts_));
    emit event("cmd", QStringLiteral("БПЛА %1/%2 · %3 · попытка %4/3")
                           .arg(selected_ >> 8).arg(selected_ & 0xff).arg(command).arg(attempts_));
}

void MavlinkManager::finishCommand(const QString &message, const QString &tone)
{
    ackTimer_.stop();
    pendingCommand_ = 0;
    emit commandChanged(message, tone);
    emit structuredEvent(quint8(selected_ >> 8), tone == "error" ? "warning" : "info", message);
    emit event(tone, message);
}

UavSimulator::UavSimulator(quint8 systemId, QObject *parent)
    : QObject(parent), systemId_(systemId)
{
    timer_.setInterval(100);
    timer_.setTimerType(Qt::PreciseTimer);
    connect(&socket_, &QUdpSocket::readyRead, this, &UavSimulator::read);
    connect(&timer_, &QTimer::timeout, this, &UavSimulator::tick);
}

bool UavSimulator::start(quint16 port)
{
    if (running())
        return true;
    stationPort_ = port;
    if (!socket_.bind(QHostAddress::LocalHost, 0)) {
        emit event(QStringLiteral("Ошибка открытия сокета: %1").arg(socket_.errorString()));
        return false;
    }
    encoder_ = {};
    tick_ = 0;
    sent_ = 0;
    altitude_ = 0;
    drift_ = 0;
    targetAltitude_ = 36;
    uptime_.start();
    timer_.start();
    emit stateChanged();
    emit event(QStringLiteral("Поток MAVLink запущен"));
    sendHeartbeat();
    return true;
}

void UavSimulator::stop()
{
    if (!running())
        return;
    timer_.stop();
    socket_.close();
    corrupt_ = skip_ = false;
    emit stateChanged();
    emit event(QStringLiteral("Передача остановлена"));
}

bool UavSimulator::transmit(const mavlink_message_t &message, bool position)
{
    auto bytes = MavlinkMessageParser::encode(message);
    if (position && corrupt_) {
        bytes[10] = char(bytes.at(10) ^ 1);
        corrupt_ = false;
        emit event(QStringLiteral("Отправлен пакет с повреждённой CRC"));
    }
    return socket_.writeDatagram(bytes, QHostAddress::LocalHost, stationPort_) == bytes.size();
}

void UavSimulator::sendHeartbeat()
{
    mavlink_message_t message{};
    mavlink_msg_heartbeat_pack_status(systemId_, Component, &encoder_, &message, MAV_TYPE_QUADROTOR,
        MAV_AUTOPILOT_GENERIC, MAV_MODE_FLAG_GUIDED_ENABLED, 0, fault_ ? MAV_STATE_CRITICAL : MAV_STATE_ACTIVE);
    transmit(message);
}

void UavSimulator::tick()
{
    if (skip_) {
        encoder_.current_tx_seq += 2;
        skip_ = false;
        emit event(QStringLiteral("Пропущены два номера последовательности"));
    }
    altitude_ += std::clamp(targetAltitude_ - altitude_, -0.1, 0.1);
    const double phase = tick_ * 0.045;
    const double latitude = 55.752220 + (systemId_ % 4) * .00020 + .00075 * std::sin(phase);
    const double longitude = 37.615560 + .00135 * (1 - std::cos(phase));
    mavlink_message_t message{};
    // Истинная высота идёт отдельным стандартным MAVLink-сообщением.
    mavlink_msg_named_value_float_pack_status(systemId_, Component, &encoder_, &message,
        quint32(uptime_.elapsed()), TrueAltitudeName, float(altitude_));
    transmit(message);
    const double measured = altitude_ + (QRandomGenerator::global()->generateDouble() - .5) * 2.0;
    const auto altitudeMm = qRound(measured * 1000);
    mavlink_msg_global_position_int_pack_status(systemId_, Component, &encoder_, &message,
        quint32(uptime_.elapsed()), qRound(latitude * 1e7), qRound(longitude * 1e7),
        altitudeMm + 156000, altitudeMm,
        0, 0, 0, 0);
    if (transmit(message, true))
        emit telemetrySent(altitude_, ++sent_);
    // Угол и угловая скорость в MAVLink передаются в радианах.
    const double t = tick_ * .1;
    const double trueRoll = 8.0 * std::sin(.4 * t);
    drift_ += .001;
    const double gyroRate = 3.2 * std::cos(.4 * t) + drift_;
    const double accelAngle = trueRoll + (QRandomGenerator::global()->generateDouble() - .5) * 4;
    mavlink_msg_attitude_pack_status(systemId_, Component, &encoder_, &message,
        quint32(uptime_.elapsed()), float(qDegreesToRadians(accelAngle)), 0, 0,
        float(qDegreesToRadians(gyroRate)), 0, 0);
    transmit(message);
    if (++tick_ % 10 == 0)
        sendHeartbeat();
}

void UavSimulator::read()
{
    while (socket_.hasPendingDatagrams()) {
        const auto datagram = socket_.receiveDatagram();
        if (!datagram.isValid() || datagram.senderPort() != stationPort_)
            continue;
        mavlink_message_t packet{};
        if (!MavlinkMessageParser::decode(datagram.data(), packet).isEmpty()
            || packet.msgid != MAVLINK_MSG_ID_COMMAND_LONG || packet.sysid != StationId)
            continue;
        mavlink_command_long_t command{};
        mavlink_msg_command_long_decode(&packet, &command);
        if (command.target_system != systemId_ || command.target_component != Component)
            continue;
        emit commandReceived(command.param7);
        if (silentAck_) {
            emit event(QStringLiteral("Команда получена, ACK подавлен"));
            continue;
        }
        quint8 result = MAV_RESULT_UNSUPPORTED;
        if (command.command == MAV_CMD_NAV_TAKEOFF || command.command == MAV_CMD_NAV_LAND) {
            const bool validAltitude = std::isfinite(command.param7)
                && command.param7 >= 10 && command.param7 <= 500;
            result = fault_ || (command.command == MAV_CMD_NAV_TAKEOFF && !validAltitude)
                ? MAV_RESULT_DENIED : MAV_RESULT_ACCEPTED;
            if (result == MAV_RESULT_ACCEPTED)
                targetAltitude_ = command.command == MAV_CMD_NAV_LAND ? 0 : command.param7;
        }

        mavlink_message_t response{};
        mavlink_msg_command_ack_pack_status(systemId_, Component, &encoder_, &response,
            command.command, result, 0, 0, packet.sysid, packet.compid);
        transmit(response);
        emit event(QStringLiteral("COMMAND_ACK: %1").arg(ackText(result)));
    }
}
