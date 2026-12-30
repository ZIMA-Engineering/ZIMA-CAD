#include <zima/assembly/assembly_document.hpp>
#include <zima/assembly/exploded_view.hpp>
#include <zima/kernel/stable_id.hpp>
#include <nlohmann/json.hpp>
#include <numbers>
#include <set>
#include <algorithm>
#include <stdexcept>

namespace zima::assembly {
namespace {
using Json=nlohmann::json;
using kernel::Vec3;
using kernel::RigidTransform;
void require(bool ok) {
    if(!ok)throw std::invalid_argument("Invalid exploded view.");
}
double length(Vec3 v){return std::hypot(v.x,v.y,v.z);}
Vec3 scale(Vec3 v,double f){return {v.x*f,v.y*f,v.z*f};}
Vec3 unit(Vec3 v) {
    const auto n=length(v);
    require(std::isfinite(n)&&n>1.e-12);
    return scale(v,1/n);
}
void validate(const ExplodedView& view) {
    require(!view.id.empty()&&!view.name.empty()&&!view.steps.empty());
    std::set<std::string> ids;
    for(const auto& step:view.steps) {
        require(!step.id.empty()&&ids.insert(step.id).second&&!step.name.empty());
        require(std::isfinite(step.seconds)&&step.seconds>0&&std::isfinite(step.travel)
            &&std::isfinite(step.turns)&&std::isfinite(length(step.pivot)));
        unit(step.axis);
        require(!step.group.empty()||!step.visibility.empty());
        std::set<std::string> members;
        for(const auto& member:step.group)
            require(!member.empty()&&member!=view.base&&members.insert(member).second);
        require(!step.visibility.contains(""));
    }
}
Json xyz(Vec3 v){return Json::array({v.x,v.y,v.z});}
Vec3 point(const Json& v) {
    require(v.is_array()&&v.size()==3);
    return {v.at(0),v.at(1),v.at(2)};
}
RigidTransform motion(Vec3 axis,Vec3 pivot,double travel,double turns) {
    double a=std::remainder(turns,1.)*2*std::numbers::pi;
    double c=std::cos(a),s=std::sin(a),t=1-c;
    auto [x,y,z]=axis;
    RigidTransform r{{c+x*x*t,x*y*t-z*s,x*z*t+y*s,
                      y*x*t+z*s,c+y*y*t,y*z*t-x*s,
                      z*x*t-y*s,z*y*t+x*s,c+z*z*t}};
    auto p=r.direction(pivot);
    r.translation={pivot.x-p.x+x*travel,pivot.y-p.y+y*travel,pivot.z-p.z+z*travel};
    require(r.valid());
    return r;
}
}

std::string store_explosions(const std::vector<ExplodedView>& views) {
    auto output=Json::array();
    std::set<std::string> unique;
    for(const auto& v:views) {
        validate(v);require(unique.insert(v.id).second);
        auto steps=Json::array();
        for(const auto& s:v.steps)steps.push_back({{"id",s.id},{"name",s.name},{"group",s.group},
            {"axis",xyz(s.axis)},{"pivot",xyz(s.pivot)},{"travel",s.travel},{"turns",s.turns},
            {"seconds",s.seconds},{"locked",s.locked},{"visibility",s.visibility}});
        output.push_back({{"id",v.id},{"name",v.name},{"base",v.base},{"steps",std::move(steps)}});
    }
    return output.dump();
}
std::vector<ExplodedView> read_explosions(const std::string& data) {
    auto input=Json::parse(data);
    require(input.is_array());
    std::set<std::string> unique;
    std::vector<ExplodedView> views;
    for(const auto& v:input) {
        ExplodedView view{v.at("id"),v.at("name"),v.at("base")};
        require(unique.insert(view.id).second&&v.at("steps").is_array());
        for(const auto& s:v.at("steps")) {
            ExplosionStep step{s.at("id"),s.at("name"),s.at("group").get<std::vector<std::string>>(),
                point(s.at("axis")),point(s.at("pivot")),s.at("travel"),s.at("turns"),
                s.at("seconds"),s.at("locked"),s.at("visibility").get<std::map<std::string,bool>>()};
            view.steps.push_back(std::move(step));
        }
        validate(view);
        views.push_back(std::move(view));
    }
    return views;
}

ExplosionPlayer::ExplosionPlayer(const AssemblyDocument& document,const ExplodedView& view) {
    validate(view);
    std::map<std::string,std::size_t> index;
    for(const auto& c:document.components) {
        if(!c.suppressed&&!c.source_missing)index.emplace(c.occurrence_id,initial_.visible.size());
        initial_.visible.push_back(c.visible&&!c.suppressed);
    }
    initial_.poses.resize(initial_.visible.size());
    const auto find=[&](const std::string& id) {
        if(!index.contains(id))throw std::invalid_argument("Missing exploded view component.");
        return index.at(id);
    };
    if(!view.base.empty())find(view.base);
    for(const auto& step:view.steps) {
        Clip clip{unit(step.axis),step.pivot,step.travel,step.turns};
        for(const auto& id:step.group)clip.members.push_back(find(id));
        for(const auto& [id,visible]:step.visibility)clip.visibility.emplace(find(id),visible);
        clips_.push_back(std::move(clip));
    }
}
ExplosionState ExplosionPlayer::sample(double position) const {
    require(std::isfinite(position)&&position>=0&&position<=clips_.size());
    auto state=initial_;
    for(std::size_t i=0;i<position;++i) {
        const auto& c=clips_[i];
        double u=std::min(1.,position-i);
        auto delta=motion(c.axis,c.pivot,c.travel*u,c.turns*u);
        for(auto j:c.members)state.poses[j]=delta*state.poses[j];
        // Show before moving, hide only on arrival.
        for(auto [j,visible]:c.visibility)if(visible||u==1)state.visible[j]=visible;
    }
    return state;
}

ExplodedView suggest_explosion(const AssemblyDocument& d,const std::map<std::string,std::string>& types,
        const ExplodedView& seed) {
    auto result=seed;
    if(result.id.empty())result.id=kernel::make_stable_id();
    auto available=[](const PartOccurrence& c){return !c.suppressed&&!c.source_missing&&c.visible;};
    auto base=std::ranges::find(d.components,seed.base,&PartOccurrence::occurrence_id);
    if(base==d.components.end()||!available(*base))
        base=std::ranges::find_if(d.components,[&](const auto& c){return available(c)&&c.grounded;});
    if(base==d.components.end())base=std::ranges::find_if(d.components,available);
    if(base==d.components.end())return result;
    result.base=base->occurrence_id;
    std::set<std::string> retained{result.base};
    std::map<std::string,std::string> prior;
    for(const auto& s:seed.steps) {
        if(s.locked)retained.insert(s.group.begin(),s.group.end());
        else if(s.group.size()==1)prior.try_emplace(s.group.front(),s.id);
    }
    // Envelope spacing is only a layout hint, never a clearance certificate.
    const auto bounds=kernel::model_envelope(d.build_scene());
    const auto& a=bounds.minimum;
    const auto& b=bounds.maximum;
    double span=bounds.valid?std::hypot(b.x-a.x,b.y-a.y,b.z-a.z):0;
    if(span<1.e-9)span=100;
    std::vector<ExplosionStep> suggested;
    constexpr Vec3 directions[]={{1,0,0},{0,1,0},{0,0,1},{-1,0,0},{0,-1,0},{0,0,-1}};
    const auto& origin=base->placement;
    for(const auto& c:d.components)if(available(c)&&!retained.contains(c.occurrence_id)) {
        const auto& p=c.placement;
        Vec3 out{p.x-origin.x,p.y-origin.y,p.z-origin.z};
        auto type=types.find(c.occurrence_id);
        bool axial=type!=types.end()&&(type->second=="bolt"||type->second=="stud"||
            type->second=="nut"||type->second=="washer"||type->second=="dowel");
        auto axis=length(out)>1.e-9?unit(out):directions[suggested.size()%6];
        if(axial) {
            axis=RigidTransform{kernel::inertia_frame({p.rotation_x,p.rotation_y,p.rotation_z})}.direction({0,0,1});
            if(axis.x*out.x+axis.y*out.y+axis.z*out.z<0)axis=scale(axis,-1);
        }
        const auto& id=c.occurrence_id;
        suggested.push_back({prior.contains(id)?prior.at(id):kernel::make_stable_id(),
            c.name.empty()?id:c.name,{id},axis,{p.x,p.y,p.z},span*(axial?.65:.4),0,.8});
    }
    result.steps.clear();
    auto next=suggested.begin();
    for(const auto& s:seed.steps) {
        if(s.locked)result.steps.push_back(s);
        else if(next!=suggested.end())result.steps.push_back(*next++);
    }
    result.steps.insert(result.steps.end(),next,suggested.end());
    return result;
}
} // namespace zima::assembly
