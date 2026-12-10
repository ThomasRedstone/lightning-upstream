#pragma once

#include <QJsonObject>
#include <QString>

namespace utpush {

struct Card {
    QString tag;          // room id; empty when the push names no room
    QJsonObject output;   // what lomiri-push-service reads back
};

// Where the app leaves hints for the helper: the notification preview level
// and, unless that level is Private, room display names. Lets an ids-only
// push show a room name without the gateway ever seeing it.
QString hintsPath(const QString &home, const QString &pkg);

// Maps a gateway payload to the helper's output. Accepts the UBports shape
// ({"message": <matrix notification>}) and the bare Matrix one
// ({"notification": {...}}). A push with no event_id is a badge update (the
// room was read elsewhere): it carries only the counter, no card.
// `hints` is the parsed hints file, or empty.
Card cardFor(const QJsonObject &input, const QString &appId,
             const QJsonObject &hints = {});

// True when the push is an encrypted event with content and the preview
// level for its room would show the message text, i.e. worth decrypting.
bool wantsDecryption(const QJsonObject &input, const QJsonObject &hints);

// The app's crypto store directory from the hints, or empty.
QString cryptoStore(const QJsonObject &hints);

// The push with the decryptor's answer ({"ok":true,"type","msgtype","body"})
// in place of the ciphertext; unchanged when the answer is not ok.
QJsonObject withDecrypted(const QJsonObject &input, const QJsonObject &decrypted);

} // namespace utpush
