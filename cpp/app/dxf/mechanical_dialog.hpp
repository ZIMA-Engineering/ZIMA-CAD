#pragma once
#include "block_dialog.hpp"
#include "mechanical_blocks.hpp"
#include <zima/ui/properties_subwindow.hpp>
#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QSpinBox>
#include <QVBoxLayout>

namespace zima::app::dxf {
// Generate the block only when parameters change. OK arms placement, and
// only the insertion point adds a definition and an INSERT to the document.
class MechanicalDialog final:public ui::PropertiesSubWindow {
    const Drawing& drawing;
    std::function<QPixmap(const BlockChoice&)> thumbnail;
    QFormLayout* form=new QFormLayout;
    QLabel* preview=new QLabel;
    QLabel* summary=new QLabel;
    QString error;
    BlockChoice result;
    QDoubleSpinBox* number(QString id,QString title,double low,double high,double initial,QString unit={}){
        auto* field=new QDoubleSpinBox;
        field->setObjectName(id);field->setDecimals(4);field->setRange(low,high);
        field->setValue(initial);field->setSuffix(unit);field->setKeyboardTracking(false);
        form->addRow(title,field);
        return field;
    }
    void display(){
        preview->clear();
        if(!error.isEmpty()){result={};summary->setText(error);return;}
        preview->setPixmap(thumbnail(result));
    }
    void gearControls(){
        auto* m=number("dxfModule",tr("Module"),.001,10000.,2.," mm");
        auto* z=new QSpinBox;z->setRange(3,1000);z->setValue(20);z->setKeyboardTracking(false);
        z->setObjectName("dxfTeeth");form->addRow(tr("Tooth count"),z);
        auto* pressure=number("dxfPressure",tr("Pressure angle"),.01,89.,20.,"°");
        auto* shift=number("dxfShift",tr("Profile shift coefficient"),-5.,5.,0.);
        auto* bore=number("dxfBore",tr("Bore diameter (0 = solid)"),0.,1.e7,0.," mm");
        const auto flag=[&](QString id,QString label,bool enabled){
            auto* field=new QCheckBox(label);field->setObjectName(id);field->setChecked(enabled);
            form->addRow(field);return field;
        };
        auto* teeth=flag("dxfOutline",tr("Tooth outline"),true);
        auto* pitch=flag("dxfPitch",tr("Pitch circle"),true);
        auto* root=flag("dxfRoot",tr("Root circle"),false);
        auto* axes=flag("dxfAxes",tr("Centerlines"),true);
        const auto regenerate=[=,this]{
            error.clear();result={};
            SpurOptions o;
            o.gear.module=m->value();o.gear.teeth=unsigned(z->value());
            o.gear.pressure_degrees=pressure->value();o.gear.shift=shift->value();
            o.bore=bore->value();o.teeth=teeth->isChecked();o.pitch=pitch->isChecked();
            o.root=root->isChecked();o.axes=axes->isChecked();
            try{
                const auto rootD=o.gear.module*(o.gear.teeth+2.*(o.gear.shift-o.gear.cutter_depth));
                if(rootD>0.&&o.bore>=rootD){error=tr("The bore must be smaller than the root diameter.");display();return;}
                result.definition=spurBlock(o);
                result.name=QString("ZC-GEAR-M%1-Z%2").arg(o.gear.module).arg(o.gear.teeth);
                if((o.pitch||o.axes)&&!drawing.layers.contains("03-CENTER")){
                    Layer layer;layer.color=4;
                    if(drawing.dashPatterns.contains("CENTER"))layer.lineType="CENTER";
                    result.additions.insert("03-CENTER",layer);
                }
                if(o.root&&!drawing.layers.contains("02-THIN"))result.additions.insert("02-THIN",Layer{});
                const auto size=[this](QString label,double d){return label+"  "+locale().toString(d,'f',3)+" mm";};
                summary->setText(size(tr("Pitch diameter"),o.gear.teeth*o.gear.module)+"\n"+
                    size(tr("Root diameter"),rootD));
            }catch(const std::exception&){error=tr("Invalid gear or generating rack parameters");}
            display();
        };
        for(auto* field:{m,pressure,shift,bore})connect(field,&QDoubleSpinBox::valueChanged,this,regenerate);
        connect(z,&QSpinBox::valueChanged,this,regenerate);
        for(auto* field:{teeth,pitch,root,axes})connect(field,&QCheckBox::toggled,this,regenerate);
        regenerate();
    }
    void sectionControls(const QString& tables){
        auto* family=new QComboBox;auto* size=new QComboBox;
        family->setObjectName("dxfSectionType");size->setObjectName("dxfSectionSize");
        form->addRow(tr("Typ"),family);form->addRow(tr("Velikost"),size);
        QMap<QString,QStringList> groups;
        for(const auto& path:sectionFiles(tables))
            groups[QFileInfo(path).completeBaseName().section('-',0,0)].append(path);
        family->addItems(groups.keys());
        const auto regenerate=[this,size]{
            result={};error.clear();
            try{
                const auto file=size->currentData().toString();
                if(file.isEmpty())throw std::runtime_error("No profile selected");
                result.definition=sectionBlock(file);
                result.name=size->currentText();
                summary->setText(result.name);
            }catch(const std::exception&){error=tr("Cannot read the profile section from the engineering tables.");}
            display();
        };
        const auto populate=[=]{
            const QSignalBlocker guard(size);
            size->clear();
            for(const auto& file:groups.value(family->currentText()))size->addItem(sectionName(file),file);
            regenerate();
        };
        connect(family,&QComboBox::currentIndexChanged,this,populate);
        connect(size,&QComboBox::currentIndexChanged,this,regenerate);
        populate();
    }
public:
    MechanicalDialog(QWidget* owner,const Drawing& doc,bool gear,const QString& tables,
                     std::function<QPixmap(const BlockChoice&)> render)
        :PropertiesSubWindow(gear?tr("Spur gear"):tr("Profile section"),owner),drawing(doc),thumbnail(std::move(render)){
        setAttribute(Qt::WA_DeleteOnClose);setObjectName(gear?"dxfGearDialog":"dxfSectionDialog");
        auto* row=new QHBoxLayout;content_layout()->addLayout(row);
        form->setFormAlignment(Qt::AlignTop);row->addLayout(form,1);
        auto* side=new QVBoxLayout;row->addLayout(side);
        preview->setFixedSize(230,210);side->addWidget(preview);
        summary->setWordWrap(true);summary->setFixedWidth(230);summary->setTextFormat(Qt::PlainText);
        side->addWidget(summary);side->addStretch();
        if(gear)gearControls();else sectionControls(tables);
        set_initial_size({720,gear?430:365});
    }
    BlockChoice choice()const{return result;}
    bool submit()override{
        if(error.isEmpty())return true;
        show_submission_error(error);return false;
    }
};
}
