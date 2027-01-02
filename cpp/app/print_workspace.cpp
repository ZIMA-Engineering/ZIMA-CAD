#include "assembly_workspace_window.hpp"
#include "print_workspace.hpp"
#include "tree_expansion_state.hpp"
#include "print_command.hpp"
#include "workspace/workspace_internal.hpp"
#include "placement_reference_dialog.hpp"
#include "command_feedback.hpp"
#include <zima/ui/container_placement_section.hpp>
#include <zima/ui/numeric_placement_toggle.hpp>
#include <zima/ui/properties_subwindow.hpp>
#include <zima/workspace/part_transactions.hpp>
#include <zima/workspace/calculated_body_source.hpp>
#include <zima/workspace/model_calculation.hpp>
#include <zima/document/placement_reference_geometry.hpp>
#include <zima/kernel/stable_id.hpp>
#include <zima/assembly/machine_motion.hpp>
#include <QDirIterator>
#include <QFile>
#include <QCheckBox>
#include <nlohmann/json.hpp>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLineEdit>
#include <QPointer>
#include <QScopedValueRollback>
#include <QSpinBox>
#include <QTabBar>
#include <QTableWidget>
#include <QThreadPool>
#include <charconv>

namespace zima::app {
using namespace workspace_detail;
namespace {
struct PrinterModel {
    QString name;
    std::filesystem::path source;
    assembly::MachineSetup setup;
};

// Optional offline models use the same print envelope. Never select one by
// display name or by a path supplied in a Part.
std::map<std::string,PrinterModel> printer_models(const QString& machines) {
    std::map<std::string,PrinterModel> result;
    if(machines.isEmpty())return result;
    std::set<std::string> duplicate;
    QDirIterator entries(QDir(machines).filePath("3D Printer"),{"*.motion.json"},
        QDir::Files|QDir::NoSymLinks,QDirIterator::Subdirectories);
    while(entries.hasNext()) {
        QFile file(entries.next());
        if(!file.open(QFile::ReadOnly)||file.size()>65536)continue;
        try {
            const auto obj=nlohmann::json::parse(file.readAll().toStdString());
            auto id=obj.at("id").get<std::string>();
            const auto name=QString::fromStdString(obj.at("name").get<std::string>());
            const auto source=QString::fromStdString(obj.at("assembly").get<std::string>());
            if(id.empty()||name.trimmed().isEmpty()||source.contains('/')||source.contains('\\')||
                source.contains(':')||!source.endsWith(".asmz",Qt::CaseInsensitive))continue;
            const QFileInfo target(QFileInfo(file).dir(),source);
            if(!target.isFile()||target.isSymLink())continue;
            PrinterModel model{name,std::filesystem::path(target.absoluteFilePath().toStdU16String())};
            const auto marker=[](const nlohmann::json& ref) {
                return assembly::MachinePoint{ref.at("path").get<std::vector<std::string>>(),ref.at("point").get<std::string>()};
            };
            model.setup.tool=marker(obj.at("tool"));
            model.setup.work=marker(obj.at("work"));
            for(const auto& drive:obj.at("drives")) {
                const auto& g=drive.at("gain");
                model.setup.drives.push_back({drive.at("path").get<std::vector<std::string>>(),
                    drive.at("mechanism").get<std::string>(),{g.at(0),g.at(1),g.at(2)},drive.at("offset")});
            }
            id="motion/"+id;
            if(!result.emplace(id,std::move(model)).second)duplicate.insert(id);
        }catch(const nlohmann::json::exception&){continue;}
    }
    for(const auto& id:duplicate)result.erase(id);
    return result;
}
using Study=document::PrintStudy;
using Simulation=document::PrintSimulation;
using Session=document::DocumentSession;
namespace printing=cam::printing;
QString tr(const char* key){return QCoreApplication::translate("AssemblyWorkspaceWindow",key);}
const kernel::BodySnapshot* source(const Session& session,const std::string& id){
    auto* body=session.document().body_history.find(id);
    if(body&&(body->suppressed||body->cursor!=body->entries.size()))return nullptr;
    return workspace::calculated_material_source(session,id);
}
kernel::ViewerReferenceGeometry plate_inputs(const Session& session,const Study& study){
    const auto& doc=session.document();
    if(auto* snapshot=source(session,study.body_id))
        return workspace::material_source_placement_geometry(doc,*snapshot,study.body_id);
    return doc.origin_viewer_mesh().original_references;
}
printing::Plate frame(const document::Placement& p){
    return {{p.x,p.y,p.z},{p.rotation_x,p.rotation_y,p.rotation_z}};
}
std::optional<printing::Settings> settings(const Session& session,const Study& study,const Simulation* sim){
    if(!study.plate||(sim&&sim->printer!="zc-print-01"&&!sim->printer.starts_with("motion/")))return {};
    auto p=*study.plate;
    if(!p.references.empty()&&!document::resolve_placement(p,plate_inputs(session,study)))return {};
    printing::Settings cfg;
    cfg.plate=frame(p);cfg.supports=study.supports;
    if(sim){
        cfg.height=sim->height;cfg.fill_percent=sim->fill_percent;cfg.feed_percent=sim->feed_percent;
    }
    return cfg;
}
std::vector<kernel::ViewerEdge> grid(const printing::Plate& plate,bool edit){
    const auto transform=printing::model_frame(plate);
    std::vector<kernel::ViewerEdge> edges;
    const auto line=[&](kernel::Vec3 a,kernel::Vec3 b,const char* color){
        auto& e=edges.emplace_back();e.points={transform.model(a),transform.model(b)};
        e.color=color;e.overlay=edit;
    };
    constexpr auto size=printing::print_volume;
    for(int i=1;i<16;++i)line({i*10.,0.,0.},{i*10.,size.y,0.},"#49788B");
    for(int i=1;i<12;++i)line({0.,i*10.,0.},{size.x,i*10.,0.},"#49788B");
    const auto edge=edit?"#00D1FF":"#43CBE7";
    for(double x:{0.,size.x})line({x,0.,0.},{x,size.y,0.},edge);
    for(double y:{0.,size.y})line({0.,y,0.},{size.x,y,0.},edge);
    line({},{14,0,0},"#FF7059");line({},{0,14,0},"#72DF70");
    line({},{0,0,14},edge);line({0,0,14},{-2,0,10},edge);line({0,0,14},{2,0,10},edge);
    return edges;
}
QString failure(printing::Issue issue){
    switch(issue){
    case printing::Issue::Envelope:return tr("The body exceeds the print volume.");
    case printing::Issue::Geometry:return tr("Regenerate a solid body first.");
    case printing::Issue::Limit:return tr("Too many print moves. Increase the layer height or reduce infill.");
    case printing::Issue::TooThin:return tr("A layer is too thin for this nozzle.");
    default:return tr("Could not slice this body.");
    }
}
template<class Items>
std::string next_name(const QString& prefix,const Items& items){
    for(int i=1;;++i){
        auto name=(prefix+" "+QString::number(i).rightJustified(2,'0')).toStdString();
        if(std::ranges::none_of(items,[&](const auto& entry){return entry.name==name;}))return name;
    }
}
class Form final : public ui::PropertiesSubWindow {
public:
    QFormLayout* fields=new QFormLayout;
    std::function<bool()> apply;
    Form(QWidget* owner,const char* id,const QString& title):PropertiesSubWindow(title,owner){
        setObjectName(id);setAttribute(Qt::WA_DeleteOnClose);
        content_layout()->addLayout(fields);set_initial_size({490,300});
    }
    QLineEdit* name(const std::string& value){
        auto* box=new QLineEdit(QString::fromStdString(value),this);box->setObjectName("printName");
        fields->addRow(tr("Název"),box);return box;
    }
    QComboBox* choice(const char* id,const QString& label){
        auto* box=new QComboBox(this);box->setObjectName(id);fields->addRow(label,box);return box;
    }
    QSpinBox* percent(const char* id,const QString& label,int initial,int minimum){
        auto* box=new QSpinBox(this);box->setObjectName(id);
        box->setRange(minimum,100);box->setSuffix(" %");box->setValue(initial);fields->addRow(label,box);return box;
    }
    bool submit()override{
        if(apply&&apply())return true;
        show_submission_error(tr("Invalid 3D print setup."));return false;
    }
};

class PlateDialog final : public ui::PropertiesSubWindow, public PlacementReferenceDialog {
    ui::ContainerPlacementSection* placement_;
    bool frame_valid_{true};
    std::string id_;
public:
    std::function<void()> changed;
    std::function<bool(document::Placement)> apply;
    PlateDialog(QWidget* owner,const std::string& id,const document::Placement& seed)
        :PropertiesSubWindow(tr("Build plate"),owner),id_(id){
        setObjectName("printPlateDialog");setAttribute(Qt::WA_DeleteOnClose);
        placement_=new ui::ContainerPlacementSection(this,content_layout(),true,true);
        placement_->reference_table()->setObjectName("printPlacementReferences");
        placement_->orientation_table()->setObjectName("printOrientationReferences");
        placement_->initialize_numeric_values(seed);
        placement_->initialize_from_references(seed.references,[](const auto& key){return QString::fromStdString(key);});
        placement_->install_dof_label(content_layout());
        placement_->set_changed_callback([this]{notify();});
        set_initial_size({720,610});
    }
    void notify(){if(changed)changed();}
    document::Placement value()const{
        auto p=placement_->numeric_placement();
        p.references=placement_->combined_references(3);p.reference_valid=frame_valid_;
        return p;
    }
    bool submit()override{
        notify();
        if(frame_valid_&&apply(value()))return true;
        show_submission_error(tr("Invalid 3D print setup."));return false;
    }
    document::Placement placement_seed()const override{return placement_->numeric_placement();}
    bool owns_reference_owner(const std::string& id)const override{return id==id_;}
    auto references_without(std::size_t i)const->std::vector<document::ConstructionReference> override{return placement_->references_without(i);}
    document::ConstructionReference prepare_reference_candidate(std::size_t i,document::ConstructionReference r)const override{return placement_->prepare_reference(i,std::move(r));}
    bool set_reference(std::size_t i,document::ConstructionReference r,const QString& label)override{
        if(owns_reference_owner(r.owner_id))return false;QString error;
        const bool ok=placement_->set_reference(i,prepare_reference_candidate(i,std::move(r)),label,&error);if(!error.isEmpty())show_submission_error(error);return ok;
    }
    void set_reference_request_callback(std::function<void(std::size_t)> f){placement_->set_reference_request_callback(std::move(f));}
    void set_reference_highlights_changed_callback(std::function<void()> f){placement_->set_highlights_changed_callback(std::move(f));}
    auto highlighted_reference_entries()const{return placement_->highlighted_reference_entries();}
    std::size_t first_empty_position_index()const override{return placement_->first_empty_position_index();}
    void set_active_reference_index(std::optional<std::size_t> i)override{placement_->set_active_reference_index(i);}
    void set_reference_inspected(std::size_t i,bool v)override{placement_->set_reference_inspected(i,v);}
    void clear_reference_highlights()override{placement_->clear_reference_highlights();notify();}
    void set_origin_selection_mode_callback(std::function<void(bool)> f)override{placement_->set_origin_selection_mode_callback(std::move(f));}
    void set_origin_selection_mode_active(bool v)override{placement_->set_origin_selection_mode_active(v);}
    void set_translation_constraint_state(const document::PointConstraintState& s,const kernel::Vec3& p)override{placement_->set_translation_constraint_state(s,p);}
    void set_remaining_rotation_dof(int n)override{placement_->set_remaining_rotation_dof(n);}
    void set_rotation_constraint_state(const document::OrientationConstraintState& s)override{placement_->set_rotation_constraint_state(s);}
    void set_orientation_base_rotation(const kernel::Vec3& v,bool c)override{placement_->set_orientation_base_rotation(v,c);}
    void set_resolved_rotation(const kernel::Vec3& v,bool valid=true)override{frame_valid_=valid;placement_->set_resolved_rotation(v,valid);}
    bool set_inline_parameter_value(std::string_view key,double value)override {
        const auto set=[value](QDoubleSpinBox* w){if(!w||!w->isEnabled()||w->isReadOnly()||!ui::is_visible_or_collapsed_numeric_editor(w))return false;w->setValue(value);return true;};
        const std::array<std::string_view,3> xyz{"placement:x","placement:y","placement:z"},rot{"placement:rotation_x","placement:rotation_y","placement:rotation_z"};
        for(int i=0;i<3;++i){if(key==xyz[i])return set(placement_->translation_fields()[i]);if(key==rot[i]){if(placement_->rotation_fields()[i]->isEnabled()&&placement_->rotation_fields()[i]->isReadOnly())return false;return set(placement_->rotation_fields()[i])||set(placement_->rotation_offset_fields()[i]);}}
        constexpr std::string_view prefix="placement:reference_offset:";
        if(key.starts_with(prefix)){key.remove_prefix(prefix.size());std::size_t i{};const auto [end,error]=std::from_chars(key.data(),key.data()+key.size(),i);return error==std::errc{}&&end==key.data()+key.size()&&placement_->set_reference_offset(i,value);}return false;
    }

};
} // namespace

const Study* PrintWorkspace::active(Window& w){
    const auto& state=w.print_workspace_;
    if(!state||state->id_.empty()||state->owner_!=w.workspace_.active_document_id()||
        state->owner_!=w.workspace_.displayed_document_id()||w.active_application_!=Window::ApplicationMode::Cam||
        w.active_cam_body())return nullptr;
    const auto* part=w.workspace_.open_part(state->owner_);if(!part||part->runtime_identity!=state->identity_)return nullptr;
    const auto& rows=part->session.document().print_studies;
    auto it=std::ranges::find(rows,state->id_,&Study::id);
    return it==rows.end()?nullptr:&*it;
}
const Simulation* PrintWorkspace::selected(Window& w){
    auto* row=active(w);if(!row)return nullptr;
    auto it=std::ranges::find(row->simulations,w.print_workspace_->sim_id_,&Simulation::id);
    return it==row->simulations.end()?nullptr:&*it;
}
const document::BrakeStudy* PrintWorkspace::active_brake(Window& w){
    const auto& state=w.print_workspace_;
    if(!state||state->brake_id_.empty()||state->owner_!=w.workspace_.active_document_id()||
        state->owner_!=w.workspace_.displayed_document_id()||w.active_application_!=Window::ApplicationMode::Cam||
        w.active_cam_body())return nullptr;
    const auto* part=w.workspace_.open_part(state->owner_);if(!part||part->runtime_identity!=state->identity_)return nullptr;
    const auto& rows=part->session.document().brake_studies;
    auto it=std::ranges::find(rows,state->brake_id_,&document::BrakeStudy::id);
    return it==rows.end()?nullptr:&*it;
}
void PrintWorkspace::leave(Window& w){
    if(w.print_workspace_)w.print_workspace_->stop_.request_stop();
    w.print_workspace_.reset();
}
void PrintWorkspace::refresh(Window& w){
    w.preserve_view_on_refresh_=true;w.refresh_tabs();w.refresh_scene();w.rebuild_application_toolbar();
}
void PrintWorkspace::select(Window& w,std::string id,std::string sim,std::string brake){
    const auto owner=w.workspace_.active_document_id();
    auto* part=w.workspace_.open_part(owner);if(!part||w.workspace_.displayed_document_id()!=owner)return;
    const auto expansion=capture_tree_expansion(w.tree_);
    if(!active(w)||active(w)->id!=id){
        leave(w);w.print_workspace_=std::make_shared<PrintWorkspace>();
        auto& state=*w.print_workspace_;state.id_=id;state.owner_=owner;state.identity_=part->runtime_identity;
    }
    if(w.print_workspace_->sim_id_!=sim&&w.print_workspace_->running_){
        w.print_workspace_->stop_.request_stop();w.print_workspace_->running_=false;
    }
    w.print_workspace_->sim_id_=std::move(sim);
    w.print_workspace_->brake_id_=std::move(brake);
    w.document_application_modes_[owner]=Window::ApplicationMode::Cam;
    w.file_overviews_.erase(owner);part->session.activate_body({});
    w.viewer_->clear_selection();refresh(w);restore_tree_expansion(w.tree_,expansion);
}
void PrintWorkspace::brake(Window& w,const std::string& id){
    if(w.properties_dialog_||w.tree_edit_dialog_||w.section_dialog_||!w.active_sketch_id_.empty())return;
    const auto owner=w.workspace_.active_document_id();
    auto* part=w.workspace_.open_part(owner);if(!part||w.workspace_.displayed_document_id()!=owner)return;
    select(w,{},{},id);
}
void PrintWorkspace::activate(Window& w,const std::string& id,const QString& role){
    if(w.properties_dialog_||w.tree_edit_dialog_||w.section_dialog_||!w.active_sketch_id_.empty())return;
    auto* part=w.workspace_.open_part(w.workspace_.active_document_id());if(!part)return;
    const auto& rows=part->session.document().print_studies;
    const auto it=std::ranges::find_if(rows,[&](const Study& s){
        return role=="print-simulation"?std::ranges::find(s.simulations,id,&Simulation::id)!=s.simulations.end():s.id==id;
    });
    if(it==rows.end())return;
    auto key=it->id;
    auto sim=role=="print-simulation"?id:std::string{};
    if(role!="print-study"&&role!="print-simulation"&&active(w)&&active(w)->id==key)sim=w.print_workspace_->sim_id_;
    select(w,key,sim);
    if(!active(w))return;
    if(role=="print-simulation"||role=="print-study"){
        return;
    }else if(role=="print-plate")plate(w);
    else options(w,role=="print-supports");
}


void PrintWorkspace::toolbar(Window& w,const std::function<void(QAction*)>& add){
    const auto owner=w.workspace_.active_document_id();
    const auto* part=w.workspace_.open_part(owner);
    const bool ready=part&&!w.properties_dialog_&&!w.tree_edit_dialog_&&!w.section_dialog_&&
        owner==w.workspace_.displayed_document_id()&&!w.workspace_.part_read_only(owner);
    const auto command=[&](const char* id,const char* icon,const QString& text,bool available,auto handler){
        auto* action=w.findChild<QAction*>(id);
        if(!action){
            action=new QAction(resource_icon(icon),QString(),&w);action->setObjectName(id);
            QObject::connect(action,&QAction::triggered,&w,[&w,handler]{handler(w);});
        }
        action->setText(text);action->setEnabled(ready&&available);add(action);
    };
    if(active_brake(w)){
        command("brakeSettingsAction","settings",tr("Press brake settings"),true,[](Window& w){
            if(const auto* study=active_brake(w))w.show_press_brake(study->id);
        });
        command("brakePlaybackAction","simulations",tr("Playback"),true,[](Window& w){
            if(const auto* study=active_brake(w))w.show_press_brake(study->id,false,true);
        });
        return;
    }
    const auto* row=active(w);
    if(!row){
        command("createPrintAction","infill",tr("Create 3D print"),true,[](Window& w){edit(w,{});});
        return;
    }
    const auto* sim=selected(w);
    const bool free=!w.print_workspace_->running_;
    command("printSettingsAction","settings",tr("Printer settings"),sim&&free,[](Window& w){
        if(auto* sim=selected(w))simulation(w,sim->id);
    });
    command("printPlateAction","plane",tr("Build plate"),free,[](Window& w){plate(w);});
    command("printFilamentAction","infill",tr("Assign filaments"),free,[](Window& w){options(w,false);});
    command("printSupportsAction","infill",tr("Supports"),free&&row->plate,[](Window& w){options(w,true);});
    command("createPrintSimulationAction","simulations",tr("Create simulation"),free&&row->plate,[](Window& w){simulation(w,{});});
    command("printPlaybackAction","simulations",tr("Simulation and export"),free&&sim&&(sim->printer=="zc-print-01"||sim->printer.starts_with("motion/")),
        [](Window& w){compute(w,true);});
}
bool PrintWorkspace::commit(Window& w,const Study& row,bool remove){
    const auto owner=w.workspace_.active_document_id();
    auto* part=w.workspace_.open_part(owner);
    if(!part||w.workspace_.part_read_only(owner)||owner!=w.workspace_.displayed_document_id())return false;
    const auto& doc=part->session.document();
    const auto& rows=doc.print_studies;
    auto it=std::ranges::find(rows,row.id,&Study::id);
    if(!remove&&it!=rows.end()&&*it==row)return true;
    if(remove&&it==rows.end())return false;
    auto next=doc;
    if(remove)next.print_studies.erase(next.print_studies.begin()+(it-rows.begin()));
    else if(it==rows.end())next.print_studies.push_back(row);
    else next.print_studies.at(it-rows.begin())=row;
    workspace::commit_part_document_metadata(w.workspace_,owner,std::move(next));
    return true;
}
void PrintWorkspace::show(Window& w,QDialog* dialog,bool placement){
    const bool enabled=w.tabs_->isEnabled();
    w.tabs_->setEnabled(false);w.properties_dialog_=dialog;w.rebuild_application_toolbar();
    const auto owner=w.workspace_.active_document_id();
    const auto* part=w.workspace_.open_part(owner);
    const auto identity=part->runtime_identity;
    const auto revision=part->session.revision();
    const auto current=[&w,owner,identity,revision]{
        const auto* now=w.workspace_.open_part(owner);
        return now&&w.workspace_.active_document_id()==owner&&now->runtime_identity==identity&&
            now->session.revision()==revision;
    };
    if(auto* form=dynamic_cast<Form*>(dialog))
        form->apply=[current,apply=form->apply]{return current()&&apply();};
    if(auto* form=dynamic_cast<PlateDialog*>(dialog))
        form->apply=[current,apply=form->apply](auto value){return current()&&apply(std::move(value));};
    QObject::connect(dialog,&QDialog::finished,&w,[&w,enabled,placement,current,dialog](int result){
        w.tabs_->setEnabled(enabled);w.properties_dialog_=nullptr;
        if(placement){
            w.set_local_origin_selection_mode(false);w.primitive_reference_dialog_=nullptr;
            w.set_primitive_reference_geometry({});w.primitive_parameter_owner_id_.clear();
            w.pending_primitive_reference_index_.reset();w.primitive_reference_auto_advance_=false;
            w.viewer_->set_transient_edges({});w.viewer_->set_constraint_reference_highlights({},{});
            w.viewer_->set_original_container_selection(false);w.viewer_->set_candidate_filter({});
            w.viewer_->set_selection_contract({});w.viewer_->clear_selection();
            w.tree_->setProperty("commandSelectionActive",false);
        }
        const auto setup=dialog->property("printStudy").toString().toStdString();
        if(result==QDialog::Accepted&&!setup.empty()&&!current()){
            select(w,setup,dialog->property("printSimulation").toString().toStdString());
        }else if(placement||!current())refresh(w);
        else w.rebuild_application_toolbar();
        if(result==QDialog::Accepted&&dialog->property("previewSupports").toBool())compute(w,false);
    });
    dialog->show();
}
void PrintWorkspace::edit(Window& w,const std::string& id,bool remove){
    const auto owner=w.workspace_.active_document_id();
    auto* part=w.workspace_.open_part(owner);
    if(!part||owner!=w.workspace_.displayed_document_id()||w.workspace_.part_read_only(owner)||w.properties_dialog_)return;
    const auto& doc=part->session.document();
    const auto& rows=doc.print_studies;
    Study draft;
    if(!id.empty()){
        const auto it=std::ranges::find(rows,id,&Study::id);if(it==rows.end())return;
        draft=*it;
        if(remove){
            const bool leaving=active(w)&&active(w)->id==id;
            if(commit(w,draft,true)){if(leaving)leave(w);refresh(w);}
            return;
        }
    }else{
        draft.id=kernel::make_stable_id();draft.name=next_name(tr("3D printing"),rows);
    }
    auto* form=new Form(&w,"printStudyDialog",tr("3D printing"));
    auto* name=form->name(draft.name);
    auto* body=form->choice("printBody",tr("Těleso"));
    const auto& graph=doc.body_history;
    for(const auto& key:graph.order()){
        const auto* item=graph.find(key);
        if(!source(part->session,key))continue;
        body->addItem(QString::fromStdString(item?item->name:graph.find_boolean(key)->name),QString::fromStdString(key));
    }
    if(!id.empty())body->setCurrentIndex(body->findData(QString::fromStdString(draft.body_id)));
    if(body->currentIndex()<0)form->show_submission_error(tr("Regenerate a solid body first."));
    form->setProperty("printStudy",QString::fromStdString(draft.id));
    form->apply=[&w,draft,name,body]()mutable{
        draft.name=name->text().trimmed().toStdString();draft.body_id=body->currentData().toString().toStdString();
        return !draft.name.empty()&&!draft.body_id.empty()&&commit(w,draft);
    };
    show(w,form);
}
void PrintWorkspace::simulation(Window& w,const std::string& id,bool remove){
    if(w.properties_dialog_)return;
    const auto key=id;
    if(!key.empty()&&(!selected(w)||selected(w)->id!=key))activate(w,key,"print-simulation");
    if(!active(w)||!active(w)->plate||(!key.empty()&&(!selected(w)||selected(w)->id!=key)))return;
    auto draft=*active(w);auto& sims=draft.simulations;
    auto it=std::ranges::find(sims,key,&Simulation::id);
    if(remove){
        if(it==sims.end())return;
        sims.erase(it);
        if(commit(w,draft))select(w,draft.id);
        return;
    }
    if(it==sims.end()){
        auto sim=selected(w)?*selected(w):Simulation{};
        sim.id=kernel::make_stable_id();sim.name=next_name(tr("Simulation"),sims);
        sims.push_back(sim);it=std::prev(sims.end());
    }
    auto* form=new Form(&w,"printSimulationDialog",tr("Printer settings"));
    auto* name=form->name(it->name);
    auto* machine=form->choice("printPrinter",tr("Machine"));
    machine->addItem(QStringLiteral("ZC Print 01 · 160 × 112 × 100 mm"),QStringLiteral("zc-print-01"));
    for(const auto& [id,model]:printer_models(w.application_settings_.resolved_paths.value("CamMachines")))
        machine->addItem(model.name+QStringLiteral(" · 160 × 112 × 100 mm"),QString::fromStdString(id));
    const auto printer_key=QString::fromStdString(it->printer);
    if(machine->findData(printer_key)<0)machine->addItem(printer_key,printer_key);
    machine->setCurrentIndex(machine->findData(printer_key));
    auto* height=new QDoubleSpinBox(form);height->setObjectName("printHeight");height->setRange(.1,.3);
    height->setSingleStep(.05);height->setSuffix(" mm");height->setValue(it->height);
    form->fields->addRow(tr("Layer height"),height);
    auto* fill=form->percent("printFill",tr("Infill"),it->fill_percent,1);
    auto* feed=form->percent("printFeed",tr("Print speed"),it->feed_percent,10);
    form->setProperty("printStudy",QString::fromStdString(draft.id));
    form->setProperty("printSimulation",QString::fromStdString(it->id));
    form->apply=[&w,draft,n=it-sims.begin(),name,machine,height,fill,feed]()mutable{
        auto& sim=draft.simulations.at(n);sim.name=name->text().trimmed().toStdString();
        sim.printer=machine->currentData().toString().toStdString();
        sim.height=height->value();sim.fill_percent=fill->value();sim.feed_percent=feed->value();
        return !sim.name.empty()&&!sim.printer.empty()&&commit(w,draft);
    };
    show(w,form);
}
void PrintWorkspace::options(Window& w,bool supports){
    if(!active(w)||w.properties_dialog_)return;
    auto draft=*active(w);
    if(supports&&!draft.plate)return;
    auto* form=new Form(&w,supports?"printSupportDialog":"printFilamentDialog",supports?tr("Supports"):tr("Assign filaments"));
    if(supports){
        auto* check=new QCheckBox(tr("Automatic supports"),form);
        check->setObjectName("printSupports");check->setChecked(true);form->fields->addRow(check);
        form->apply=[&w,form,draft,check]()mutable{
            draft.supports=check->isChecked();form->setProperty("previewSupports",draft.supports);
            return commit(w,draft);
        };
    }else{
        auto* filament=form->choice("printFilament",tr("Filament"));
        filament->addItems({"PLA","PETG","ABS","ASA","CoPA","PC","TPU-95A"});
        filament->setCurrentIndex(filament->findText(QString::fromStdString(draft.filament)));
        auto* color=form->choice("printColor",tr("Barva"));
        for(const auto* hex:{"#1CD6CC","#FFAA33","#508BED","#FF695D","#9C88E9","#F8F9FB","#424D5D"}){
            QPixmap swatch(32,16);swatch.fill(QColor(hex));color->addItem(QIcon(swatch),hex);
        }
        const auto saved=QString::fromStdString(draft.color);
        if(color->findText(saved)<0)color->addItem(saved);
        color->setCurrentIndex(color->findText(saved));
        form->apply=[&w,draft,filament,color]()mutable{
            draft.filament=filament->currentText().toStdString();draft.color=color->currentText().toStdString();
            return !draft.filament.empty()&&commit(w,draft);
        };
    }
    show(w,form);
}

void PrintWorkspace::plate(Window& w){
    if(!active(w)||w.properties_dialog_)return;
    const auto draft=*active(w);
    const auto& session=w.workspace_.open_part(w.workspace_.active_document_id())->session;
    const auto* body=source(session,draft.body_id);
    if(!body){w.state_->setText(tr("Regenerate a solid body first."));return;}
    document::Placement seed;
    if(draft.plate)seed=*draft.plate;
    else{
        try{
            const auto o=printing::suggested_plate(body->get()).origin;
            seed.x=o.x;seed.y=o.y;seed.z=o.z;
        }catch(const printing::Failure& f){w.state_->setText(failure(f.issue));return;}
    }
    auto* dialog=new PlateDialog(&w,draft.id,seed);
    w.primitive_reference_dialog_=dialog;w.primitive_parameter_owner_id_=draft.id;
    w.set_primitive_reference_geometry(plate_inputs(session,draft));
    const auto inputs=std::make_shared<document::PlacementReferenceGeometryIndex>(w.primitive_reference_geometry_);
    auto scene=body->get().mesh;
    scene.original_references=w.primitive_reference_geometry_;
    w.viewer_->set_mesh(std::move(scene));
    auto highlight=[&w,dialog]{w.viewer_->set_constraint_reference_highlights({},highlighted_reference_edge_keys(*dialog));};
    dialog->set_reference_highlights_changed_callback(highlight);
    dialog->set_reference_request_callback([&w](std::size_t row){w.start_primitive_reference_selection(row);});
    dialog->changed=[&w,dialog,inputs,highlight,updating=false]()mutable{
        if(updating)return;
        const QScopedValueRollback guard(updating,true);
        auto p=dialog->value();kernel::Vec3 rotation{};bool oriented=false;
        const auto geometry=inputs->select(p.references);
        const bool valid=document::resolve_placement(p,geometry,&rotation,&oriented);
        const auto constraint=document::point_constraint_state(p.references,geometry,{p.x,p.y,p.z});
        w.primitive_translation_dof_=constraint.remaining_dof;
        dialog->set_translation_constraint_state(constraint,{p.x,p.y,p.z});
        dialog->set_rotation_constraint_state(document::orientation_constraint_state(p.references,geometry,true,{p.x,p.y,p.z}));
        dialog->set_orientation_base_rotation(rotation,oriented);
        dialog->set_resolved_rotation({p.rotation_x,p.rotation_y,p.rotation_z},valid);
        w.viewer_->set_transient_edges(grid(frame(p),true));highlight();
    };
    dialog->apply=[&w,draft,inputs](document::Placement p){
        if(!document::resolve_placement(p,inputs->select(p.references)))return false;
        auto next=draft;next.plate=p;return commit(w,next);
    };
    w.bind_local_origin_selection(dialog);show(w,dialog,true);dialog->changed();
}
kernel::ViewerMesh PrintWorkspace::scene(Window& w){
    auto* draft=active(w);if(!draft)return {};
    const auto& session=w.workspace_.open_part(w.workspace_.active_document_id())->session;
    const auto* snapshot=source(session,draft->body_id);
    auto mesh=snapshot?snapshot->get().mesh:kernel::ViewerMesh{};
    if(!draft->plate)return mesh;
    const auto cfg=settings(session,*draft,selected(w));
    auto edges=grid(cfg?*cfg->plate:frame(*draft->plate),false);
    mesh.edges.insert(mesh.edges.end(),std::make_move_iterator(edges.begin()),std::make_move_iterator(edges.end()));
    auto& state=*w.print_workspace_;
    if(snapshot&&cfg&&draft->supports&&state.job_&&state.input_&&state.input_->shares_with(*snapshot)&&
            *cfg==state.job_->settings)
        mesh.edges.insert(mesh.edges.end(),state.support_edges_.begin(),state.support_edges_.end());
    return mesh;
}
void PrintWorkspace::compute(Window& w,bool play){
    if(!active(w)||w.properties_dialog_||!active(w)->plate||(play&&!selected(w)))return;
    const auto state=w.print_workspace_;
    const auto& session=w.workspace_.open_part(state->owner_)->session;
    const auto* snapshot=source(session,active(w)->body_id);
    const auto cfg=settings(session,*active(w),selected(w));
    if(!snapshot){w.state_->setText(tr("Regenerate a solid body first."));return;}
    if(!cfg){w.state_->setText(tr("Invalid 3D print setup."));return;}
    if(state->job_&&state->input_&&state->input_->shares_with(*snapshot)&&state->job_->settings==*cfg){
        if(play)playback(w);
        return;
    }
    if(state->running_)return;
    state->running_=true;state->stop_=std::stop_source{};
    w.rebuild_application_toolbar();w.state_->setText(tr("Slicing…"));
    QThreadPool::globalInstance()->start([window=QPointer<Window>(&w),weak=std::weak_ptr(state),
            token=state->stop_.get_token(),input=*snapshot,cfg=*cfg,play,sim=state->sim_id_]{
        std::shared_ptr<const printing::Job> job;
        auto issue=printing::Issue::Section;
        std::vector<kernel::ViewerEdge> edges;
        try{
            auto result=std::make_shared<printing::Job>(printing::slice_body(input.get(),cfg,token));
            // The preparation view uses lightweight support strokes, never solids.
            // Keep each contact layer and sample tall runs of repeated hatching.
            if(cfg.supports){
                const auto transform=printing::model_frame(*cfg.plate);
                auto prev=printing::print_start;
                const auto stride=std::max<std::size_t>(1,result->layer_count/80);
                const auto paths=result->timeline.segments();
                const auto count=std::ranges::count_if(paths,[stride](const auto& step){
                    return step.move.role==printing::Role::Interface||
                        (step.move.role==printing::Role::Support&&step.layer%stride==0);
                });
                const auto sample=std::max<std::size_t>(1,(count+19999)/20000);
                std::size_t index{};
                edges.reserve(std::min<std::size_t>(count,20000));
                for(const auto& step:paths){
                    const auto& m=step.move;
                    const bool contact=m.role==printing::Role::Interface;
                    if((contact||(m.role==printing::Role::Support&&step.layer%stride==0))&&index++%sample==0){
                        auto& edge=edges.emplace_back();edge.color=contact?"#FFD071":"#FF9D37";
                        edge.points={transform.model(prev),transform.model(m.end)};
                    }
                    prev=m.end;
                }
            }
            job=std::move(result);
        }catch(const printing::Failure& e){issue=e.issue;}
        catch(const std::exception&){issue=printing::Issue::Section;}
        if(token.stop_requested())return;
        QMetaObject::invokeMethod(qApp,[window,weak,input,cfg,play,sim,token,job,issue,edges=std::move(edges)]()mutable{
            const auto state=weak.lock();
            if(token.stop_requested()||!window||!state||state!=window->print_workspace_)return;
            state->running_=false;
            auto& w=*window;
            w.rebuild_application_toolbar();
            const auto* row=active(w);
            if(!row||w.properties_dialog_||sim!=state->sim_id_)return;
            const auto& session=w.workspace_.open_part(state->owner_)->session;
            const auto* body=source(session,row->body_id);
            if(!body||!input.shares_with(*body)||settings(session,*row,selected(w))!=cfg)return;
            if(!job){w.state_->setText(failure(issue));return;}
            state->job_=job;state->input_=input;state->support_edges_=std::move(edges);
            w.preserve_view_on_refresh_=true;w.refresh_scene();
            w.state_->setText(job->unresolved_support?tr("Unsupported regions. Change orientation or enable supports before export."):tr("Připraveno."));
            if(play)playback(w);
        },Qt::QueuedConnection);
    });
}
void PrintWorkspace::playback(Window& w){
    const auto state=w.print_workspace_;
    if(!active(w)||!selected(w)||!state->job_||w.properties_dialog_)return;
    const auto& session=w.workspace_.open_part(state->owner_)->session;
    auto current=[&w,state,revision=session.revision(),generation=session.data_generation()]{
        if(w.print_workspace_!=state||!active(w)||!selected(w))return false;
        const auto& session=w.workspace_.open_part(state->owner_)->session;
        return session.revision()==revision&&session.data_generation()==generation;
    };
    if(selected(w)->printer=="zc-print-01") {
        show(w,create_print_dialog(&w,*active(w),*selected(w),state->job_,current));
        return;
    }
    if(state->running_)return;
    const auto models=printer_models(w.application_settings_.resolved_paths.value("CamMachines"));
    const auto it=models.find(selected(w)->printer);
    if(it==models.end()){w.state_->setText(tr("Check the machine model, drives and tracking points."));return;}
    state->running_=true;state->stop_=std::stop_source{};
    w.rebuild_application_toolbar();w.state_->setText(tr("Loading machine…"));
    QThreadPool::globalInstance()->start([window=QPointer<Window>(&w),state,current,
            token=state->stop_.get_token(),model=it->second,sim=state->sim_id_]{
        std::shared_ptr<assembly::MachineMotion> motion;
        try {
            motion=assembly::MachineMotion::load(model.source,model.setup,token);
            if(!motion)return;
            for(double x:{-80.,80.})for(double y:{-56.,56.})for(double z:{0.,100.})
                if(!motion->move({x,y,z}))throw std::invalid_argument("Machine travel");
            if(!motion->move({0,0,0}))motion.reset();
        }catch(const std::exception&){motion.reset();}
        QMetaObject::invokeMethod(qApp,[window,state,current,token,motion,sim,name=model.name]{
            if(!window||token.stop_requested()||window->print_workspace_!=state)return;
            state->running_=false;
            auto& w=*window;
            w.rebuild_application_toolbar();
            if(sim!=state->sim_id_||w.properties_dialog_||!current())return;
            if(!motion){w.state_->setText(tr("Check the machine model, drives and tracking points."));return;}
            w.state_->setText(tr("Připraveno."));
            show(w,create_print_dialog(&w,*active(w),*selected(w),state->job_,current,motion,name));
        },Qt::QueuedConnection);
    });
}
} // namespace zima::app
