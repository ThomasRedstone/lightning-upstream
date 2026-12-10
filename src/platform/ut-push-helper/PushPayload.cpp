#include "PushPayload.h"

#include <QJsonArray>

namespace utpush {

namespace {

// Same values as SettingsManager's notification preview.
enum Preview { SenderAndMessage = 0, SenderOnly = 1, Private = 2, FollowGeneral = 3 };

QJsonObject matrixNotification(const QJsonObject &input)
{
    QJsonObject n = input.value(QStringLiteral("message")).toObject();
    if (n.contains(QStringLiteral("notification")))
        n = n.value(QStringLiteral("notification")).toObject();
    if (n.isEmpty())
        n = input.value(QStringLiteral("notification")).toObject();
    return n;
}

int previewFor(const QJsonObject &hints, const QJsonObject &room, bool encryptedEvent)
{
    const int general = hints.value(QStringLiteral("preview")).toInt(Private);
    const int forEncrypted =
        hints.value(QStringLiteral("previewEncrypted")).toInt(FollowGeneral);
    const bool encrypted = encryptedEvent
        || room.value(QStringLiteral("encrypted")).toBool(false);
    if (encrypted && forEncrypted != FollowGeneral)
        return qMax(general, forEncrypted);
    return general;
}

} // namespace

QString hintsPath(const QString &home, const QString &pkg)
{
    return home + QStringLiteral("/.local/share/") + pkg
        + QStringLiteral("/push-hints.json");
}

Card cardFor(const QJsonObject &input, const QString &appId, const QJsonObject &hints)
{
    const QJsonObject n = matrixNotification(input);
    const QString roomId = n.value(QStringLiteral("room_id")).toString();
    const QString eventId = n.value(QStringLiteral("event_id")).toString();
    const QJsonObject counts = n.value(QStringLiteral("counts")).toObject();
    const int unread = counts.value(QStringLiteral("unread")).toInt(-1);

    QJsonObject note;
    if (unread >= 0) {
        note.insert(QStringLiteral("emblem-counter"),
                    QJsonObject{{QStringLiteral("count"), unread},
                                {QStringLiteral("visible"), unread > 0}});
    }

    Card result;
    result.tag = roomId;
    if (!eventId.isEmpty()) {
        const QString type = n.value(QStringLiteral("type")).toString();
        const QJsonObject room = hints.value(QStringLiteral("rooms")).toObject()
            .value(roomId).toObject();
        const int preview =
            previewFor(hints, room, type == QLatin1String("m.room.encrypted"));

        QString roomName = room.value(QStringLiteral("name")).toString();
        if (roomName.isEmpty())
            roomName = n.value(QStringLiteral("room_name")).toString();
        const QString sender = n.value(QStringLiteral("sender_display_name")).toString();
        const QString text = type == QLatin1String("m.room.message")
            ? n.value(QStringLiteral("content")).toObject()
                  .value(QStringLiteral("body")).toString()
            : QString();

        // counts.unread is account-wide, so it drives the badge, not the text.
        QString summary = QStringLiteral("Lightning");
        QString body = type == QLatin1String("m.call.invite")
            ? QStringLiteral("Incoming call")
            : QStringLiteral("New message");
        if (preview != Private && !roomName.isEmpty())
            summary = roomName;
        if (preview == SenderAndMessage && !sender.isEmpty() && !text.isEmpty())
            body = sender + QStringLiteral(": ") + text.left(200);
        else if (preview != Private && !sender.isEmpty())
            body = body + QStringLiteral(" from ") + sender;

        const QString pkg = appId.section(QLatin1Char('_'), 0, 0);
        const QString app = appId.section(QLatin1Char('_'), 1, 1);
        note.insert(QStringLiteral("tag"), roomId);
        note.insert(QStringLiteral("sound"), true);
        note.insert(QStringLiteral("vibrate"), true);
        note.insert(QStringLiteral("card"), QJsonObject{
            {QStringLiteral("summary"), summary},
            {QStringLiteral("body"), body},
            {QStringLiteral("popup"), true},
            {QStringLiteral("persist"), true},
            {QStringLiteral("actions"), QJsonArray{
                QStringLiteral("appid://%1/%2/current-user-version").arg(pkg, app)}},
        });
    }
    result.output = QJsonObject{{QStringLiteral("notification"), note}};
    return result;
}

} // namespace utpush
