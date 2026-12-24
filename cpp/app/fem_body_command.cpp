#include <zima/ui/decimal_spin_box.hpp>
#include "assembly_workspace_window.hpp"
#include "fem_body_dialog.hpp"
#include "airfoil_dialog.hpp"
#include "airfoil_mesh.hpp"
#include "fem_deformation_player.hpp"
#include "fem_source_identity.hpp"
#include "fem_video_export.hpp"
#include "file_dialog.hpp"
#include "tool_button_style.hpp"
#include "workspace/workspace_internal.hpp"
#include <zima/workspace/fem_operations.hpp>
#include <zima/workspace/assembly_fem_operations.hpp>
#include <zima/workspace/assembly_fem_sources.hpp>
#include <zima/workspace/engineering_metadata_operations.hpp>
#include <zima/document/physical_properties.hpp>
#include <zima/document/weldment_source.hpp>
#include <zima/viewer/mesh_view.hpp>
#include <zima/ui/unit_spin_box.hpp>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QTreeWidget>
#include <QTimer>
#include <QVariantAnimation>
#include <QPushButton>
#include <QAction>
#include <QSlider>
#include <QSignalBlocker>
#include <QFileInfo>
#include <QToolButton>
#include <QScopeGuard>
#include <cmath>
#include <numbers>
#include <limits>
#include <ranges>
#ifdef ZIMA_ENABLE_FEM_MESHER
#include "fem_linear_statics.hpp"
#include "fem_task_progress.hpp"
#include "fem_volume_mesh.hpp"
#include "fem_thermal.hpp"
#include "fem_probe.hpp"
#include "fem_assembly_calculation.hpp"
#endif

