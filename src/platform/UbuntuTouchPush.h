#pragma once

#include <QObject>
#include <QPointer>
#include <QString>

class MatrixClient;

// Ubuntu Touch push: a confined click cannot reach the freedesktop
// notification daemon and is SIGSTOPped in the background, so messages reach
// the phone through lomiri-push-service and the UBports Matrix push gateway.
// Inert on every other platform and in any build without
// LIGHTNING_ENABLE_UBUNTU_TOUCH_PUSH.
class UbuntuTouchPush : public QObject
{
    Q_OBJECT
public:
    explicit UbuntuTouchPush(MatrixClient *client, QObject *parent = nullptr);

    // "pkg_app" from the launcher's APP_ID ("pkg_app_version"), or empty when
    // not running as a click.
    static QString clickAppId(const QByteArray &appIdEnv);
    // lomiri-push-service object-path quoting: every byte outside [A-Za-z0-9]
    // becomes _xx (lowercase hex).
    static QString quotePathElement(const QString &element);

    static constexpr const char *kGatewayUrl =
        "https://push.ubports.com:5003/_matrix/push/v1/notify";

public Q_SLOTS:
    // Ask the push service for this device's token and register it as a
    // Matrix pusher for the signed-in session.
    void registerForSession();

private:
    QPointer<MatrixClient> m_client;
    QString m_appId;
};
