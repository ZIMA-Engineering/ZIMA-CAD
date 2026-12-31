#include "bending_tools_editor.hpp"
#include "sketch_properties_dialog.hpp"
#include "application_settings.hpp"
#include <zima/document/bend.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <QApplication>
#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QDir>
#include <iostream>

namespace {
void check(bool result,const char* message){if(!result)throw std::runtime_error(message);}
template<class T> T* child(QWidget& w,const char* name){auto* result=w.findChild<T*>(name);check(result,"Bending UI control is missing");return result;}
void choose(QComboBox* combo,int index){combo->setCurrentIndex(index);QMetaObject::invokeMethod(combo,"activated",Qt::DirectConnection,Q_ARG(int,index));}
}
int verify_bending_tools_ui(QApplication& application,QWidget& parent) {
    using namespace zima;parent.resize(1500,1050);parent.show();application.processEvents();
    const auto count=kernel::body_calculation_count.load();int commits=0;document::BendingCatalogue saved;
    QTemporaryDir directory;check(directory.isValid(),"Cannot create bending UI directory");
    {
        app::BendingToolsEditor editor({},"en",[&](const auto& c){saved=c;app::write_bending_catalogue(directory.path(),c);++commits;},&parent);
        editor.show();application.processEvents();
        check(editor.windowFlags().testFlag(Qt::SubWindow)&&editor.parentWidget()==&parent,"Bending editor escaped shared properties presentation");
        check(!editor.buttons()->button(QDialogButtonBox::Apply),"Bending editor added Apply");
        child<QLineEdit>(editor,"bendingNewGroup")->setText("Workshop steel");child<QPushButton>(editor,"bendingAddGroup")->click();
        child<QDoubleSpinBox>(editor,"bendingNewThickness")->setValue(1.5);child<QPushButton>(editor,"bendingAddThickness")->click();
        child<QPushButton>(editor,"bendingAddTool")->click();auto* table=child<QTableWidget>(editor,"bendingToolsTable");
        check(table->rowCount()==1,"Bending editor did not add a tool");
        qobject_cast<QLineEdit*>(table->cellWidget(0,1))->setText("OZU352");
        qobject_cast<QDoubleSpinBox*>(table->cellWidget(0,3))->setValue(12);
        qobject_cast<QDoubleSpinBox*>(table->cellWidget(0,4))->setValue(1.5);
        qobject_cast<QDoubleSpinBox*>(table->cellWidget(0,5))->setValue(.44);
        qobject_cast<QCheckBox*>(table->cellWidget(0,0))->setChecked(true);
        const int top=child<QComboBox>(editor,"bendingMaterialGroups")->mapTo(&editor,QPoint{}).y(),height=table->height();
        editor.resize(editor.width(),editor.height()+140);application.processEvents();
        check(child<QComboBox>(editor,"bendingMaterialGroups")->mapTo(&editor,QPoint{}).y()==top&&table->height()>height,"Bending editor distributed extra height between upper fields");
        check(table->rowHeight(0)==34,"Bending table stretched its row");
        child<QPushButton>(editor,"bendingDuplicateTool")->click();check(table->rowCount()==2,"Tool duplication failed");
        table->cellWidget(0,1)->setFocus();application.processEvents();check(table->currentRow()==0,"Editing a tool did not select its row");
        child<QPushButton>(editor,"bendingRemoveTool")->click();check(table->rowCount()==1,"Tool removal failed");
        qobject_cast<QCheckBox*>(table->cellWidget(0,0))->setChecked(true);
        editor.buttons()->button(QDialogButtonBox::Ok)->click();application.processEvents();
        check(commits==1&&saved.tools.size()==1&&saved.tools.front().k_factor==.44,"Editor did not save its authored tool");
        check(app::read_bending_catalogue(directory.path())==saved,"Catalogue disk round trip changed authored data");
    }
    {
        app::BendingToolsEditor editor(saved,"en",[&](const auto&){++commits;},&parent);editor.show();
        child<QPushButton>(editor,"bendingAddTool")->click();editor.buttons()->button(QDialogButtonBox::Cancel)->click();application.processEvents();
        check(commits==1&&app::read_bending_catalogue(directory.path())==saved,"Editor Cancel changed the catalogue");
    }
    auto alternative=saved.tools.front();alternative.id="alternative";alternative.name="Other die";alternative.inside_radius_mm=2;alternative.preferred=false;saved.tools.push_back(alternative);
    {
        const auto original=saved;
        app::BendingToolsEditor editor(saved,"en",[&](const auto& c){saved=c;++commits;},&parent);
        child<QPushButton>(editor,"bendingAddPresets")->click();
        child<QPushButton>(editor,"bendingAddPresets")->click();
        editor.buttons()->button(QDialogButtonBox::Cancel)->click();
        check(saved==original&&commits==1,"Cancelled presets changed the catalogue");
        app::BendingToolsEditor accepted(saved,"en",[&](const auto& c){saved=c;++commits;},&parent);
        child<QPushButton>(accepted,"bendingAddPresets")->click();
        child<QPushButton>(accepted,"bendingAddPresets")->click();
        accepted.buttons()->button(QDialogButtonBox::Ok)->click();
        check(commits==2&&saved.tools.size()==original.tools.size()+96,"Starter presets missing or duplicated");
        check(saved.tools[0]==original.tools[0]&&saved.tools[1]==original.tools[1],"Presets overwrote workshop tools");
        for(const auto& t:saved.tools)if(t.id.starts_with("zc-starter-v1:")) {
            check(t.inside_radius_mm==t.thickness_mm&&!t.preferred&&t.minimum_angle==90&&t.maximum_angle==90,"Starter radius/angle/default contract changed");
            check(t.k_factor==(t.group_id=="steel"?.44:t.group_id=="stainless"?.25:.6),"Starter K defaults changed");
            check(t.note.find("https://wilsontool.com/")!=std::string::npos,"Starter lost source provenance");
        }
        app::write_bending_catalogue(directory.path(),saved);
        check(app::read_bending_catalogue(directory.path())==saved,"Starter catalogue round trip failed");
        saved=original;
    }
    QDir().mkpath("build/bending-tools-ui");
    for(const auto* language:{"cs","en","de","fr","ru","pl","es","pt","zh","ja","ar","fa","he","tr","hi","it"})for(const auto* theme:{"light","dark"}) {
        app::ApplicationSettings settings;settings.language=language;settings.theme=theme;
        QFile file(QString("config/localization/%1.qt.json").arg(language));check(file.open(QIODevice::ReadOnly),"Translation catalogue missing");
        const auto messages=QJsonDocument::fromJson(file.readAll()).object();
        for(auto it=messages.begin();it!=messages.end();++it)settings.qt_translations.insert(it.key(),it.value().toString());
        app::apply_application_translations(application,settings);app::apply_application_appearance(application,settings);
        app::BendingToolsEditor editor(saved,language,[](const auto&){},&parent);editor.show();application.processEvents();
        check(child<QPushButton>(editor,"bendingAddTool")->text()==settings.qt_translations.value("Add tool"),"Bending editor is not localized");
        check(child<QPushButton>(editor,"bendingAddPresets")->text()==settings.qt_translations.value("Add starter presets"),"Preset action is not localized");
        child<QPushButton>(editor,"bendingAddPresets")->click();
        auto* groups=child<QComboBox>(editor,"bendingMaterialGroups");groups->setCurrentIndex(groups->findData("steel"));
        auto* preset_table=child<QTableWidget>(editor,"bendingToolsTable");
        check(preset_table->rowCount()==2,"Localized preset rows are missing");
        const auto preset_note=qobject_cast<QLineEdit*>(preset_table->cellWidget(0,9))->text();
        check(preset_note.startsWith(settings.qt_translations.value("Starter estimate: V follows the Wilson Tool opening guideline. Ri = thickness and K are editable workshop defaults, not manufacturer calibration. Verify alloy, tooling and a test bend.")),"Preset note is not localized");
        check(parent.rect().contains(editor.geometry()),"Bending editor is outside its parent");
        editor.grab().save(QString("build/bending-tools-ui/editor-%1-%2.png").arg(language,theme));editor.close();
        QFile workshop_file("config/lib/01-ZIMA-CAD/01-SHEETMETAL/02-BENDING/workshop-presets.json");
        check(workshop_file.open(QIODevice::ReadOnly),"Workshop presets missing");
        const auto workshop=document::parse_bending_catalogue(workshop_file.readAll().toStdString());
        document::BendingCatalogue accepted;
        app::BendingToolsEditor workshop_editor(workshop,language,[&](const auto& c){accepted=c;},&parent);
        workshop_editor.show();application.processEvents();
        auto* workshop_groups=child<QComboBox>(workshop_editor,"bendingMaterialGroups");
        auto* workshop_table=child<QTableWidget>(workshop_editor,"bendingToolsTable");
        for(const auto& group:workshop.groups) {
            const auto group_index=workshop_groups->findData(QString::fromStdString(group.id));
            check(group_index>=0&&workshop_groups->itemText(group_index)==QString::fromStdString(group.labels.at(language)),"Workshop group label is not localized");
            choose(workshop_groups,group_index);
            auto* thicknesses=child<QComboBox>(workshop_editor,"bendingThicknesses");
            choose(thicknesses,thicknesses->findData(2.));
            check(workshop_table->rowCount()==(group.id.ends_with("1.0038")?2:1),"Workshop rows missing at 2 mm");
            for(int row=0;row<workshop_table->rowCount();++row) {
                auto* mode=qobject_cast<QComboBox*>(workshop_table->cellWidget(row,11));
                check(mode&&mode->currentIndex()==1&&mode->currentText()==settings.qt_translations.value("90° deduction"),
                    "Workshop deduction mode is missing or not localized");
                check(workshop_table->cellWidget(row,12)->isEnabled()&&!workshop_table->cellWidget(row,5)->isEnabled(),
                    "Workshop deduction exposes the inactive K field");
            }
        }
        workshop_editor.grab().save(QString("build/bending-tools-ui/workshop-%1-%2.png").arg(language,theme));
        workshop_editor.buttons()->button(QDialogButtonBox::Ok)->click();
        check(accepted==workshop,"Unchanged workshop editor rounded or changed the source-derived values");
    }
    for(bool source_radius:{false,true}) {
        auto feature=document::PartDocument::create_sketch_container();feature.feature_kind=document::FeatureKind::Bend;
        auto sketch=sketcher::Sketch::create_default();sketch.owner_container_id=feature.id;feature.bend.sketch_id=sketch.id;
        document::initialize_bend_start_profile(sketch,30);feature.bend.radius=1.5;feature.bend.radius_follows_thickness=false;
        document::BendParameters pending=feature.bend;std::set<std::string> locks;
        app::SketchPropertiesDialog dialog(sketch,{},false,{},[](auto,auto,bool){},&parent);
        dialog.set_bend_mode(pending,{1.5,.5,{}},locks,[&](auto p){pending=std::move(p);},{},{},saved,"en",source_radius);
        dialog.show();application.processEvents();auto* selection=child<QComboBox>(dialog,"bendingToolSelection");
        check(selection->count()==(source_radius?2:3),"Bend tool filter ignored source radius");
        auto* radius_lock=child<QAction>(dialog,"valueLock:radius");radius_lock->setChecked(true);
        check(selection->isEnabled()==source_radius,"Tool selection bypassed the Bend radius lock");
        radius_lock->setChecked(false);check(selection->isEnabled(),"Unlock did not restore Bend tool selection");
        choose(selection,source_radius?1:2);check(pending.tooling.has_value()&&pending.k_factor==.44&&pending.k_factor_override,"Tool selection did not set K");
        check(pending.radius==(source_radius?1.5:2),"Tool selection changed the wrong radius");
        choose(selection,0);check(!pending.tooling&&pending.k_factor==.44,"Manual mode did not retain editable numeric values");
        dialog.buttons()->button(QDialogButtonBox::Cancel)->click();application.processEvents();
    }
    {
        auto sketch=sketcher::Sketch::create_default();
        document::LineBendParameters pending;pending.sketch_id=sketch.id;
        pending.segment_id=sketch.add_segment(-15,0,15,0);pending.radius=1.5;pending.angle_degrees=90;
        std::set<std::string> locks;
        app::SketchPropertiesDialog dialog(sketch,{},false,{},[](auto,auto,bool){},&parent);
        dialog.set_line_bend_mode(pending,{1.5,.5,{}},locks,[&](auto p){pending=std::move(p);},{},saved,"en");
        dialog.show();application.processEvents();auto* selection=child<QComboBox>(dialog,"bendingToolSelection");
        check(selection->count()==3,"Line Bend did not offer compatible tools");
        for(const auto* key:{"valueLock:radius","valueLock:k_factor"}) {
            auto* lock=child<QAction>(dialog,key);lock->setChecked(true);
            check(!selection->isEnabled(),"Tool selection bypassed a Line Bend value lock");
            lock->setChecked(false);check(selection->isEnabled(),"Unlock did not restore Line Bend tool selection");
        }
        choose(selection,2);
        check(pending.tooling&&pending.radius==2&&pending.k_factor==.44&&pending.k_factor_override,"Line Bend did not adopt tool Ri and K");
        choose(selection,0);check(!pending.tooling&&pending.radius==2&&pending.k_factor==.44,"Manual Line Bend lost its numeric parameters");
        dialog.buttons()->button(QDialogButtonBox::Cancel)->click();application.processEvents();
    }
    for(bool line:{false,true})for(bool reopened:{false,true}) {
        auto direct=saved.tools.front();direct.allowance_method=document::BendAllowanceMethod::Deduction90;
        direct.deduction90_mm=2.6;direct.minimum_angle=direct.maximum_angle=90;
        document::BendingCatalogue catalogue=saved;catalogue.tools={direct};
        auto sketch=sketcher::Sketch::create_default();std::set<std::string> locks;
        document::BendParameters bend;document::LineBendParameters line_bend;
        bend.sketch_id=line_bend.sketch_id=sketch.id;
        bend.radius=line_bend.radius=1.5;bend.radius_follows_thickness=false;
        bend.angle_degrees=line_bend.angle_degrees=90;
        if(line)line_bend.segment_id=sketch.add_segment(-15,0,15,0);
        else document::initialize_bend_start_profile(sketch,30);
        if(reopened) {
            bend.tooling=line_bend.tooling=direct;
            bend.k_factor_override=line_bend.k_factor_override=true;
            bend.k_factor=line_bend.k_factor=direct.k_factor;
        }
        app::SketchPropertiesDialog dialog(sketch,{},false,{},[](auto,auto,bool){},&parent);
        if(line)dialog.set_line_bend_mode(line_bend,{1.5,.5,{}},locks,[&](auto p){line_bend=std::move(p);},{},catalogue,"en");
        else dialog.set_bend_mode(bend,{1.5,.5,{}},locks,[&](auto p){bend=std::move(p);},{},{},catalogue,"en",false);
        dialog.show();application.processEvents();
        auto* selection=child<QComboBox>(dialog,"bendingToolSelection");
        if(!reopened)choose(selection,1);
        const QString prefix=line?"lineBend":"bend";
        auto* radius=dialog.findChild<QDoubleSpinBox*>(prefix+"Radius");
        auto* factor=dialog.findChild<QDoubleSpinBox*>(prefix+"KFactor");
        auto* override=dialog.findChild<QCheckBox*>(prefix+"KFactorOverride");
        check(radius&&factor&&override,"Direct deduction parameter controls missing");
        for(double value:{3.,6.,1.5}) {
            radius->setValue(value);application.processEvents();
            const auto& tooling=line?line_bend.tooling:bend.tooling;
            check(tooling&&tooling->deduction90_mm==2.6,"Radius edit detached or changed workshop deduction");
            check((line?line_bend.radius:bend.radius)==value,"Direct deduction radius cannot be edited");
            check(!factor->isEnabled()&&!override->isEnabled()&&!child<QWidget>(dialog,"bendingKCalibration")->isEnabled(),
                "Direct deduction left inactive K calibration editable");
        }
        choose(selection,0);
        check(!(line?line_bend.tooling:bend.tooling)&&factor->isEnabled()&&override->isEnabled(),
            "Manual mode did not restore K editing");
        choose(selection,1);
        check(!factor->isEnabled(),"Reselecting direct deduction did not disable K");
        dialog.buttons()->button(QDialogButtonBox::Cancel)->click();application.processEvents();
    }
    check(kernel::body_calculation_count.load()==count,"Editing bending tables or choosing tools calculated a solid");
    std::cout<<"Bending editor, selection, Cancel, resize, seven languages and both themes passed\n";return 0;
}
