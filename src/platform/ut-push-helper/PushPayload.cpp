#include "PushPayload.h"

#include <QJsonArray>

namespace utpush {

namespace {

QJsonObject matrixNotification(const QJsonObject &input)
{
    QJsonObject n = input.value(QStringLiteral("message")).toObject();
    if (n.contains(QStringLiteral("notification")))
        n = n.value(QStringLiteral("notification")).toObject();
    if (n.isEmpty())
        n = input.value(QStringLiteral("notification")).toObject();
    return n;
}

} // namespace

Card cardFor(const QJsonObject &input, const QString &appId)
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
        const QString pkg = appId.section(QLatin1Char('_'), 0, 0);
        const QString app = appId.section(QLatin1Char('_'), 1, 1);
        const QString summary = n.value(QStringLiteral("room_name")).toString(
            QStringLiteral("Lightning"));
        // counts.unread is account-wide, so it drives the badge, not the text.
        const QString body = n.value(QStringLiteral("type")).toString()
                == QLatin1String("m.call.invite")
            ? QStringLiteral("Incoming call")
            : QStringLiteral("New message");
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
