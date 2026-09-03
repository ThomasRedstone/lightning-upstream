#pragma once

#include <QObject>
#include <QQmlEngine>
#include <QString>
#include <QVariantMap>

// QML's door to telemetry::event().
//
// Some of the things worth capturing only exist in QML — which route
// opened a menu, whether a gesture arrived as the button it should have.
// Those cannot be seen from C++ at all, and on a phone they are exactly
// the ones that are hard to reproduce by description.
//
// The same rules apply on this side as on the C++ side, and QML makes one
// of them easier to break: `kind` and `summary` must be FIXED strings, and
// attribute values must be bounded categories, never anything
// account-shaped. A room id or a display name interpolated into a summary
// here would leave the device exactly as readily as one in C++.
//
// Inert unless the sender was compiled in AND switched on AND given an
// endpoint; see telemetry/Telemetry.h.
class TelemetryBridge : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
public:
    explicit TelemetryBridge(QObject *parent = nullptr);

    // False in a default build, so QML can skip preparing attributes it
    // would only throw away.
    Q_INVOKABLE bool isEnabled() const;

    Q_INVOKABLE void event(const QString &kind,
                           const QString &summary,
                           const QVariantMap &attributes = {});
};
