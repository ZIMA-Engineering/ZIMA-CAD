#pragma once

#include "resource_icon.hpp"
#include <QMenu>

namespace zima::app {
inline QAction* add_activation_action(QMenu& menu, const QIcon& icon, bool active) {
    return active ? menu.addAction(resource_icon("active-check"), QObject::tr("Aktivní"))
                  : menu.addAction(icon, QObject::tr("Aktivovat"));
}
}
