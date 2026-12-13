#pragma once

#include <QDir>
#include <QPixmap>
#include <QWidget>
#include <stdexcept>

namespace zima::tests {
// Verification fixtures only. Keep the native pixels and the selected language together.
inline void save_guide_snapshot(QWidget& widget,const QString& language,const QString& name,
                                const QString& group={}) {
    const auto root=qEnvironmentVariable("ZIMA_CAPTURE_GUIDE_DIALOGS");
    if(root.isEmpty())return;
    const QDir output(QDir(root).filePath(group.isEmpty()?language:group+"/"+language));
    if(!QDir::isAbsolutePath(root)||!QDir().mkpath(output.absolutePath())||
       !widget.grab().save(output.filePath(name+".png")))
        throw std::runtime_error("Cannot save native guide screenshot");
}
}
