#include "altitudefilter.h"
#include "network.h"
#include <QSignalSpy>
#include "kalmanfilter1d.h"
#include "complementaryfilter.h"
#include <QtTest>
#include <cmath>
class Filters : public QObject {
    Q_OBJECT
private slots:
    void noInventedTruth() {
        TelemetryModel model; MavlinkManager manager(model);
        QSignalSpy samples(&model,&TelemetryModel::filteredSample);
        model.fleet().onPacket(1,0,true);
        model.receivePosition(1,100,55,37,10);
        QCOMPARE(samples.size(),1);
        QVERIFY(std::isnan(samples.last().at(4).toDouble()));
        model.receiveTruth(1,10);
        model.receivePosition(1,200,55,37,10);
        QCOMPARE(samples.last().at(4).toDouble(),0.0);
    }
    void noisyHeight() {
        AltitudeFilter exponential(.2);
        KalmanFilter1D kalman(.05, .34);
        double rawError=0, expError=0, kalmanError=0;
        for (int i=0;i<500;++i) {
            double raw=30 + (i%2 ? 1.0 : -1.0);
            double e=exponential.update(raw), k=kalman.update(raw,.1);
            if(i>50) { rawError+=std::pow(raw-30,2); expError+=std::pow(e-30,2); kalmanError+=std::pow(k-30,2); }
        }
        QVERIFY(expError < rawError*.1);
        QVERIFY(kalmanError < rawError*.2);
    }
    void climb() {
        AltitudeFilter exponential(.2);
        KalmanFilter1D kalman(.05,.34);
        double e=0,k=0;
        for(int i=0;i<=200;++i) { e=exponential.update(i*.1); k=kalman.update(i*.1,.1); }
        QVERIFY(20-e <= .5); // скорость 1 м/с: задержка <= 0.5 с
        QVERIFY(std::abs(20-k) <= .5);
    }
    void complementaryDrift() {
        ComplementaryFilter f(.98);
        double gyro=0, drift=0, filtered=0;
        for(int i=0;i<1000;++i) {
            drift+=.001;
            gyro+=drift*.1;
            filtered=f.update(drift,i%2 ? 1.0 : -1.0,.1);
        }
        QVERIFY(gyro>40);
        QVERIFY(std::abs(filtered)<6);
    }
};
QTEST_GUILESS_MAIN(Filters)
#include "filters.moc"
