#pragma once

#include <QHBoxLayout>
#include <QPushButton>
#include <algorithm>

namespace zima::ui {
// Equal shares of the available width, with a common minimum that keeps the
// longest localized action readable. Call again when another action is added.
inline void equalize_button_row(QHBoxLayout* row) {
    row->setSpacing(6);
    int minimum{};
    for(int i=0;i<row->count();++i)
        if(auto* button=qobject_cast<QPushButton*>(row->itemAt(i)->widget())) {
            button->ensurePolished();
            minimum=std::max(minimum,button->sizeHint().width());
        }
    for(int i=0;i<row->count();++i)
        if(auto* button=qobject_cast<QPushButton*>(row->itemAt(i)->widget())) {
            button->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
            button->setMinimumWidth(minimum);
            row->setStretch(i,1);
        }
}
} // namespace zima::ui
