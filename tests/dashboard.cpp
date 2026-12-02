#include "mainwindow.h"
#include "flightmap.h"
#include <QComboBox>
#include <QTableWidget>
#include <QPushButton>
#include <QLabel>
#include <QListWidget>
#include <QChartView>
#include <QChart>
#include <QLineSeries>
#include <QTabWidget>
#include <QtTest>
class Dashboard : public QObject {
 Q_OBJECT
private slots:
 void operatorScenario() {
   MainWindow window(0); window.show();
   auto *combo=window.findChild<QComboBox*>("comboFilter");
   QVERIFY(combo); QCOMPARE(combo->count(),3);
   auto *fleet=window.findChild<QTableWidget*>("aircraftTable"); QVERIFY(fleet); QCOMPARE(fleet->rowCount(),0);
   auto *takeoff=window.findChild<QPushButton*>("btnTakeoff"); QVERIFY(takeoff); QVERIFY(!takeoff->isEnabled());
   window.startDemo();
   QTRY_COMPARE(fleet->rowCount(),2);
   QTRY_COMPARE(fleet->item(1,5)->text(),QString("Online"));
   auto *chart=window.findChild<QChartView*>("chartView"); QVERIFY(chart);
   QCOMPARE(chart->chart()->series().size(),3);
   auto *raw=qobject_cast<QLineSeries*>(chart->chart()->series().at(0)); QVERIFY(raw);
   QTRY_VERIFY(raw->count()>=10);
   QVERIFY(takeoff->isEnabled());
   combo->setCurrentIndex(0); QTRY_VERIFY(!chart->chart()->series().at(1)->isVisible());
   combo->setCurrentIndex(2); QTRY_VERIFY(chart->chart()->series().at(2)->isVisible());
   combo->setCurrentIndex(1);
   auto *exp=qobject_cast<QLineSeries*>(chart->chart()->series().at(1));
   auto *kal=qobject_cast<QLineSeries*>(chart->chart()->series().at(2));
   QVERIFY(exp->pen().widthF()>kal->pen().widthF());
   combo->setCurrentIndex(2);
   QVERIFY(kal->pen().widthF()>exp->pen().widthF());
   combo->setCurrentIndex(1);
   QVERIFY(exp->pen().widthF()>kal->pen().widthF());
   fleet->selectRow(1);
   auto *stop=window.findChild<QPushButton*>("simulatorTransmission2"); QVERIFY(stop); QTest::mouseClick(stop,Qt::LeftButton);
   QTRY_COMPARE_WITH_TIMEOUT(fleet->item(1,5)->text(),QString("Offline"),4500);
   QCOMPARE(fleet->item(0,5)->text(),QString("Online")); QVERIFY(!takeoff->isEnabled());
   auto *journal=window.findChild<QListWidget*>("listCommandLog"); QVERIFY(journal);
   bool critical=false;for(int i=0;i<journal->count();++i) if(journal->item(i)->text().contains("critical") && journal->item(i)->text().contains("2"))critical=true;
   QVERIFY(critical);
   QTest::mouseClick(stop,Qt::LeftButton); QTRY_COMPARE(fleet->item(1,5)->text(),QString("Online"));
   QTRY_VERIFY(takeoff->isEnabled());
   QTRY_VERIFY(raw->count()>=10);
   if(!qEnvironmentVariableIsEmpty("PRACTICE5_SCREENSHOT_DIR")) {
      auto dir=qEnvironmentVariable("PRACTICE5_SCREENSHOT_DIR");
      window.grab().save(dir+"/station.png");
      auto *tabs=window.findChild<QTabWidget*>("telemetryTabs"); tabs->setCurrentIndex(2);
      QTest::qWait(100); window.grab().save(dir+"/map.png");
      tabs->setCurrentIndex(1);QTest::qWait(100);window.grab().save(dir+"/roll.png");
   }
 }
};
QTEST_MAIN(Dashboard)
#include "dashboard.moc"
