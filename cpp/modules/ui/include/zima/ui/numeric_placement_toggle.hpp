#pragma once

#include <QPushButton>
#include <QStyle>

namespace zima::ui {

// Presentation only: hiding these editors must never reset a value, change
// reference-entry state or notify the modeling/placement preview callbacks.
inline QPushButton* create_numeric_placement_toggle(QWidget* panel) {
    panel->setProperty("zimaNumericPlacementPanel",true);
    auto* button=new QPushButton(QObject::tr("Číselné umístění"),panel->parentWidget());
    button->setObjectName("numericPlacementToggle");
    button->setToolTip(QObject::tr("Zobrazit nebo skrýt číselné nastavení umístění"));
    button->setCheckable(true);
    button->setAutoDefault(false);
    button->setSizePolicy(QSizePolicy::Maximum,QSizePolicy::Fixed);
    button->setIcon(button->style()->standardIcon(QStyle::SP_ArrowRight));
    panel->hide();
    QObject::connect(button,&QPushButton::toggled,panel,[button,panel](bool expanded) {
        panel->setVisible(expanded);
        button->setIcon(button->style()->standardIcon(expanded?QStyle::SP_ArrowDown:QStyle::SP_ArrowRight));
    });
    return button;
}

// Collapsing the numeric presentation must not disable dimension editing in
// the View. Keep the existing visibility guard for fields hidden by a command
// mode, an inactive page, a hidden adapter or a closed dialog.
inline bool is_visible_or_collapsed_numeric_editor(const QWidget* field) {
    if(!field)return false;
    if(field->isVisible())return true;
    for(auto* panel=field->parentWidget();panel;panel=panel->parentWidget())
        if(panel->property("zimaNumericPlacementPanel").toBool())
            return field->isVisibleTo(panel)&&panel->parentWidget()&&panel->parentWidget()->isVisible();
    return false;
}

} // namespace zima::ui
