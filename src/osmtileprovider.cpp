#include "mapprovider.h"
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
NetworkTileProvider::NetworkTileProvider(QObject *parent, QUrl baseUrl)
    : MapProvider(parent), network_(new QNetworkAccessManager(this)), baseUrl_(baseUrl) {}
QImage NetworkTileProvider::tile(int zoom, int x, int y) const {
    const QString key = QString("%1/%2/%3.png").arg(zoom).arg(x).arg(y);
    if (cache_.contains(key)) return cache_.value(key);
    const auto placeholder = OfflineTileProvider().tile(zoom,x,y);
    if (pending_.contains(key)) return placeholder;
    pending_.insert(key);
    QNetworkRequest request(baseUrl_.resolved(QUrl(key)));
    request.setRawHeader("User-Agent", "Practical05-FilteredFleetStation/1.0 (educational desktop project)");
    request.setTransferTimeout(8000);
    auto *reply = network_->get(request);
    connect(reply, &QNetworkReply::finished, this, [this,reply,key,placeholder] {
        QImage image;
        if (reply->error() != QNetworkReply::NoError || !image.loadFromData(reply->readAll())) {
            image = placeholder;
            emit const_cast<NetworkTileProvider*>(this)->errorOccurred(
                QStringLiteral("Тайл %1 недоступен: показана офлайн-сетка").arg(key));
        }
        // В ключе есть zoom: одинаковые x/y разных масштабов не смешиваются.
        cache_.insert(key,image);
        pending_.remove(key);
        reply->deleteLater();
        emit const_cast<NetworkTileProvider*>(this)->tileReady();
    });
    return placeholder;
}
