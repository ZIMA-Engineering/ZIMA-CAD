#include <zima/assembly/planar_motion_scene.hpp>
#include <map>

namespace zima::assembly {
PreparedPlanarMotionScene::PreparedPlanarMotionScene(const AssemblySession& session,
        const PreparedPlanarMotion& motion,kernel::RigidTransform parent,std::string path)
    :motion_(&motion),parent_(parent) {
    if(!motion.source_current(session)||!parent.valid())
        throw MotionPreparationError(MotionPreparationIssue::InvalidFrame,session.document().document_id);
    static_cast<void>(InstancePath::decode(path));
    const auto& document=session.document();
    const auto suppressed=document.effectively_suppressed_occurrences();
    std::map<std::string,std::size_t> members;
    for(std::size_t i=0;i<motion.poses().size();++i)members.emplace(motion.poses()[i].occurrence_id,i);
    std::map<const kernel::BodyResult*,std::shared_ptr<const viewer::RigidSceneGeometry>> sources;
    std::vector<viewer::RigidSceneInstance> instances;
    for(const auto& component:document.components) {
        if(!component.visible||suppressed.contains(component.occurrence_id))continue;
        const auto* key=&component.calculated_source.get();
        auto& geometry=sources[key];
        if(!geometry) {
            // Owning a BodySnapshot copies its immutable handles only. The alias
            // keeps lazy-composed data alive after a later session publication.
            auto owner=std::make_shared<const kernel::BodySnapshot>(component.calculated_source);
            auto mesh=std::shared_ptr<const kernel::ViewerMesh>(owner,&owner->get().mesh);
            geometry=std::make_shared<const viewer::RigidSceneGeometry>(std::move(mesh));
        }
        const auto& p=component.placement;
        const kernel::RigidTransform local{kernel::inertia_frame({p.rotation_x,p.rotation_y,p.rotation_z}),{p.x,p.y,p.z}};
        local_construction_.push_back(local);pending_.push_back(parent_*local);
        const auto member=members.find(component.occurrence_id);
        motion_indices_.push_back(member==members.end()?std::nullopt:std::optional<std::size_t>{member->second});
        instances.push_back({path+InstancePath{}.child(component.occurrence_id).encoded(),geometry,parent_*local});
    }
    scene_=std::make_unique<viewer::RigidScene>(std::move(instances));
    if(!synchronize(session,motion))throw MotionPreparationError(MotionPreparationIssue::InvalidFrame,document.document_id);
}
bool PreparedPlanarMotionScene::synchronize(const AssemblySession& session,const PreparedPlanarMotion& motion) {
    if(&motion!=motion_||!motion.source_current(session))return false;
    for(std::size_t i=0;i<pending_.size();++i)
        pending_[i]=motion_indices_[i]?parent_*motion.poses()[*motion_indices_[i]]*local_construction_[i]
            :parent_*local_construction_[i];
    return scene_->set_poses(pending_);
}
} // namespace zima::assembly
