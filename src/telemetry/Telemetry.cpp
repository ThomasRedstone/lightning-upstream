#include "telemetry/Telemetry.h"

#ifdef LIGHTNING_HAVE_TELEMETRY

#include <QCoreApplication>
#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QThread>
#include <QTimer>
#include <QUrl>

Q_LOGGING_CATEGORY(lcTelemetry, "lightning.telemetry")

namespace telemetry {
namespace {

constexpr int kSendTimeoutMs = 2000;
struct Config {
    bool enabled = false;
    QString endpoint;
    QString version;
};

Config &config()
{
    static Config c;
    return c;
}

// The worker owns the network stack: QNetworkAccessManager belongs to one
// thread, and the point of this class is that the GUI thread never waits.
class Worker : public QObject
{
    Q_OBJECT
public:
    explicit Worker(QString endpoint, QString version)
        : m_endpoint(std::move(endpoint)), m_version(std::move(version))
    {
    }

public slots:
    void post(const QString &payload)
    {
        if (!m_net)
            m_net = new QNetworkAccessManager(this);
        QNetworkRequest request{QUrl(m_endpoint + QStringLiteral("/v1/logs"))};
        request.setHeader(QNetworkRequest::ContentTypeHeader,
                          QStringLiteral("application/json"));
        request.setTransferTimeout(kSendTimeoutMs);
        QNetworkReply *reply = m_net->post(request, payload.toUtf8());
        // Errors are the expected case on a device with no broker, so they
        // are counted and dropped rather than reported. Logging each one
        // would turn a missing broker into log spam.
        QObject::connect(reply, &QNetworkReply::finished, reply, [reply] {
            reply->deleteLater();
        });
    }

private:
    QString m_endpoint;
    QString m_version;
    QNetworkAccessManager *m_net = nullptr;
};

// Owned for the process lifetime; torn down by shutdown().
QThread *g_thread = nullptr;
Worker *g_worker = nullptr;

// Everything is assembled with QJsonDocument rather than string
// concatenation: the broker silently DROPS a malformed payload with no
// error back, so a hand-rolled escape that is subtly wrong is
// indistinguishable from a broker that is not running.
QJsonObject stringAttribute(const QString &key, const QString &value)
{
    QJsonObject inner;
    inner.insert(QStringLiteral("stringValue"), value);
    QJsonObject attr;
    attr.insert(QStringLiteral("key"), key);
    attr.insert(QStringLiteral("value"), inner);
    return attr;
}

QJsonObject intAttribute(const QString &key, qint64 value)
{
    QJsonObject inner;
    // intValue is a JSON STRING in OTLP/JSON. A number here is dropped by
    // the collector with no error returned.
    inner.insert(QStringLiteral("intValue"), QString::number(value));
    QJsonObject attr;
    attr.insert(QStringLiteral("key"), key);
    attr.insert(QStringLiteral("value"), inner);
    return attr;
}

QString buildPayload(const QString &kind,
                     const QString &summary,
                     const QVariantMap &attributes)
{
    QJsonArray resourceAttrs{
        stringAttribute(QStringLiteral("service.name"),
                        QStringLiteral("lightning")),
        stringAttribute(QStringLiteral("service.version"), config().version),
    };

    QJsonArray recordAttrs{
        stringAttribute(QStringLiteral("event.kind"), kind),
    };
    for (auto it = attributes.constBegin(); it != attributes.constEnd(); ++it) {
        switch (it.value().typeId()) {
        case QMetaType::QString:
            recordAttrs.append(stringAttribute(it.key(), it.value().toString()));
            break;
        case QMetaType::Int:
        case QMetaType::UInt:
        case QMetaType::LongLong:
        case QMetaType::ULongLong:
            recordAttrs.append(intAttribute(it.key(), it.value().toLongLong()));
            break;
        case QMetaType::Bool:
            recordAttrs.append(stringAttribute(
                it.key(), it.value().toBool() ? QStringLiteral("true")
                                              : QStringLiteral("false")));
            break;
        default:
            // Deliberately dropped. Guessing at a type is how an
            // unexpected value ends up stringified into an attribute.
            break;
        }
    }

    QJsonObject body;
    body.insert(QStringLiteral("stringValue"), summary);

    QJsonObject record;
    // timeUnixNano is a JSON string too.
    record.insert(QStringLiteral("timeUnixNano"),
                  QString::number(QDateTime::currentMSecsSinceEpoch()
                                  * 1000000LL));
    record.insert(QStringLiteral("severityText"), QStringLiteral("INFO"));
    record.insert(QStringLiteral("body"), body);
    record.insert(QStringLiteral("attributes"), recordAttrs);

    QJsonObject scope;
    scope.insert(QStringLiteral("name"), QStringLiteral("lightning"));

    QJsonObject scopeLogs;
    scopeLogs.insert(QStringLiteral("scope"), scope);
    scopeLogs.insert(QStringLiteral("logRecords"), QJsonArray{record});

    QJsonObject resource;
    resource.insert(QStringLiteral("attributes"), resourceAttrs);

    QJsonObject resourceLogs;
    resourceLogs.insert(QStringLiteral("resource"), resource);
    resourceLogs.insert(QStringLiteral("scopeLogs"), QJsonArray{scopeLogs});

    QJsonObject root;
    root.insert(QStringLiteral("resourceLogs"), QJsonArray{resourceLogs});

    return QString::fromUtf8(
        QJsonDocument(root).toJson(QJsonDocument::Compact));
}

} // namespace

void initialize(const QString &serviceVersion)
{
    Config &c = config();
    if (c.enabled)
        return;

    // OFF unless asked for. Anything other than "1" leaves this inert,
    // including the empty string, so an exported-but-blank variable in a
    // shell profile cannot switch it on by accident.
    if (qEnvironmentVariable("LIGHTNING_TELEMETRY") != QStringLiteral("1"))
        return;

    // NO DEFAULT ENDPOINT, deliberately. Defaulting to the loopback broker
    // would be harmless in practice — it reaches only a collector the
    // device's own owner configured, and nothing at all otherwise — but a
    // destination nobody typed is still a destination nobody chose. Both
    // the switch and the address have to be stated.
    c.endpoint = qEnvironmentVariable("LIGHTNING_OTEL_ENDPOINT");
    if (c.endpoint.isEmpty()) {
        qCInfo(lcTelemetry)
            << "telemetry requested but LIGHTNING_OTEL_ENDPOINT is unset —"
            << "no destination, so nothing is sent";
        return;
    }
    c.version = serviceVersion;
    c.enabled = true;

    g_thread = new QThread;
    g_thread->setObjectName(QStringLiteral("lightning-telemetry"));
    g_worker = new Worker(c.endpoint, c.version);
    g_worker->moveToThread(g_thread);
    QObject::connect(g_thread, &QThread::finished, g_worker,
                     &QObject::deleteLater);
    g_thread->start();

    qCInfo(lcTelemetry) << "telemetry enabled, endpoint" << c.endpoint;
    event(QStringLiteral("app.start"), QStringLiteral("Lightning started"));
}

bool isEnabled()
{
    return config().enabled;
}

void event(const QString &kind,
           const QString &summary,
           const QVariantMap &attributes)
{
    if (!config().enabled)
        return;
    const QString payload = buildPayload(kind, summary, attributes);
    if (!g_worker)
        return;
    QMetaObject::invokeMethod(g_worker, "post", Qt::QueuedConnection,
                              Q_ARG(QString, payload));
}

void shutdown()
{
    Config &c = config();
    if (!c.enabled)
        return;
    c.enabled = false;
    if (!g_thread)
        return;
    g_thread->quit();
    // Bounded: a broker that never answers must not hold up exit.
    g_thread->wait(kSendTimeoutMs);
    g_thread = nullptr;
    g_worker = nullptr;
}

} // namespace telemetry

#include "Telemetry.moc"

#endif // LIGHTNING_HAVE_TELEMETRY
