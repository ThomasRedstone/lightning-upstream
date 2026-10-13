#pragma once

#include "storage/SecretStore.h"

#include <QHash>
#include <QString>
#include <QStringList>

#ifdef HAVE_SIGNON

// Credential storage through AccountsSSO / signond — the ONLY secure store a
// confined Ubuntu Touch application can reach.
//
// Ubuntu Touch's AppArmor confinement grants no access whatsoever to the
// freedesktop Secret Service: no policy group under
// /usr/share/apparmor/easyprof/policygroups/ubuntu/ mentions it, so
// gnome-keyring answers on the bus and then refuses every operation at
// Secret.Service.OpenSession (measured on a Fairphone 4, 2026-08-30). The
// `accounts` policy group instead grants the signond interfaces —
// AuthService, AuthSession and Identity — and that is the sanctioned path.
//
// Two constraints the policy imposes, both load-bearing:
//
//  * The p2p socket (/run/user/*/signond/socket) is explicitly DENIED, so
//    every call must travel over the session bus. A libsignon-qt built with
//    p2p support will fail here in a way that looks like the daemon is
//    missing.
//  * signond authorises callers by their AppArmor label, so identities this
//    application creates are reachable by this application and nothing else.
//    That is the property that makes the store secure rather than merely
//    private.
//
// ── Mapping a keyed store onto signond ────────────────────────────────────
// signond stores an *identity* (a username/secret pair reached through an
// auth session), not an arbitrary key/value space, so each (userId, key)
// pair becomes one identity and the identity's numeric id is recorded in
// QSettings. The id is NOT a secret — it is a handle that is useless without
// the AppArmor label that owns it — and recording it follows the same rule
// the account/store mapping already obeys: a location that was written is
// read back, never re-derived.
class SignonSecretStore : public SecretStore
{
    Q_OBJECT
public:
    explicit SignonSecretStore(QObject *parent = nullptr);
    ~SignonSecretStore() override;

    bool isSecure() const override { return true; }
    bool isAvailable() const override { return m_available; }
    QString backendName() const override;
    QString lastError() const override { return m_lastError; }
    // True when the last read could not be answered (daemon error, timeout,
    // an identity that would not open), as opposed to a key never stored.
    bool lastReadFailed() const override { return m_lastReadFailed; }

    bool storeSecret(const QString &userId,
                     const QString &key,
                     const QString &value) override;
    QString readSecret(const QString &userId,
                       const QString &key) const override;
    bool deleteSecret(const QString &userId, const QString &key) override;
    bool clearAccountSecrets(const QString &userId) override;

private:
    // Mutable so the const read path can report why it failed, matching
    // LibSecretStore. SecretStore declares no shared error state — each
    // backend owns its own — so this pair is required, not optional: without
    // lastError() the class stays abstract and nothing can construct it.
    void setError(const QString &err) const { m_lastError = err; }
    void probe();

    // Identity-id bookkeeping. Values are handles, never secrets.
    quint32 recordedIdentity(const QString &userId, const QString &key) const;
    void recordIdentity(const QString &userId, const QString &key, quint32 id);
    void forgetIdentity(const QString &userId, const QString &key);
    QStringList recordedKeys(const QString &userId) const;

    bool m_available = false;
    mutable QString m_lastError;
    mutable bool m_lastReadFailed = false;
};

#endif // HAVE_SIGNON
