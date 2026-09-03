#pragma once

#include <QString>
#include <QVariantMap>

// Optional OTLP telemetry, for diagnosing what a phone actually did.
//
// Ubuntu Touch makes the ordinary debugging loop expensive: a confined app
// cannot be driven from outside, journald has to be trawled over ssh, and
// the interesting failures (a wedged sync, a decryption that never
// completes, a touch that arrives as the wrong button) happen minutes apart
// on a device that is not plugged in. This posts structured events to the
// device telemetry broker instead, so a session can be read back afterwards.
//
// ── The rules this obeys, from the broker's own contract ──────────────────
//
//  * OFF unless asked for. LIGHTNING_TELEMETRY=1 enables it; absent, every
//    call here is a couple of branches and a return. A released build that
//    nobody opted into sends nothing, ever.
//  * Fire and forget. One worker thread, a 2s timeout, every error
//    swallowed. A broker that is missing, refusing or hanging must cost the
//    user precisely nothing — connection refused is the NORMAL case on a
//    device without pmd telemetry configured.
//  * NO PII, and this bar is higher here than for a local log file.
//    Anything sent leaves the device. Lightning's own local logs may carry
//    account slugs and store paths; this must not. No user ids, no room
//    ids, no event ids, no display names, no message bodies, no homeserver
//    names, no tokens. Error CLASSES, counts, durations and versions only.
//    If a value could identify a person or a conversation, it does not go
//    in an attribute.
//  * Events over metrics, one per user action or per error — never per
//    frame. Attribute names stay stable once shipped.
namespace telemetry {

// Reads LIGHTNING_TELEMETRY / LIGHTNING_OTEL_ENDPOINT once and starts the
// worker if enabled. Safe to call when disabled, and safe to never call.
void initialize(const QString &serviceVersion);

// True when events are actually being sent, for tests and for the
// diagnostics surface. Never used to gate call sites: a disabled event is
// cheaper than asking.
bool isEnabled();

/// One structured event.
///
/// `kind` is the stable `event.kind` attribute (e.g. "app.start",
/// "sync.error", "decrypt.failure"). `summary` is human-readable and must
/// be a FIXED string, never interpolated with anything account-shaped.
/// `attributes` accepts QString and integral values; anything else is
/// dropped rather than guessed at.
void event(const QString &kind,
           const QString &summary,
           const QVariantMap &attributes = {});

// Flush-and-stop, so a clean exit does not abandon a queued event. Bounded:
// shutdown never waits on the network for longer than the send timeout.
void shutdown();

} // namespace telemetry
