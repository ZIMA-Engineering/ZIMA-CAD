#include "workspace/workspace_internal.hpp"
#include "reference_display.hpp"
#include <zima/ui/properties_subwindow.hpp>
#include <zima/symbols/definition.hpp>
#include <zima/symbols/placement.hpp>
#include <zima/ui/reference_cell.hpp>
#include <zima/ui/unit_spin_box.hpp>
#include <zima/workspace/assembly_weld.hpp>
#include <zima/workspace/assembly_fem_sources.hpp>
#include <zima/workspace/modeling_confirmation.hpp>
#include <zima/document/material_library.hpp>
#include <zima/document/physical_properties.hpp>
#include <QMouseEvent>
#include "../tests/profile_solid_fixture.hpp"
#include <zima/document/component_source.hpp>
#include <iostream>
#include "application_settings.hpp"
#include <QTemporaryDir>
#include <QScopeGuard>
#include <QSettings>
#include <QDialogButtonBox>
#include <QCheckBox>
#include <QDirIterator>
#include <QFormLayout>
#include <QHeaderView>
#include <QTableWidget>
#include <QToolButton>
#include <QVBoxLayout>

namespace zima::app {
namespace {
using assembly::Weld;
using assembly::WeldDefinition;
using assembly::WeldFace;
using Kind=WeldDefinition::Kind;
class WeldDialog final : public ui::PropertiesSubWindow {
public:
    Weld pending;
    workspace::ModelingConfirmation confirmation;
    std::function<void()> changed,commit;
    QComboBox* representation{};
    std::function<QString(const WeldFace&)> label;
    int active{-1};
    std::array<bool,2> inspected{};

