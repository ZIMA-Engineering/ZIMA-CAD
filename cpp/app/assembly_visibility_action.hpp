#pragma once
#include "resource_icon.hpp"
#include <zima/workspace/component_visibility.hpp>
#include <zima/workspace/component_source_operations.hpp>
#include <QMenu>
#include <QMessageBox>

namespace zima::app {
// Scope is an Assembly occurrence (empty for the displayed root). Opening a
// source for this explicit edit does not activate it or replace the top View.
inline void add_assembly_show_all_action(QMenu& menu,workspace::Workspace& live,
        std::string top,assembly::InstancePath scope,std::function<void()> changed) {
    auto* action=menu.addAction(resource_icon("show"),QObject::tr("Zobrazit vše"));
    action->setObjectName("assemblyShowAllAction");
    action->setToolTip(QObject::tr("Zobrazí všechny přímé komponenty této sestavy. Potlačené komponenty zůstanou potlačené."));
    QObject::connect(action,&QAction::triggered,&menu,[&live,&menu,top=std::move(top),scope=std::move(scope),changed=std::move(changed)] {
        try {
            const auto id=scope.occurrence_ids.empty()?top:
                workspace::open_component_source(live,top,scope).document_id;
            if(workspace::show_all_components(live,id))changed();
        }catch(const std::exception& error) {
            QMessageBox::warning(menu.parentWidget(),QObject::tr("Zobrazit vše"),QObject::tr(error.what()));
        }
    });
}
}
