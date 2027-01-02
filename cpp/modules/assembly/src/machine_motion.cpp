#include <zima/assembly/machine_motion.hpp>
#include <zima/assembly/spatial_motion.hpp>
#include <zima/assembly/mechanism_point_attachment.hpp>

#include <cmath>
#include <set>
#include <stdexcept>

namespace zima::assembly {
namespace {
using Frame=kernel::RigidTransform;
using Path=std::vector<std::string>;
void check(bool valid) {
    if(!valid)throw std::invalid_argument("Invalid machine motion binding");
}
bool prefix(const Path& child,const Path& parent) {
    return child.size()>=parent.size()&&std::equal(parent.begin(),parent.end(),child.begin());
}
}
struct MachineMotion::State {
    struct Drive {
        std::unique_ptr<PreparedSpatialMotion> motion;
        const AssemblySession* owner{};
        kernel::Vec3 gain;
        double offset{};
        PreparedSpatialMotion::PoseCheckpoint saved;
    };
    struct Link {
        std::size_t parent{};
        Frame placement;
        const OccurrenceMotionPose* delta{};
        Frame world;
    };
    std::map<std::string,std::unique_ptr<AssemblySession>> owners;
    std::vector<Drive> drives;
    std::vector<Link> links{Link{}};
    std::vector<MachineMember> members;
    std::vector<std::size_t> indices;
    std::size_t tool{},work{};

    void update() {
        for(std::size_t i=1;i<links.size();++i) {
            auto& link=links[i];
            const auto& base=links[link.parent].world;
            link.world=link.delta?base*(*link.delta)*link.placement:base*link.placement;
        }
    }

    void bind(const MachineSetup& setup,Sources& sources,const std::string& id,
            const Path& path,std::size_t parent,std::set<std::string>& ancestors) {
        check(ancestors.insert(id).second);
        auto& owner=owners[id];
        if(!owner)owner=std::make_unique<AssemblySession>(std::move(sources.at(id)));
        const auto& doc=owner->document();
        check(doc.document_id==id);
        std::map<std::string,const OccurrenceMotionPose*> poses;
        for(const auto& item:setup.drives)if(item.path==path) {
            auto motion=std::make_unique<PreparedSpatialMotion>(*owner,item.mechanism);
            for(const auto& pose:motion->poses())
                check(poses.emplace(pose.occurrence_id,&pose).second);
            auto saved=motion->capture_pose();
            drives.push_back({std::move(motion),owner.get(),item.gain,item.offset,std::move(saved)});
        }
        const auto suppressed=doc.effectively_suppressed_occurrences();
        const auto marker=[&](const MachinePoint& ref,std::size_t& out) {
            if(ref.path!=path)return;
            const auto* pt=doc.find_construction(ref.point);
            check(pt&&pt->kind==document::ConstructionKind::Point&&!pt->suppressed&&pt->reference_valid);
            auto carrier=mechanism_point_occurrence(*pt);
            if(!pt->references.empty())check(carrier&&poses.contains(*carrier));
            out=links.size();
            links.push_back({parent,{kernel::inertia_frame(pt->rotation),pt->origin},
                carrier?poses.at(*carrier):nullptr});
        };
        marker(setup.tool,tool);
        marker(setup.work,work);
        for(const auto& item:doc.components) {
            if(!item.visible||suppressed.contains(item.occurrence_id))continue;
            check(!item.source_missing);
            const auto& p=item.placement;
            const auto index=links.size();
            links.push_back({parent,{kernel::inertia_frame({p.rotation_x,p.rotation_y,p.rotation_z}),
                {p.x,p.y,p.z}},poses[item.occurrence_id]});
            auto next=path;
            next.push_back(item.occurrence_id);
            const bool nested=prefix(setup.tool.path,next)||prefix(setup.work.path,next)||
                std::ranges::any_of(setup.drives,[&](const auto& d){return prefix(d.path,next);});
            // Descend into ordinary subassemblies so that leaf finishes and
            // visibility survive playback. An authored override keeps its
            // occurrence-level appearance for an otherwise static branch.
            const bool leaves=item.source_kind==ComponentSourceKind::Assembly&&
                sources.contains(item.source_document_id)&&!item.appearance_override&&!item.body_color_override&&
                !item.derived_copy;
            if(nested||leaves) {
                check(item.source_kind==ComponentSourceKind::Assembly);
                bind(setup,sources,item.source_document_id,next,index,ancestors);
            } else if(!item.calculated_source.get().mesh.triangles.empty()) {
                indices.push_back(index);
                members.push_back({item.calculated_source,{},item.body_color_override.value_or(item.body_color)});
            }
        }
        ancestors.erase(id);
    }
};
MachineMotion::MachineMotion(AssemblyDocument root,Sources children,const MachineSetup& setup)
    :state_(std::make_unique<State>()) {
    const auto id=root.document_id;
    check(children.emplace(id,std::move(root)).second);
    std::set<std::string> ancestors;
    state_->bind(setup,children,id,{},0,ancestors);
    check(state_->tool&&state_->work&&!setup.drives.empty()&&state_->drives.size()==setup.drives.size());
    state_->update();
    for(std::size_t i=0;i<state_->indices.size();++i)
        state_->members[i].pose=state_->links[state_->indices[i]].world;
}
MachineMotion::~MachineMotion()=default;
std::unique_ptr<MachineMotion> MachineMotion::load(const std::filesystem::path& path,
        const MachineSetup& setup,std::stop_token stop) {
    Sources children;
    auto root=AssemblyDocument::load(path,{},true,{},[&](AssemblyDocument::LoadedAssemblySource item){
        if(stop.stop_requested())throw std::runtime_error("Cancelled");
        const auto id=item.document.document_id;
        children.try_emplace(id,std::move(item.document));
    });
    if(stop.stop_requested())return {};
    return std::make_unique<MachineMotion>(std::move(root),std::move(children),setup);
}
kernel::RigidTransform MachineMotion::tool()const{return state_->links[state_->tool].world;}
kernel::RigidTransform MachineMotion::work()const{return state_->links[state_->work].world;}
kernel::RigidTransform MachineMotion::relative()const{return work().inverse()*tool();}
std::span<const MachineMember> MachineMotion::members()const{return state_->members;}
bool MachineMotion::move(kernel::Vec3 demand,double tolerance) {
    auto& s=*state_;
    if(!std::isfinite(tolerance)||tolerance<=0||!std::isfinite(demand.x)||
       !std::isfinite(demand.y)||!std::isfinite(demand.z))return false;
    for(auto& d:s.drives)if(!d.motion->capture_pose(d.saved))return false;
    const auto restore=[&]{
        for(auto& d:s.drives)check(d.motion->restore_pose(*d.owner,d.saved));
        s.update();
        return false;
    };
    try {
        bool valid=true;
        for(auto& d:s.drives) {
            const auto q=d.offset+d.gain.x*demand.x+d.gain.y*demand.y+d.gain.z*demand.z;
            if(!std::isfinite(q)||!d.motion->move_to(*d.owner,q).valid()){valid=false;break;}
        }
        s.update();
        const auto p=relative().translation;
        if(valid&&std::hypot(p.x-demand.x,p.y-demand.y,p.z-demand.z)<=tolerance) {
            for(std::size_t i=0;i<s.indices.size();++i)s.members[i].pose=s.links[s.indices[i]].world;
            return true;
        }
    } catch(...) {restore();throw;}
    return restore();
}
}
