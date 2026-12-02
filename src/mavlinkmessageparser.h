#pragma once

#include <QByteArray>
#include <QString>
#include <common/mavlink.h>

class MavlinkMessageParser {
public:
    static QByteArray encode(const mavlink_message_t &message);
    static QString decode(const QByteArray &frame, mavlink_message_t &message);
};
