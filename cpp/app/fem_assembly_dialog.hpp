#pragma once
#include "fem_source_table.hpp"
#include <zima/ui/properties_subwindow.hpp>
#include <QFormLayout>
#include <QGroupBox>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QCheckBox>

namespace zima::app {
class FemAssemblyDialog final:public ui::PropertiesSubWindow {
public:
    std::function<void()> changed;
    FemAssemblyDialog(assembly::FemStudy value,std::function<void(assembly::FemStudy)> commit,QWidget* parent)
        :PropertiesSubWindow(tr("Assembly FEM properties"),parent),initial_(std::move(value)),commit_(std::move(commit)) {
        setObjectName("femAssemblyDialog");setAttribute(Qt::WA_DeleteOnClose);setProperty("expandBottomTable",true);
        auto* form=new QFormLayout;form_=form;name_=new QLineEdit(QString::fromStdString(initial_.name),this);
        name_->setObjectName("femStudyName");form->addRow(tr("Název"),name_);content_layout()->addLayout(form);
        sources_=new FemSourceTable(initial_.sources,this);sources_->setObjectName("femStudySources");content_layout()->addWidget(sources_);
        bind(sources_);
        explanation_=new QLabel(tr("Geometry and material come from the selected Parts. Touching Bodies transfer load only through an explicit bonded connection."),this);
        explanation_->setWordWrap(true);content_layout()->addWidget(explanation_);
        scroll_=new QScrollArea(this);scroll_->setWidgetResizable(true);scroll_->setMinimumHeight(140);
        auto* container=new QWidget(scroll_);bonds_layout_=new QVBoxLayout(container);bonds_layout_->setAlignment(Qt::AlignTop);scroll_->setWidget(container);content_layout()->addWidget(scroll_,1);
        for(const auto& bond:initial_.connections)add_bond(bond);
        add_=new QPushButton(tr("Add bonded connection"),this);add_->setObjectName("femAddBond");content_layout()->addWidget(add_);
        connect(add_,&QPushButton::clicked,this,[this]{assembly::FemBondedConnection bond;bond.name=tr("Bonded connection").toStdString()+" "+std::to_string(bonds_.size()+1);add_bond(bond);notify();});
        status_=new QLabel(this);status_->setWordWrap(true);status_->setObjectName("femStudyStatus");content_layout()->addWidget(status_);
        set_initial_size({580,620});
    }
    assembly::FemStudy pending_value()const {
        auto value=initial_;value.name=name_->text().toStdString();value.sources=sources_->values();value.connections.clear();
        if(!welds_.empty()) {
            std::erase_if(value.welds,[&](const auto& old){
                const auto row=std::ranges::find(welds_,old.weld_id,&WeldRow::id);
                return row!=welds_.end()&&!row->value;
            });
            for(const auto& row:welds_)if(row.value) {
                const auto old=std::ranges::find(value.welds,row.id,&assembly::FemWeldSelection::weld_id);
                if(old==value.welds.end())value.welds.push_back(*row.value);
                else *old=*row.value;
            }
        }
        for(const auto& bond:bonds_) {auto next=bond.value;next.name=bond.name->text().toStdString();
            next.first=bond.sources->values().at(0);next.second=bond.sources->values().at(1);value.connections.push_back(std::move(next));}
        return value;
    }
    using WeldBodies=std::array<assembly::FemSourceSelection,2>;
    void add_weld(const std::string& id,unsigned number,bool fillet,std::function<QString()> faces,
                  const std::string& material,std::optional<WeldBodies> bodies,
                  std::function<assembly::FemWeldSelection()> read,unsigned spots=0,double diameter=0,int flare=0,bool seam=false) {
        if(!weld_group_) {
            weld_group_=new QGroupBox(scroll_->widget());
            weld_layout_=new QVBoxLayout(weld_group_);
            bonds_layout_->insertWidget(0,weld_group_);
        }
        auto* box=new QCheckBox(weld_group_);box->setObjectName("femWeldSelection");
        auto* detail=new QLabel(weld_group_);detail->setWordWrap(true);
        weld_layout_->addWidget(box);weld_layout_->addWidget(detail);
        const auto saved=std::ranges::find(initial_.welds,id,&assembly::FemWeldSelection::weld_id);
        const auto index=welds_.size();
        auto& row=welds_.emplace_back(WeldRow{id,number,fillet,std::move(faces),material,box,detail,bodies,{},spots,diameter});
        row.flare=flare;row.seam=seam;
        if(saved!=initial_.welds.end())row.value=*saved;
        box->setChecked(row.value.has_value());refresh_weld(row);
        connect(box,&QCheckBox::toggled,this,[this,index,read=std::move(read)](bool checked) {
            auto& current=welds_.at(index);status_->clear();
            if(checked) {
                try {
                    if(!current.bodies)throw std::invalid_argument("The selected weld is unavailable. Repair it or clear it in the FEM study.");
                    current.value=read();
                    sources_->include_weld_bodies(*current.bodies);
                } catch(const std::exception& e) {
                    const QSignalBlocker block(current.box);
                    current.box->setChecked(false);current.value.reset();status_->setText(tr(e.what()));
                }
            } else current.value.reset();
            refresh_weld(current);
        });
    }
    void set_catalog(std::function<QString(const assembly::FemSourceSelection&)> label,
            std::function<bool(const assembly::FemSourceSelection&)> available) {
        label_=std::move(label);available_=std::move(available);for(auto* table:tables()){table->label=label_;table->available=available_;table->refresh();}
    }
    bool active_input()const{for(auto* table:tables())if(table->active_input())return true;return false;}
    bool selecting_whole_part()const{for(auto* table:tables())if(table->active_input())return table->whole_part();return false;}
    bool accept_source(const assembly::FemSourceSelection& source){for(auto* table:tables())if(table->active_input())return table->accept(source);return false;}
    void end_input(){for(auto* table:tables())table->end_input(true);notify();}
    auto inspected_sources()const {std::vector<assembly::FemSourceSelection> result;for(auto* table:tables())result.insert(result.end(),table->inspected().begin(),table->inspected().end());return result;}
protected:
    void changeEvent(QEvent* event)override {
        PropertiesSubWindow::changeEvent(event);if(event->type()!=QEvent::LanguageChange||!status_)return;
        set_internal_title(tr("Assembly FEM properties"));
        if(auto* label=qobject_cast<QLabel*>(form_->labelForField(name_)))label->setText(tr("Název"));
        if(welds_.empty())explanation_->setText(tr("Geometry and material come from the selected Parts. Touching Bodies transfer load only through an explicit bonded connection."));
        for(auto& row:welds_)refresh_weld(row);
        add_->setText(tr("Add bonded connection"));
        for(const auto& bond:bonds_){bond.group->setTitle(tr("Bonded connection"));if(auto* remove=bond.group->findChild<QPushButton*>("femRemoveBond"))remove->setText(tr("Remove connection"));}
    }
    bool submit()override {
        try{auto value=pending_value();assembly::validate_fem_study(value);commit_(std::move(value));return true;}
        catch(const std::exception& error){status_->setText(tr(error.what()));return false;}
    }
private:
    struct WeldRow {
        std::string id;
        unsigned number;
        bool fillet;
        std::function<QString()> faces;
        std::string material;
        QCheckBox* box;
        QLabel* detail;
        std::optional<WeldBodies> bodies;
        std::optional<assembly::FemWeldSelection> value;
        unsigned spots;
        double diameter;
        int flare{};bool seam{};
    };
    std::vector<WeldRow> welds_;
    QGroupBox* weld_group_{};
    QVBoxLayout* weld_layout_{};
    void refresh_weld(const WeldRow& row) {
        explanation_->setText(tr("Selecting a weld adds its two Bodies and connects only the welded areas. Clearing it keeps the Bodies."));
        weld_group_->setTitle(tr("3D weld connections"));
        row.box->setEnabled(row.bodies.has_value()||row.value.has_value());
        const auto label=row.number?tr("Weld %1").arg(row.number)+" · "+(row.seam?tr("Resistance seam weld"):row.spots?tr("Resistance spot weld"):row.flare==1?tr("Flare bevel weld"):row.flare==2?tr("Flare V weld"):row.fillet?tr("Fillet weld"):tr("Square butt weld")):
            tr("Missing weld")+" · "+QString::fromStdString(row.id);
        row.box->setText(label+(row.seam?QStringLiteral(" · %1 mm").arg(QLocale().toString(row.diameter)):row.spots?QStringLiteral(" · %1 × Ø%2 mm").arg(row.spots).arg(QLocale().toString(row.diameter)):
            row.material.empty()?QString{}:" · "+QString::fromStdString(row.material)));
        auto text=row.faces?row.faces():QString{};
        if(!row.bodies)text+=" "+tr("The selected weld is unavailable. Repair it or clear it in the FEM study.");
        else if(row.value) {
            if(row.value->material!=row.material)text+=" "+tr("The weld material changed. Select the weld again in FEM properties.");
            else if(!row.spots&&!row.seam)text+=QStringLiteral("\nE = %1 MPa   ·   ν = %2").arg(QLocale().toString(row.value->young_MPa,'g',9),QLocale().toString(row.value->poisson,'g',8));
        }
        row.detail->setTextFormat(Qt::PlainText);row.detail->setText(text);
    }
    struct Bond {assembly::FemBondedConnection value;QGroupBox* group{};QLineEdit* name{};FemSourceTable* sources{};};
    assembly::FemStudy initial_;std::function<void(assembly::FemStudy)> commit_;
    std::function<QString(const assembly::FemSourceSelection&)> label_;
    std::function<bool(const assembly::FemSourceSelection&)> available_;
    QLineEdit* name_{};FemSourceTable* sources_{};QLabel *explanation_{},*status_{};QScrollArea* scroll_{};
    QPushButton* add_{};QVBoxLayout* bonds_layout_{};QFormLayout* form_{};std::vector<Bond> bonds_;
    std::vector<FemSourceTable*> tables()const{std::vector<FemSourceTable*> result{sources_};for(const auto& b:bonds_)result.push_back(b.sources);return result;}
    void notify(){if(changed)changed();}
    void bind(FemSourceTable* table) {
        table->label=label_;table->available=available_;
        table->armed=[this,table]{for(auto* other:tables())if(other!=table)other->end_input();};
        table->changed=[this]{notify();};
    }
    void add_bond(assembly::FemBondedConnection value) {
        auto* group=new QGroupBox(tr("Bonded connection"),this);auto* layout=new QVBoxLayout(group);
        group->setSizePolicy(QSizePolicy::Preferred,QSizePolicy::Maximum);layout->setAlignment(Qt::AlignTop);
        auto* row=new QHBoxLayout;auto* name=new QLineEdit(QString::fromStdString(value.name),group);name->setObjectName("femBondName");row->addWidget(name);
        auto* remove=new QPushButton(tr("Remove connection"),group);remove->setObjectName("femRemoveBond");row->addWidget(remove);layout->addLayout(row);
        auto* sources=new FemSourceTable({value.first,value.second},group,false,true);sources->setObjectName("femBondSources");layout->addWidget(sources);
        bonds_.push_back({std::move(value),group,name,sources});bind(sources);bonds_layout_->addWidget(group);
        connect(remove,&QPushButton::clicked,this,[this,group]{std::erase_if(bonds_,[&](const auto& bond){return bond.group==group;});group->deleteLater();notify();});
        sources->refresh();
    }
};
}
