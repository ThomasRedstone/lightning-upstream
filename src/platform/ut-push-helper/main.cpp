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

    const utpush::Card card =
        utpush::cardFor(input, QString::fromLatin1(kAppId), hints);
    if (!card.tag.isEmpty())
        clearRoomCards(card.tag);

    QFile out(QString::fromLocal8Bit(argv[2]));
    if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return 1;
    out.write(QJsonDocument(card.output).toJson(QJsonDocument::Compact));
    return 0;
}
