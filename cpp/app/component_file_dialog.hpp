#pragma once
#include "file_manager_tab.hpp"
#include <zima/ui/properties_subwindow.hpp>
#include <QDialogButtonBox>
#include <QPushButton>
#include <QVBoxLayout>

namespace zima::app {
// Reuse the same directory sources, HTML overview, metadata and thumbnails.
// This internal picker returns one file; insertion owns its usual transaction.
class ComponentFileDialog final : public ui::PropertiesSubWindow {
public:
    ComponentFileDialog(const ApplicationSettings& settings,const QString& working,
            bool skeleton_only,QWidget* parent)
        :PropertiesSubWindow(tr("Vložit komponentu"),parent) {
        setObjectName("componentFileDialog");setProperty("expandBottomTable",true);
        set_initial_size({1100,720});
        browser_=new FileManagerTab(settings,working,{},this,skeleton_only?
            FileManagerTab::Purpose::Skeleton:FileManagerTab::Purpose::Component);
        content_layout()->addWidget(browser_,1);
        buttons()->button(QDialogButtonBox::Ok)->setEnabled(false);
        browser_->component_selection_changed=[this](const QString& path){
            buttons()->button(QDialogButtonBox::Ok)->setEnabled(!path.isEmpty());
        };
        browser_->component_file_activated=[this](const QString& path){
            if(!path.isEmpty()&&path==selected_file())buttons()->button(QDialogButtonBox::Ok)->click();
        };
    }
    FileManagerTab* browser() const{return browser_;}
    QString selected_file() const{return browser_->selected_component_file();}
protected:
    bool submit() override{return !selected_file().isEmpty();}
private:
    FileManagerTab* browser_{};
};
}
