#include "UbuntuTouchPush.h"

#include "matrix/MatrixClient.h"

#include <QLocale>
#include <QLoggingCategory>

#if defined(LIGHTNING_HAVE_UT_PUSH) && defined(HAVE_QT_DBUS)
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#endif

Q_LOGGING_CATEGORY(lcUtPush, "lightning.utpush")

UbuntuTouchPush::UbuntuTouchPush(MatrixClient *client, QObject *parent)
    : QObject(parent)
    , m_client(client)
    , m_appId(clickAppId(qgetenv("APP_ID")))
{
}

QString UbuntuTouchPush::clickAppId(const QByteArray &appIdEnv)
{
    const QList<QByteArray> parts = appIdEnv.split('_');
    if (parts.size() < 2 || parts.at(0).isEmpty() || parts.at(1).isEmpty())
        return {};
    return QString::fromUtf8(parts.at(0) + '_' + parts.at(1));
}

QString UbuntuTouchPush::quotePathElement(const QString &element)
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

void UbuntuTouchPush::registerForSession()
{
#if defined(LIGHTNING_HAVE_UT_PUSH) && defined(HAVE_QT_DBUS)
    if (m_appId.isEmpty() || !m_client)
        return;
    const QString pkg = m_appId.section(QLatin1Char('_'), 0, 0);
    QDBusMessage call = QDBusMessage::createMethodCall(
        QStringLiteral("com.lomiri.PushNotifications"),
        QStringLiteral("/com/lomiri/PushNotifications/") + quotePathElement(pkg),
        QStringLiteral("com.lomiri.PushNotifications"),
        QStringLiteral("Register"));
    call << m_appId;
    auto *watcher = new QDBusPendingCallWatcher(
        QDBusConnection::sessionBus().asyncCall(call), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this,
            [this](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        const QDBusPendingReply<QString> reply = *w;
        if (reply.isError()) {
            qCWarning(lcUtPush) << "push service registration failed:"
                                << reply.error().name();
            return;
        }
        const QString token = reply.value();
        if (token.isEmpty() || !m_client)
            return;
        m_client->setHttpPusher(m_appId, token, QString::fromLatin1(kGatewayUrl),
                                QStringLiteral("Lightning"),
                                QStringLiteral("Ubuntu Touch"),
                                QLocale().bcp47Name(),
                                /*eventIdOnly=*/true);
    });
#endif
}
