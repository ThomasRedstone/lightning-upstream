#include "storage/SignonSecretStore.h"

#ifdef HAVE_SIGNON

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QEventLoop>
#include <QLoggingCategory>
#include <QSettings>
#include <QTimer>

#include <SignOn/AuthSession>
#include <SignOn/Error>
#include <SignOn/Identity>
#include <SignOn/IdentityInfo>
#include <SignOn/SessionData>

Q_LOGGING_CATEGORY(lcSignon, "matrix.secret.signon")

namespace {

// Every signond round trip is asynchronous and this store's interface is
// not, so each call runs a bounded local event loop. The bound matters more
// than its value: a signond that never answers must degrade to a reported
// failure, never to a hung UI thread.
constexpr int kCallTimeoutMs = 10000;

constexpr const char *kMethod = "password";
constexpr const char *kMechanism = "password";

// signond's D-Bus name; the `accounts` policy group grants exactly this.
constexpr const char *kSignondService =
    "com.google.code.AccountsSSO.SingleSignOn";

QString indexKey(const QString &userId, const QString &key)
{
    // The pair is opaque to signond; keep it opaque here too rather than
    // encoding either half into a format something else might parse.
    return userId + QLatin1Char('\x1f') + key;
}

} // namespace

SignonSecretStore::SignonSecretStore(QObject *parent)
    : SecretStore(parent)
{
    probe();
}

SignonSecretStore::~SignonSecretStore() = default;

QString SignonSecretStore::backendName() const
{
    return QStringLiteral("signond (Online Accounts)");
}

void SignonSecretStore::probe()
{
    // Unlike the Secret Service case, presence is a sufficient question
    // here: the `accounts` policy group either grants these interfaces or
    // the profile does not carry it, and a granted caller is not then
    // refused per operation. signond is D-Bus activated, so an activatable
    // name counts as available.
    auto *iface = QDBusConnection::sessionBus().interface();
    if (!iface) {
        m_available = false;
        setError(QStringLiteral("no session bus"));
        qCInfo(lcSignon) << "signond unavailable: no session bus";
        return;
    }
    const QString service = QLatin1String(kSignondService);
    const bool registered =
        iface->isServiceRegistered(service)
        || iface->activatableServiceNames().value().contains(service);
    if (!registered) {
        m_available = false;
        setError(QStringLiteral("signond is not on the session bus"));
        qCInfo(lcSignon) << "signond unavailable:" << lastError();
        return;
    }
    m_available = true;
    qCInfo(lcSignon) << "signond backend ready";
}

quint32 SignonSecretStore::recordedIdentity(const QString &userId,
                                            const QString &key) const
{
    QSettings s;
    s.beginGroup(QStringLiteral("signon-identities"));
    return s.value(indexKey(userId, key), 0u).toUInt();
}

void SignonSecretStore::recordIdentity(const QString &userId,
                                       const QString &key, quint32 id)
{
    QSettings s;
    s.beginGroup(QStringLiteral("signon-identities"));
    s.setValue(indexKey(userId, key), id);
}

void SignonSecretStore::forgetIdentity(const QString &userId,
                                       const QString &key)
{
    QSettings s;
    s.beginGroup(QStringLiteral("signon-identities"));
    s.remove(indexKey(userId, key));
}

QStringList SignonSecretStore::recordedKeys(const QString &userId) const
{
    QSettings s;
    s.beginGroup(QStringLiteral("signon-identities"));
    const QString prefix = userId + QLatin1Char('\x1f');
    QStringList out;
    const auto keys = s.childKeys();
    for (const QString &k : keys) {
        if (k.startsWith(prefix))
            out << k.mid(prefix.size());
    }
    return out;
}

bool SignonSecretStore::storeSecret(const QString &userId,
                                    const QString &key,
                                    const QString &value)
{
    if (!m_available) {
        setError(QStringLiteral("signond unavailable"));
        return false;
    }

    SignOn::IdentityInfo info;
    info.setCaption(QStringLiteral("Lightning"));
    info.setUserName(indexKey(userId, key));
    info.setSecret(value, /*storeSecret=*/true);
    info.setMethod(QLatin1String(kMethod),
                   QStringList{QLatin1String(kMechanism)});
    // Access control is left to signond, which keys it on the caller's
    // AppArmor label. Naming an ACL here could only widen it.

    // Reuse this pair's identity when it has one, so a token refresh does
    // not leak a fresh identity per sign-in.
    const quint32 existing = recordedIdentity(userId, key);
    SignOn::Identity *identity =
        existing != 0 ? SignOn::Identity::existingIdentity(existing)
                      : SignOn::Identity::newIdentity(info);
    if (!identity) {
        setError(QStringLiteral("could not create a signond identity"));
        return false;
    }

    QEventLoop loop;
    bool ok = false;
    quint32 storedId = 0;
    QString err;

    QObject::connect(identity, &SignOn::Identity::credentialsStored, &loop,
                     [&](quint32 id) { ok = true; storedId = id; loop.quit(); });
    QObject::connect(identity,
                     qOverload<const SignOn::Error &>(&SignOn::Identity::error),
                     &loop, [&](const SignOn::Error &e) {
                         err = e.message();
                         loop.quit();
                     });
    QTimer::singleShot(kCallTimeoutMs, &loop, [&] {
        err = QStringLiteral("timed out");
        loop.quit();
    });

    identity->storeCredentials(info);
    loop.exec();
    identity->deleteLater();

    if (!ok) {
        setError(err.isEmpty() ? QStringLiteral("storeCredentials failed") : err);
        qCWarning(lcSignon) << "storeSecret failed:" << lastError();
        return false;
    }
    recordIdentity(userId, key, storedId);
    return true;
}

