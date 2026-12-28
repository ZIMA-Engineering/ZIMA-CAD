#include "flexibility_motion_controller.hpp"
#include <zima/mechanisms/hose.hpp>
#include "motion_control_presentation.hpp"
#include <QTimer>
#include <iostream>
#include <algorithm>
#include <set>

namespace zima::app {
namespace {
template<class R> auto key(const R& ref){return std::tuple{ref.owner_id,ref.semantic_key,ref.instance_path};}
}
FlexibilityMotionController::FlexibilityMotionController(QObject* owner,viewer::MeshView* view,
    const document::DocumentSession& session,std::string definition,std::function<bool()> current,
    std::function<void(const QString&)> feedback,std::optional<document::BodyFlexibilityDefinition> draft):QObject(owner),view_(view),session_(&session),
        definition_id_(std::move(definition)),draft_(std::move(draft)),current_(std::move(current)),feedback_(std::move(feedback)) {
    setObjectName("flexibilityMotionController");auto* timer=new QTimer(this);timer->setInterval(150);
    connect(timer,&QTimer::timeout,this,[this]{if(motion_&&!active()){retire();feedback_(tr("The source or View changed. Prepare motion again."));}});timer->start();
}
FlexibilityMotionController::~FlexibilityMotionController(){retire();}
FlexibilityMotionController* FlexibilityMotionController::find(QObject* owner) {
    return dynamic_cast<FlexibilityMotionController*>(owner->findChild<QObject*>("flexibilityMotionController",Qt::FindDirectChildrenOnly));
}
bool FlexibilityMotionController::current() const {return view_&&current_()&&(!motion_||motion_->source_current());}
bool FlexibilityMotionController::active() const {return motion_&&current()&&view_->deformation_active()&&view_->base_mesh_revision()==publication_;}
void FlexibilityMotionController::retire() {
    if(view_&&motion_&&publication_&&view_->base_mesh_revision()==publication_) {
        view_->set_motion_control_callbacks({},{},{},{});view_->set_mesh(std::move(original_),false);
    }
    input_.reset();motion_.reset();original_={};publication_=0;
}
void FlexibilityMotionController::prepare() {
    retire();if(!current())return;
    try {
        const auto& definitions=session_->document().flexibility;
        const auto found=std::ranges::find(definitions,definition_id_,&document::BodyFlexibilityDefinition::id);
        if(!draft_&&found==definitions.end())return;
        motion_=std::make_unique<document::PreparedBodyFlexibility>(*session_,draft_?*draft_:*found);
        input_=std::make_unique<assembly::FlexibilityMotionInput>(*motion_);radius_=motion_->definition().length;
        input_->set_increments(1.,1.);
        original_=view_->mesh();
        if(!publish_scene())throw std::runtime_error("Flexible Body is not independently visible");
        install_controls();feedback_(tr("Ready. Drag the purple control in View."));
    }catch(const std::exception& error) {
        std::cerr<<"Flexibility preview preparation: "<<error.what()<<std::endl;
        retire();feedback_(tr("Flexibility could not be prepared. Check the Body, attachments, regions and limits."));
    }
}
bool FlexibilityMotionController::publish_scene() {
    const auto& nominal=motion_->nominal_mesh();
    using Key=decltype(key(kernel::FaceReference{}));std::set<Key> faces,edges,points;
    for(const auto& face:nominal.triangle_references)faces.insert(key(face));
    for(const auto& edge:nominal.edges)edges.insert(key(edge.reference));
    for(const auto& point:nominal.points)points.insert(key(point.reference));
    auto scene=original_;scene.triangles.clear();scene.triangle_references.clear();std::size_t replaced{};
    for(std::size_t i=0;i<original_.triangle_references.size();++i) {
        if(faces.contains(key(original_.triangle_references[i]))){++replaced;continue;}
        scene.triangle_references.push_back(original_.triangle_references[i]);
        scene.triangles.insert(scene.triangles.end(),original_.triangles.begin()+3*i,original_.triangles.begin()+3*i+3);
    }
    // Ambiguous repeated identities must not remove another Body's material.
    if(replaced!=nominal.triangle_references.size()) {
        std::cerr<<"Flexibility scene replacement: "<<replaced<<" matches for "<<nominal.triangle_references.size()<<" nominal triangles; scene "<<original_.triangle_references.size()<<std::endl;
        return false;
    }
    std::erase_if(scene.edges,[&](const auto& edge){return edges.contains(key(edge.reference));});
    std::erase_if(scene.points,[&](const auto& point){return points.contains(key(point.reference));});
    const auto& region=motion_->mesh();
    viewer::MeshView::DeformationRange range{scene.vertices.size(),scene.triangle_references.size(),scene.edges.size(),scene.points.size()};
    scene.vertices.insert(scene.vertices.end(),region.vertices.begin(),region.vertices.end());
    for(auto triangle:region.triangles)scene.triangles.push_back(static_cast<std::uint32_t>(range.vertex)+triangle);
    scene.triangle_references.insert(scene.triangle_references.end(),region.triangle_references.begin(),region.triangle_references.end());
    scene.edges.insert(scene.edges.end(),region.edges.begin(),region.edges.end());scene.points.insert(scene.points.end(),region.points.begin(),region.points.end());
    // Only the explicit preview controls are editable in the displaced scene.
    scene.original_references={};scene.dimensions.clear();scene.constraint_markers.clear();
    if(view_->deformation_active()) {
        const bool accepted=view_->replace_deformation_scene(std::move(scene),range,region);
        publication_=view_->base_mesh_revision();return accepted;
    }
    view_->set_mesh(std::move(scene),false);publication_=view_->base_mesh_revision();
    if(!view_->begin_deformation(range,region)){view_->set_mesh(original_,false);return false;}
    return true;
}
bool FlexibilityMotionController::publish() {
    if(!active())return false;
    // An unbounded leaf may need a finer disposable triangulation. Reprepare
    // only at that budget boundary; ordinary frames keep the prepared buffers.
    if(view_->set_deformed_region(motion_->mesh()))return true;
    return publish_scene();
}
void FlexibilityMotionController::reset() {
    if(!active())return;
    view_->set_motion_control_callbacks({},{},{},{});
    static_cast<void>(motion_->move_to(0));static_cast<void>(publish());install_controls();
    feedback_(tr("Ready. Drag the purple control in View."));
}
void FlexibilityMotionController::install_controls() {
    view_->set_motion_control_callbacks([this]()->std::optional<viewer::MotionControl> {
        if(!active())return {};const auto handle=input_->handle(radius_);if(!handle)return {};
        viewer::MotionControl control;present_motion_handle(control,*handle,*view_,radius_);control.purple_guides=true;return control;
    },[this](auto origin,auto direction){return active()&&input_->begin(origin,direction,radius_,radius_*1e-6);},
    [this](auto origin,auto direction) {
        if(!active())return;const auto before=motion_->coordinate();const auto result=input_->move(origin,direction);
        if(!publish()){static_cast<void>(motion_->move_to(before));feedback_(tr("This position is not reachable. The last valid position is retained."));return;}
        using S=assembly::MotionInputStatus;
        const auto& d=motion_->definition();
        if(d.hose&&result==S::AtLimit&&std::abs(motion_->coordinate()-d.hose->taut_travel)<=d.linear_tolerance) {
            feedback_(tr("The hose or cable is taut. Further extension is blocked."));return;
        }
        if(d.hose&&result==S::Rejected) {
            feedback_(tr("The hose cannot follow this motion. Check the bend radius and tangents."));return;
        }
        feedback_(result==S::AtLimit?tr("The drive limit has been reached."):
            result==S::Rejected?tr("This position is not reachable. The last valid position is retained."):
            result==S::InvalidRay?tr("Change the viewing direction to move this control."):tr("Ready. Drag the purple control in View."));
    },[this](bool cancel){if(current()&&input_->active()){static_cast<void>(input_->finish(cancel));static_cast<void>(publish());}});
}
}
