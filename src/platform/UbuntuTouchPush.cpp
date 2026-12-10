#include "UbuntuTouchPush.h"

#include "app/SettingsManager.h"
#include "matrix/MatrixClient.h"
#include "platform/UtPushSupport.h"
#include "ut-push-helper/PushPayload.h"

#include <QDir>
#include <QJsonDocument>
#include <QLocale>
#include <QLoggingCategory>
#include <QSaveFile>

#if defined(LIGHTNING_HAVE_UT_PUSH) && defined(HAVE_QT_DBUS)
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#endif

Q_LOGGING_CATEGORY(lcUtPush, "lightning.utpush")

UbuntuTouchPush::UbuntuTouchPush(MatrixClient *client, SettingsManager *settings,
                                 QObject *parent)
    : QObject(parent)
    , m_client(client)
    , m_settings(settings)
    , m_appId(utpush::clickAppId(qgetenv("APP_ID")))
{
    if (!active())
        return;
    m_hintsTimer.setSingleShot(true);
    m_hintsTimer.setInterval(2000);
    connect(&m_hintsTimer, &QTimer::timeout, this, &UbuntuTouchPush::writeHints);
    const auto scheduleHints = [this] { m_hintsTimer.start(); };
    if (m_client) {
        connect(m_client, &MatrixClient::roomsChanged, this, scheduleHints);
        connect(m_client, &MatrixClient::roomUpdated, this, scheduleHints);
    }
    if (m_settings) {
        connect(m_settings, &SettingsManager::notificationPreviewChanged, this, scheduleHints);
        connect(m_settings, &SettingsManager::notificationPreviewEncryptedChanged,
                this, scheduleHints);
        connect(m_settings, &SettingsManager::pushGatewayContentChanged,
                this, &UbuntuTouchPush::applyPusher);
    }
}

bool UbuntuTouchPush::active() const
{
#if defined(LIGHTNING_HAVE_UT_PUSH) && defined(HAVE_QT_DBUS)
    return !m_appId.isEmpty();
#else
    return false;
#endif
}

void UbuntuTouchPush::writeHints()
{
    if (!active() || !m_client || !m_settings)
        return;
    const QString pkg = m_appId.section(QLatin1Char('_'), 0, 0);
    const QString path = utpush::hintsPath(QDir::homePath(), pkg);
    const QJsonObject hints = utpush::hintsFor(m_client->rooms(), m_settings->notificationPreview(),
                                       m_settings->notificationPreviewEncrypted());
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        qCWarning(lcUtPush) << "cannot write push hints";
        return;
    }
    file.write(QJsonDocument(hints).toJson(QJsonDocument::Compact));
    if (!file.commit())
        qCWarning(lcUtPush) << "cannot write push hints";
}

void UbuntuTouchPush::applyPusher()
{
    if (!active() || m_token.isEmpty() || !m_client)
        return;
    const bool idsOnly = !m_settings || m_settings->pushGatewayContent() == 0;
    m_client->setHttpPusher(m_appId, m_token, QString::fromLatin1(kGatewayUrl),
                            QStringLiteral("Lightning"),
                            QStringLiteral("Ubuntu Touch"),
                            QLocale().bcp47Name(), idsOnly);
}

void UbuntuTouchPush::registerForSession()
{
#if defined(LIGHTNING_HAVE_UT_PUSH) && defined(HAVE_QT_DBUS)
    if (!active() || !m_client)
        return;
    writeHints();
    const QString pkg = m_appId.section(QLatin1Char('_'), 0, 0);
    QDBusMessage call = QDBusMessage::createMethodCall(
        QStringLiteral("com.lomiri.PushNotifications"),
        QStringLiteral("/com/lomiri/PushNotifications/") + utpush::quotePathElement(pkg),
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
        m_token = reply.value();
        applyPusher();
    });
#endif
}