QString SignonSecretStore::readSecret(const QString &userId,
                                      const QString &key) const
{
    // Every path that cannot ANSWER is a failed read, not a miss: an empty
    // string from a recorded identity would otherwise read as "no saved
    // sign-in" and arm the destructive local reset (CLAUDE.md §6). Only a
    // key that was never recorded is a genuine miss.
    m_lastReadFailed = true;
    if (!m_available) {
        setError(QStringLiteral("signond unavailable"));
        return {};
    }
    const quint32 id = recordedIdentity(userId, key);
    if (id == 0) {
        m_lastReadFailed = false;
        return {};  // Never stored. Not an error, and not "no account".
    }

    SignOn::Identity *identity = SignOn::Identity::existingIdentity(id);
    if (!identity) {
        setError(QStringLiteral("could not open the recorded signond identity"));
        return {};
    }

    // The secret comes back through an auth session, not through queryInfo:
    // signond deliberately withholds stored secrets from identity metadata.
    SignOn::AuthSession *session =
        identity->createSession(QLatin1String(kMethod));
    if (!session) {
        setError(QStringLiteral("could not create a signond auth session"));
        identity->deleteLater();
        return {};
    }

    QEventLoop loop;
    QString secret;
    bool answered = false;
    QObject::connect(session, &SignOn::AuthSession::response, &loop,
                     [&](const SignOn::SessionData &data) {
                         secret = data.getProperty(QStringLiteral("Secret"))
                                      .toString();
                         answered = true;
                         loop.quit();
                     });
    QObject::connect(
        session, qOverload<const SignOn::Error &>(&SignOn::AuthSession::error),
        &loop, [&](const SignOn::Error &e) {
            setError(e.message());
            qCWarning(lcSignon) << "readSecret failed:" << e.message();
            loop.quit();
        });
    QTimer::singleShot(kCallTimeoutMs, &loop, [&] {
        if (!answered)
            setError(QStringLiteral("timed out"));
        loop.quit();
    });

    SignOn::SessionData data;
    session->process(data, QLatin1String(kMechanism));
    loop.exec();

    identity->destroySession(session);
    identity->deleteLater();
    m_lastReadFailed = !answered;
    return secret;
}

bool SignonSecretStore::deleteSecret(const QString &userId, const QString &key)
{
    if (!m_available) {
        setError(QStringLiteral("signond unavailable"));
        return false;
    }
    const quint32 id = recordedIdentity(userId, key);
    if (id == 0)
        return true;  // Absent is the requested end state.

    SignOn::Identity *identity = SignOn::Identity::existingIdentity(id);
    if (!identity) {
        forgetIdentity(userId, key);
        return true;
    }

    QEventLoop loop;
    bool removed = false;
    QObject::connect(identity, &SignOn::Identity::removed, &loop,
                     [&] { removed = true; loop.quit(); });
    QObject::connect(identity,
                     qOverload<const SignOn::Error &>(&SignOn::Identity::error),
                     &loop, [&](const SignOn::Error &e) {
                         setError(e.message());
                         loop.quit();
                     });
    QTimer::singleShot(kCallTimeoutMs, &loop, [&] {
        setError(QStringLiteral("timed out"));
        loop.quit();
    });

    identity->remove();
    loop.exec();
    identity->deleteLater();

    // The index entry goes only once the identity is actually gone: a
    // forgotten handle to a surviving identity is an orphan nothing can
    // reach, which is the failure mode the recorded-location rule exists to
    // prevent.
    if (removed)
        forgetIdentity(userId, key);
    else
        qCWarning(lcSignon) << "deleteSecret failed:" << lastError();
    return removed;
}

bool SignonSecretStore::clearAccountSecrets(const QString &userId)
{
    if (!m_available) {
        setError(QStringLiteral("signond unavailable"));
        return false;
    }
    bool all = true;
    const QStringList keys = recordedKeys(userId);
    for (const QString &key : keys) {
        if (!deleteSecret(userId, key))
            all = false;
    }
    return all;
}

#endif // HAVE_SIGNON
