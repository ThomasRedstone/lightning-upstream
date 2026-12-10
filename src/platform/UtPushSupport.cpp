#include "UtPushSupport.h"

namespace utpush {

QString clickAppId(const QByteArray &appIdEnv)
{
    const QList<QByteArray> parts = appIdEnv.split('_');
    if (parts.size() < 2 || parts.at(0).isEmpty() || parts.at(1).isEmpty())
        return {};
    return QString::fromUtf8(parts.at(0) + '_' + parts.at(1));
}

QString quotePathElement(const QString &element)
{
    QString out;
    const QByteArray bytes = element.toUtf8();
    for (const char c : bytes) {
        const auto u = static_cast<unsigned char>(c);
        if ((u >= 'a' && u <= 'z') || (u >= 'A' && u <= 'Z') || (u >= '0' && u <= '9'))
            out += QLatin1Char(c);
        else
            out += QStringLiteral("_%1").arg(u, 2, 16, QLatin1Char('0'));
    }
    return out;
}

QJsonObject hintsFor(const QList<RoomInfo> &rooms, int preview, int previewEncrypted)
{
    constexpr int kPrivate = 2;
    constexpr int kFollowGeneral = 3;
    QJsonObject hints{{QStringLiteral("preview"), preview},
                      {QStringLiteral("previewEncrypted"), previewEncrypted}};
    const bool anyNames = preview != kPrivate
        || (previewEncrypted != kPrivate && previewEncrypted != kFollowGeneral);
    if (!anyNames)
        return hints;
    QJsonObject byId;
    for (const RoomInfo &room : rooms) {
        if (room.id.isEmpty())
            continue;
        const int level = room.encrypted && previewEncrypted != kFollowGeneral
            ? previewEncrypted : preview;
        QJsonObject entry{{QStringLiteral("encrypted"), room.encrypted}};
        if (level != kPrivate && !room.name.isEmpty())
            entry.insert(QStringLiteral("name"), room.name);
        byId.insert(room.id, entry);
    }
    hints.insert(QStringLiteral("rooms"), byId);
    return hints;
}

} // namespace utpush