namespace zima::app {
namespace {
#ifdef ZIMA_ENABLE_FEM_MESHER
// Resolve the active occurrence frame once per presentation update. FEM
// values and probe indices remain local to the immutable source mesh.
struct FemPresentationFrame {
    kernel::Vec3 origin{},x{1,0,0},y{0,1,0},z{0,0,1};
    explicit FemPresentationFrame(const workspace::Workspace& workspace) {
        const auto& encoded=workspace.active_occurrence_path();
        if(encoded.empty())return;
        const auto path=assembly::InstancePath::decode(encoded);
        const auto& top=workspace.displayed_document_id();
        origin=workspace.occurrence_point_to_scene(top,path,{});
        x=workspace.occurrence_direction_to_scene(top,path,{1,0,0});
        y=workspace.occurrence_direction_to_scene(top,path,{0,1,0});
        z=workspace.occurrence_direction_to_scene(top,path,{0,0,1});
    }
    kernel::Vec3 direction(kernel::Vec3 p)const {
        return {x.x*p.x+y.x*p.y+z.x*p.z,x.y*p.x+y.y*p.y+z.y*p.z,x.z*p.x+y.z*p.y+z.z*p.z};
    }
    kernel::Vec3 point(kernel::Vec3 p)const {return kernel::dimension_add(origin,direction(p));}
};
FemElasticMaterial elastic_material(const document::MaterialData& data) {
    return fem_elastic_material(data);
}
auto calculation_conditions(const document::FemDefinition& definition) {
    return definition.conditions|std::views::filter([analysis=definition.analysis,expansion=document::fem_thermal_expansion(definition)](const auto& condition){
        return document::fem_condition_applies_to_analysis(condition.kind,analysis,expansion);
    });
}
bool same_mesh_definition(const document::FemDefinition& current,const document::FemDefinition& generated) {
    const auto same_region=[](const auto& a,const auto& b) {
        return a.id==b.id&&a.region==b.region&&a.references==b.references&&a.projected_sketch==b.projected_sketch&&
            a.cylindrical_region==b.cylindrical_region&&
            a.calculation_error==b.calculation_error&&
            a.placement.reference_valid==b.placement.reference_valid&&
            (!a.projected_sketch||
                std::tie(a.placement.x,a.placement.y,a.placement.z,a.placement.rotation_x,a.placement.rotation_y,a.placement.rotation_z)==
                std::tie(b.placement.x,b.placement.y,b.placement.z,b.placement.rotation_x,b.placement.rotation_y,b.placement.rotation_z))&&
            (!a.references.empty()||a.region!=document::FemRegionKind::Point||
                std::tie(a.placement.x,a.placement.y,a.placement.z)==
                std::tie(b.placement.x,b.placement.y,b.placement.z));
    };
    return current.mesh==generated.mesh&&current.source_id==generated.source_id&&
        std::ranges::equal(calculation_conditions(current),calculation_conditions(generated),same_region);
}
bool same_calculation_definition(const document::FemDefinition& a,const document::FemDefinition& b) {
    return a.source_id==b.source_id&&a.analysis==b.analysis&&a.mesh==b.mesh&&a.thermal==b.thermal&&
        std::ranges::equal(calculation_conditions(a),calculation_conditions(b));
}
#endif
class FemMeshSettingsDialog final : public ui::PropertiesSubWindow {
public:
    FemMeshSettingsDialog(document::FemMeshControls initial,
            std::function<void(document::FemMeshControls)> commit,QWidget* parent)
        : PropertiesSubWindow(tr("Mesh settings"),parent),initial_(initial),commit_(std::move(commit)) {
        setObjectName("femMeshSettingsDialog");
        setAttribute(Qt::WA_DeleteOnClose);
        auto* form=new QFormLayout;
        const auto length=[this,form](const QString& label,const char* name,double value) {
            auto* field=new ui::UnitDoubleSpinBox(ui::InputQuantity::Length,this);
            field->setObjectName(name);
            field->setRange(0,std::numeric_limits<double>::max());
            field->setValue(value);
            form->addRow(label,field);
            return field;
        };
        minimum_=length(tr("Minimum element size"),"femMeshMinimum",initial_.minimum_size_mm);
        maximum_=length(tr("Maximum element size"),"femMeshMaximum",initial_.maximum_size_mm);
        layers_=new ui::DecimalDoubleSpinBox(this);
        layers_->setObjectName("femMeshLayers");
        layers_->setDecimals(0);
        layers_->setRange(1,std::numeric_limits<unsigned>::max());
        layers_->setValue(initial_.elements_through_thickness);
        form->addRow(tr("Elements through thickness"),layers_);
        order_=new QComboBox(this);
        order_->setObjectName("femMeshOrder");
        order_->addItem(tr("Linear"),static_cast<int>(document::FemElementOrder::Linear));
        order_->addItem(tr("Quadratic"),static_cast<int>(document::FemElementOrder::Quadratic));
        order_->setCurrentIndex(order_->findData(static_cast<int>(initial_.order)));
        form->addRow(tr("Element order"),order_);
        content_layout()->addLayout(form);
        status_=new QLabel(this);
        status_->setWordWrap(true);
        content_layout()->addWidget(status_);
        set_initial_size({470,245});
    }
protected:
    bool submit() override {
        auto value=initial_;
        value.minimum_size_mm=minimum_->value();
        value.maximum_size_mm=maximum_->value();
        value.elements_through_thickness=static_cast<unsigned>(layers_->value());
        value.order=static_cast<document::FemElementOrder>(order_->currentData().toInt());
        try {
            commit_(value);
            return true;
        }catch(const std::exception& error) {
            status_->setText(tr(error.what()));
            return false;
        }
    }
private:
    document::FemMeshControls initial_;
    std::function<void(document::FemMeshControls)> commit_;
    QDoubleSpinBox *minimum_{},*maximum_{},*layers_{};
    QComboBox* order_{};
    QLabel* status_{};
};
}

bool AssemblyWorkspaceWindow::active_fem_body()const {
    const auto* part=workspace_.open_part(workspace_.active_document_id());
    const auto* body=part?part->session.document().body_history.find(part->session.document().body_history.active_body_id()):nullptr;
    return part?body&&body->fem.has_value():active_application_==ApplicationMode::Fem&&active_assembly_fem_study();
}

bool AssemblyWorkspaceWindow::fem_thermal_analysis()const {
    return document::fem_thermal_analysis(fem_analysis_kind());
}

document::FemAnalysisKind AssemblyWorkspaceWindow::fem_analysis_kind()const {
    const auto* part=workspace_.open_part(workspace_.active_document_id());
    const auto* body=part?part->session.document().body_history.find(part->session.document().body_history.active_body_id()):nullptr;
    return body&&body->fem?body->fem->analysis:document::FemAnalysisKind::LinearElasticStatic;
}

bool AssemblyWorkspaceWindow::fem_expansion_analysis()const {
    const auto* part=workspace_.open_part(workspace_.active_document_id());
    const auto* body=part?part->session.document().body_history.find(part->session.document().body_history.active_body_id()):nullptr;
    return body&&body->fem&&document::fem_thermal_expansion(*body->fem);
}

#ifdef ZIMA_ENABLE_FEM_MESHER
struct AssemblyWorkspaceWindow::GeneratedFemMesh {
    std::string document_id,body_id;
    kernel::BodySnapshot source;
    document::FemDefinition definition;
    FemVolumeMesh mesh;
    std::optional<assembly::FemStudy> assembly_study;
    std::optional<workspace::AssemblyFemSources> assembly_sources;
    std::vector<std::size_t> element_bodies;
    struct Solution {
        document::FemDefinition definition;
        FemElasticMaterial material;
        std::vector<FemElasticMaterial> body_materials;
        kernel::ViewerMesh deformation;
        double maximum_mm{};
        std::vector<double> displacement_field,stress_field;
        double maximum_MPa{};
        std::vector<kernel::Vec3> displacement;
        std::vector<double> nodal_magnitude,element_stress;
        std::optional<FemThermalResult> thermal;
        FemThermalMaterial thermal_material;
        std::optional<FemExpansionMaterial> expansion_material;
        std::vector<double> temperature_field;
        struct Measurement {document::FemCondition condition;std::vector<assembly::FemSourceSelection> targets;std::optional<FemProbeLocation> location;};
        std::map<std::string,Measurement> measurements;
        // A solution owns its mesh and the exact contacts used to solve it.
        std::optional<std::vector<viewer::MeshView::ResultMarker>> spot_markers;
    };
    std::optional<Solution> solution;
    std::optional<AirfoilMeshLoad> airfoil;
    std::vector<document::MaterialData> stock_materials;
    std::vector<std::shared_ptr<const document::WeldmentSource>> stock_inputs;
    std::optional<document::MaterialData> local_stock_material;
};
#endif

const kernel::ViewerMesh* AssemblyWorkspaceWindow::active_fem_deformation() const {
#ifdef ZIMA_ENABLE_FEM_MESHER
    if(!active_generated_fem_mesh()||!generated_fem_mesh_->solution)return nullptr;
    const auto& calculated=*generated_fem_mesh_->solution;
    const auto& id=workspace_.active_document_id();
    std::optional<document::FemDefinition> converted;
    const auto* current=current_fem_definition(converted);if(!current)return nullptr;const auto& definition=*current;
    if(generated_fem_mesh_->assembly_sources) {
        if(!same_calculation_definition(calculated.definition,definition))return nullptr;
        const auto& bodies=generated_fem_mesh_->assembly_sources->bodies;
        if(bodies.size()!=calculated.body_materials.size())return nullptr;
        std::map<std::pair<std::string,std::string>,FemElasticMaterial> materials;
        for(std::size_t i=0;i<bodies.size();++i) {
            const auto key=std::pair{bodies[i].source.source_document_id,bodies[i].source.body_id};
            auto found=materials.find(key);
            if(found==materials.end())found=materials.emplace(key,fem_elastic_material(workspace::assembly_fem_current_material(workspace_,bodies[i]))).first;
            if(calculated.body_materials[i]!=found->second)return nullptr;
        }
        return &calculated.deformation;
    }
    if(!generated_fem_mesh_->stock_materials.empty())
        return same_calculation_definition(calculated.definition,definition)?&calculated.deformation:nullptr;
    const auto material=document::body_material(workspace_.open_part(id)->session.document(),definition.source_id);
    if(same_calculation_definition(calculated.definition,definition)&&
            (calculated.thermal?calculated.thermal_material==fem_thermal_material(material):calculated.material==elastic_material(material))&&
            (!calculated.expansion_material||(calculated.material==elastic_material(material)&&
                *calculated.expansion_material==fem_expansion_material(material))))
        return &calculated.deformation;
#endif
    return nullptr;
}

void AssemblyWorkspaceWindow::solve_fem_statics() {
#ifdef ZIMA_ENABLE_FEM_MESHER
    if(properties_dialog_||!active_fem_body())return;
    bool progress_started=false;
    try {
        const auto& id=workspace_.active_document_id();
        std::optional<document::FemDefinition> converted;
        const auto* current=current_fem_definition(converted);if(!current)return;const auto definition=*current;
        document::require_resolved_fem_conditions(definition);
        if(!active_generated_fem_mesh())throw std::runtime_error("Generate the FEM mesh before solving.");
        const auto mesh=generated_fem_mesh_;
        if(mesh->assembly_sources)mesh->assembly_sources=workspace::read_assembly_fem_sources(workspace_,id,*active_assembly_fem_study());
        const auto metadata=mesh->assembly_sources?document::MaterialData{}:
            document::body_material(workspace_.open_part(id)->session.document(),definition.source_id);
        const auto material=elastic_material(metadata);
        const auto thermal_material=fem_thermal_material(metadata);
        const auto expansion_material=fem_expansion_material(metadata);
        std::vector<FemElasticMaterial> body_materials,element_materials;
        if(mesh->assembly_sources) {
            for(const auto& body:mesh->assembly_sources->bodies)body_materials.push_back(fem_elastic_material(body.material));
            element_materials=fem_assembly_element_materials(*mesh->assembly_sources,mesh->element_bodies);
        } else if(!mesh->stock_materials.empty()) {
            for(const auto& region:mesh->stock_materials)body_materials.push_back(fem_elastic_material(region));
            for(auto index:mesh->element_bodies)element_materials.push_back(body_materials.at(index));
        }
        if(!active_fem_deformation()){
            begin_status_operation(tr("FEM: assembling the system…"));
            progress_started=true;
            FemTaskProgress progress([this](const FemProgress& value) {
                update_status_operation(FemTaskProgress::message(value),FemTaskProgress::percent(value),value.total?100:0);
            });
            auto solution=ui::run_background_task([mesh,definition,material,thermal_material,expansion_material,body_materials=std::move(body_materials),element_materials=std::move(element_materials),report=progress.callback()]{
                GeneratedFemMesh::Solution calculated;calculated.definition=definition;calculated.material=material;calculated.body_materials=body_materials;
                if(document::fem_thermal_analysis(definition.analysis)) {
                    calculated.thermal=solve_fem_steady_thermal(mesh->mesh,definition,thermal_material,report);
                    calculated.thermal_material=thermal_material;calculated.deformation=mesh->mesh.surface;
                    calculated.deformation.edges.clear();calculated.displacement.resize(mesh->mesh.surface.vertices.size());
                    report_fem_progress(report,FemProgressPhase::PreparingDisplay);
                    const auto& triangles=mesh->mesh.surface.triangles;
                    for(std::size_t i=0;i<triangles.size();i+=3) {
                        double temperature{};for(unsigned j=0;j<3;++j)temperature+=calculated.thermal->temperature_C.at(triangles[i+j])/3;
                        calculated.temperature_field.push_back(temperature);
                    }
                    if(!document::fem_thermal_expansion(definition))return calculated;
                    calculated.expansion_material=expansion_material;
                }
                const FemThermalStrain strain{expansion_material,calculated.thermal?
                    std::span<const double>(calculated.thermal->temperature_C):std::span<const double>{}};
                const auto result=element_materials.empty()?solve_fem_linear_statics(mesh->mesh,definition,material,report,calculated.expansion_material?&strain:nullptr,
                    mesh->airfoil&&definition.analysis==document::FemAnalysisKind::LinearElasticStatic?
                        std::span<const kernel::Vec3>(mesh->airfoil->forces_N):std::span<const kernel::Vec3>{}):
                    solve_fem_linear_statics_materials(mesh->mesh,definition,std::span<const FemElasticMaterial>(element_materials),report);
                report_fem_progress(report,FemProgressPhase::PreparingDisplay);
                calculated.deformation=fem_deformed_mesh(mesh->mesh,result);calculated.maximum_mm=result.maximum_displacement_mm;
                const auto& triangles=mesh->mesh.surface.triangles;
                for(std::size_t t=0;t<triangles.size()/3;++t) {
                    double displacement=0;
                    for(unsigned c=0;c<3;++c) {
                        const auto u=result.displacement.at(triangles[t*3+c]);
                        displacement+=std::hypot(u.x,u.y,u.z)/3;
                    }
                    calculated.displacement_field.push_back(displacement);
                    calculated.stress_field.push_back(result.element_von_mises_MPa.at(mesh->mesh.surface_elements.at(t)));
                }
                calculated.maximum_MPa=result.maximum_von_mises_MPa;
                calculated.displacement=result.displacement;
                calculated.element_stress=result.element_von_mises_MPa;
                for(const auto u:result.displacement)calculated.nodal_magnitude.push_back(std::hypot(u.x,u.y,u.z));
                return calculated;
            });
            progress.flush();
            mesh->solution=std::move(solution);
            fem_probe_selection_.reset();
            if(fem_animation_)fem_animation_->stop();
            fem_animation_fraction_=1;
            fem_result_quantity_=mesh->solution->thermal?FemResultQuantity::Temperature:FemResultQuantity::Displacement;
        }
        if(!active_fem_deformation()) {
            if(progress_started)finish_status_operation(tr("FEM inputs changed. Repeat the operation."),false);
            return;
        }
        show_fem_deformation_=true;
        preserve_view_on_refresh_=true;
        refresh_scene();
        rebuild_application_toolbar();
        update_fem_result_presentation();
        if(progress_started)finish_status_operation(state_->text());
    }catch(const std::exception& error){
        if(progress_started)finish_status_operation(tr(error.what()),false);
        else state_->setText(tr(error.what()));
    }
#endif
}

void AssemblyWorkspaceWindow::update_fem_result_presentation() {
#ifdef ZIMA_ENABLE_FEM_MESHER
    if(!show_fem_deformation_||properties_dialog_||!active_sketch_id_.empty()||!active_fem_deformation()) {
        viewer_->set_triangle_scalar_field({});viewer_->set_result_displacements({});
        set_fem_animation(false);return;
    }
    const auto& result=*generated_fem_mesh_->solution;
    const bool stress=fem_result_quantity_==FemResultQuantity::VonMises;
    const bool temperature=fem_result_quantity_==FemResultQuantity::Temperature&&result.thermal;
    if(temperature)viewer_->set_triangle_scalar_field(result.temperature_field,tr("Temperature [°C]"),result.thermal->minimum_C,result.thermal->maximum_C);
    else viewer_->set_triangle_scalar_field(stress?result.stress_field:result.displacement_field,
        stress?tr("Von Mises stress [MPa]"):tr("Displacement [mm]"),0,stress?result.maximum_MPa:result.maximum_mm);
    if(workspace_.active_occurrence_path().empty())viewer_->set_result_displacements(result.displacement);
    else {
        const FemPresentationFrame frame(workspace_);
        auto displacements=result.displacement;
        for(auto& displacement:displacements)displacement=frame.direction(displacement);
        viewer_->set_result_displacements(std::move(displacements));
    }
    std::vector<viewer::MeshView::ResultPatch> patches;
    std::optional<std::size_t> strongest_contact;
    if(stress&&generated_fem_mesh_->assembly_sources) {
        const auto& mesh=generated_fem_mesh_->mesh;
        const auto& domain=generated_fem_mesh_->element_bodies;
        const auto parent_count=generated_fem_mesh_->assembly_sources->bodies.size();
        for(const auto& face:mesh.weld_faces) {
            const auto [a,b]=face.cells;
            // Direct contacts have no filler. Compare both adjacent elements.
            // A deposited weld has its own constitutive law and stresses.
            const bool direct=domain[a]<parent_count&&domain[b]<parent_count;
            const auto side=direct?(result.element_stress[a]>result.element_stress[b]?a:b):
                (domain[a]>=parent_count?a:b);
            if(direct&&(!strongest_contact||result.element_stress[side]>result.element_stress[*strongest_contact]))
                strongest_contact=side;
            patches.push_back({face.nodes,result.element_stress.at(side)});
        }
        if(!patches.empty()) {
            for(std::size_t i=0;i<mesh.surface_elements.size();++i) {
                const auto cell=mesh.surface_elements[i];
                if(domain[cell]<parent_count)continue;
                const auto* nodes=mesh.surface.triangles.data()+3*i;
                patches.push_back({{nodes[0],nodes[1],nodes[2]},result.element_stress.at(cell)});
            }
            std::ranges::sort(patches,{},&viewer::MeshView::ResultPatch::value);
        }
    }
    viewer_->set_result_patches(std::move(patches));
    viewer_->set_result_probe(fem_probe_enabled_?std::function<void(const viewer::MeshView::ResultHit&)>{[this](const auto& hit) {
        fem_probe_selection_=std::pair{hit.triangle,hit.node};update_fem_result_markers();
    }}:std::function<void(const viewer::MeshView::ResultHit&)>{});
    update_fem_deformation();update_fem_result_markers();
    if(temperature)state_->setText(tr("Temperature: %1 to %2 °C · input %3 W · output %4 W")
        .arg(result.thermal->minimum_C,0,'g',6).arg(result.thermal->maximum_C,0,'g',6)
        .arg(result.thermal->input_W,0,'g',6).arg(result.thermal->output_W,0,'g',6));
    else state_->setText(stress?tr("Maximum von Mises stress (element average): %1 MPa").arg(result.maximum_MPa,0,'g',6):
        tr("Maximum displacement: %1 mm").arg(result.maximum_mm,0,'g',6));
    if(strongest_contact) {
        const auto domain=generated_fem_mesh_->element_bodies.at(*strongest_contact);
        const auto& ref=generated_fem_mesh_->assembly_sources->bodies.at(domain).source;
        const auto path=assembly::InstancePath::decode(ref.instance_path);
        if(const auto* opened=workspace_.open_assembly(workspace_.active_document_id());opened&&!path.occurrence_ids.empty())
            if(const auto* part=opened->session.document().find_occurrence(path.occurrence_ids.front()))
                state_->setText(state_->text()+tr(" · Direct contacts, higher side maximum: %1 MPa (%2)")
                    .arg(locale().toString(result.element_stress.at(*strongest_contact),'g',5),QString::fromStdString(part->name)));
    }
#endif
}

bool AssemblyWorkspaceWindow::fem_animation_running()const {
    return fem_animation_&&fem_animation_->state()==QAbstractAnimation::Running;
}
void AssemblyWorkspaceWindow::set_fem_animation(bool run) {
    if(!run) {
        if(fem_animation_running())fem_animation_->pause();
        return;
    }
    if(!active_fem_deformation()||properties_dialog_||(fem_thermal_analysis()&&!fem_expansion_analysis()))return;
    if(!show_fem_deformation_) {show_fem_deformation_=true;preserve_view_on_refresh_=true;refresh_scene();}
    if(!fem_animation_) {
        fem_animation_=new QVariantAnimation(this);
        fem_animation_->setStartValue(0.);fem_animation_->setKeyValueAt(.5,1.);fem_animation_->setEndValue(0.);
        fem_animation_->setLoopCount(-1);
        connect(fem_animation_,&QVariantAnimation::valueChanged,this,[this](const QVariant& value) {
            if(viewer_->triangle_scalar_field().empty()||!viewer_->isVisible()) {set_fem_animation(false);return;}
            fem_animation_fraction_=.5-.5*std::cos(value.toDouble()*std::numbers::pi);
            update_fem_deformation();
        });
    }
    fem_animation_->setDuration(static_cast<int>(3000/fem_animation_speed_));
    if(fem_animation_->state()==QAbstractAnimation::Paused)fem_animation_->resume();
    else {fem_animation_fraction_=0;update_fem_deformation();fem_animation_->start();}
}
void AssemblyWorkspaceWindow::update_fem_deformation() {
    if(fem_thermal_analysis()&&!fem_expansion_analysis()) {
        viewer_->set_result_deformation(1,false);viewer_->set_result_caption(tr("Steady-state temperature"));return;
    }
    viewer_->set_result_deformation(fem_magnification_*fem_animation_fraction_,fem_show_original_);
    viewer_->set_result_caption((fem_analysis_kind()==document::FemAnalysisKind::ThermalMechanical?tr("Combined deformation ×%1 · static result"):
        fem_expansion_analysis()?tr("Thermal deformation ×%1 · static result"):
        tr("Deformation ×%1 · static result")).arg(fem_magnification_*fem_animation_fraction_,0,'g',4));
}
void AssemblyWorkspaceWindow::update_fem_result_markers() {
#ifdef ZIMA_ENABLE_FEM_MESHER
    if(!active_fem_deformation())return;
    auto& solved=*generated_fem_mesh_->solution;const auto& mesh=generated_fem_mesh_->mesh;
    const bool stress=fem_result_quantity_==FemResultQuantity::VonMises;
    const bool temperature=fem_result_quantity_==FemResultQuantity::Temperature&&solved.thermal;
    std::vector<viewer::MeshView::ResultMarker> markers;
    const auto marker=[&](std::size_t index,const QString& prefix) {
        viewer::MeshView::ResultMarker result;
        if(stress) {
            for(unsigned i=0;i<4;++i) {
                const auto node=mesh.tetrahedra.at(index)[i];
                result.position=kernel::dimension_add(result.position,kernel::dimension_scale(solved.deformation.vertices[node],.25));
                result.displacement=kernel::dimension_add(result.displacement,kernel::dimension_scale(solved.displacement[node],.25));
            }
        }else {result.position=solved.deformation.vertices.at(index);result.displacement=solved.displacement.at(index);}
        result.label=prefix+" "+locale().toString(temperature?solved.thermal->temperature_C.at(index):
            stress?solved.element_stress.at(index):solved.nodal_magnitude.at(index),'g',6)+(temperature?" °C":stress?" MPa":" mm");
        markers.push_back(std::move(result));
    };
    if(fem_show_extrema_) {
        const auto& values=temperature?solved.thermal->temperature_C:stress?solved.element_stress:solved.nodal_magnitude;
        if(!values.empty()) {
            const auto [low,high]=std::minmax_element(values.begin(),values.end());
            marker(low-values.begin(),tr("Minimum:"));marker(high-values.begin(),tr("Maximum:"));
        }
    }
    if(fem_probe_enabled_&&fem_probe_selection_) {
        const auto [triangle,node]=*fem_probe_selection_;
        if(triangle<mesh.surface_elements.size()&&node<solved.displacement.size()) {
            marker(stress?mesh.surface_elements[triangle]:node,stress?tr("Element average:"):tr("Mesh node:"));
            state_->setText(markers.back().label);
        }
    }
    std::optional<document::FemDefinition> converted;
    const auto* definition=current_fem_definition(converted);if(!definition)return;
    if(generated_fem_mesh_->assembly_sources&&!solved.displacement.empty()) {
        if(!solved.spot_markers) {
            auto& spots=solved.spot_markers.emplace();
            unsigned number=0;
            for(const auto& weld:generated_fem_mesh_->assembly_sources->welds) {
                if(!weld.spots)continue;
                for(const auto& spot:*weld.spots) {
                    ++number;
                    const auto hit=locate_fem_point_in_bodies(mesh,spot.centre,generated_fem_mesh_->element_bodies,weld.supports);
                    if(!hit)continue;
                    const auto u=fem_probe_displacement(mesh,*hit,solved.displacement);
                    spots.push_back({kernel::dimension_add(spot.centre,u),u,QStringLiteral("○ %1").arg(number)});
                }
            }
        }
        markers.insert(markers.end(),solved.spot_markers->begin(),solved.spot_markers->end());
    }
    const auto& conditions=definition->conditions;
    const auto location=[&](const document::FemCondition& point) -> std::optional<FemProbeLocation> {
        std::vector<assembly::FemSourceSelection> targets;
        if(const auto* study=active_assembly_fem_study())for(const auto& item:study->conditions)if(item.definition.id==point.id){targets=item.targets;break;}
        auto found=solved.measurements.find(point.id);
        if(found==solved.measurements.end()||found->second.condition!=point||found->second.targets!=targets) {
            std::optional<FemProbeLocation> hit;
            if(point.placement.reference_valid) {
                const kernel::Vec3 position{point.placement.x,point.placement.y,point.placement.z};
                if(generated_fem_mesh_->assembly_sources) {
                    std::vector<std::size_t> bodies;const auto& source_bodies=generated_fem_mesh_->assembly_sources->bodies;
                    for(std::size_t i=0;i<source_bodies.size();++i)if(std::ranges::find(targets,source_bodies[i].source)!=targets.end())bodies.push_back(i);
                    hit=locate_fem_point_in_bodies(mesh,position,generated_fem_mesh_->element_bodies,bodies);
                }else hit=locate_fem_point(mesh,position);
            }
            found=solved.measurements.insert_or_assign(point.id,GeneratedFemMesh::Solution::Measurement{point,std::move(targets),hit}).first;
        }
        return found->second.location;
    };
    for(const auto& condition:conditions)
        if(condition.kind==document::FemConditionKind::MeasurementPoint&&condition.visible) {
            const kernel::Vec3 point{condition.placement.x,condition.placement.y,condition.placement.z};
            const auto hit=location(condition);
            viewer::MeshView::ResultMarker measurement;measurement.position=point;
            measurement.label=QString::fromStdString(condition.name)+": ";
            if(!condition.placement.reference_valid)measurement.label+=tr("The condition placement is unresolved.");
            else if(!hit)measurement.label+=tr("Measurement point is outside the FEM volume.");
            else {
                if(solved.thermal)measurement.label+=locale().toString(fem_probe_scalar(mesh,*hit,solved.thermal->temperature_C),'g',6)+" °C";
                if(!solved.thermal||solved.expansion_material) {
                    if(solved.thermal)measurement.label+=" · ";
                    const auto u=fem_probe_displacement(mesh,*hit,solved.displacement);
                    measurement.displacement=u;measurement.position=kernel::dimension_add(point,u);
                    measurement.label+=tr("ΔX %1 · ΔY %2 · ΔZ %3 · total %4 mm")
                        .arg(locale().toString(u.x,'g',6),locale().toString(u.y,'g',6),locale().toString(u.z,'g',6),locale().toString(std::hypot(u.x,u.y,u.z),'g',6));
                }
            }
            markers.push_back(std::move(measurement));
        }
        else if(condition.distance&&condition.visible) {
            const auto& distance=*condition.distance;viewer::MeshView::ResultMarker measurement;
            measurement.position=kernel::dimension_add(distance.positions[0],kernel::dimension_scale(
                kernel::dimension_sub(distance.positions[1],distance.positions[0]),.5));
            measurement.label=QString::fromStdString(condition.name)+": ";
            std::array<kernel::Vec3,2> u{};bool available=distance.reference_valid;
            if(!available)measurement.label+=tr("A measurement point reference is unavailable.");
            else {
                for(unsigned i=0;i<2;++i) {
                    const auto point=std::ranges::find(conditions,distance.point_ids[i],&document::FemCondition::id);
                    const auto hit=point==conditions.end()?std::nullopt:location(*point);
                    if(!hit){available=false;break;}
                    u[i]=fem_probe_displacement(mesh,*hit,solved.displacement);
                }
                if(!available)measurement.label+=tr("Measurement point is outside the FEM volume.");
                else if(solved.thermal&&!solved.expansion_material)measurement.label+=tr("Mechanical displacement is unavailable.");
                else {
                    const auto result=fem_distance_result(distance.positions[0],distance.positions[1],u[0],u[1]);
                    measurement.displacement=kernel::dimension_scale(kernel::dimension_add(u[0],u[1]),.5);
                    measurement.position=kernel::dimension_add(measurement.position,measurement.displacement);
                    measurement.label+=tr("Original %1 · deformed %2 · Δ %3 mm").arg(locale().toString(result.original_mm,'g',9),
                        locale().toString(result.deformed_mm,'g',9),locale().toString(result.change_mm,'g',9));
                }
            }
            markers.push_back(std::move(measurement));
        }
    if(!workspace_.active_occurrence_path().empty()) {
        const FemPresentationFrame frame(workspace_);
        for(auto& marker:markers) {
            marker.position=frame.point(marker.position);
            marker.displacement=frame.direction(marker.displacement);
        }
    }
    viewer_->set_result_markers(std::move(markers));
#endif
}
void AssemblyWorkspaceWindow::show_fem_deformation_settings() {
#ifdef ZIMA_ENABLE_FEM_MESHER
    if(properties_dialog_||!active_fem_deformation()||(fem_thermal_analysis()&&!fem_expansion_analysis()))return;
    const bool was_running=fem_animation_running();
    const auto initial_scale=fem_magnification_,initial_speed=fem_animation_speed_,initial_fraction=fem_animation_fraction_;
    const auto initial_camera=viewer_->camera_state();
    const bool initial_display=show_fem_deformation_;
    set_fem_animation(false);
    if(!show_fem_deformation_){show_fem_deformation_=true;preserve_view_on_refresh_=true;refresh_scene();}
    const auto& solved=*generated_fem_mesh_->solution;
    kernel::Vec3 low=solved.deformation.vertices.front(),high=low;
    for(const auto p:generated_fem_mesh_->mesh.surface.vertices) {
        low={std::min(low.x,p.x),std::min(low.y,p.y),std::min(low.z,p.z)};
        high={std::max(high.x,p.x),std::max(high.y,p.y),std::max(high.z,p.z)};
    }
    const double span=std::hypot(high.x-low.x,high.y-low.y,high.z-low.z);
    const double suggested=solved.maximum_mm>0?std::clamp(.1*span/solved.maximum_mm,1.,1000000.):1.;
    const double phase=fem_animation_&&fem_animation_->state()!=QAbstractAnimation::Stopped?
        double(fem_animation_->currentLoopTime())/fem_animation_->duration():
        std::acos(1-2*std::clamp(initial_fraction,0.,1.))/(2*std::numbers::pi);
    const auto preview=[this](double scale,double fraction) {
        fem_magnification_=scale;fem_animation_fraction_=fraction;update_fem_deformation();
    };
    const auto commit=[this,initial_scale,initial_speed](double scale,double speed) {
        if(initial_scale==scale&&initial_speed==speed)return;
        const bool scale_changed=initial_scale!=scale;
        fem_magnification_=scale;fem_animation_speed_=speed;fem_animation_fraction_=1;
        if(fem_animation_)fem_animation_->stop();
        update_fem_deformation();
        if(scale_changed) {
            const auto& result=*generated_fem_mesh_->solution;
            std::vector<kernel::Vec3> bounds=generated_fem_mesh_->mesh.surface.vertices;
            for(std::size_t i=0;i<result.displacement.size();++i)
                bounds.push_back(kernel::dimension_add(result.deformation.vertices[i],kernel::dimension_scale(result.displacement[i],scale-1)));
            if(!workspace_.active_occurrence_path().empty()) {
                const FemPresentationFrame frame(workspace_);
                for(auto& point:bounds)point=frame.point(point);
            }
            viewer_->fit_points(bounds);
        }
    };
    const auto export_video=[this](double duration) {
        const auto* part=workspace_.open_part(workspace_.active_document_id());
        const auto* assembly=workspace_.open_assembly(workspace_.active_document_id());
        auto suggested=part?part->path:assembly->path;
        if(suggested.empty())suggested=working_directory_/std::filesystem::u8path(part?part->session.document().name:assembly->session.document().name);
        return export_deformation_video(this,properties_dialog_,suggested,application_settings_.translations,
            duration,fem_animation_fraction_,[this]{update_fem_deformation();},[this]{return viewer_->grabFramebuffer();});
    };
    auto* dialog=new FemDeformationSettingsDialog(fem_magnification_,fem_animation_speed_,suggested,phase,preview,commit,export_video,this);
    properties_dialog_=dialog;
    connect(dialog,&QDialog::finished,this,[this,was_running,initial_scale,initial_speed,initial_fraction,initial_camera,initial_display](int result) {
        properties_dialog_=nullptr;
        if(result==QDialog::Rejected) {
            fem_magnification_=initial_scale;fem_animation_speed_=initial_speed;fem_animation_fraction_=initial_fraction;
            if(show_fem_deformation_!=initial_display) {
                show_fem_deformation_=initial_display;preserve_view_on_refresh_=true;refresh_scene();
            }else update_fem_deformation();
            if(viewer_->camera_state()!=initial_camera)viewer_->set_camera_state(initial_camera);
            if(was_running)set_fem_animation(true);
        }
        rebuild_application_toolbar();
    });
    rebuild_application_toolbar();dialog->show();dialog->set_anchor(viewer_);
#endif
}

void AssemblyWorkspaceWindow::select_fem_result(FemResultQuantity quantity) {
    if(!active_fem_deformation()||properties_dialog_)return;
    if(quantity==FemResultQuantity::Temperature?!fem_thermal_analysis():(fem_thermal_analysis()&&!fem_expansion_analysis()))return;
    fem_result_quantity_=quantity;
    if(!show_fem_deformation_) {show_fem_deformation_=true;preserve_view_on_refresh_=true;refresh_scene();}
    else update_fem_result_presentation();
    rebuild_application_toolbar();
}

bool AssemblyWorkspaceWindow::part_fem_mesh_current(const std::string& id) const {
#ifdef ZIMA_ENABLE_FEM_MESHER
    if(!generated_fem_mesh_||generated_fem_mesh_->document_id!=workspace_.active_document_id()||
       generated_fem_mesh_->body_id!=id||generated_fem_mesh_->assembly_sources)return false;
    const auto* part=workspace_.open_part(workspace_.active_document_id());
    const auto* body=part?part->session.document().body_history.find(id):nullptr;
    if(!body||body->suppressed||!body->fem||!same_mesh_definition(*body->fem,generated_fem_mesh_->definition))return false;
    try {
        if(!generated_fem_mesh_->stock_inputs.empty()) {
            const auto& doc=part->session.document();
            std::size_t next=0;
            for(const auto& feature:doc.history)if(feature.imported_step.weldment) {
                if(next>=generated_fem_mesh_->stock_inputs.size()||
                   feature.imported_step.weldment!=generated_fem_mesh_->stock_inputs[next++])return false;
            }
            if(next!=generated_fem_mesh_->stock_inputs.size()||
               (generated_fem_mesh_->local_stock_material&&
                *generated_fem_mesh_->local_stock_material!=document::body_material(doc,body->fem->source_id)))return false;
        }
        const auto current=workspace::read_fem_source(part->session,id);
        if(same_fem_source_geometry(generated_fem_mesh_->source,current)) {
            // Future hot-path checks are pointer comparisons again. This only
            // adopts equivalent derived metadata, never a new geometric input.
            generated_fem_mesh_->source=current;
            return true;
        }
    }catch(const std::invalid_argument&) {}
#endif
    return false;
}

QString AssemblyWorkspaceWindow::fem_airfoil_label() const {
#ifdef ZIMA_ENABLE_FEM_MESHER
    if(generated_fem_mesh_&&generated_fem_mesh_->airfoil) {
        const auto& load=*generated_fem_mesh_->airfoil;
        return QStringLiteral("CFD (%1 m/s, %2°)").arg(locale().toString(load.speed)).arg(locale().toString(load.angle));
    }
#endif
    return {};
}

void AssemblyWorkspaceWindow::clear_fem_airfoil() {
#ifdef ZIMA_ENABLE_FEM_MESHER
    if(properties_dialog_||!part_fem_mesh_current(active_fem_id())||!generated_fem_mesh_->airfoil)return;
    generated_fem_mesh_->airfoil.reset();
    generated_fem_mesh_->solution.reset();
    fem_probe_selection_.reset();
    show_fem_deformation_=false;
    preserve_view_on_refresh_=true;
    refresh_scene();
    rebuild_application_toolbar();
#endif
}

void AssemblyWorkspaceWindow::open_airfoil_study(bool from_fem) {
    if(properties_dialog_||tree_edit_dialog_||section_dialog_||!active_sketch_id_.empty())return;
    std::shared_ptr<AirfoilMeshTarget> target;
#ifdef ZIMA_ENABLE_FEM_MESHER
    const auto mesh=generated_fem_mesh_;
    if(mesh&&workspace_.active_occurrence_path().empty()&&(!from_fem||mesh->body_id==active_fem_id())&&
       part_fem_mesh_current(mesh->body_id)) {
        const auto* part=workspace_.open_part(mesh->document_id);
        const auto* body=part->session.document().body_history.find(mesh->body_id);
        if(body->fem->analysis==document::FemAnalysisKind::LinearElasticStatic) {
            target=std::make_shared<AirfoilMeshTarget>();
            target->mesh=std::shared_ptr<const FemVolumeMesh>(mesh,&mesh->mesh);
            target->source_id=body->fem->source_id;
            target->name=body->name;
            target->from_fem=from_fem;
            if(mesh->airfoil)target->previous=*mesh->airfoil;
            target->current=[this,mesh,identity=part->runtime_identity,revision=part->session.revision()] {
                const auto* live=workspace_.open_part(mesh->document_id);
                return live&&live->runtime_identity==identity&&live->session.revision()==revision&&
                    workspace_.active_occurrence_path().empty()&&generated_fem_mesh_==mesh&&part_fem_mesh_current(mesh->body_id);
            };
        }
    }
#endif
    if(from_fem&&!target)return;
    const auto* item=tree_->currentItem();
    // Retain the equation example only for old studies that explicitly used it.
    const auto legacy=[&](const auto* state) {
        if(!state||editing_cfd_study_.empty())return false;
        const auto& studies=state->session.document().cfd_studies;
        const auto it=std::ranges::find(studies,editing_cfd_study_,&document::CfdStudy::id);
        return it!=studies.end()&&it->kind=="profile"&&it->source=="|";
    };
    const auto& id=workspace_.active_document_id();
    auto* dialog=create_airfoil_dialog(this,workspace_,item?item->data(0,Qt::UserRole).toString():QString{},
        application_settings_.translations,application_settings_.resolved_paths.value("SketchEquations"),target,
        legacy(workspace_.open_part(id))||legacy(workspace_.open_assembly(id)));
    if(!from_fem)bind_cfd_study(dialog);
    properties_dialog_=dialog;
    connect(dialog,&QDialog::finished,this,[this,dialog,target](int code) {
        if(properties_dialog_==dialog)properties_dialog_=nullptr;
#ifdef ZIMA_ENABLE_FEM_MESHER
        if(code!=QDialog::Accepted||!target||!target->pending||!target->current())return;
        const auto mesh=generated_fem_mesh_;
        if(!mesh->airfoil||mesh->airfoil->forces_N!=target->pending->forces_N) {
            mesh->solution.reset();
            fem_probe_selection_.reset();
            show_fem_deformation_=false;
        }
        mesh->airfoil=std::move(target->pending);
        if(active_fem_id()!=mesh->body_id) {
            // Use the same transient activation as the FEM workspace button.
            auto* part=workspace_.open_part(mesh->document_id);
            document_application_modes_[mesh->document_id]=ApplicationMode::Fem;
            part->session.activate_body(mesh->body_id);
            viewer_->clear_selection();
            refresh_tabs();
        }
        rebuild_application_toolbar();
        solve_fem_statics();
        if(!active_fem_deformation()) {
            const auto error=state_->text();
            preserve_view_on_refresh_=true;
            refresh_scene();
            rebuild_application_toolbar();
            state_->setText(error);
        }
#endif
    });
    dialog->show();
}

const kernel::ViewerMesh* AssemblyWorkspaceWindow::active_generated_fem_mesh() const {
#ifdef ZIMA_ENABLE_FEM_MESHER
    if(!generated_fem_mesh_||generated_fem_mesh_->document_id!=workspace_.active_document_id())return nullptr;
    const auto* part=workspace_.open_part(workspace_.active_document_id());
    if(part)return part_fem_mesh_current(active_fem_id())?&generated_fem_mesh_->mesh.surface:nullptr;
    std::optional<document::FemDefinition> converted;const auto* definition=current_fem_definition(converted);
    if(!definition||active_fem_id()!=generated_fem_mesh_->body_id||!same_mesh_definition(*definition,generated_fem_mesh_->definition))return nullptr;
    if(!part) {
        const auto* study=active_assembly_fem_study();
        if(!study||!generated_fem_mesh_->assembly_sources||!generated_fem_mesh_->assembly_study)return nullptr;
        const auto& old=*generated_fem_mesh_->assembly_study;
        if(study->sources!=old.sources||study->connections.size()!=old.connections.size())return nullptr;
        for(std::size_t i=0;i<study->connections.size();++i)if(study->connections[i].first!=old.connections[i].first||study->connections[i].second!=old.connections[i].second)return nullptr;
        for(const auto& condition:study->conditions)if(!document::fem_measurement(condition.definition.kind)) {
            const auto prior=std::ranges::find(old.conditions,condition.definition.id,[](const auto& item){return item.definition.id;});
            if(prior==old.conditions.end()||prior->targets!=condition.targets)return nullptr;
        }
        return workspace::assembly_fem_sources_current(workspace_,workspace_.active_document_id(),*study,*generated_fem_mesh_->assembly_sources)?&generated_fem_mesh_->mesh.surface:nullptr;
    }
#endif
    return nullptr;
}

void AssemblyWorkspaceWindow::generate_fem_mesh() {
#ifdef ZIMA_ENABLE_FEM_MESHER
    if(properties_dialog_||!active_fem_body())return;
    const auto document_id=workspace_.active_document_id();
    const auto* part=workspace_.open_part(document_id);
    const auto body_id=active_fem_id();
    bool progress_started=false;
    try {
        std::optional<document::FemDefinition> converted;const auto* current=current_fem_definition(converted);if(!current)return;
        const auto definition=*current;document::require_resolved_fem_conditions(definition);
        std::optional<workspace::AssemblyFemSources> sources;
        std::optional<assembly::FemStudy> study;
        if(!part){study=*active_assembly_fem_study();sources=workspace::read_assembly_fem_sources(workspace_,document_id,*study);}
        if(!active_generated_fem_mesh()) {
            const kernel::BodySnapshot source=part?workspace::read_fem_source(part->session,body_id):kernel::BodySnapshot(sources->aggregate);
            auto domains=sources?std::optional{fem_assembly_mesh_definition(*study,*sources)}:std::nullopt;
            StockFemInput stock;
            if(part&&document::has_inserted_stock(part->session.document())) {
                stock=stock_fem_input(part->session.document(),source.get(),definition);
                if(!stock.materials.empty())domains=std::move(stock.mesh);
            }
            begin_status_operation(tr("FEM: preparing geometry…"));
            progress_started=true;
            FemTaskProgress progress([this](const FemProgress& value) {
                update_status_operation(FemTaskProgress::message(value),FemTaskProgress::percent(value),value.total?100:0);
            });
            auto mesh=ui::run_background_task([source,definition,domains,report=progress.callback()]{
                if(domains)return generate_fem_assembly_volume_mesh(source.get(),definition,*domains,report);
                return FemAssemblyVolumeMesh{generate_fem_volume_mesh(source.get(),definition,report),{}};
            });
            progress.flush();
            generated_fem_mesh_=std::make_shared<GeneratedFemMesh>(GeneratedFemMesh{
                document_id,body_id,source,definition,std::move(mesh.mesh),study,std::move(sources),std::move(mesh.element_bodies)});
            if(!stock.materials.empty()) {
                if(domains->stock_regions.back().empty())generated_fem_mesh_->local_stock_material=stock.materials.back();
                generated_fem_mesh_->stock_materials=std::move(stock.materials);
                for(const auto& feature:part->session.document().history)if(feature.imported_step.weldment)
                    generated_fem_mesh_->stock_inputs.push_back(feature.imported_step.weldment);
            }
            if(!active_generated_fem_mesh()) {
                finish_status_operation(tr("FEM inputs changed. Repeat the operation."),false);
                return;
            }
        }
        show_generated_fem_mesh_=true;
        show_fem_deformation_=false;
        preserve_view_on_refresh_=true;
        refresh_scene();
        rebuild_application_toolbar();
        if(progress_started)finish_status_operation(tr("FEM mesh generated."));
    }catch(const std::exception& error){
        if(progress_started)finish_status_operation(tr(error.what()),false);
        else state_->setText(tr(error.what()));
    }
#endif
}

void AssemblyWorkspaceWindow::show_fem_mesh_settings() {
    if(properties_dialog_||!active_fem_body())return;
    if(const auto* study=active_assembly_fem_study()) {
        const auto edit=workspace::prepare_assembly_fem_edit(workspace_,workspace_.active_document_id(),study->id);
        auto* dialog=new FemMeshSettingsDialog(study->mesh,[this,edit](auto controls){auto value=*edit.initial;value.mesh=controls;static_cast<void>(workspace::commit_assembly_fem(workspace_,edit,std::move(value)));},this);
        properties_dialog_=dialog;properties_dialog_instance_path_=workspace_.active_occurrence_path();
        connect(dialog,&QDialog::finished,this,[this]{properties_dialog_=nullptr;properties_dialog_instance_path_.clear();refresh_tabs();rebuild_application_toolbar();});
        rebuild_application_toolbar();dialog->show();return;
    }
    const auto* part=workspace_.open_part(workspace_.active_document_id());
    const auto& document=part->session.document();
    auto initial=*document.body_history.find(document.body_history.active_body_id());
    const auto edit=workspace::prepare_fem_edit(document,initial.scope.id);
    const auto controls=initial.fem->mesh;
    auto* dialog=new FemMeshSettingsDialog(controls,[this,edit,initial=std::move(initial)](auto value) {
        auto pending=initial;
        pending.fem->mesh=value;
        static_cast<void>(workspace::commit_fem(workspace_,edit,std::move(pending)));
    },this);
    properties_dialog_=dialog;
    properties_dialog_instance_path_=workspace_.active_occurrence_path();
    connect(dialog,&QDialog::finished,this,[this] {
        properties_dialog_=nullptr;
        properties_dialog_instance_path_.clear();
        refresh_tabs();
        rebuild_application_toolbar();
    });
    rebuild_application_toolbar();
    dialog->show();
}

void AssemblyWorkspaceWindow::show_fem_body_properties(const std::string& id) {
    if(properties_dialog_){properties_dialog_->raise();return;}
    if(workspace_.open_assembly(workspace_.active_document_id())){show_assembly_fem_properties(id);return;}
    const auto document_id=workspace_.active_document_id();const auto* part=workspace_.open_part(document_id);
    if(!part)return;
    const auto& graph=part->session.document().body_history;
    if(id.empty()&&!graph.active_body_id().empty())return;
    std::shared_ptr<workspace::BodyGraphEdit> edit;
    std::vector<std::string> candidates;
    try {
        edit=std::make_shared<workspace::BodyGraphEdit>(workspace::prepare_fem_edit(part->session.document(),id));
        candidates=workspace::fem_source_candidates(part->session,*edit);
    }catch(const std::exception& error){state_->setText(tr(error.what()));return;}
    if(id.empty()&&candidates.empty()){state_->setText(tr("FEM requires a valid calculated solid. Regenerate the source first."));return;}
    struct Source {QString name;kernel::BodySnapshot geometry;};std::map<std::string,Source> sources;
    for(const auto& source:candidates) {
        const auto* body=graph.find(source);const auto* operation=graph.find_boolean(source);
        sources.emplace(source,Source{QString::fromStdString(body?body->name:operation->name),part->session.calculated_boundaries().back().body_outputs.at(source)});
    }
    document::BodyHistory initial;
    if(!id.empty())initial=*graph.find(id);
    else {
        initial.scope.id=edit->object_id;initial.fem=document::FemDefinition{};
        const auto prefix=tr("FEM Body").toStdString();
        for(unsigned number=1;;++number) {
            initial.name=prefix+" "+std::to_string(number);
            if(std::ranges::none_of(graph.bodies(),[&](const auto& body){return body.name==initial.name;}))break;
        }
        if(tree_->currentItem()) {
            const auto selected=tree_->currentItem()->data(0,Qt::UserRole).toString().toStdString();
            if(sources.contains(selected))initial.fem->source_id=selected;
        }
        if(initial.fem->source_id.empty()&&candidates.size()==1)initial.fem->source_id=candidates.front();
    }
    const auto boundary=id.empty()?graph.insertion_cursor():static_cast<std::size_t>(std::ranges::find(graph.order(),id)-graph.order().begin());
    std::vector<std::string> context;
    for(const auto& source:graph.available_before(boundary))if(sources.contains(source)) {
        const auto* body=graph.find(source);const auto* operation=graph.find_boolean(source);
        if(body?body->visible:operation->visible)context.push_back(source);
    }
    const auto prefix=workspace_.active_occurrence_path();
    auto* dialog=new FemBodyDialog(initial,[this,edit](auto value){static_cast<void>(workspace::commit_fem(workspace_,*edit,std::move(value)));},this);
    const auto* source_body=graph.find(initial.fem->source_id);const auto* source_boolean=graph.find_boolean(initial.fem->source_id);
    if(!initial.fem->source_id.empty())dialog->set_source(initial.fem->source_id,
        QString::fromStdString(source_body?source_body->name:source_boolean?source_boolean->name:initial.fem->source_id));
    properties_dialog_=dialog;properties_dialog_instance_path_=prefix;body_dialog_context_=context;body_dialog_step_id_=initial.scope.id;
    if(id.empty())dialog->setProperty("creationApplication",static_cast<int>(ApplicationMode::Fem));
    // Publish the command's input once. Entry and the independent eye only
    // consume this packet and the immutable source snapshots below.
    preserve_view_on_refresh_=true;
    if(prefix.empty())refresh_scene();
    else refresh_scene([&] {
        kernel::BodyResult input;
        for(const auto& source:context)workspace_detail::append_mesh(input.mesh,sources.at(source).geometry->mesh);
        return workspace_.build_scene_with_part_override(workspace_.displayed_document_id(),
            assembly::InstancePath::decode(prefix),std::move(input));
    });
    auto base=std::make_shared<kernel::ViewerMesh>(viewer_->mesh());
    auto offered=std::make_shared<kernel::ViewerMesh>(*base);
    const auto transform=[this,prefix](auto p){return prefix.empty()?p:workspace_.occurrence_point_to_scene(workspace_.displayed_document_id(),assembly::InstancePath::decode(prefix),p);};
    for(const auto& [source_id,source]:sources) {
        const auto& mesh=source.geometry->mesh;const auto offset=static_cast<std::uint32_t>(offered->original_references.vertices.size());
        for(auto p:mesh.vertices)offered->original_references.vertices.push_back(transform(p));
        for(auto index:mesh.triangles)offered->original_references.triangles.push_back(offset+index);
        offered->original_references.triangle_references.insert(offered->original_references.triangle_references.end(),mesh.triangles.size()/3,kernel::FaceReference{source_id,"container:display",prefix});
        for(auto edge:mesh.edges) {
            edge.reference={source_id,"container:display",prefix};edge.display_owner_id=source_id;
            for(auto& p:edge.points)p=transform(p);
            if(edge.exact_spline)for(auto& p:edge.exact_spline->poles)p=transform(p);
            if(edge.annotation)kernel::transform_annotation(*edge.annotation,transform);
            offered->original_references.edges.push_back(std::move(edge));
        }
    }
    auto offering=std::make_shared<std::optional<bool>>();
    dialog->changed=[this,dialog,sources,prefix,base,offered,offering,transform] {
        const auto accepts=[sources,prefix](const viewer::ViewerCandidate& c){return c.kind==viewer::CandidateKind::Container&&c.instance_path==prefix&&sources.contains(c.owner_id);};
        const bool active=dialog->active_input();
        if(!*offering||**offering!=active){viewer_->set_mesh(active?*offered:*base);*offering=active;}
        viewer_->set_original_container_selection(active);viewer_->set_selection_contract(active?std::vector{viewer::CandidateKind::Container}:std::vector<viewer::CandidateKind>{});
        viewer_->set_candidate_filter(active?std::function<bool(const viewer::ViewerCandidate&)>(accepts):std::function<bool(const viewer::ViewerCandidate&)>([](const auto&){return false;}));
        tree_->setProperty("commandSelectionActive",active);
        feature_reference_pick_={};
        if(active)feature_reference_pick_=[this,dialog,sources,accepts](const auto& candidate) {
            if(!accepts(candidate))return;
            const auto source=candidate.owner_id;const auto label=sources.at(source).name;auto* target=dialog;
            viewer_->clear_selection();tree_->clearSelection();feature_reference_pick_={};target->set_source(source,label);
        };
        const auto source=sources.find(dialog->pending.fem->source_id);
        dialog->set_source_available(source!=sources.end());
        dialog->set_status(source!=sources.end()||dialog->pending.fem->source_id.empty()?QString{}:tr("The FEM source is missing or suppressed."));
        std::vector<kernel::ViewerEdge> inspection;
        if(dialog->inspected()&&source!=sources.end())for(auto edge:source->second.geometry->mesh.edges) {
            edge.overlay=true;edge.color="#00D1FF";
            for(auto& p:edge.points)p=transform(p);
            if(edge.exact_spline)for(auto& p:edge.exact_spline->poles)p=transform(p);
            if(edge.annotation)kernel::transform_annotation(*edge.annotation,transform);
            inspection.push_back(std::move(edge));
        }
        viewer_->set_transient_edges(std::move(inspection));
        feature_reference_end_=[this,dialog]{auto* target=dialog;feature_reference_pick_={};feature_reference_end_={};target->end_input();};
    };
    connect(dialog,&QDialog::finished,this,[this] {
        properties_dialog_=nullptr;properties_dialog_instance_path_.clear();body_dialog_context_.reset();body_dialog_step_id_.clear();
        feature_reference_pick_={};feature_reference_end_={};viewer_->set_transient_edges({});
        viewer_->set_original_container_selection(false);viewer_->set_candidate_filter({});viewer_->set_selection_contract({});viewer_->clear_selection();
        tree_->setProperty("commandSelectionActive",false);preserve_view_on_refresh_=true;refresh_tabs();refresh_scene();
    });
    // A suggested source still needs hover feedback and immediate replacement.
    dialog->show();
    if(id.empty()||initial.fem->source_id.empty())dialog->arm();else dialog->changed();
}

bool AssemblyWorkspaceWindow::accept_fem_tree_reference(QTreeWidgetItem* item) {
    if(accept_assembly_fem_tree_reference(item))return true;
    auto* dialog=dynamic_cast<FemBodyDialog*>(properties_dialog_);
    if(!item||!dialog||!dialog->active_input()||!feature_reference_pick_)return false;
    const auto kind=item->data(0,Qt::UserRole+3).toString();
    if(kind!="part-body"&&kind!="part-body-boolean")return false;
    viewer::ViewerCandidate candidate;candidate.kind=viewer::CandidateKind::Container;
    candidate.owner_id=item->data(0,Qt::UserRole).toString().toStdString();candidate.instance_path=workspace_.active_occurrence_path();
    const auto pick=feature_reference_pick_;pick(candidate);return true;
}
} // namespace zima::app
