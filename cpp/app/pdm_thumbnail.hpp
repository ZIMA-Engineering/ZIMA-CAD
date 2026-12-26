#pragma once
#include "pdm_preview.hpp"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>

namespace zima::app {
// Bind only disposable lab thumbnails to the bytes just saved. An old image
// left behind after an external edit must not follow the next revision.
inline bool mark_pdm_thumbnail(QImage& image, const QString& path) {
    const auto home = pdm_preview_home();
    if (home.isEmpty() || !QDir::isAbsolutePath(home)) return false;
    const auto work = QFileInfo(QDir(home).filePath("work")).canonicalFilePath();
    if (work.isEmpty() || !QFileInfo(path).canonicalFilePath().startsWith(work + '/')) return false;
    QFile source(path);
    if (!source.open(QIODevice::ReadOnly) || source.size() > 32 * 1024 * 1024) return false;
    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (!hash.addData(&source)) return false;
    image.setText(QStringLiteral("ZimaDocumentSHA256"), QString::fromLatin1(hash.result().toHex()));
    return true;
}
} // namespace zima::app
