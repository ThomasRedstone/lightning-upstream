#include "PushPayload.h"
#include "platform/UbuntuTouchPush.h"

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
};

void UtPushTest::clickAppIdDropsTheVersion()
{
    QCOMPARE(UbuntuTouchPush::clickAppId("lightning.thomasredstone_lightning_0.10.7"),
             QStringLiteral("lightning.thomasredstone_lightning"));
    QCOMPARE(UbuntuTouchPush::clickAppId(""), QString());
    QCOMPARE(UbuntuTouchPush::clickAppId("lightning-matrix"), QString());
}

void UtPushTest::pathQuotingMatchesThePushService()
{
    QCOMPARE(UbuntuTouchPush::quotePathElement(QStringLiteral("lightning.thomasredstone")),
             QStringLiteral("lightning_2ethomasredstone"));
    QCOMPARE(UbuntuTouchPush::quotePathElement(QStringLiteral("a-b_c")),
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
        QStringLiteral("p_a"));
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

QTEST_GUILESS_MAIN(UtPushTest)
#include "UtPushTest.moc"
