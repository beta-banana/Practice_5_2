#include "telemetryhub.h"
#include "flightlogger.h"
#include "network.h"
#include <QWebSocket>
#include <QSignalSpy>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QFile>
#include <QtTest>
#include <cmath>
class Publication : public QObject {
 Q_OBJECT
private slots:
 void jsonForTwoVehicles() {
   TelemetryHub hub; QVERIFY(hub.start(0));
   QWebSocket client;
   QSignalSpy opened(&client,&QWebSocket::connected), messages(&client,&QWebSocket::textMessageReceived);
   client.open(QUrl(QString("ws://127.0.0.1:%1").arg(hub.port())));
   QTRY_COMPARE(opened.size(),1);
   hub.publish(1,55.75,37.61,80); hub.publish(2,55.76,37.62,60);
   QTRY_COMPARE(messages.size(),2);
   auto first=QJsonDocument::fromJson(messages.at(0).at(0).toString().toUtf8()).object();
   QCOMPARE(first.value("sysid").toInt(),1); QCOMPARE(first.value("alt").toDouble(),80.0);
   QCOMPARE(first.value("lat").toDouble(),55.75); QCOMPARE(first.value("lon").toDouble(),37.61);
   auto second=QJsonDocument::fromJson(messages.at(1).at(0).toString().toUtf8()).object();
   QCOMPARE(second.value("sysid").toInt(),2);
   client.close(); QTest::qWait(50); hub.publish(1,0,0,0);
 }
 void udpToWebsocket() {
   TelemetryModel model; MavlinkManager manager(model);
   TelemetryHub hub; UavSimulator first(1),second(2); FlightLogger log;
   connect(&model.fleet(),&FleetRegistry::vehicleAppeared,&log,&FlightLogger::onAppeared);
   connect(&model,&TelemetryModel::flightModeChanged,&log,&FlightLogger::onMode);
   connect(&manager,&MavlinkManager::structuredEvent,&log,&FlightLogger::writeEvent);
   connect(&model.fleet(),&FleetRegistry::vehicleUpdated,&hub,&TelemetryHub::publish);
   QVERIFY(manager.start(0)); QVERIFY(hub.start(0));
   QWebSocket client; QSignalSpy opened(&client,&QWebSocket::connected),messages(&client,&QWebSocket::textMessageReceived);
   client.open(QUrl(QString("ws://127.0.0.1:%1").arg(hub.port())));QTRY_COMPARE(opened.size(),1);
   QVERIFY(first.start(manager.localPort()));QVERIFY(second.start(manager.localPort()));
   QTRY_VERIFY(messages.size()>=20);
   QSet<int> ids;
   for(const auto &record:messages) {
     auto obj=QJsonDocument::fromJson(record.at(0).toString().toUtf8()).object();
     ids.insert(obj.value("sysid").toInt());
     QVERIFY(obj.value("lat").toDouble()>55.75);QVERIFY(obj.value("lon").toDouble()>37.61);
     QVERIFY(std::isfinite(obj.value("alt").toDouble()));
   }
   QCOMPARE(ids,QSet<int>({1,2}));
   model.setFilterType(TelemetryModel::NoFilter);messages.clear();
   QTRY_VERIFY(messages.size()>=2);
   auto obj=QJsonDocument::fromJson(messages.last().at(0).toString().toUtf8()).object();
   auto id=quint8(obj.value("sysid").toInt());
   QCOMPARE(obj.value("alt").toDouble(),model.fleet().altitude(id));
   QSignalSpy result(&manager,&MavlinkManager::commandChanged);
   manager.sendTakeoff(80);
   QTRY_VERIFY(!result.isEmpty() && result.last().at(0).toString()==QStringLiteral("Команда принята"));
   if(!qEnvironmentVariableIsEmpty("PRACTICE5_SCREENSHOT_DIR"))
     QVERIFY(log.saveToFile(qEnvironmentVariable("PRACTICE5_SCREENSHOT_DIR")+"/journal-example.csv"));
 }
 void significantEventsCsv() {
   FlightLogger log;
   QSignalSpy records(&log,&FlightLogger::recordAdded);
   log.onAppeared(2);
   for(int i=0;i<100;++i) log.onTelemetry(2,55,37,i);
   QCOMPARE(records.size(),1);
   log.onMode(2,"GUIDED"); log.onLost(2);
   log.writeEvent(2,"warning",QStringLiteral("ошибка; \"CRC\"\nновая строка"));
   QTemporaryDir d; QVERIFY(d.isValid());
   QVERIFY(log.saveToFile(d.filePath("events.csv")));
   QFile file(d.filePath("events.csv")); QVERIFY(file.open(QIODevice::ReadOnly));
   auto csv=QString::fromUtf8(file.readAll());
   QVERIFY(csv.startsWith(QStringLiteral("время;серьёзность;sysid;сообщение")));
   QVERIFY(csv.contains(";critical;2;"));
   QVERIFY(csv.contains(QStringLiteral("\"ошибка; \"\"CRC\"\"\nновая строка\"")));
   QVERIFY(!log.saveToFile(d.filePath("missing/events.csv")));
 }
};
QTEST_GUILESS_MAIN(Publication)
#include "publication.moc"
