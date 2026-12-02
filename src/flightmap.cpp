#include "flightmap.h"
#include <QGraphicsScene>
#include <QGraphicsEllipseItem>
#include <QGraphicsPixmapItem>
#include <QResizeEvent>
#include <QtMath>
#include <cmath>
#include <algorithm>
FlightMap::FlightMap(QWidget *parent) : QGraphicsView(parent) {
    setScene(new QGraphicsScene(this));
    scene()->setSceneRect(0,0,768,768);
    setRenderHint(QPainter::Antialiasing);
    setMinimumSize(250,220);
    connect(provider_, &MapProvider::tileReady, this, &FlightMap::redraw);
    redraw();
}
QPointF FlightMap::worldPixel(double lat, double lon, int zoom) {
    lat = std::clamp(lat,-85.05112878,85.05112878);
    const double n = 256.0 * (1 << zoom);
    const double rad = qDegreesToRadians(lat);
    return {(lon + 180.0) / 360.0 * n,
            (1 - std::log(std::tan(rad) + 1/std::cos(rad)) / M_PI) / 2 * n};
}
void FlightMap::setProvider(MapProvider *provider) {
    if (!provider || provider == provider_) return;
    disconnect(provider_, nullptr, this, nullptr);
    provider_ = provider;
    connect(provider_, &MapProvider::tileReady, this, &FlightMap::redraw);
    redraw();
}
void FlightMap::setZoom(int zoom) {
    zoom_ = std::clamp(zoom,1,19);
    redraw();
}
void FlightMap::redraw() {
    qDeleteAll(tiles_); tiles_.clear();
    const auto center = worldPixel(55.75222,37.61556,zoom_);
    tileX_ = int(center.x()/256) - 1;
    tileY_ = int(center.y()/256) - 1;
    const int n = 1 << zoom_;
    for(int row=0; row<3; ++row) for(int col=0; col<3; ++col) {
        const int x=(tileX_+col+n)%n, y=std::clamp(tileY_+row,0,n-1);
        auto *tile=scene()->addPixmap(QPixmap::fromImage(provider_->tile(zoom_,x,y)));
        tile->setPos(col*256,row*256); tile->setZValue(-1);
        tiles_.append(tile);
    }
    positionMarkers();
    fitInView(sceneRect(),Qt::KeepAspectRatio);
}
void FlightMap::positionMarkers() {
    for(auto &marker:markers_) {
        const auto position = worldPixel(marker.lat,marker.lon,zoom_);
        marker.item->setPos(position - QPointF(tileX_*256,tileY_*256));
    }
}
void FlightMap::updateVehicle(quint8 id, double lat, double lon, double alt) {
    auto &marker=markers_[id];
    if (!marker.item) {
        marker.item=scene()->addEllipse(-6,-6,12,12,QPen(Qt::black),QBrush(Qt::blue));
        marker.item->setData(0,int(id)); marker.item->setZValue(2);
    }
    marker.lat=lat; marker.lon=lon;
    marker.item->setBrush(QColor::fromHsv((id*95)%360,210,210));
    marker.item->setToolTip(QStringLiteral("БПЛА %1: %2 м").arg(id).arg(alt,0,'f',1));
    positionMarkers();
}
void FlightMap::vehicleLost(quint8 id) {
    if(markers_.contains(id)) markers_[id].item->setBrush(Qt::gray);
}
void FlightMap::resizeEvent(QResizeEvent *event) {
    QGraphicsView::resizeEvent(event);
    fitInView(sceneRect(),Qt::KeepAspectRatio);
}
