#include "PushPayload.h"
#include "platform/UtPushSupport.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QTest>

class UtPushTest : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void clickAppIdDropsTheVersion();
    void pathQuotingMatchesThePushService();
    void aGatewayMessageBecomesARoomCard();
    void aBareMatrixNotificationIsAcceptedToo();
    void aPushWithoutAnEventOnlyUpdatesTheBadge();
    void hintsCarryNamesOnlyWhereThePreviewAllowsIt();
    void hintsNameAnIdsOnlyPush();
    void fullContentFollowsThePreviewLevel();
    void encryptedRoomsUseTheirOwnLevel();
    void decryptionIsAskedForOnlyWhenTheTextMayShow();
    void aDecryptedPushShowsTheTextUnderTheEncryptedLevel();
};

void UtPushTest::clickAppIdDropsTheVersion()
{
    QCOMPARE(utpush::clickAppId("lightning.thomasredstone_lightning_0.10.7"),
             QStringLiteral("lightning.thomasredstone_lightning"));
    QCOMPARE(utpush::clickAppId(""), QString());
    QCOMPARE(utpush::clickAppId("lightning-matrix"), QString());
}

void UtPushTest::pathQuotingMatchesThePushService()
{
    QCOMPARE(utpush::quotePathElement(QStringLiteral("lightning.thomasredstone")),
             QStringLiteral("lightning_2ethomasredstone"));
    QCOMPARE(utpush::quotePathElement(QStringLiteral("a-b_c")),
             QStringLiteral("a_2db_5fc"));
}

static QJsonObject parse(const char *json)
{
    return QJsonDocument::fromJson(json).object();
}

void UtPushTest::aGatewayMessageBecomesARoomCard()
{
    const auto card = utpush::cardFor(parse(R"({"message":{
        "event_id":"$e","room_id":"!r:example.org","prio":"high",
        "counts":{"unread":3}}})"),
        QStringLiteral("lightning.thomasredstone_lightning"));
    QCOMPARE(card.tag, QStringLiteral("!r:example.org"));
    const QJsonObject n = card.output.value(QStringLiteral("notification")).toObject();
    QCOMPARE(n.value(QStringLiteral("tag")).toString(), QStringLiteral("!r:example.org"));
    const QJsonObject c = n.value(QStringLiteral("card")).toObject();
    QCOMPARE(c.value(QStringLiteral("summary")).toString(), QStringLiteral("Lightning"));
    QCOMPARE(c.value(QStringLiteral("body")).toString(), QStringLiteral("New message"));
    QCOMPARE(c.value(QStringLiteral("actions")).toArray().first().toString(),
             QStringLiteral("appid://lightning.thomasredstone/lightning/current-user-version"));
    const QJsonObject badge = n.value(QStringLiteral("emblem-counter")).toObject();
    QCOMPARE(badge.value(QStringLiteral("count")).toInt(), 3);
    QVERIFY(badge.value(QStringLiteral("visible")).toBool());
}

void UtPushTest::aBareMatrixNotificationIsAcceptedToo()
{
    const auto card = utpush::cardFor(parse(R"({"notification":{
        "event_id":"$e","room_id":"!r:x","room_name":"Ops","counts":{"unread":1}}})"),
        QStringLiteral("p_a"), QJsonObject{{QStringLiteral("preview"), 1}});
    const QJsonObject c = card.output.value(QStringLiteral("notification")).toObject()
        .value(QStringLiteral("card")).toObject();
    QCOMPARE(c.value(QStringLiteral("summary")).toString(), QStringLiteral("Ops"));
}

void UtPushTest::aPushWithoutAnEventOnlyUpdatesTheBadge()
{
    const auto card = utpush::cardFor(parse(R"({"message":{
        "room_id":"!r:x","counts":{"unread":0}}})"), QStringLiteral("p_a"));
    QCOMPARE(card.tag, QStringLiteral("!r:x"));
    const QJsonObject n = card.output.value(QStringLiteral("notification")).toObject();
    QVERIFY(!n.contains(QStringLiteral("card")));
    QVERIFY(!n.value(QStringLiteral("emblem-counter")).toObject()
                 .value(QStringLiteral("visible")).toBool());
}

