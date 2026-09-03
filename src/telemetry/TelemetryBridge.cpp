#include "telemetry/TelemetryBridge.h"

#include "telemetry/Telemetry.h"

TelemetryBridge::TelemetryBridge(QObject *parent) : QObject(parent) {}

bool TelemetryBridge::isEnabled() const
{
    return telemetry::isEnabled();
}

void TelemetryBridge::event(const QString &kind,
                            const QString &summary,
                            const QVariantMap &attributes)
{
    telemetry::event(kind, summary, attributes);
}
