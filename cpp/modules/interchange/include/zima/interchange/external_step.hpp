#pragma once
#include <QString>
class QTemporaryDir;

namespace zima::interchange::external_step {
inline QString application(const QString& suffix) {
    if (suffix.compare("blend", Qt::CaseInsensitive) == 0)
        return QStringLiteral("Blender");
    if (suffix.compare("sc", Qt::CaseInsensitive) == 0)
        return QStringLiteral("SolidCraft");
    if (suffix.compare("ifc", Qt::CaseInsensitive) == 0)
        return QStringLiteral("IfcOpenShell");
    if (suffix.compare("mitcad", Qt::CaseInsensitive) == 0 ||
        suffix.compare("f3d", Qt::CaseInsensitive) == 0 || suffix.compare("ipt", Qt::CaseInsensitive) == 0)
        return QStringLiteral("MitCad");
    return {};
}

QString executable(const QString& suffix);
// Synchronous. The caller owns a new private directory through final STEP transfer.
QString convert(const QString& executable, const QString& source, const QTemporaryDir& staging);
} // namespace zima::interchange::external_step
