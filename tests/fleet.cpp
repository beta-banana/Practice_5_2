#include "fleetregistry.h"
#include <QtTest>
#include <QSignalSpy>
class FleetTests : public QObject {
 Q_OBJECT
private slots:
 void sequences() {
   FleetRegistry r;
   r.onPacket(1,254,true); r.onPacket(2,10,true);
   r.onPacket(1,255,false); r.onPacket(1,0,false); r.onPacket(1,3,false);
   r.onPacket(1,3,false); r.onPacket(1,2,false);
   QCOMPARE(r.received(1),quint64(6)); QCOMPARE(r.lost(1),quint64(2));
   QCOMPARE(r.received(2),quint64(1)); QCOMPARE(r.lost(2),quint64(0));
 }
 void independentTimeout() {
   FleetRegistry r; QSignalSpy lost(&r,&FleetRegistry::vehicleLost);
   r.onPacket(1,0,true); r.onPacket(2,0,true);
   QTest::qWait(2100); r.onPacket(1,1,true);
   // Обычная телеметрия не заменяет HEARTBEAT.
   r.onPacket(2,1,false);
   QTest::qWait(1100); r.checkTimeouts();
   QVERIFY(r.online(1)); QVERIFY(!r.online(2)); QCOMPARE(lost.size(),1);
   r.onPacket(2,0,true); QVERIFY(r.online(2)); QCOMPARE(r.lost(2),quint64(0));
 }
};
QTEST_GUILESS_MAIN(FleetTests)
#include "fleet.moc"
