#include "network.h"

#include <QSignalSpy>
#include <QtTest>

class Scenarios : public QObject {
    Q_OBJECT
private slots:
    void integration();
    void bindErrorReported();
    void validateFrame();
    void independentAircraft();
};

void Scenarios::integration()
{
    TelemetryModel model;
    MavlinkManager station(model);
    UavSimulator sim;
    QSignalSpy journal(&station, &MavlinkManager::event);
    QSignalSpy result(&station, &MavlinkManager::commandChanged);
    QSignalSpy sent(&sim, &UavSimulator::commandReceived);
    QSignalSpy position(&model, &TelemetryModel::positionChanged);

    QVERIFY(!station.isOpen());                                  // 1
    QVERIFY(!model.connected());
    QVERIFY(station.start(0));                               // 2
    QVERIFY(station.isOpen());
    QVERIFY(!model.connected());
    QVERIFY(sim.start(station.localPort()));                                   // 3
    QTRY_VERIFY_WITH_TIMEOUT(position.size() >= 10, 2000);
    QVERIFY(station.received() >= 10);
    QVERIFY(qAbs(model.latitude() - 55.7522200) < .003);
    QCOMPARE(model.mode(), QStringLiteral("GUIDED"));
    QVERIFY(station.packetsPerSecond() >= 9);
    QVERIFY(station.packetAgeMs() < 150);

    const auto priorPosition = position.size();
    sim.corruptNext();
    QTRY_COMPARE_WITH_TIMEOUT(station.errors(), quint64{1}, 1000); // 4
    QCOMPARE(position.size(), priorPosition);
    QTRY_VERIFY(position.size() > priorPosition);
    const auto previousLoss = station.lost();
    sim.skipTwo();
    QTRY_COMPARE_WITH_TIMEOUT(station.lost(), previousLoss + 2, 1000); // 5

    station.sendTakeoff(80);                                      // 6
    QTRY_COMPARE(sent.size(), 1);
    QCOMPARE(sent.at(0).at(0).toDouble(), 80.0);
    QTRY_COMPARE(result.last().at(0).toString(), QStringLiteral("Команда принята")); // 7

    sim.setSilentAck(true);
    station.sendTakeoff(80);
    QTRY_COMPARE_WITH_TIMEOUT(result.last().at(0).toString(),
                             QStringLiteral("Подтверждение не получено"), 4000); // 8
    QCOMPARE(sent.size(), 4); // первое подтверждение и ровно три попытки без ACK
    sim.setSilentAck(false);
    sim.setFault(true);
    QTRY_VERIFY(model.fault());
    station.sendTakeoff(80);
    QTRY_COMPARE(result.last().at(0).toString(), QStringLiteral("Команда отклонена"));
    sim.setFault(false);

    sim.stop();                                                   // 9
    QTRY_VERIFY_WITH_TIMEOUT(!model.connected(), 4300);
    QVERIFY(model.lastPacket().isValid());
    const auto commands = sent.size();
    station.sendTakeoff(80);
    QCOMPARE(sent.size(), commands);
    QCOMPARE(result.last().at(0).toString(), QStringLiteral("Команда недоступна: нет связи"));

    QVERIFY(sim.start(station.localPort()));                                   // 10
    QTRY_VERIFY_WITH_TIMEOUT(model.connected(), 1000);
    QTRY_VERIFY(!model.fault());
    station.sendTakeoff(80);
    QTRY_COMPARE(sent.size(), commands + 1);
    QTRY_COMPARE(result.last().at(0).toString(), QStringLiteral("Команда принята"));
    QVERIFY(!journal.empty());
}

void Scenarios::independentAircraft()
{
    TelemetryModel model;
    MavlinkManager station(model);
    UavSimulator first;
    UavSimulator second(2);
    QVERIFY(station.start(0));
    QVERIFY(first.start(station.localPort()));
    QVERIFY(second.start(station.localPort()));
    QTRY_COMPARE(station.aircraft().size(), 2);
    QCOMPARE(station.selectedAircraft(), quint16(0x0101));
    QSignalSpy firstCommands(&first, &UavSimulator::commandReceived);
    QSignalSpy secondCommands(&second, &UavSimulator::commandReceived);
    station.selectAircraft(0x0201);
    station.sendTakeoff(60);
    QTRY_COMPARE(secondCommands.size(), 1);
    QCOMPARE(firstCommands.size(), 0);

    const auto loss = station.lost();
    first.skipTwo();
    QTRY_COMPARE(station.lost(), loss + 2);
    first.stop();
    QTRY_VERIFY_WITH_TIMEOUT(!station.aircraft().value(0x0101).online, 4300);
    QVERIFY(station.aircraft().value(0x0201).online);
    QVERIFY(model.connected());
    QVERIFY(first.start(station.localPort()));
    QTRY_VERIFY(station.aircraft().value(0x0101).online);
}

void Scenarios::bindErrorReported()
{
    QUdpSocket occupied;
    QVERIFY(occupied.bind(QHostAddress::LocalHost, quint16(0), QUdpSocket::DontShareAddress));
    TelemetryModel model;
    MavlinkManager station(model);
    QSignalSpy errors(&station, &MavlinkManager::structuredEvent);
    QVERIFY(!station.start(occupied.localPort()));
    QCOMPARE(errors.size(), 1);
    QCOMPARE(errors.first().at(1).toString(), QString("warning"));
    QVERIFY(!errors.first().at(2).toString().isEmpty());
}

void Scenarios::validateFrame()
{
    mavlink_message_t msg{};
    mavlink_status_t status{};
    mavlink_msg_heartbeat_pack_status(1, 1, &status, &msg, MAV_TYPE_QUADROTOR,
        MAV_AUTOPILOT_GENERIC, MAV_MODE_FLAG_GUIDED_ENABLED, 0, MAV_STATE_ACTIVE);
    auto bytes = MavlinkMessageParser::encode(msg);
    mavlink_message_t decoded{};
    QCOMPARE(MavlinkMessageParser::decode(bytes, decoded), QString{});
    QCOMPARE(decoded.msgid + 0, unsigned(MAVLINK_MSG_ID_HEARTBEAT));
    QVERIFY(!MavlinkMessageParser::decode(bytes.chopped(1), decoded).isEmpty());
    bytes[10] = char(bytes.at(10) ^ 1);
    QCOMPARE(MavlinkMessageParser::decode(bytes, decoded), QStringLiteral("Неверная CRC"));
}
QTEST_GUILESS_MAIN(Scenarios)
#include "scenarios.moc"
