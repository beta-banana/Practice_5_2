#include "mapprovider.h"
#include <QPainter>
QImage OfflineTileProvider::tile(int zoom, int x, int y) const {
    QImage image(256, 256, QImage::Format_RGB32);
    image.fill(QColor("#e9edf0"));
    QPainter painter(&image);
    painter.setPen(QColor("#aebac3"));
    painter.drawRect(0,0,255,255);
    painter.setPen(QColor("#607080"));
    painter.drawText(12,24,QString("z=%1  x=%2  y=%3").arg(zoom).arg(x).arg(y));
    return image;
}