static RoomInfo room(const char *id, const char *name, bool encrypted)
{
    RoomInfo r;
    r.id = QString::fromLatin1(id);
    r.name = QString::fromLatin1(name);
    r.encrypted = encrypted;
    return r;
}

static QJsonObject cardOf(const QJsonObject &input, const QJsonObject &hints)
{
    return utpush::cardFor(input, QStringLiteral("p_a"), hints).output
        .value(QStringLiteral("notification")).toObject()
        .value(QStringLiteral("card")).toObject();
}

void UtPushTest::hintsCarryNamesOnlyWhereThePreviewAllowsIt()
{
    const QList<RoomInfo> rooms{room("!a:x", "Plain", false), room("!b:x", "Secret", true)};
    // Private everywhere: no room list at all.
    QVERIFY(!utpush::hintsFor(rooms, 2, 3).contains(QStringLiteral("rooms")));
    // Sender only, encrypted rooms Private: only the plain room is named.
    const QJsonObject mixed = utpush::hintsFor(rooms, 1, 2)
        .value(QStringLiteral("rooms")).toObject();
    QCOMPARE(mixed.value(QStringLiteral("!a:x")).toObject()
                 .value(QStringLiteral("name")).toString(), QStringLiteral("Plain"));
    QVERIFY(!mixed.value(QStringLiteral("!b:x")).toObject().contains(QStringLiteral("name")));
    QVERIFY(mixed.value(QStringLiteral("!b:x")).toObject()
                .value(QStringLiteral("encrypted")).toBool());
}

void UtPushTest::hintsNameAnIdsOnlyPush()
{
    const QJsonObject hints = utpush::hintsFor({room("!a:x", "Plain", false)}, 1, 3);
    const QJsonObject c = cardOf(parse(R"({"message":{"event_id":"$e","room_id":"!a:x"}})"), hints);
    QCOMPARE(c.value(QStringLiteral("summary")).toString(), QStringLiteral("Plain"));
    QCOMPARE(c.value(QStringLiteral("body")).toString(), QStringLiteral("New message"));
    // No hints file: nothing personal, even if the payload carries names.
    const QJsonObject bare = cardOf(parse(R"({"message":{"event_id":"$e","room_id":"!a:x",
        "room_name":"Plain","sender_display_name":"Ann","type":"m.room.message",
        "content":{"body":"hi"}}})"), {});
    QCOMPARE(bare.value(QStringLiteral("summary")).toString(), QStringLiteral("Lightning"));
    QCOMPARE(bare.value(QStringLiteral("body")).toString(), QStringLiteral("New message"));
}

void UtPushTest::fullContentFollowsThePreviewLevel()
{
    const QJsonObject push = parse(R"({"message":{"event_id":"$e","room_id":"!a:x",
        "room_name":"Plain","sender_display_name":"Ann","type":"m.room.message",
        "content":{"body":"hi"}}})");
    const QList<RoomInfo> rooms{room("!a:x", "Plain", false)};
    QCOMPARE(cardOf(push, utpush::hintsFor(rooms, 0, 3)).value(QStringLiteral("body")).toString(),
             QStringLiteral("Ann: hi"));
    QCOMPARE(cardOf(push, utpush::hintsFor(rooms, 1, 3)).value(QStringLiteral("body")).toString(),
             QStringLiteral("New message from Ann"));
    const QJsonObject priv = cardOf(push, utpush::hintsFor(rooms, 2, 3));
    QCOMPARE(priv.value(QStringLiteral("summary")).toString(), QStringLiteral("Lightning"));
    QCOMPARE(priv.value(QStringLiteral("body")).toString(), QStringLiteral("New message"));
}

