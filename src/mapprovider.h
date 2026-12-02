#pragma once
#include <QObject>
#include <QImage>
#include <QMap>
#include <QSet>
#include <QUrl>
class QNetworkAccessManager;
class MapProvider : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;
    virtual QImage tile(int zoom, int x, int y) const = 0;
    virtual QString name() const = 0;
signals:
    void tileReady();
    void errorOccurred(const QString &reason);
};
class OfflineTileProvider : public MapProvider {
public:
    using MapProvider::MapProvider;
    QImage tile(int zoom, int x, int y) const override;
    QString name() const override { return "Offline grid"; }
};
class NetworkTileProvider : public MapProvider {
public:
    explicit NetworkTileProvider(QObject *parent = nullptr,
                                 QUrl baseUrl = QUrl("https://tile.openstreetmap.org/"));
    QImage tile(int zoom, int x, int y) const override;
    QString name() const override { return "OpenStreetMap"; }
private:
    QNetworkAccessManager *network_;
    QUrl baseUrl_;
    mutable QMap<QString, QImage> cache_;
    mutable QSet<QString> pending_;
};
