#pragma once

#include <QJsonObject>
#include <QString>

namespace utpush {

struct Card {
    QString tag;          // room id; empty when the push names no room
    QJsonObject output;   // what lomiri-push-service reads back
};

// Maps a gateway payload to the helper's output. Accepts the UBports shape
// ({"message": <matrix notification>}) and the bare Matrix one
// ({"notification": {...}}). A push with no event_id is a badge update (the
// room was read elsewhere): it carries only the counter, no card.
Card cardFor(const QJsonObject &input, const QString &appId);

} // namespace utpush
