#pragma once

#include <QJsonObject>
#include <QList>
#include <QString>

#include "matrix/RoomInfo.h"

namespace utpush {

// "pkg_app" from the launcher's APP_ID ("pkg_app_version"), or empty when not
// running as a click.
QString clickAppId(const QByteArray &appIdEnv);

// lomiri-push-service object-path quoting: every byte outside [A-Za-z0-9]
// becomes _xx (lowercase hex).
QString quotePathElement(const QString &element);

// The helper's hints: both preview levels, plus room names wherever the level
// that applies to the room is not Private.
QJsonObject hintsFor(const QList<RoomInfo> &rooms, int preview, int previewEncrypted);

} // namespace utpush
