#pragma once
#include "tool_button_style.hpp"
#include <QHBoxLayout>
#include <QToolButton>

namespace zima::app {
inline QHBoxLayout* application_mode_layout(QWidget* selector){
    selector->setObjectName("applicationModeSelector");
    selector->setSizePolicy(QSizePolicy::Preferred,QSizePolicy::Fixed);
    selector->setStyleSheet(
        QStringLiteral("QWidget#applicationModeSelector {"
            "border-left:1px solid palette(mid); padding-left:5px;}")+
        command_button_style());
    auto* layout=new QHBoxLayout(selector);
    layout->setContentsMargins(6,0,3,0);
    layout->setSpacing(2);
    return layout;
}

inline void add_application_mode_button(QHBoxLayout* layout,QToolButton* button){
    button->setAutoRaise(true);
    button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    button->setIconSize(QSize(16,16));
    button->setMinimumWidth(112);
    button->setFixedHeight(26);
    button->setSizePolicy(QSizePolicy::Preferred,QSizePolicy::Fixed);
    layout->addWidget(button);
}
}