    WeldDialog(Weld initial,const QString& root,QWidget* parent,bool creating=false)
        :PropertiesSubWindow(creating?tr("Weld…"):tr("3D weld…"),parent),pending(std::move(initial)) {
        setObjectName("assemblyWeldDialog");
        setAttribute(Qt::WA_DeleteOnClose);
        setProperty("originSelectionBound",true);
        auto& d=pending.definition;
        auto* form=new QFormLayout;
        content_layout()->addLayout(form);
        if(creating) {
            representation=new QComboBox(this);
            representation->setObjectName("weldRepresentation");
            representation->addItems({tr("3D weld"),tr("Weld symbol (ISO 2553)…")});
            form->addRow(tr("Weld representation"),representation);
        }
        auto* type=new QComboBox(this);
        type->setObjectName("weldKind");
        type->addItems({tr("Fillet weld"),tr("Square butt weld"),tr("Resistance spot weld")});
        type->setCurrentIndex(d.is_spot()?2:d.kind==Kind::Fillet?0:1);
        form->addRow(tr("Typ"),type);
        auto* hint=new QLabel(this);
        hint->setWordWrap(true);
        form->addRow(hint);
        faces_=new QTableWidget(2,4,this);
        faces_->setObjectName("weldFaces");
        faces_->setHorizontalHeaderLabels({tr("Č."),{},tr("Plocha"),{}});
        faces_->verticalHeader()->hide();
        faces_->setSelectionMode(QAbstractItemView::NoSelection);
        faces_->setEditTriggers(QAbstractItemView::NoEditTriggers);
        ui::install_reference_cell_delegate(faces_);
        for(int col:{0,1,3}){
            faces_->horizontalHeader()->setSectionResizeMode(col,QHeaderView::Fixed);
            faces_->setColumnWidth(col,34);
        }
        faces_->horizontalHeader()->setSectionResizeMode(2,QHeaderView::Stretch);
        for(int i=0;i<2;++i) {
            faces_->setRowHeight(i,34);
            faces_->setItem(i,0,new QTableWidgetItem(QString::number(i+1)));
            arrows_[i]=ui::build_reference_row_indicator({});
            faces_->setCellWidget(i,1,ui::centered_cell_widget(arrows_[i]));
            faces_->setItem(i,2,new ui::ReferenceCellItem);
            if(d.faces[i].key.empty()&&active<0)active=i;
            eyes_[i]=ui::build_reference_inspection_button(false,false,[this,i](bool on){
                inspected[i]=on;refresh();
            });
            faces_->setCellWidget(i,3,ui::centered_cell_widget(eyes_[i]));
        }
        connect(faces_,&QTableWidget::cellClicked,this,[this](int row,int column){
            if(column==2){active=row;refresh();}
        });
        faces_->setFixedHeight(faces_->horizontalHeader()->sizeHint().height()+2*faces_->frameWidth()+68);
        form->addRow(faces_);
        auto* materials=new QComboBox(this);
        materials->setObjectName("weldMaterial");
        const auto saved=d.material;
        const double saved_density=d.density_kg_m3;
        if(!saved.empty())materials->addItem(QString::fromStdString(saved));
        QDirIterator entries(root.isEmpty()?QStringLiteral("config/materials"):root,
                              {"*.matz"},QDir::Files,QDirIterator::Subdirectories);
        QMap<QString,QString> names;
        while(entries.hasNext()) {
            entries.next();
            names.insert(entries.fileInfo().completeBaseName(),entries.filePath());
        }
        for(auto it=names.cbegin();it!=names.cend();++it)
            if(it.key()!=QString::fromStdString(saved))materials->addItem(it.key(),it.value());
        if(saved.empty()&&materials->findText("S235JR")>=0)materials->setCurrentText("S235JR");
        form->addRow(tr("Material"),materials);
        auto* density=new QLabel(this);
        form->addRow(tr("Density"),density);
        const auto select_material=[this,materials,density,saved,saved_density] {
            auto& def=pending.definition;
            def.material=materials->currentText().toStdString();
            def.density_kg_m3=0;
            if(def.material==saved)def.density_kg_m3=saved_density;
            else try {
                const auto data=document::load_material_library(std::filesystem::u8path(materials->currentData().toString().toStdString()));
                struct Parameters {
                    const std::map<std::string,std::string>& physical_parameters;
                    const std::map<std::string,std::string>& physical_parameter_units;
                };
                def.density_kg_m3=document::material_density_kg_mm3(Parameters{data.properties,data.units}).value_or(0.)*1e9;
            }catch(const std::exception&){ /* Invalid library entries cannot be accepted. */ }
            density->setText(def.density_kg_m3>0?QLocale().toString(def.density_kg_m3,'g',9)+" kg/m³":
                             tr("Choose a weld material with a positive density."));
        };
        select_material();
        connect(materials,&QComboBox::currentIndexChanged,this,select_material);
        auto length=[this,form](const char* name,QLabel* caption,double& value,double minimum) {
            auto* field=new ui::UnitDoubleSpinBox(ui::InputQuantity::Length,this);
            field->setObjectName(name);field->setRange(minimum,1e9);field->setValue(value);
            form->addRow(caption,field);
            connect(field,&QDoubleSpinBox::valueChanged,this,[this,&value](double v){value=v;notify();});
            return field;
        };
        auto* size=new QLabel(this);
        length("weldSize",size,d.size,1e-6);
        auto* crown=length("weldCrown",new QLabel(tr("Reinforcement (0 = flat)"),this),d.crown,0);
        auto* opposite=new QCheckBox(tr("Fill from the other side"),this);
        opposite->setChecked(d.opposite);
        form->addRow(QString(),opposite);
        connect(opposite,&QCheckBox::toggled,this,[this](bool on){pending.definition.opposite=on;notify();});
        auto* x=length("spotCentreX",new QLabel(tr("Row centre X"),this),d.spot_x,-1e9);
        auto* y=length("spotCentreY",new QLabel(tr("Row centre Y"),this),d.spot_y,-1e9);
        auto* angle=new ui::UnitDoubleSpinBox(ui::InputQuantity::Angle,this);
        angle->setObjectName("spotAngle");angle->setRange(-360.,360.);angle->setValue(d.spot_angle);
        form->addRow(tr("Row angle"),angle);
        connect(angle,&QDoubleSpinBox::valueChanged,this,[this](double v){pending.definition.spot_angle=v;notify();});
        auto* full=new QCheckBox(tr("Full length"),this);
        full->setObjectName("weldFull");full->setChecked(d.full);
        form->addRow(QString(),full);
        auto* reverse=new QCheckBox(tr("Start at the other end"),this);
        reverse->setChecked(d.reverse);
        form->addRow(QString(),reverse);
        connect(reverse,&QCheckBox::toggled,this,[this](bool on){pending.definition.reverse=on;notify();});
        auto* offset=length("weldOffset",new QLabel(tr("Start offset"),this),d.offset,0);
        auto* segment=length("weldLength",new QLabel(tr("Segment length"),this),d.length,1e-6);
        auto* count=new QSpinBox(this);
        count->setObjectName("weldCount");count->setRange(1,1000);count->setValue(d.count);
        form->addRow(tr("Počet"),count);
        auto* pitch=length("weldPitch",new QLabel(tr("Pitch"),this),d.pitch,1e-6);
        const auto repeat=[=,this] {
            auto& def=pending.definition;
            const bool spot=def.is_spot();
            def.full=!spot&&full->isChecked();def.count=count->value();
            for(QWidget* control:std::array<QWidget*,3>{reverse,offset,segment})
                form->setRowVisible(control,!spot&&!def.full);
            form->setRowVisible(count,!def.full);
            form->setRowVisible(angle,spot&&def.count>1);
            form->setRowVisible(pitch,!def.full&&def.count>1);notify();
        };
        const auto set_kind=[=,this](int i) {
            auto& def=pending.definition;
            def.kind=i==2?Kind::Spot:i==1?Kind::Butt:Kind::Fillet;
            const bool spot=def.is_spot();
            size->setText(spot?tr("Spot weld diameter"):i?tr("Fill depth"):tr("Throat a"));
            hint->setText(spot?tr("Select two touching sheet faces. The row centre is offset from the centre of their overlap in the first sheet's frame."):
                i?tr("Select opposite parallel faces with a positive root gap."):
                  tr("Select two planar faces meeting along a straight line."));
            for(QWidget* field:std::array<QWidget*,4>{materials,density,crown,full})
                form->setRowVisible(field,!spot);
            form->setRowVisible(opposite,i==1);
            form->setRowVisible(x,spot);form->setRowVisible(y,spot);
            if(spot){def.material.clear();def.density_kg_m3=0;}
            else if(def.material.empty())select_material();
            repeat();
        };
        set_kind(type->currentIndex());
        connect(type,&QComboBox::currentIndexChanged,this,set_kind);
        connect(full,&QCheckBox::toggled,this,repeat);
        connect(count,&QSpinBox::valueChanged,this,repeat);repeat();
        status=new QLabel(this);status->setWordWrap(true);status->setObjectName("weldStatus");
        content_layout()->addWidget(status);
        set_initial_size({540,630});
    }
    void select(WeldFace face) {
        if(active<0||face.occurrence==pending.definition.faces[1-active].occurrence)return;
        pending.definition.faces[active]=std::move(face);
        inspected[active]=true;
        active=pending.definition.faces[1-active].key.empty()?1-active:-1;
        refresh();
    }
    void refresh() {
        for(int i=0;i<2;++i) {
            const auto& ref=pending.definition.faces[i];const bool exists=!ref.key.empty();
            auto* cell=static_cast<ui::ReferenceCellItem*>(faces_->item(i,2));
            if(exists){cell->set_reference(QString::fromStdString(ref.occurrence+":"+ref.owner+":"+ref.key));cell->setText(label(ref));}
            else {cell->clear_reference();cell->setText(tr("Vyberte plochu…"));}
            cell->set_active_input(i==active);cell->set_inspected(inspected[i]);
            arrows_[i]->setVisible(!exists);
            const QSignalBlocker block(eyes_[i]);
            eyes_[i]->setEnabled(exists);eyes_[i]->setChecked(inspected[i]);
        }
        faces_->viewport()->update();notify();
    }
    QLabel* status{};
private:
    void notify(){if(changed)changed();}
    bool submit() override {
        try {
            const auto& d=pending.definition;
            if(d.faces[0].key.empty()||d.faces[1].key.empty())throw std::invalid_argument("Select one planar face on each of two different parts.");
            if(!d.is_spot()&&d.density_kg_m3<=0)throw std::invalid_argument("Choose a weld material with a positive density.");
            commit();return true;
        }catch(const std::exception& e){status->setText(tr(e.what()));return false;}
    }
    QTableWidget* faces_{};
    std::array<QWidget*,2> arrows_{};
    std::array<QToolButton*,2> eyes_{};
};
}

void AssemblyWorkspaceWindow::show_assembly_weld_properties(const std::string& id) {
    if(properties_dialog_||!active_sketch_id_.empty())return;
    const auto doc_id=workspace_.active_document_id();
    auto* state=workspace_.open_assembly(doc_id);
    if(!state)return;
    const auto& doc=state->session.document();
    const auto path=assembly::InstancePath::decode(workspace_.active_occurrence_path());
    Weld w;
    if(id.empty())w.id=kernel::make_stable_id();
    else {
        const auto old=std::ranges::find(doc.welds,id,&Weld::id);
        if(old==doc.welds.end()||old->suppressed||!doc.history_visible(id))return;
        w=*old;
    }
    auto* dialog=new WeldDialog(w,application_settings_.resolved_paths.value("Materials"),this,id.empty());
    if(dialog->representation)connect(dialog->representation,&QComboBox::currentIndexChanged,dialog,[this,dialog](int index){
        if(!index)return;
        // A symbol has its own existing attachment and variant editor. Opening
        // it must leave no partial deposit or intermediate Undo transaction.
        symbols::Placement placement;
        try {
            const auto file=QDir(application_settings_.resolved_paths.value("Symbols"))
                .filePath("welding/ZE-WELDING-ISO2553.symz");
            const auto definition=symbols::Definition::load(std::filesystem::u8path(file.toStdString()));
            placement.symbol.id=kernel::make_stable_id();
            placement.symbol.definition=definition.serialized();
            placement.symbol.variant=definition.default_variant;
            placement.leader_ending=definition.leader_ending;
            placement.leader=definition.frame_layout.has_value()||definition.reference_line_layout.has_value();
            if(placement.leader){placement.symbol.x=15;placement.symbol.y=8;}
            placement.perpendicular_leader=true;
        }catch(const std::exception&){
            dialog->representation->setCurrentIndex(0);
            dialog->status->setText(tr("Symbol nelze načíst. Zkontrolujte jeho definici."));return;
        }
        dialog->reject();
        show_model_symbol_properties({},std::move(placement));
    });
    editing_weld_=id;
    properties_dialog_=dialog;properties_dialog_instance_path_=path.encoded();track_tree_edit(dialog);
    tree_->setProperty("commandSelectionActive",true);
    dialog->label=[this,doc_id,path](const WeldFace& ref) {
        const auto* part=workspace_.open_assembly(doc_id)->session.document().find_occurrence(ref.occurrence);
        const kernel::FaceReference face{ref.owner,ref.key,path.child(ref.occurrence).encoded()};
        return QString::fromStdString(part?part->name:ref.occurrence)+" / "+
            reference_display_label(face,viewer_->mesh().original_references).value_or(tr("Plocha"));
    };
    dialog->commit=[this,doc_id,path,dialog,id] {
        auto* current=workspace_.open_assembly(doc_id);
        if(!current||workspace_.active_document_id()!=doc_id||workspace_.active_occurrence_path()!=path.encoded())
            throw std::invalid_argument("Select one planar face on each of two different parts.");
        auto candidate=current->session.document();
        auto pending=dialog->pending;
        pending.invalidate();
        if(pending.definition.is_spot()) {
            auto& d=pending.definition;
            d.reverse=d.opposite=false;d.offset=d.crown=0;d.length=40;
        }else pending.definition.spot_x=pending.definition.spot_y=pending.definition.spot_angle=0;
        if(id.empty()) {
            candidate.welds.push_back(pending);
            candidate.insert_history_entry(assembly::AssemblyDocument::HistoryKind::Weld,pending.id);
        } else {
            auto old=std::ranges::find(candidate.welds,id,&Weld::id);
            if(old==candidate.welds.end())throw std::invalid_argument("Invalid weld definition.");
            if(old->calculated()) {
                if(old->definition==pending.definition)return;
                auto material_edit=old->definition;
                material_edit.material=pending.definition.material;
                material_edit.density_kg_m3=pending.definition.density_kg_m3;
                if(material_edit==pending.definition) {
                    // The deposit geometry and its support references are unchanged.
                    old->definition=std::move(material_edit);
                    current->session.commit(std::move(candidate));
                    return;
                }
            }
            *old=pending;
        }
        candidate.synchronize_history();
        workspace::ModelingConfirmationAttempt attempt(dialog->confirmation,workspace_,doc_id);
        attempt.calculate(candidate,[&](auto& input,bool){
            auto& target=*std::ranges::find(input.welds,pending.id,&Weld::id);
            workspace::calculate_weld(input,target);
        });
        current->session.commit(std::move(candidate));
    };
    const auto reference=[this,path,doc_id,dialog](const viewer::ViewerCandidate& c)->std::optional<WeldFace>{
        if(dialog->active<0||c.kind!=viewer::CandidateKind::Face||c.geometry!=viewer::CandidateGeometry::Display||
           c.owner_id.empty()||c.semantic_key.empty()||c.instance_path.empty())return {};
        const auto full=assembly::InstancePath::decode(c.instance_path);
        if(full.parent().value_or(assembly::InstancePath{})!=path||full.occurrence_ids.empty())return {};
        const auto* part=workspace_.open_assembly(doc_id)->session.document().find_occurrence(full.occurrence_ids.back());
        if(!part||assembly::is_skeleton(*part)||part->source_kind!=assembly::ComponentSourceKind::Part||
           part->occurrence_id==dialog->pending.definition.faces[1-dialog->active].occurrence)return {};
        return WeldFace{part->occurrence_id,part->source_document_id,c.owner_id,c.semantic_key};
    };
    dialog->changed=[this,dialog,reference,path,doc_id,guide=w.route,previous=w.definition]() mutable {
        viewer_->set_selection_contract({viewer::CandidateKind::Face});
        viewer_->set_candidate_filter([reference](const auto& c){return reference(c).has_value();},false);
        const auto& d=dialog->pending.definition;
        std::vector<viewer::ViewerCandidate> selected;
        const auto& faces=viewer_->mesh().triangle_references;
        for(int i=0;i<2;++i)if(dialog->inspected[i]) {
            const auto& f=d.faces[i];
            const auto instance=path.child(f.occurrence).encoded();
            const auto hit=std::ranges::find_if(faces,[&](const auto& ref){
                return ref.instance_path==instance&&ref.owner_id==f.owner&&ref.semantic_key==f.key;
            });
            if(hit==faces.end())continue;
            viewer::ViewerCandidate c;
            c.kind=viewer::CandidateKind::Face;c.owner_id=f.owner;c.semantic_key=f.key;c.instance_path=instance;
            c.geometry_index=std::distance(faces.begin(),hit);selected.push_back(std::move(c));
        }
        viewer_->set_inspected_faces(std::move(selected));
        if(previous.faces!=d.faces||previous.kind!=d.kind) {
            previous=d;guide.reset();dialog->status->clear();
            if(!d.faces[0].key.empty()&&!d.faces[1].key.empty()) {
                try{guide=workspace::weld_guide(workspace_.open_assembly(doc_id)->session.document(),d);}
                catch(const std::exception& e){dialog->status->setText(tr(e.what()));}
            }
        }
        auto preview=dialog->pending;preview.route=guide;
        auto edges=workspace::weld_preview(preview);
        if(!path.occurrence_ids.empty())for(auto& edge:edges)for(auto& p:edge.points)
            p=workspace_.occurrence_point_to_scene(workspace_.displayed_document_id(),path,p);
        viewer_->set_transient_edges(std::move(edges));
    };
    feature_reference_pick_=[this,reference,dialog](const viewer::ViewerCandidate& c) {
        if(auto face=reference(c)){dialog->select(*face);viewer_->clear_selection();}
    };
    feature_reference_end_=[dialog]{dialog->active=-1;dialog->inspected={};dialog->refresh();};
    connect(dialog,&QDialog::finished,this,[this,dialog] {
        dialog->changed={};feature_reference_pick_={};feature_reference_end_={};
        editing_weld_.clear();properties_dialog_=nullptr;properties_dialog_instance_path_.clear();
        viewer_->set_transient_edges({});viewer_->set_candidate_filter({});viewer_->set_selection_contract({});
        viewer_->set_inspected_faces({});viewer_->clear_selection();tree_->setProperty("commandSelectionActive",false);
        preserve_view_on_refresh_=true;refresh_tabs();refresh_scene();
    });
    preserve_view_on_refresh_=true;
    if(!id.empty())refresh_scene();
    dialog->refresh();dialog->show();
}

int verify_assembly_weld(QApplication& app,AssemblyWorkspaceWindow& window,const std::filesystem::path& directory) try {
    const auto check=[](bool ok,const std::string& msg){if(!ok)throw std::runtime_error(msg);};
    const auto flush=[&]{app.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);app.processEvents();};
    const auto original_settings=ApplicationSettings::load();
    const auto restore=qScopeGuard([&]{apply_application_translations(app,original_settings);});
    QTemporaryDir languages;
    check(languages.isValid(),"No temporary language directory");
    for(const auto* language:{"en","de","fr","ru","it","pl","cs"}) {
        QSettings cfg(languages.filePath("config.ini"),QSettings::IniFormat);
        cfg.setValue("Application/Language",language);
        cfg.setValue("Paths/Localization",QDir::current().absoluteFilePath("config/localization"));cfg.sync();
        const auto settings=ApplicationSettings::load(languages.path());
        apply_application_translations(app,settings);
        WeldDialog probe({},window.application_settings_.resolved_paths.value("Materials"),&window);
        auto* kinds=probe.findChild<QComboBox*>("weldKind");
        check(kinds&&kinds->itemText(0)==settings.qt_translations.value("Fillet weld")&&
            kinds->itemText(2)==settings.qt_translations.value("Resistance spot weld")&&
            kinds->itemText(1)==settings.qt_translations.value("Square butt weld"),"Missing localized weld types");
    }
    auto model=assembly::AssemblyDocument::create_default();
    kernel::OcctKernel kernel;
    const auto add=[&](std::string name,kernel::Vec3 size,double z) {
        auto part=document::PartDocument::create_default();
        part.physical_parameters["MASS_DENSITY"]="7850";part.physical_parameter_units["MASS_DENSITY"]="kg/m^3";
        part.physical_parameters["YOUNG_MODULUS"]="210000";part.physical_parameter_units["YOUNG_MODULUS"]="MPa";
        part.physical_parameters["POISSON_RATIO"]="0.3";
        part.history={test::rectangular_feature(part,size)};
        document::BodyHistoryGraph graph;
        static_cast<void>(graph.create_body("B-01"));graph.insert({document::PartHistoryKind::Feature,part.history.back().id});
        graph.activate({});part.set_body_history(graph);
        auto geometry=kernel.evaluate_history(part.kernel_operations());
        const auto file=directory/(name+".prtz");part.save(file,geometry);
        auto item=assembly::AssemblyDocument::create_part_occurrence(name,part.document_id,file,document::component_source(part,geometry));
        item.placement.z=z;item.grounded=true;model.components.push_back(item);
    };
    add("WELD-PLATE",{300,80,10},-5);add("WELD-RIB",{300,10,40},20);
    const auto file=directory/"WELD-TEST.asmz";
    model.save(file);
    window.resize(1500,1000);window.show();
    check(window.open_document_path(QString::fromStdString(document::path_to_utf8(file))),"Cannot open weld assembly");flush();
    auto& session=window.workspace_.open_assembly(model.document_id)->session;
    const auto before=window.viewer_->mesh().triangles.size();
    check(window.weld_action_&&window.weld_action_->isEnabled(),"No weld action");
    window.weld_action_->trigger();flush();
    auto current=[&]{return dynamic_cast<WeldDialog*>(window.properties_dialog_);};
    auto* dialog=current();check(dialog&&dialog->representation,"No properties");
    const auto initial_revision=session.revision();
    dialog->representation->setCurrentIndex(1);flush();
    check(window.properties_dialog_&&window.properties_dialog_->objectName()=="symbolAttachmentDialog",
          "Weld symbol did not open the ISO variant editor");
    window.properties_dialog_->reject();flush();
    check(session.revision()==initial_revision&&!session.can_undo()&&session.document().symbol_annotations.empty(),
          "Cancelled symbol left an authored change");
    check(session.document().welds.empty(),"Symbol created a deposit");
    window.weld_action_->trigger();flush();
    dialog=current();check(dialog,"Cannot reopen after symbol");
    const auto select=[&](int row,bool spot=false){
        const auto& part=model.components.at(row);
        const auto path=assembly::InstancePath{{part.occurrence_id}}.encoded();
        auto* view=window.viewer_;view->fit_all();flush();
        const auto& mesh=view->mesh();
        std::set<std::pair<std::string,std::string>> supports;
        for(std::size_t i=0;i<mesh.triangle_references.size();++i) {
            const auto& ref=mesh.triangle_references[i];
            if(ref.instance_path!=path)continue;
            bool planar=true;
            for(unsigned j=0;j<3;++j) {
                const auto& p=mesh.vertices[mesh.triangles[3*i+j]];
                if((row==0||spot)?std::abs(p.z)>1e-6:std::abs(p.y-5)>1e-6)planar=false;
                if(row&&!spot&&p.y*mesh.vertices[mesh.triangles[3*i]].y<0)planar=false;
            }
            if(planar)supports.emplace(ref.owner_id,ref.semantic_key);
        }
        check(!supports.empty(),"No test face on occurrence "+path+" of "+std::to_string(mesh.triangle_references.size())+" triangles");
        const auto wanted=[&](const auto& c){
            return c.kind==viewer::CandidateKind::Face&&c.instance_path==path&&supports.contains({c.owner_id,c.semantic_key});
        };
        std::optional<QPointF> hit;
        for(int y=4;y<view->height()&&!hit;y+=10)for(int x=4;x<view->width()&&!hit;x+=10)
            for(const auto& c:view->selection_candidates_at(QPointF(x,y)))if(wanted(c)){hit=QPointF(x,y);break;}
        check(hit.has_value(),"No face pick candidate for row "+std::to_string(row));
        auto send=[&](QEvent::Type type,Qt::MouseButton button) {
            QMouseEvent event(type,*hit,QPointF(view->mapToGlobal(hit->toPoint())),button,
                              type==QEvent::MouseButtonPress?button:Qt::NoButton,Qt::NoModifier);
            QApplication::sendEvent(view,&event);flush();
        };
        send(QEvent::MouseMove,Qt::NoButton);
        for(auto n=view->selection_candidates_at(*hit).size();n>0;--n) {
            if(view->offered_candidate()&&wanted(*view->offered_candidate()))break;
            send(QEvent::MouseButtonPress,Qt::RightButton);send(QEvent::MouseButtonRelease,Qt::RightButton);
        }
        send(QEvent::MouseButtonPress,Qt::LeftButton);send(QEvent::MouseButtonRelease,Qt::LeftButton);
        check(!dialog->pending.definition.faces[row].key.empty(),"Face not selected");
    };
    select(0);select(1);
    const auto picked=dialog->pending.definition.faces;
    auto* faces=dialog->findChild<QTableWidget*>("weldFaces");
    check(faces&&dialog->active==-1,"Unexpected face entry state");
    auto* eye=faces->cellWidget(0,3)->findChild<QToolButton*>();
    check(eye&&eye->isEnabled()&&eye->isChecked(),"Face inspection not enabled");
    eye->click();flush();
    check(!dialog->inspected[0]&&dialog->inspected[1]&&dialog->active==-1&&
        dialog->pending.definition.faces==picked,"Inspection changed the selection");
    faces->cellClicked(0,2);flush();
    check(dialog->active==0,"Reference field did not arm replacement");
    select(0);
    check(dialog->active==-1&&dialog->pending.definition.faces==picked,"Replacement changed the other support");
    auto ok=[&]{
        auto* d=current();check(d,"Dialog closed unexpectedly");
        d->buttons()->button(QDialogButtonBox::Ok)->click();flush();
    };
    dialog->findChild<QCheckBox*>("weldFull")->setChecked(false);
    dialog->findChild<QSpinBox*>("weldCount")->setValue(4);
    dialog->findChild<QDoubleSpinBox*>("weldOffset")->setValue(25);
    auto* material=dialog->findChild<QComboBox*>("weldMaterial");
    check(material->findText("S235JR")>=0,"Missing steel material");material->setCurrentText("S235JR");
    const auto output=qEnvironmentVariable("ZIMA_WELD_TEST_OUTPUT");
    flush();
    if(!output.isEmpty())dialog->grab().save(output+"/weld-dialog.png");
    ok();
    if(current())throw std::runtime_error("Creation failed "+current()->status->text().toStdString());
    check(session.document().welds.size()==1&&session.document().welds[0].solid.has_value(),"No calculated deposit");
    const auto id=session.document().welds.front().id;
    const auto& weld=session.document().welds.front();
    check(std::abs(weld.solid->get().volume-2560.)<1e-6&&std::abs(weld.mass_kg()-.020096)<1e-7,"Wrong volume or mass");
    const auto count=window.viewer_->mesh().triangles.size();
    check(count>before,"Weld hidden from display "+std::to_string(count)+" vs "+std::to_string(before));
    if(!output.isEmpty())window.grab().save(output+"/weld-result.png");
    const auto saved=directory/"WELD-SAVED.asmz";
    session.document().save(saved);
    if(!output.isEmpty()) {
        const auto example=std::filesystem::u8path(output.toStdString())/"WELD-EXAMPLE";
        check(std::filesystem::create_directories(example),"Use an unused output folder for the weld example");
        for(const auto& part:model.components)
            std::filesystem::copy_file(part.source_path,example/part.source_path.filename(),std::filesystem::copy_options::skip_existing);
        auto copy=session.document();
        for(auto& part:copy.components)part.source_path=example/part.source_path.filename();
        copy.save(example/"WELD-EXAMPLE.asmz");
        const auto opened=assembly::AssemblyDocument::load(example/"WELD-EXAMPLE.asmz");
        check(opened.welds.front().solid.has_value(),"Portable weld example has unresolved references");
    }
    const auto loaded=assembly::AssemblyDocument::load(saved);
    check(std::abs(loaded.welds.at(0).mass_kg()-.020096)<1e-7,"Native readback lost weld mass");
    auto regenerated=window.workspace_;
    workspace::regenerate_assembly(regenerated,kernel,model.document_id);
    const auto& rebuilt=regenerated.open_assembly(model.document_id)->session.document();
    check(std::abs(rebuilt.welds.at(0).mass_kg()-.020096)<1e-7,"Explicit regeneration lost the weld");
    const auto original_solid=*session.document().welds.front().solid;
    window.show_assembly_weld_properties(id);flush();
    check(current(),"Cannot edit weld material");
    auto* library=current()->findChild<QComboBox*>("weldMaterial");
    library->setCurrentText("EN_AW-6082_T6");
    const double density=current()->pending.definition.density_kg_m3;
    check(density>2500&&density<3000,"Weld material did not load aluminium density");
    ok();
    const auto& changed=session.document().welds.at(0);
    check(!current()&&changed.solid&&changed.solid->shares_with(original_solid)&&
        std::abs(changed.mass_kg()-2560.*density*1e-9)<1e-10,"Material edit lost geometry or mass");
    check(session.undo()&&std::abs(session.document().welds.front().mass_kg()-.020096)<1e-7,
          "Material change was not a single undo step");
    window.refresh_scene();flush();
    const auto generation=session.data_generation();
    window.show_assembly_weld_properties(id);flush();
    check(current()&&window.viewer_->mesh().triangles.size()==before,"Edit did not roll back");
    ok();
    check(!current()&&session.data_generation()==generation,"Unchanged OK modified the assembly");
    window.show_assembly_weld_properties(id);flush();
    current()->findChild<QDoubleSpinBox*>("weldSize")->setValue(200);
    ok();check(current()&&session.data_generation()==generation,"Failed OK committed");
    current()->reject();flush();
    check(session.data_generation()==generation&&window.viewer_->mesh().triangles.size()==count,"Cancel lost geometry");
    window.show_assembly_weld_properties(id);flush();
    current()->findChild<QDoubleSpinBox*>("weldSize")->setValue(200);
    ok();check(current(),"Expected first failed OK");
    current()->findChild<QDoubleSpinBox*>("weldSize")->setValue(201);
    ok();check(current(),"Changed inputs should require a new acknowledgement");
    ok();check(!current()&&!session.document().welds.front().solid,"Failed retry did not retain unresolved definition");
    check(session.undo()&&session.document().welds.front().solid&&session.redo()&&!session.document().welds.front().solid,
          "Undo/redo did not restore calculation state");
    check(session.undo()&&session.undo()&&session.document().welds.empty(),"Extra undo transaction");
#ifdef ZIMA_ENABLE_FEM_MESHER
    check(session.redo(),"Cannot restore weld for FEM study");
    window.refresh_scene();flush();
    window.fem_mode_button_->click();flush();
    const auto pick_weld=[&](const std::string& study_id) {
        window.show_assembly_fem_properties(study_id);flush();
        auto* editor=window.properties_dialog_;
        check(editor&&editor->objectName()=="femAssemblyDialog","No Assembly FEM dialog");
        auto* box=editor->findChild<QCheckBox*>("femWeldSelection");
        check(box&&box->isEnabled()&&box->text().contains("S235JR"),"Weld not available to the FEM study");
        const auto* detail=box->parentWidget()->findChild<QLabel*>();
        check(detail&&detail->text().contains(QObject::tr("Plocha %1").arg(6))&&
              detail->text().contains(QObject::tr("Plocha %1").arg(3)),"Weld support face labels lost");
        return box;
    };
    auto* choice=pick_weld({});
    check(!choice->isChecked(),"FEM included weld without consent");
    choice->click();flush();
    check(choice->isChecked(),"Cannot select weld");
    if(!output.isEmpty())window.properties_dialog_->grab().save(output+"/fem-weld-dialog.png");
    window.properties_dialog_->reject();flush();
    check(session.document().fem_studies.empty(),"Cancelled selection changed the Assembly");
    pick_weld({})->click();flush();
    const auto accept_study=[&] {
        auto* editor=window.properties_dialog_;
        editor->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        if(window.properties_dialog_)throw std::runtime_error(editor->findChild<QLabel*>("femStudyStatus")->text().toStdString());
    };
    accept_study();
    const auto study=session.document().fem_studies.at(0);
    check(study.welds.size()==1&&study.welds.front().weld_id==id&&study.sources.size()==2&&
        study.connections.empty()&&std::abs(study.welds.front().young_MPa-210000.)<1e-6&&
        std::abs(study.welds.front().poisson-.3)<1e-8,"FEM weld input lost support or material");
    choice=pick_weld(study.id);
    check(choice->isChecked(),"Missing retained selection");
    const auto revision=session.revision();accept_study();
    check(session.revision()==revision,"Unchanged FEM weld created a transaction");
    session.document().save(saved);
    check(assembly::AssemblyDocument::load(saved).fem_studies.at(0)==study,"Saved FEM weld changed");
    // Load the rib through the four fillet segments, without a direct bond
    // between the plate and the rib. Keep this calculation on a test copy.
    auto example=session.document();
    auto& analysis=example.fem_studies.front();
    const auto sources=workspace::read_assembly_fem_sources(window.workspace_,model.document_id,study);
    const auto cap=[](const auto& data,unsigned index,double z) {
        const auto& mesh=data.bodies.at(index).placed->mesh;
        for(std::size_t t=0;t<mesh.triangle_references.size();++t) {
            bool match=true;
            for(unsigned i=0;i<3;++i)match&=std::abs(mesh.vertices[mesh.triangles[t*3+i]].z-z)<1e-7;
            if(!match)continue;
            const auto& ref=mesh.triangle_references[t];
            return document::FemRegionReference{ref.owner_id,ref.semantic_key,ref.instance_path};
        }
        throw std::runtime_error("Missing FEM weld example cap");
    };
    document::FemCondition base;base.id=kernel::make_stable_id();base.name="Base";
    base.region=document::FemRegionKind::Surface;base.references={cap(sources,0,-10)};
    document::FemCondition pressure;pressure.id=kernel::make_stable_id();pressure.name="1 MPa";
    pressure.kind=document::FemConditionKind::Pressure;pressure.pressure_MPa=1;
    pressure.region=document::FemRegionKind::Surface;pressure.references={cap(sources,1,40)};
    analysis.conditions={{base,{study.sources.at(0)}},{pressure,{study.sources.at(1)}}};
    analysis.mesh.maximum_size_mm=12.;analysis.mesh.order=document::FemElementOrder::Linear;
    session.commit(example);window.refresh_scene();flush();
    const auto calculation_revision=session.revision();
    window.generate_fem_mesh();flush();
    check(window.active_generated_fem_mesh(),"Weld meshing failed: "+window.state_->text().toStdString());
    window.solve_fem_statics();flush();
    check(window.active_fem_deformation()&&session.revision()==calculation_revision,
          "Weld solve failed: "+window.state_->text().toStdString());
    if(!output.isEmpty()) {
        const auto folder=std::filesystem::u8path(output.toStdString())/"WELD-EXAMPLE";
        for(auto& part:example.components)part.source_path=folder/part.source_path.filename();
        example.save(folder/"WELD-FEM.asmz");
        const auto reopened=assembly::AssemblyDocument::load(folder/"WELD-FEM.asmz");
        check(reopened.fem_studies.at(0)==analysis&&reopened.welds.front().solid,"Portable FEM example lost weld");
    }
    check(session.undo(),"Cannot undo example conditions");window.refresh_scene();flush();
    pick_weld(study.id)->click();flush();accept_study();
    check(session.document().fem_studies.front().welds.empty()&&session.document().fem_studies.front().sources.size()==2&&
        session.undo()&&session.document().fem_studies.front()==study&&session.redo()&&
        session.document().fem_studies.front().welds.empty(),"Clearing or restoring the weld changed FEM sources");

