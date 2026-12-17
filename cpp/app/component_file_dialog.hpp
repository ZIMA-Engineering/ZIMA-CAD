#pragma once
#include "file_manager_tab.hpp"
#include <zima/ui/properties_subwindow.hpp>
#include <QDialogButtonBox>
#include <QPushButton>
#include <QVBoxLayout>

namespace zima::app {
// Reuse the same directory sources, HTML overview, metadata and thumbnails.
// This internal picker returns one file; insertion owns its usual transaction.
class ComponentFileDialog : public ui::PropertiesSubWindow {
public:
    ComponentFileDialog(const ApplicationSettings& settings,const QString& working,
            bool skeleton_only,QWidget* parent)
        :ComponentFileDialog(settings,working,skeleton_only?FileManagerTab::Purpose::Skeleton:
            FileManagerTab::Purpose::Component,tr("Vložit komponentu"),parent){}
protected:
    ComponentFileDialog(const ApplicationSettings& settings,const QString& working,
            FileManagerTab::Purpose purpose,const QString& title,QWidget* parent)
        :PropertiesSubWindow(title,parent) {
        setObjectName("componentFileDialog");setProperty("expandBottomTable",true);
        set_initial_size({1100,720});
        browser_=new FileManagerTab(settings,working,{},this,purpose);
        if(purpose==FileManagerTab::Purpose::DxfBlock){
            auto* row=new QHBoxLayout;
            row->addWidget(browser_,1);
            side_=new QVBoxLayout;
            row->addLayout(side_);
            content_layout()->addLayout(row,1);
        }else content_layout()->addWidget(browser_,1);
        buttons()->button(QDialogButtonBox::Ok)->setEnabled(false);
        browser_->component_selection_changed=[this](const QString& path){
            buttons()->button(QDialogButtonBox::Ok)->setEnabled(!path.isEmpty());
        };
        browser_->component_file_activated=[this](const QString& path){
            if(!path.isEmpty()&&path==selected_file())buttons()->button(QDialogButtonBox::Ok)->click();
        };
    }
    QVBoxLayout* side_{};
public:
    FileManagerTab* browser() const{return browser_;}
    QString selected_file() const{return browser_->selected_component_file();}
    static ComponentFileDialog* source_picker(const ApplicationSettings& settings,const QString& working,
            QWidget* parent,const QString& title,auto parameters) {
        auto* picker=new ComponentFileDialog(settings,working,false,parent);
        picker->set_internal_title(title);
        picker->setObjectName("componentSourceFileDialog");
        picker->browser()->native_parameters_requested=std::move(parameters);
        picker->browser()->refresh_contents();
        picker->setAttribute(Qt::WA_DeleteOnClose);
        return picker;
    }
protected:
    bool submit() override{return !selected_file().isEmpty();}
private:
    FileManagerTab* browser_{};
};
}
