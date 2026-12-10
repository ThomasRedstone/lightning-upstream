#pragma once

#include <QObject>
#include <QPointer>
#include <QString>
#include <QTimer>

class MatrixClient;
class SettingsManager;

// Ubuntu Touch push: a confined click cannot reach the freedesktop
// notification daemon and is SIGSTOPped in the background, so messages reach
// the phone through lomiri-push-service and the UBports Matrix push gateway.
// Inert on every other platform and in any build without
// LIGHTNING_ENABLE_UBUNTU_TOUCH_PUSH.
class UbuntuTouchPush : public QObject
{
    Q_OBJECT
public:
    UbuntuTouchPush(MatrixClient *client, SettingsManager *settings,
                    QObject *parent = nullptr);

    // True when built with push and running as the click.
    bool active() const;

    static constexpr const char *kGatewayUrl =
        "https://push.ubports.com:5003/_matrix/push/v1/notify";

public Q_SLOTS:
    // Ask the push service for this device's token and register it as a
    // Matrix pusher for the signed-in session.
    void registerForSession();

private:
    void applyPusher();
    void writeHints();

    QPointer<MatrixClient> m_client;
    QPointer<SettingsManager> m_settings;
    QString m_appId;
    QString m_token;
    QTimer m_hintsTimer;
};
