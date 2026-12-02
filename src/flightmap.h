#pragma once
#include <QGraphicsView>
#include <QMap>
#include "mapprovider.h"
class QGraphicsEllipseItem;
class QGraphicsPixmapItem;
class FlightMap final : public QGraphicsView {
    Q_OBJECT
public:
    explicit FlightMap(QWidget *parent = nullptr);
    void setProvider(MapProvider *provider);
    void setZoom(int zoom);
    int zoom() const { return zoom_; }
public slots:
    void updateVehicle(quint8 sysid, double latitude, double longitude, double altitude);
    void vehicleLost(quint8 sysid);
protected:
    void resizeEvent(QResizeEvent *event) override;
private:
    static QPointF worldPixel(double lat, double lon, int zoom);
    void redraw();
    void positionMarkers();
    struct Marker {
        double lat = 0, lon = 0;
        QGraphicsEllipseItem *item = nullptr;
    };
    QMap<quint8, Marker> markers_;
    QList<QGraphicsPixmapItem*> tiles_;
    OfflineTileProvider offline_;
    MapProvider *provider_ = &offline_;
    int zoom_ = 15, tileX_ = 0, tileY_ = 0;
};
