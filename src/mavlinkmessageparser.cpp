#include "mavlinkmessageparser.h"

QByteArray MavlinkMessageParser::encode(const mavlink_message_t &message)
{
    uint8_t bytes[MAVLINK_MAX_PACKET_LEN]{};
    const auto size = mavlink_msg_to_send_buffer(bytes, &message);
    return QByteArray(reinterpret_cast<const char *>(bytes), size);
}

QString MavlinkMessageParser::decode(const QByteArray &frame, mavlink_message_t &message)
{
    // One unsigned MAVLink 2 frame per datagram in the local simulator.
    if (frame.size() < 12 || quint8(frame.at(0)) != MAVLINK_STX)
        return QStringLiteral("Неверный заголовок MAVLink 2");
    if (frame.at(2) != 0)
        return QStringLiteral("Неподдерживаемые флаги MAVLink 2");
    if (frame.size() != 12 + quint8(frame.at(1)))
        return QStringLiteral("Неверная длина пакета");

    mavlink_message_t buffer{};
    mavlink_status_t status{};
    uint8_t result = MAVLINK_FRAMING_INCOMPLETE;
    for (char byte : frame)
        result = mavlink_frame_char_buffer(&buffer, &status, quint8(byte), &message, nullptr);
    if (result == MAVLINK_FRAMING_OK)
        return {};
    if (result == MAVLINK_FRAMING_BAD_CRC)
        return QStringLiteral("Неверная CRC");
    return QStringLiteral("Пакет не распознан");
}
