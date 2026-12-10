// lomiri-push-service helper: `lightning-push-helper <in> <out>`.
// Reads the UBports Matrix gateway payload and writes the notification card.
// What the card shows follows the app's notification preview setting, read
// from the hints file the app keeps; with no hints it shows nothing personal.

#include "PushPayload.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>

#ifdef HAVE_QT_DBUS
#include <QDBusConnection>
#include <QDBusMessage>
#endif

namespace {

constexpr const char *kAppId = "lightning.thomasredstone_lightning";

void clearRoomCards(const QString &tag)
{
#ifdef HAVE_QT_DBUS
    QDBusMessage call = QDBusMessage::createMethodCall(
        QStringLiteral("com.lomiri.Postal"),
        QStringLiteral("/com/lomiri/Postal/lightning_2ethomasredstone"),
        QStringLiteral("com.lomiri.Postal"), QStringLiteral("ClearPersistent"));
    call << QString::fromLatin1(kAppId) << tag;
    // Best effort: a stale card is cosmetic, a hung helper is killed.
    QDBusConnection::sessionBus().call(call, QDBus::Block, 1000);
#else
    Q_UNUSED(tag);
#endif
}

// lomiri-push-service kills the helper at 5 s; leave room to write the card.
constexpr int kDecryptBudgetMs = 3000;

QJsonObject decrypt(const QString &storeDir, const QJsonObject &input)
{
    const QString decryptor =
        QCoreApplication::applicationDirPath() + QStringLiteral("/lightning-push-decrypt");
    if (!QFile::exists(decryptor))
        return {};
    QJsonObject notification = input.value(QStringLiteral("message")).toObject();
    if (notification.contains(QStringLiteral("notification")))
        notification = notification.value(QStringLiteral("notification")).toObject();
    if (notification.isEmpty())
        notification = input.value(QStringLiteral("notification")).toObject();
    QProcess proc;
    proc.setProcessChannelMode(QProcess::SeparateChannels);
    proc.start(decryptor, {storeDir});
    if (!proc.waitForStarted(1000))
        return {};
    proc.write(QJsonDocument(notification).toJson(QJsonDocument::Compact));
    proc.closeWriteChannel();
    if (!proc.waitForFinished(kDecryptBudgetMs)) {
        proc.kill();
        proc.waitForFinished(200);
        return {};
    }
    return QJsonDocument::fromJson(proc.readAllStandardOutput()).object();
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    if (argc < 3)
        return 2;

    QFile in(QString::fromLocal8Bit(argv[1]));
    if (!in.open(QIODevice::ReadOnly))
        return 1;
    const QJsonObject input = QJsonDocument::fromJson(in.readAll()).object();
    in.close();

    QJsonObject hints;
    QFile hintsFile(utpush::hintsPath(
        QDir::homePath(), QString::fromLatin1(kAppId).section(QLatin1Char('_'), 0, 0)));
    if (hintsFile.open(QIODevice::ReadOnly))
        hints = QJsonDocument::fromJson(hintsFile.read(4 * 1024 * 1024)).object();

    QJsonObject push = input;
    if (utpush::wantsDecryption(input, hints))
        push = utpush::withDecrypted(input, decrypt(utpush::cryptoStore(hints), input));

    const utpush::Card card =
        utpush::cardFor(push, QString::fromLatin1(kAppId), hints);
    if (!card.tag.isEmpty())
        clearRoomCards(card.tag);

    QFile out(QString::fromLocal8Bit(argv[2]));
    if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return 1;
    out.write(QJsonDocument(card.output).toJson(QJsonDocument::Compact));
    return 0;
}
