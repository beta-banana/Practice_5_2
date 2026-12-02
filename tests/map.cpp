#include "flightmap.h"
#include "mapprovider.h"
#include <QGraphicsEllipseItem>
#include <QGraphicsScene>
#include <QtTest>
#include <QTcpServer>
#include <QTcpSocket>
#include <QBuffer>
#include <QSignalSpy>
class MapTests : public QObject {
 Q_OBJECT
private slots:
 void cachedTilesIncludeZoom() {
   QTcpServer server; QVERIFY(server.listen(QHostAddress::LocalHost,0));
   int requests=0;
   QImage image(256,256,QImage::Format_RGB32);image.fill(Qt::red);
   QByteArray png;QBuffer buffer(&png);buffer.open(QIODevice::WriteOnly);QVERIFY(image.save(&buffer,"PNG"));
   connect(&server,&QTcpServer::newConnection,&server,[&] {
     auto *socket=server.nextPendingConnection();
     connect(socket,&QTcpSocket::readyRead,socket,[&,socket] {
       socket->readAll();++requests;
       socket->write("HTTP/1.1 200 OK\r\nContent-Type: image/png\r\nConnection: close\r\nContent-Length: "+QByteArray::number(png.size())+"\r\n\r\n"+png);
       socket->disconnectFromHost();
     });
     connect(socket,&QTcpSocket::disconnected,socket,&QObject::deleteLater);
   });
   NetworkTileProvider provider(nullptr,QUrl(QString("http://127.0.0.1:%1/").arg(server.serverPort())));
   QSignalSpy ready(&provider,&MapProvider::tileReady);
   provider.tile(5,1,1);provider.tile(5,1,1);
   QTRY_COMPARE(ready.size(),1);QCOMPARE(requests,1);
   QCOMPARE(provider.tile(5,1,1).pixelColor(100,100),QColor(Qt::red));
   QTest::qWait(50);QCOMPARE(requests,1);
   provider.tile(6,1,1);QTRY_COMPARE(ready.size(),2);QCOMPARE(requests,2);
 }
 void geographicZoomAndOffline() {
   OfflineTileProvider offline; FlightMap map; map.setProvider(&offline);
   map.updateVehicle(1,55.75222,37.61556,50);
   map.updateVehicle(2,55.75242,37.61656,60);
   QGraphicsEllipseItem *marker=nullptr;
   for(auto *item:map.scene()->items()) if(item->data(0).toInt()==2) marker=qgraphicsitem_cast<QGraphicsEllipseItem*>(item);
   QVERIFY(marker);
   auto first=marker->pos(); auto *same=marker;
   map.setZoom(16);
   QVERIFY(marker==same); QVERIFY(marker->pos()!=first);
   map.setZoom(15); QVERIFY(QLineF(first,marker->pos()).length()<.01);
   map.vehicleLost(2); QCOMPARE(marker->brush().color(),QColor(Qt::gray));
   map.updateVehicle(2,55.75242,37.61656,60); QVERIFY(marker->brush().color()!=QColor(Qt::gray));
   map.setZoom(100); QCOMPARE(map.zoom(),19); map.setZoom(-5); QCOMPARE(map.zoom(),1);
 }
};
QTEST_MAIN(MapTests)
#include "map.moc"
