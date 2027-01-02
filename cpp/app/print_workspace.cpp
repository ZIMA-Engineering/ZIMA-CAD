#include "assembly_workspace_window.hpp"
#include "print_workspace.hpp"
#include "file_dialog.hpp"
#include <zima/document/history_reference_view.hpp>
#include <QPushButton>
#include <QHeaderView>
#include <QLabel>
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
using Preset=document::PrintPreset;
cam::Point volume(const Preset& p){return {p.width,p.depth,p.limit_z};}
struct PrinterModel {
    QString name;
    std::filesystem::path source;
    assembly::MachineSetup setup;
    cam::Point space=cam::printing::print_volume;
    QStringList filaments{"PLA"};
};

// Optional offline profiles are resolved locally. Never select one by
// display name or by a path supplied in a Part.
std::map<std::string,PrinterModel> printer_models(const QString& machines) {
    std::map<std::string,PrinterModel> result;
    auto& builtin=result["zc-print-01"];
    builtin.name=QStringLiteral("ZC Print 01");
    builtin.filaments={"PLA","PETG","ABS","ASA","CoPA","PC","TPU-95A"};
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
            if(obj.contains("volume")){
                const auto& v=obj.at("volume");
                if(!v.is_array()||v.size()!=3||!std::ranges::all_of(v,[](const auto& n){
                    return n.is_number()&&n>=1.&&n<=10000.;
                }))continue;
                model.space={v.at(0),v.at(1),v.at(2)};
            }
            if(obj.contains("filaments")){
                const auto& materials=obj.at("filaments");
                if(!materials.is_array()||materials.empty())continue;
                model.filaments.clear();
                for(const auto& item:materials){
                    const auto name=QString::fromStdString(item.get<std::string>()).trimmed();
                    if(name.isEmpty()||model.filaments.contains(name)){model.filaments.clear();break;}
                    model.filaments.append(name);
                }
                if(model.filaments.empty())continue;
            }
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
const Preset& preset(const Study& row,const Simulation* sim){
    return sim?static_cast<const Preset&>(*sim):row.defaults;
}
QString check_profile(const QString& machines,const Study& row,const Simulation* sim){
    const auto& config=preset(row,sim);
    const auto profiles=printer_models(machines);
    auto it=profiles.find(config.printer);
    if(it==profiles.end())return tr("Check the machine model, drives and tracking points.");
    const auto v=volume(config),available=it->second.space;
    if(v.x>available.x||v.y>available.y||v.z>available.z)return tr("The body exceeds the print volume.");
    if(!it->second.filaments.contains(QString::fromStdString(row.filament)))
        return tr("Assign a filament supported by this printer.");
    return {};
}
const kernel::BodySnapshot* source(const Session& session,const std::string& id){
    auto* body=session.document().body_history.find(id);
    if(body&&(body->suppressed||body->cursor!=body->entries.size()))return nullptr;
    return workspace::calculated_material_source(session,id);
}
printing::Inputs sources(const Session& session,const Study& study){
    const auto& graph=session.document().body_history;
    printing::Inputs inputs;
    std::set<std::string> used;
    const auto collect=[&](auto& self,const std::string& id)->bool{
        if(!used.insert(id).second)return false;
        const auto* op=graph.find_boolean(id);
        return !op||(self(self,op->target_id)&&self(self,op->tool_id));
    };
    for(const auto& item:study.bodies){
        const auto* body=source(session,item.id);
        if(!body||!collect(collect,item.id))return {};
        inputs.push_back(*body);
    }
    return inputs;
}
bool same_sources(const printing::Inputs& a,const printing::Inputs& b){
    return !a.empty()&&std::ranges::equal(a,b,[](const auto& x,const auto& y){return x.shares_with(y);});
}
kernel::ViewerReferenceGeometry plate_inputs(const Session& session,const Study& study){
    const auto& doc=session.document();
    kernel::ViewerReferenceGeometry result;
    for(const auto& item:study.bodies){
        const auto* snapshot=source(session,item.id);
        if(!snapshot)return doc.origin_viewer_mesh().original_references;
        auto geometry=workspace::material_source_placement_geometry(doc,*snapshot,item.id);
        if(study.bodies.size()==1)return geometry;
        document::history_reference_detail::append(result,geometry);
    }
    return result;
}
kernel::ViewerMesh body_mesh(const printing::Inputs& inputs,const std::vector<cam::Point>& offsets){
    if(inputs.size()==1&&offsets.empty())return inputs.front()->mesh;
    kernel::ViewerMesh result;
    for(std::size_t i=0;i<inputs.size();++i){
        const auto& m=inputs[i]->mesh;
        const auto shift=offsets.empty()?cam::Point{}:offsets.at(i);
        const auto move=[shift](kernel::Vec3& v){v.x+=shift.x;v.y+=shift.y;v.z+=shift.z;};
        const auto offset=static_cast<std::uint32_t>(result.vertices.size());
        for(auto v:m.vertices){move(v);result.vertices.push_back(v);}
        for(auto index:m.triangles)result.triangles.push_back(offset+index);
        auto& refs=result.triangle_references;
        refs.insert(refs.end(),m.triangle_references.begin(),m.triangle_references.end());
        for(auto edge:m.edges){
            for(auto& p:edge.points)move(p);
            result.edges.push_back(std::move(edge));
        }
        for(auto point:m.points){move(point.position);result.points.push_back(std::move(point));}
        for(auto axis:m.axes){move(axis.point);result.axes.push_back(std::move(axis));}
    }
    return result;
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
    const auto& pset=preset(study,sim);
    cfg.height=pset.height;cfg.fill_percent=pset.fill_percent;cfg.feed_percent=pset.feed_percent;
    cfg.volume=volume(pset);cfg.minimum_gap=study.minimum_gap;
    if(study.separate)for(const auto& item:study.bodies)cfg.centres.push_back({item.x,item.y,0});
    return cfg;
}
std::vector<kernel::ViewerEdge> grid(const printing::Plate& plate,cam::Point size,bool edit){
    const auto transform=printing::model_frame(plate,size);
    std::vector<kernel::ViewerEdge> edges;
    const auto line=[&](kernel::Vec3 a,kernel::Vec3 b,const char* color){
        auto& e=edges.emplace_back();e.points={transform.model(a),transform.model(b)};
        e.color=color;e.overlay=edit;
    };
    for(int i=1;i*10.<size.x;++i)line({i*10.,0.,0.},{i*10.,size.y,0.},"#49788B");
    for(int i=1;i*10.<size.y;++i)line({0.,i*10.,0.},{size.x,i*10.,0.},"#49788B");
    const auto edge=edit?"#00D1FF":"#43CBE7";
    for(double x:{0.,size.x})line({x,0.,0.},{x,size.y,0.},edge);
    for(double y:{0.,size.y})line({0.,y,0.},{size.x,y,0.},edge);
    line({},{14,0,0},"#FF7059");line({},{0,14,0},"#72DF70");
    line({},{0,0,14},edge);line({0,0,14},{-2,0,10},edge);line({0,0,14},{2,0,10},edge);
    return edges;
}
QString failure(printing::Issue issue){
    switch(issue){
    case printing::Issue::Clearance:return tr("Bodies touch or the printing gap is too small.");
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
    void body_table(QTableWidget* table){
        setProperty("expandBottomTable",true);
        content_layout()->addWidget(table,1);
        set_initial_size({590,470});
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
    if((!active(w)||active(w)->id!=id)&&(!active_brake(w)||active_brake(w)->id!=brake)){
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
        const bool calculated=brake_ready(w);
        command("brakeCalculateAction","simulations",tr("Create simulation"),!calculated,[](Window& w){
            if(const auto* study=active_brake(w))w.show_press_brake(study->id,false,true);
        });
        command("brakePlaybackAction","media-play",tr("Player"),calculated,[](Window& w){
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
    command("printSettingsAction","settings",tr("Printer settings"),free,[](Window& w){
        if(auto* sim=selected(w))simulation(w,sim->id);
        else simulation(w,{},false,true);
    });
    command("printBodiesAction","result-body",tr("Bodies"),free,[](Window& w){if(auto* active_row=active(w))edit(w,active_row->id);});
    command("printPlateAction","plane",tr("Build plate"),free,[](Window& w){plate(w);});
    command("printFilamentAction","infill",tr("Assign filaments"),free,[](Window& w){options(w,false);});
    command("printSupportsAction","infill",tr("Supports"),free&&row->plate,[](Window& w){options(w,true);});
    const bool calculated=free&&sim&&PrintWorkspace::ready(w);
    command("createPrintSimulationAction","simulations",sim?tr("Calculate"):tr("Create simulation"),
        free&&row->plate&&!calculated,[](Window& w){compute(w,!selected(w));});
    command("printPlaybackAction","media-play",tr("Player"),calculated,[](Window& w){playback(w);});
    command("printExportAction","export",tr("Export"),calculated&&sim->printer=="zc-print-01"&&
        row->filament=="PLA"&&!w.print_workspace_->job_->unresolved_support,[](Window& w){export_code(w);});
    auto* export_action=w.findChild<QAction*>("printExportAction");
    if(calculated&&sim->printer!="zc-print-01")
        export_action->setToolTip(tr("Motion preview only. G-code export is unavailable for this machine."));
    else if(calculated&&row->filament!="PLA")export_action->setToolTip(tr("Only PLA is supported for G-code export."));
    else if(calculated&&w.print_workspace_->job_->unresolved_support)
        export_action->setToolTip(tr("Unsupported regions. Change orientation or enable supports before export."));
    else export_action->setToolTip(tr("Export G-code…"));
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
        if(result==QDialog::Accepted&&dialog->property("previewSupports").toBool())compute(w);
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
    auto* mode=form->choice("printMode",tr("Umístění"));
    mode->addItems({tr("Print in place"),tr("Separate objects")});mode->setCurrentIndex(draft.separate?1:0);
    auto* gap=new QDoubleSpinBox(form);gap->setObjectName("printGap");gap->setDecimals(4);
    gap->setRange(0,10000);gap->setSingleStep(.05);gap->setSuffix(" mm");gap->setValue(draft.minimum_gap);
    form->fields->addRow(tr("Minimum gap"),gap);
    auto* all=new QCheckBox(tr("Select all"),form);all->setObjectName("printAll");
    auto* arrange=new QPushButton(tr("Arrange"),form);arrange->setObjectName("printArrange");
    form->fields->addRow(all,arrange);
    auto* table=new QTableWidget(0,3,form);table->setObjectName("printBodies");
    table->setHorizontalHeaderLabels({tr("Bodies"),"X (mm)","Y (mm)"});
    table->horizontalHeader()->setSectionResizeMode(0,QHeaderView::Stretch);
    for(int col:{1,2})table->setColumnWidth(col,132);
    form->body_table(table);
    const auto& graph=doc.body_history;
    auto keys=graph.order();
    for(const auto& item:draft.bodies)
        if(std::ranges::find(keys,item.id)==keys.end())keys.push_back(item.id);
    for(const auto& key:keys){
        const auto saved=std::ranges::find(draft.bodies,key,&document::PrintBody::id);
        const bool present=source(part->session,key)!=nullptr;
        if(!present&&saved==draft.bodies.end())continue;
        const int row=table->rowCount();table->insertRow(row);
        const auto* item=graph.find(key);const auto* op=graph.find_boolean(key);
        auto* label=new QTableWidgetItem(QString::fromStdString(item?item->name:op?op->name:key));
        label->setData(Qt::UserRole,QString::fromStdString(key));
        label->setFlags(Qt::ItemIsUserCheckable|Qt::ItemIsEnabled|Qt::ItemIsSelectable);
        label->setCheckState(saved!=draft.bodies.end()||(id.empty()&&row==0)?Qt::Checked:Qt::Unchecked);
        if(!present){label->setIcon(resource_icon("warning"));label->setToolTip(tr("Regenerate a solid body first."));}
        table->setItem(row,0,label);
        for(int col:{1,2}){
            auto* pos=new QDoubleSpinBox(table);pos->setRange(-10000,10000);pos->setDecimals(5);
            if(saved!=draft.bodies.end())pos->setValue(col==1?saved->x:saved->y);
            table->setCellWidget(row,col,pos);
        }
    }
    const auto update=[=]{
        int count=0;
        for(int i=0;i<table->rowCount();++i)count+=table->item(i,0)->checkState()==Qt::Checked;
        const bool separate=count>1&&mode->currentIndex()==1;
        mode->setEnabled(count>1);gap->setEnabled(count>1);arrange->setEnabled(separate);
        all->setChecked(count&&count==table->rowCount());
        for(int col:{1,2}){
            table->setColumnHidden(col,!separate);
            for(int i=0;i<table->rowCount();++i)
                table->cellWidget(i,col)->setEnabled(table->item(i,0)->checkState()==Qt::Checked);
        }
    };
    QObject::connect(all,&QCheckBox::clicked,form,[=](bool enabled){
        const QSignalBlocker block(table);
        for(int i=0;i<table->rowCount();++i)table->item(i,0)->setCheckState(enabled?Qt::Checked:Qt::Unchecked);
        update();
    });
    QObject::connect(table,&QTableWidget::itemChanged,form,update);
    QObject::connect(mode,&QComboBox::currentIndexChanged,form,update);update();
    const auto collect=[=]{
        auto next=draft;next.name=name->text().trimmed().toStdString();next.bodies.clear();
        next.separate=arrange->isEnabled();
        for(int i=0;i<table->rowCount();++i){
            auto* label=table->item(i,0);
            if(label->checkState()!=Qt::Checked)continue;
            document::PrintBody body{label->data(Qt::UserRole).toString().toStdString()};
            if(next.separate){
                body.x=static_cast<QDoubleSpinBox*>(table->cellWidget(i,1))->value();
                body.y=static_cast<QDoubleSpinBox*>(table->cellWidget(i,2))->value();
            }
            next.bodies.push_back(body);
        }
        next.minimum_gap=next.bodies.size()>1?gap->value():0.;
        return next;
    };
    QObject::connect(arrange,&QPushButton::clicked,form,[&w,form,table,collect]{
        try{
            const auto draft=collect();
            const auto& session=w.workspace_.open_part(w.workspace_.active_document_id())->session;
            const auto bodies=sources(session,draft);
            const auto cfg=settings(session,draft,nullptr);
            if(draft.plate&&!cfg){form->show_submission_error(tr("Invalid 3D print setup."));return;}
            const auto plate=cfg?*cfg->plate:printing::suggested_plate(bodies);
            const auto layout=printing::arrange(bodies,plate,draft.minimum_gap,volume(draft.defaults));
            std::size_t n=0;
            for(int i=0;i<table->rowCount();++i){
                if(table->item(i,0)->checkState()!=Qt::Checked)continue;
                const auto p=layout.at(n++);
                static_cast<QDoubleSpinBox*>(table->cellWidget(i,1))->setValue(p.x);
                static_cast<QDoubleSpinBox*>(table->cellWidget(i,2))->setValue(p.y);
            }
            form->show_submission_error({});
        }catch(const printing::Failure& f){form->show_submission_error(failure(f.issue));}
        catch(const std::exception&){form->show_submission_error(tr("Regenerate a solid body first."));}
    });
    // Seed a new separate layout once. Never replace existing manual positions.
    QObject::connect(mode,&QComboBox::currentIndexChanged,form,[collect,arrange]{
        const auto row=collect();
        if(row.separate&&std::ranges::all_of(row.bodies,[](const auto& b){return b.x==0&&b.y==0;}))arrange->click();
    });
    if(!table->rowCount())form->show_submission_error(tr("Regenerate a solid body first."));
    form->setProperty("printStudy",QString::fromStdString(draft.id));
    form->apply=[&w,collect]{
        auto next=collect();
        const auto& session=w.workspace_.open_part(w.workspace_.active_document_id())->session;
        if(next.name.empty()||sources(session,next).empty())return false;
        return commit(w,next);
    };
    show(w,form);
}
void PrintWorkspace::simulation(Window& w,const std::string& id,bool remove,bool defaults){
    if(w.properties_dialog_)return;
    const auto key=id;
    if(!key.empty()&&(!selected(w)||selected(w)->id!=key))activate(w,key,"print-simulation");
    if(!active(w)||(!defaults&&!active(w)->plate)||(!key.empty()&&(!selected(w)||selected(w)->id!=key)))return;
    auto draft=*active(w);auto& sims=draft.simulations;
    auto it=std::ranges::find(sims,key,&Simulation::id);
    if(remove){
        if(it==sims.end())return;
        sims.erase(it);
        if(commit(w,draft))select(w,draft.id);
        return;
    }
    if(!defaults&&it==sims.end()){compute(w,true);return;}
    const Preset& initial=defaults?draft.defaults:static_cast<const Preset&>(*it);
    auto* form=new Form(&w,"printSimulationDialog",tr("Printer settings"));
    auto* name=defaults?nullptr:form->name(it->name);
    auto* machine=form->choice("printPrinter",tr("Machine"));
    const auto profiles=printer_models(w.application_settings_.resolved_paths.value("CamMachines"));
    for(const auto& [id,model]:profiles){
        const auto v=model.space;
        machine->insertItem(id=="zc-print-01"?0:machine->count(),model.name+QStringLiteral(" · %1 × %2 × %3 mm").arg(v.x).arg(v.y).arg(v.z),QString::fromStdString(id));
    }
    const auto printer_key=QString::fromStdString(initial.printer);
    if(machine->findData(printer_key)<0)machine->addItem(printer_key,printer_key);
    machine->setCurrentIndex(machine->findData(printer_key));
    auto* height=new QDoubleSpinBox(form);height->setObjectName("printHeight");height->setRange(.1,.3);
    height->setSingleStep(.05);height->setSuffix(" mm");height->setValue(initial.height);
    form->fields->addRow(tr("Layer height"),height);
    auto* fill=form->percent("printFill",tr("Infill"),initial.fill_percent,1);
    auto* feed=form->percent("printFeed",tr("Print speed"),initial.feed_percent,10);
    form->setProperty("printStudy",QString::fromStdString(draft.id));
    auto* materials=new QLabel(form);materials->setWordWrap(true);materials->setTextFormat(Qt::PlainText);
    form->fields->addRow(tr("Filament"),materials);
    const auto update=[profiles,machine,materials,material=QString::fromStdString(draft.filament)]{
        const auto it=profiles.find(machine->currentData().toString().toStdString());
        if(it==profiles.end()){materials->setText(tr("Check the machine model, drives and tracking points."));return;}
        const auto& list=it->second.filaments;
        auto text=list.join(", ");
        if(!list.contains(material))text+="\n"+tr("Assign a filament supported by this printer.");
        materials->setText(text);
    };
    QObject::connect(machine,&QComboBox::currentIndexChanged,form,update);update();
    if(!defaults)form->setProperty("printSimulation",QString::fromStdString(it->id));
    form->apply=[&w,draft,n=it-sims.begin(),name,machine,height,fill,feed,profiles]()mutable{
        Preset& sim=name?static_cast<Preset&>(draft.simulations.at(n)):draft.defaults;
        if(name){
            auto& target=draft.simulations.at(n);target.name=name->text().trimmed().toStdString();
            if(target.name.empty())return false;
        }
        sim.printer=machine->currentData().toString().toStdString();
        auto it=profiles.find(sim.printer);if(it==profiles.end())return false;
        const auto v=it->second.space;
        sim.width=v.x;sim.depth=v.y;sim.limit_z=v.z;
        sim.height=height->value();sim.fill_percent=fill->value();sim.feed_percent=feed->value();
        return commit(w,draft);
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
        const auto profiles=printer_models(w.application_settings_.resolved_paths.value("CamMachines"));
        auto it=profiles.find(preset(draft,selected(w)).printer);
        if(it!=profiles.end())filament->addItems(it->second.filaments);
        filament->setCurrentIndex(filament->findText(QString::fromStdString(draft.filament)));
        if(filament->currentIndex()<0)form->show_submission_error(it==profiles.end()?
            tr("Check the machine model, drives and tracking points."):tr("Assign a filament supported by this printer."));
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
    const auto bodies=sources(session,draft);
    if(bodies.empty()){w.state_->setText(tr("Regenerate a solid body first."));return;}
    document::Placement seed;
    if(draft.plate)seed=*draft.plate;
    else{
        try{
            const auto o=printing::suggested_plate(bodies).origin;
            seed.x=o.x;seed.y=o.y;seed.z=o.z;
        }catch(const printing::Failure& f){w.state_->setText(failure(f.issue));return;}
    }
    auto* dialog=new PlateDialog(&w,draft.id,seed);
    w.primitive_reference_dialog_=dialog;w.primitive_parameter_owner_id_=draft.id;
    w.set_primitive_reference_geometry(plate_inputs(session,draft));
    const auto inputs=std::make_shared<document::PlacementReferenceGeometryIndex>(w.primitive_reference_geometry_);
    auto scene=body_mesh(bodies,{});
    scene.original_references=w.primitive_reference_geometry_;
    w.viewer_->set_mesh(std::move(scene));
    auto highlight=[&w,dialog]{w.viewer_->set_constraint_reference_highlights({},highlighted_reference_edge_keys(*dialog));};
    dialog->set_reference_highlights_changed_callback(highlight);
    dialog->set_reference_request_callback([&w](std::size_t row){w.start_primitive_reference_selection(row);});
    dialog->changed=[&w,dialog,inputs,highlight,size=volume(preset(draft,selected(w))),updating=false]()mutable{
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
        w.viewer_->set_transient_edges(grid(frame(p),size,true));highlight();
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
    const auto inputs=sources(session,*draft);
    if(!draft->plate)return body_mesh(inputs,{});
    const auto cfg=settings(session,*draft,selected(w));
    auto& state=*w.print_workspace_;
    if(!inputs.empty()&&cfg&&!cfg->centres.empty()&&
        (!same_sources(inputs,state.layout_sources_)||state.layout_settings_!=cfg)){
        try{
            state.offsets_=printing::body_offsets(inputs,*cfg);
            state.layout_sources_=inputs;state.layout_settings_=cfg;
        }catch(...){state.layout_settings_.reset();state.offsets_.clear();}
    }
    auto mesh=cfg&&!cfg->centres.empty()?body_mesh(inputs,state.offsets_):body_mesh(inputs,{});
    auto edges=grid(cfg?*cfg->plate:frame(*draft->plate),volume(preset(*draft,selected(w))),false);
    mesh.edges.insert(mesh.edges.end(),std::make_move_iterator(edges.begin()),std::make_move_iterator(edges.end()));
    if(cfg&&draft->supports&&state.job_&&same_sources(inputs,state.input_)&&*cfg==state.job_->settings)
        mesh.edges.insert(mesh.edges.end(),state.support_edges_.begin(),state.support_edges_.end());
    return mesh;
}
bool PrintWorkspace::ready(Window& w){
    const auto* row=active(w);if(!row)return false;
    const auto& state=*w.print_workspace_;
    const auto* sim=selected(w);
    if(!state.job_||state.job_printer_!=preset(*row,sim).printer||row->filament!=state.job_material_)return false;
    const auto& session=w.workspace_.open_part(state.owner_)->session;
    return same_sources(state.input_,sources(session,*row))&&settings(session,*row,sim)==state.job_->settings;
}
void PrintWorkspace::export_code(Window& w){
    auto allowed=[&w]{
        return !w.properties_dialog_&&ready(w)&&selected(w)&&selected(w)->printer=="zc-print-01"&&
            active(w)->filament=="PLA"&&!w.print_workspace_->job_->unresolved_support;
    };
    if(!allowed())return;
    const auto job=w.print_workspace_->job_;
    const auto path=save_file(&w,tr("Export G-code…"),QStringLiteral("ZC-Print-01.gcode"),
        QStringLiteral("G-code (*.gcode)"),QStringLiteral("gcode"));
    if(path.isEmpty()||!allowed()||job!=w.print_workspace_->job_)return;
    w.state_->setText(save_print_code(path,*job)?path:tr("Export selhal"));
}
void PrintWorkspace::compute(Window& w,bool create){
    if(!active(w)||w.properties_dialog_||!active(w)->plate)return;
    const auto state=w.print_workspace_;
    if(state->running_)return;
    const auto& session=w.workspace_.open_part(state->owner_)->session;
    const auto* sim=create?nullptr:selected(w);
    const auto profile_error=check_profile(w.application_settings_.resolved_paths.value("CamMachines"),*active(w),sim);
    if(!profile_error.isEmpty()){w.state_->setText(profile_error);return;}
    const auto input=sources(session,*active(w));
    const auto cfg=settings(session,*active(w),sim);
    if(input.empty()){w.state_->setText(tr("Regenerate a solid body first."));return;}
    if(!cfg){w.state_->setText(tr("Invalid 3D print setup."));return;}
    // Publish a named simulation only after a successful, still-current calculation.
    const auto publish=[create](Window& w){
        if(!create)return;
        auto draft=*active(w);auto& sims=draft.simulations;
        Simulation s;static_cast<Preset&>(s)=draft.defaults;
        s.id=kernel::make_stable_id();s.name=next_name(tr("Simulation"),sims);
        sims.push_back(s);
        if(commit(w,draft))select(w,draft.id,s.id);
    };
    if((!create||!selected(w))&&ready(w)){publish(w);return;}
    state->running_=true;state->stop_=std::stop_source{};
    w.rebuild_application_toolbar();w.state_->setText(tr("Slicing…"));
    QThreadPool::globalInstance()->start([window=QPointer<Window>(&w),weak=std::weak_ptr(state),
            token=state->stop_.get_token(),input,cfg=*cfg,publish,create,sim=state->sim_id_,
            generation=session.data_generation(),revision=session.revision()]{
        std::shared_ptr<const printing::Job> job;
        auto issue=printing::Issue::Section;
        std::vector<kernel::ViewerEdge> edges;
        try{
            auto result=std::make_shared<printing::Job>(printing::slice_bodies(input,cfg,token));
            // The preparation view uses lightweight support strokes, never solids.
            // Keep each contact layer and sample tall runs of repeated hatching.
            if(cfg.supports){
                const auto transform=printing::model_frame(*cfg.plate,cfg.volume);
                auto prev=printing::start_position(cfg.volume);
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
        QMetaObject::invokeMethod(qApp,[window,weak,input,cfg,publish,create,revision,generation,sim,token,job,issue,edges=std::move(edges)]()mutable{
            const auto state=weak.lock();
            if(token.stop_requested()||!window||!state||state!=window->print_workspace_)return;
            state->running_=false;
            auto& w=*window;
            w.rebuild_application_toolbar();
            const auto* row=active(w);
            if(!row||w.properties_dialog_||sim!=state->sim_id_)return;
            const auto& session=w.workspace_.open_part(state->owner_)->session;
            const auto* selected_sim=create?nullptr:selected(w);
            if(session.revision()!=revision||generation!=session.data_generation()||
               !same_sources(input,sources(session,*row))||settings(session,*row,selected_sim)!=cfg)return;
            if(!job){w.state_->setText(failure(issue));return;}
            state->job_=job;state->input_=input;state->support_edges_=std::move(edges);
            state->job_printer_=preset(*row,selected_sim).printer;state->job_material_=row->filament;
            if(create)publish(w);
            else{w.preserve_view_on_refresh_=true;w.refresh_scene();w.rebuild_application_toolbar();}
            w.state_->setText(job->unresolved_support?tr("Unsupported regions. Change orientation or enable supports before export."):tr("Připraveno."));
        },Qt::QueuedConnection);
    });
}
void PrintWorkspace::playback(Window& w){
    const auto state=w.print_workspace_;
    if(!selected(w)||!ready(w)||w.properties_dialog_)return;
    const auto profile_error=check_profile(w.application_settings_.resolved_paths.value("CamMachines"),*active(w),selected(w));
    if(!profile_error.isEmpty()){w.state_->setText(profile_error);return;}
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
            token=state->stop_.get_token(),model=it->second,sim=state->sim_id_,v=state->job_->settings.volume]{
        std::shared_ptr<assembly::MachineMotion> motion;
        try {
            motion=assembly::MachineMotion::load(model.source,model.setup,token);
            if(!motion)return;
            for(double x:{-v.x*.5,v.x*.5})for(double y:{-v.y*.5,v.y*.5})for(double z:{0.,v.z})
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