    // Two 2 mm sheets with a 40 x 40 mm lap. Pick the actual hidden
    // interface faces, then solve through four spots only.
    model=assembly::AssemblyDocument::create_default();
    add("SPOT-LOWER",{120,40,2},-1);add("SPOT-UPPER",{120,40,2},1);
    model.components[0].placement.x=-40;model.components[1].placement.x=40;
    const auto spot_file=directory/"SPOT-TEST.asmz";
    model.save(spot_file);
    check(window.open_document_path(QString::fromStdString(document::path_to_utf8(spot_file))),"Cannot open sheet pair");flush();
    auto& lap=window.workspace_.open_assembly(model.document_id)->session;
    window.weld_action_->trigger();flush();
    dialog=current();check(dialog,"No spot properties");
    dialog->findChild<QComboBox*>("weldKind")->setCurrentIndex(2);flush();
    select(0,true);select(1,true);
    dialog->findChild<QSpinBox*>("weldCount")->setValue(4);
    dialog->findChild<QDoubleSpinBox*>("weldPitch")->setValue(10.);
    dialog->findChild<QDoubleSpinBox*>("spotAngle")->setValue(90.);
    dialog->findChild<QDoubleSpinBox*>("weldSize")->setValue(5.);flush();
    check(!dialog->findChild<QComboBox*>("weldMaterial")->isVisible()&&
          dialog->findChild<QDoubleSpinBox*>("spotAngle")->isVisible(),"Wrong spot properties");
    if(!output.isEmpty())dialog->grab().save(output+"/spot-dialog.png");
    ok();
    if(current())throw std::runtime_error("Spot confirmation: "+current()->status->text().toStdString());
    const auto spot=lap.document().welds.at(0);
    check(spot.spots&&spot.spots->size()==4&&!spot.solid&&spot.mass_kg()==0,"Spots added material");
    for(unsigned i=0;i<4;++i) {
        const auto p=spot.spots->at(i).centre;
        check(std::abs(p.x)<1e-7&&std::abs(p.y+15.-10*i)<1e-7&&std::abs(p.z)<1e-7,"Spot centres moved");
    }
    const auto stamp=lap.revision();
    window.show_assembly_weld_properties(spot.id);flush();ok();
    check(!current()&&lap.revision()==stamp,"Unchanged spots created a transaction");
    window.show_assembly_weld_properties(spot.id);flush();
    current()->findChild<QDoubleSpinBox*>("spotCentreX")->setValue(30.);
    ok();check(current(),"Invalid spot accepted");
    current()->reject();flush();
    check(lap.revision()==stamp&&lap.undo()&&lap.document().welds.empty()&&lap.redo()&&
        lap.document().welds.front().spots,"Spot Cancel/Undo/Redo failed");
    window.refresh_scene();flush();window.fem_mode_button_->click();flush();
    window.show_assembly_fem_properties({});flush();
    check(window.properties_dialog_,"No FEM spot properties");
    auto* select_spot=window.properties_dialog_->findChild<QCheckBox*>("femWeldSelection");
    check(select_spot&&select_spot->isEnabled()&&!select_spot->isChecked(),"Unavailable FEM spot");
    select_spot->click();flush();
    if(!output.isEmpty())window.properties_dialog_->grab().save(output+"/spot-fem.png");
    accept_study();
    auto pair=lap.document();
    auto& fem=pair.fem_studies.at(0);
    check(fem.sources.size()==2&&fem.welds.size()==1&&fem.welds[0].spot&&fem.connections.empty(),"Spot bond not stored");
    const auto sheets=workspace::read_assembly_fem_sources(window.workspace_,model.document_id,fem);
    base.references={cap(sheets,0,-2)};pressure.references={cap(sheets,1,2)};
    pressure.name="0.01 MPa";pressure.pressure_MPa=.01;
    fem.conditions={{base,{fem.sources[0]}},{pressure,{fem.sources[1]}}};
    fem.mesh.maximum_size_mm=6;fem.mesh.order=document::FemElementOrder::Linear;
    lap.commit(pair);window.refresh_scene();flush();
    window.generate_fem_mesh();flush();
    check(window.active_generated_fem_mesh(),"Spot mesh failed: "+window.state_->text().toStdString());
    window.solve_fem_statics();flush();
    check(window.active_fem_deformation(),"Spot analysis failed: "+window.state_->text().toStdString());
    if(!output.isEmpty()) {
        window.grab().save(output+"/spot-result.png");
        const auto folder=std::filesystem::u8path(output.toStdString())/"SPOT-EXAMPLE";
        std::filesystem::create_directories(folder);
        for(auto& part:pair.components) {
            const auto dest=folder/part.source_path.filename();
            std::filesystem::copy_file(part.source_path,dest);
            part.source_path=dest;
        }
        pair.save(folder/"SPOT-FEM.asmz");
    }
    pair.save(spot_file);
    const auto roundtrip=assembly::AssemblyDocument::load(spot_file);
    check(roundtrip.fem_studies.at(0)==fem&&roundtrip.welds.at(0).spots&&
          roundtrip.welds.at(0).spots->size()==4,"Lost FEM spot references on reopen");
    auto rebuilt_spots=window.workspace_;
    workspace::regenerate_assembly(rebuilt_spots,kernel,model.document_id);
    const auto& restored=rebuilt_spots.open_assembly(model.document_id)->session.document();
    check(restored.welds.at(0).spots&&restored.fem_studies.at(0)==fem,"Regeneration lost spot contacts");
#endif
    std::cout<<"Assembly weld UI passed\n";return 0;
} catch(const std::exception& e){std::cerr<<"Assembly weld UI failed: "<<e.what()<<'\n';return 1;}
}