void UtPushTest::encryptedRoomsUseTheirOwnLevel()
{
    const QJsonObject push = parse(R"({"message":{"event_id":"$e","room_id":"!b:x",
        "room_name":"Secret","sender_display_name":"Ann","type":"m.room.encrypted"}})");
    const QList<RoomInfo> rooms{room("!b:x", "Secret", true)};
    const QJsonObject priv = cardOf(push, utpush::hintsFor(rooms, 0, 2));
    QCOMPARE(priv.value(QStringLiteral("summary")).toString(), QStringLiteral("Lightning"));
    QCOMPARE(priv.value(QStringLiteral("body")).toString(), QStringLiteral("New message"));
    const QJsonObject named = cardOf(push, utpush::hintsFor(rooms, 0, 3));
    QCOMPARE(named.value(QStringLiteral("summary")).toString(), QStringLiteral("Secret"));
    QCOMPARE(named.value(QStringLiteral("body")).toString(), QStringLiteral("New message from Ann"));
}

static QJsonObject encryptedPush()
{
    return parse(R"({"message":{"event_id":"$e","room_id":"!b:x","room_name":"Secret",
        "sender_display_name":"Ann","type":"m.room.encrypted",
        "content":{"algorithm":"m.megolm.v1.aes-sha2","ciphertext":"x"}}})");
}

void UtPushTest::decryptionIsAskedForOnlyWhenTheTextMayShow()
{
    const QList<RoomInfo> rooms{room("!b:x", "Secret", true)};
    QJsonObject hints = utpush::hintsFor(rooms, 0, 3);
    QVERIFY(!utpush::wantsDecryption(encryptedPush(), hints));   // no store named
    hints.insert(QStringLiteral("cryptoStores"), QJsonArray{QStringLiteral("/s")});
    QVERIFY(utpush::wantsDecryption(encryptedPush(), hints));
    QCOMPARE(utpush::cryptoStore(hints), QStringLiteral("/s"));
    QJsonObject senderOnly = utpush::hintsFor(rooms, 0, 1);
    senderOnly.insert(QStringLiteral("cryptoStores"), QJsonArray{QStringLiteral("/s")});
    QVERIFY(!utpush::wantsDecryption(encryptedPush(), senderOnly));
    QVERIFY(!utpush::wantsDecryption(
        parse(R"({"message":{"event_id":"$e","room_id":"!b:x"}})"), hints));
    QCOMPARE(utpush::cryptoStore({}), QString());
}

void UtPushTest::aDecryptedPushShowsTheTextUnderTheEncryptedLevel()
{
    const QList<RoomInfo> rooms{room("!b:x", "Secret", true)};
    const QJsonObject decrypted{{QStringLiteral("ok"), true},
                                {QStringLiteral("type"), QStringLiteral("m.room.message")},
                                {QStringLiteral("msgtype"), QStringLiteral("m.text")},
                                {QStringLiteral("body"), QStringLiteral("hi")}};
    const QJsonObject push = utpush::withDecrypted(encryptedPush(), decrypted);
    QCOMPARE(cardOf(push, utpush::hintsFor(rooms, 0, 3)).value(QStringLiteral("body")).toString(),
             QStringLiteral("Ann: hi"));
    // The general level allows text, the encrypted one does not.
    QCOMPARE(cardOf(push, utpush::hintsFor(rooms, 0, 1)).value(QStringLiteral("body")).toString(),
             QStringLiteral("New message from Ann"));
    // A failed decryption leaves the push as it was.
    const QJsonObject failed{{QStringLiteral("ok"), false}};
    QCOMPARE(utpush::withDecrypted(encryptedPush(), failed), encryptedPush());
    const QJsonObject image{{QStringLiteral("ok"), true},
                            {QStringLiteral("type"), QStringLiteral("m.room.message")},
                            {QStringLiteral("msgtype"), QStringLiteral("m.image")},
                            {QStringLiteral("body"), QStringLiteral("IMG_1.jpg")}};
    QCOMPARE(cardOf(utpush::withDecrypted(encryptedPush(), image), utpush::hintsFor(rooms, 0, 3))
                 .value(QStringLiteral("body")).toString(),
             QStringLiteral("Ann sent an image"));
}

QTEST_GUILESS_MAIN(UtPushTest)
#include "UtPushTest.moc"
