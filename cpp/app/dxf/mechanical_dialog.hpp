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
enum class MechanicalKind { Gear, Sprocket, Keyway, StraightSpline, Section };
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
    QCheckBox* flag(QString id,QString label,bool enabled){
        auto* field=new QCheckBox(label);field->setObjectName(id);field->setChecked(enabled);
        form->addRow(field);return field;
    }
    void centerLayer(){
        if(drawing.layers.contains("03-CENTER"))return;
        Layer layer;layer.color=4;
        if(drawing.dashPatterns.contains("CENTER"))layer.lineType="CENTER";
        result.additions.insert("03-CENTER",layer);
    }
    QString mm(QString label,double d)const{return label+"  "+locale().toString(d,'f',3)+" mm";}
    void gearControls(bool sprocket){
        QComboBox* chain=nullptr;
        if(sprocket){
            chain=new QComboBox;chain->setObjectName("dxfChain");
            for(const auto& row:document::sprocket::chains)chain->addItem(row.name,row.size);
            chain->setCurrentIndex(chain->findData(8u));
            form->addRow(tr("Simplex roller chain"),chain);
        }
        auto* m=sprocket?nullptr:number("dxfModule",tr("Module"),.001,10000.,2.," mm");
        auto* z=new QSpinBox;
        if(sprocket)z->setRange(document::sprocket::min_teeth,document::sprocket::max_teeth);
        else z->setRange(3,1000);
        z->setValue(20);z->setKeyboardTracking(false);
        z->setObjectName("dxfTeeth");form->addRow(tr("Tooth count"),z);
        auto* pressure=sprocket?nullptr:number("dxfPressure",tr("Pressure angle"),.01,89.,20.,"°");
        auto* shift=sprocket?nullptr:number("dxfShift",tr("Profile shift coefficient"),-5.,5.,0.);
        auto* bore=number("dxfBore",tr("Bore diameter (0 = solid)"),0.,1.e7,0.," mm");
        auto* teeth=flag("dxfOutline",tr("Tooth outline"),true);
        auto* pitch=flag("dxfPitch",tr("Pitch circle"),true);
        auto* root=flag("dxfRoot",tr("Root circle"),false);
        auto* axes=flag("dxfAxes",tr("Centerlines"),true);
        const auto regenerate=[=,this]{
            error.clear();result={};
            SpurOptions o;
            o.gear.teeth=unsigned(z->value());
            if(sprocket){
                o.gear.kind=document::gear_geometry::Kind::Sprocket;
                o.gear.chain_size=chain->currentData().toUInt();
            }else{
                o.gear.module=m->value();o.gear.pressure_degrees=pressure->value();o.gear.shift=shift->value();
            }
            o.bore=bore->value();o.teeth=teeth->isChecked();o.pitch=pitch->isChecked();
            o.root=root->isChecked();o.axes=axes->isChecked();
            try{
                double rootD=o.gear.module*(o.gear.teeth+2.*(o.gear.shift-o.gear.cutter_depth));
                double pitchD=o.gear.teeth*o.gear.module;
                std::optional<document::sprocket::Profile> profile;
                if(sprocket){
                    profile.emplace(o.gear);
                    rootD=2.*profile->root;pitchD=2.*profile->pitch;
                }
                if(rootD>0.&&o.bore>=rootD){error=tr("The bore must be smaller than the root diameter.");display();return;}
                if(profile){
                    result.definition=sprocketBlock(o,*profile);
                    result.name=QString("ZC-SPROCKET-%1-Z%2").arg(chain->currentText()).arg(o.gear.teeth);
                }else{
                    result.definition=spurBlock(o);
                    result.name=QString("ZC-GEAR-M%1-Z%2").arg(o.gear.module).arg(o.gear.teeth);
                }
                if(o.pitch||o.axes)centerLayer();
                if(o.root&&!drawing.layers.contains("02-THIN"))result.additions.insert("02-THIN",Layer{});
                summary->setText(mm(tr("Pitch diameter"),pitchD)+"\n"+mm(tr("Root diameter"),rootD));
            }catch(const std::exception&){error=sprocket?tr("Invalid sprocket profile."):tr("Invalid gear or generating rack parameters");}
            display();
        };
        for(auto* field:{m,pressure,shift,bore})if(field)connect(field,&QDoubleSpinBox::valueChanged,this,regenerate);
        if(chain)connect(chain,&QComboBox::currentIndexChanged,this,regenerate);
        connect(z,&QSpinBox::valueChanged,this,regenerate);
        for(auto* field:{teeth,pitch,root,axes})connect(field,&QCheckBox::toggled,this,regenerate);
        regenerate();
    }
    void shaftControls(bool spline){
        auto* side=new QComboBox;side->setObjectName("dxfSide");
        side->addItems({tr("Hřídel"),tr("Náboj")});form->addRow(tr("Typ"),side);
        auto* standard=new QComboBox;standard->setObjectName("dxfStandard");
        form->addRow(tr("Standard"),standard);
        auto* size=spline?new QComboBox(this):nullptr;
        if(spline){
            size->setObjectName("dxfSplineSize");
            for(const auto& c:document::spline_catalogues()){
                if(document::spline_family(c.id)!=document::SplineFamily::Straight)continue;
                const auto series=c.id=="light"?tr("Light series"):c.id=="medium"?tr("Medium series"):tr("Heavy series");
                standard->addItem(QString::fromStdString(c.standard)+" · "+series,QString::fromStdString(c.id));
            }
            form->addRow(tr("Velikost"),size);
        }else{
            standard->addItem("DIN 6885-1 · A (Mädler)","din6885-1-maedler");
            standard->addItem(tr("CSN 02 2507 / 02 2562 (historical table)"),"zima-csn-parallel");
        }
        auto* diameter=spline?nullptr:number("dxfDiameter",tr("Diameter"),.001,1.e6,30.," mm");
        auto* angle=number("dxfAngle",tr("Úhel"),-360.,360.,0.,"°");
        auto* axes=flag("dxfAxes",tr("Centerlines"),true);
        const auto regenerate=[=,this]{
            error.clear();result={};
            const auto catalogue=standard->currentData().toString().toStdString();
            const bool hub=side->currentIndex()==1;
            const auto prefix=hub?QStringLiteral("HUB"):QStringLiteral("SHAFT");
            try{
                if(spline){
                    document::MechSplineParameters p;
                    p.internal=hub;p.catalogue=catalogue;p.row=size->currentText().toStdString();
                    p.root_radius=document::spline_size(p.catalogue,p.row).root_limit(hub);
                    document::select_spline_size(p);
                    result.definition=straightSplineBlock(p,axes->isChecked());
                    result.name=QString("ZC-SPLINE-%1-%2").arg(prefix,size->currentText());
                    summary->setText(mm(tr("Minor diameter"),p.minor_diameter)+"\n"+
                        mm(tr("Major diameter"),p.major_diameter)+"\n"+mm(tr("Tooth width"),p.tooth_width));
                }else{
                    document::MechKeywayParameters p;
                    p.internal=hub;p.table_id=catalogue;
                    document::select_keyway_size(p,diameter->value());
                    result.definition=keywayBlock(p,diameter->value(),axes->isChecked());
                    result.name=QString("ZC-KEYWAY-%1-D%2").arg(prefix).arg(diameter->value());
                    summary->setText(mm(tr("Width"),p.width)+"\n"+mm(tr("Depth"),p.depth)+"\n"+
                        mm(tr("Radius"),p.bottom_radius));
                }
                if(axes->isChecked())centerLayer();
                if(angle->value()!=0.){
                    QTransform turn;turn.rotate(angle->value());
                    for(auto& edge:result.definition.members)if(edge.layer!="03-CENTER")edge=edge.moved(turn);
                }
            }catch(const std::exception&){
                error=spline?tr("Invalid straight-sided spline section"):tr("No keyway size is available for this support diameter");
            }
            display();
        };
        const auto populate=[=]{
            if(spline){
                const QSignalBlocker guard(size);
                const auto catalogue=standard->currentData().toString().toStdString();
                size->clear();
                for(const auto& c:document::spline_catalogues())if(c.id==catalogue)
                    for(const auto& row:c.rows)size->addItem(QString::fromStdString(row.id));
            }
            regenerate();
        };
        connect(standard,&QComboBox::currentIndexChanged,this,populate);
        for(auto* field:{side,size})if(field)connect(field,&QComboBox::currentIndexChanged,this,regenerate);
        for(auto* field:{diameter,angle})if(field)connect(field,&QDoubleSpinBox::valueChanged,this,regenerate);
        connect(axes,&QCheckBox::toggled,this,regenerate);
        populate();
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
    MechanicalDialog(QWidget* owner,const Drawing& doc,MechanicalKind kind,const QString& tables,
                     const QString& title,const QString& id,
                     std::function<QPixmap(const BlockChoice&)> render)
        :PropertiesSubWindow(title,owner),drawing(doc),thumbnail(std::move(render)){
        setAttribute(Qt::WA_DeleteOnClose);setObjectName(id+"Dialog");
        auto* row=new QHBoxLayout;content_layout()->addLayout(row);
        form->setFormAlignment(Qt::AlignTop);row->addLayout(form,1);
        auto* side=new QVBoxLayout;row->addLayout(side);
        preview->setFixedSize(230,210);side->addWidget(preview);
        summary->setWordWrap(true);summary->setFixedWidth(230);summary->setTextFormat(Qt::PlainText);
        side->addWidget(summary);side->addStretch();
        switch(kind){
        case MechanicalKind::Gear:case MechanicalKind::Sprocket:gearControls(kind==MechanicalKind::Sprocket);break;
        case MechanicalKind::Keyway:case MechanicalKind::StraightSpline:shaftControls(kind==MechanicalKind::StraightSpline);break;
        case MechanicalKind::Section:sectionControls(tables);break;
        }
        set_initial_size({720,kind==MechanicalKind::Gear?430:365});
    }
    BlockChoice choice()const{return result;}
    bool submit()override{
        if(error.isEmpty())return true;
        show_submission_error(error);return false;
    }
};
}
