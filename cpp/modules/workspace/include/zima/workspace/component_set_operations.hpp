#pragma once
#include <zima/workspace/component_set.hpp>
#include <zima/workspace/family_operations.hpp>
#include <zima/workspace/engineering_metadata_operations.hpp>
#include <zima/workspace/native_documents.hpp>
#include <zima/assembly/scene_reference_geometry.hpp>
#include <charconv>
#include <cmath>

namespace zima::workspace::component_set {
using Set = assembly::ComponentSet;
using Occurrence = assembly::PartOccurrence;
using Assembly = assembly::AssemblyDocument;
using Reference = document::PortReference;
inline constexpr auto bad_seat="Select a bore or axis and two opposing bearing planes or a positive grip.";
inline constexpr auto bad_ports="Select two opposing ports on each component.";
inline constexpr auto bad_size="Check the thread, bore diameter and available screw lengths.";
inline constexpr auto bad_link="Detach the copy or edit its source set.";
inline constexpr auto duplicate="This hole already has a component set.";
inline constexpr auto missing="A set component or placement reference is unavailable.";

inline auto find_set(auto& doc,const std::string& id){
    return std::ranges::find(doc.component_sets,id,&Set::id);
}
inline bool owns(const Set& set,const std::string& occurrence){
    for(const auto& side:set.sides)
        if(std::ranges::find(side,occurrence,&assembly::SetLayer::occurrence)!=side.end())return true;
    return false;
}
inline std::optional<Grip> bearings(const Assembly& doc,const Set& set){
    std::vector<document::ConstructionReference> refs;
    for(const auto& r:set.supports)if(!r.kind.empty()){
        if(!r.instance_path.empty()){
            const auto path=assembly::InstancePath::decode(r.instance_path);
            if(path.occurrence_ids.empty())return {};
            const auto& id=path.occurrence_ids.front();
            const auto* part=doc.find_occurrence(id);
            if(!part||part->suppressed||part->source_missing||!part->placement_valid||!doc.history_visible(id)||
               std::ranges::any_of(doc.component_sets,[&](const Set& item){return owns(item,id);}))return {};
        }
        refs.push_back({r.instance_path,r.owner_id,r.semantic_key});
    }
    const auto& r=set.supports;
    std::optional<Reference> opposite;
    if(!r[3].kind.empty())opposite=r[3];
    return grip({0,"A",{r[0],r[1],r[2]}},opposite,set.grip_mm,
        assembly::selected_scene_reference_geometry(doc,refs));
}
inline double number(const std::string& value){
    double result{};
    auto end=value.data()+value.size();
    auto [p,ec]=std::from_chars(value.data(),end,result);
    if(p!=end||ec!=std::errc{}||!std::isfinite(result)||!(result>0))throw std::runtime_error(bad_size);
    return result;
}
struct Member {
    Layer ports;
    double size{},pitch{},length{};
};
inline Member member(const Workspace& live,const Occurrence& part,const assembly::SetLayer& item){
    const auto& id=part.source_document_id;
    const auto& file=part.source_path;
    if(part.source_missing||part.derived_copy||part.suppressed||!part.placement_references.empty())
        throw std::runtime_error(missing);
    const auto read=[&](const auto& model){
        if(model.document_id!=id)throw std::runtime_error(missing);
        const auto ports=document::RelationProgram(model.relations).routing_ports();
        const auto a=std::ranges::find(ports,item.contact,&document::RoutingPort::name);
        const auto b=std::ranges::find(ports,item.outside,&document::RoutingPort::name);
        if(a==ports.end()||b==ports.end()||a==b)throw std::runtime_error(bad_ports);
        // Read a copy at the identity so that a previous solve cannot
        // change the local planes or the clocking of the next solve.
        Assembly probe;
        auto& copy=probe.components.emplace_back(part);
        copy.placement={};copy.placement_valid=true;
        const auto prefix=assembly::InstancePath{}.child(part.occurrence_id);
        const auto first=occurrence_port(*a,prefix),last=occurrence_port(*b,prefix);
        std::vector<document::ConstructionReference> refs;
        for(const auto* port:{&first,&last})for(const auto& ref:port->references)if(!ref.kind.empty())
            refs.push_back({ref.instance_path,ref.owner_id,ref.semantic_key});
        const auto packet=assembly::selected_scene_reference_geometry(probe,refs);
        const auto x=resolve_routing_port(first,packet),y=resolve_routing_port(last,packet);
        if(!x||!y)throw std::runtime_error(bad_ports);
        const auto parameter=[&](const std::string& key){
            const auto found=model.user_parameters.find(key);
            return found==model.user_parameters.end()?0.:number(found->second);
        };
        return Member{{*x,*y},parameter("SET_SIZE"),parameter("SET_PITCH"),parameter("SET_LENGTH")};
    };
    if(part.source_kind==assembly::ComponentSourceKind::Part){
        if(const auto* p=live.open_part(id))return read(p->session.document());
        if(const auto* p=live.cached_part_source_document(file,id))return read(*p);
        std::vector<kernel::BodyResult> bodies;
        return read(read_family_part(&live,file,id,bodies));
    }
    if(part.source_kind==assembly::ComponentSourceKind::Assembly){
        if(const auto* p=live.open_assembly(id))return read(p->session.document());
        if(const auto* p=live.cached_assembly_source_document(file,id))return read(*p);
        return read(read_family_assembly(&live,file,id,false));
    }
    throw std::runtime_error(missing);
}

// Only an authored internal metric thread on the selected bore identifies
// a tapped support. Nominal size cannot be inferred from its core diameter.
inline std::optional<Size> bore_thread(const document::PartDocument& part,const std::string& owner){
    const auto* feature=part.find_container(owner);
    if(!feature){
        const auto i=std::ranges::find(part.history,owner,&document::HistoryContainer::feature_id);
        if(i==part.history.end())return {};
        feature=&*i;
    }
    if(feature->feature_kind==document::FeatureKind::Thread&&feature->thread.enabled){
        const auto& t=feature->thread;
        if(t.side==document::ThreadSide::External||t.standard!=document::ThreadStandard::Metric||t.left_hand)
            throw std::runtime_error(bad_size);
        return Size{t.nominal_diameter,t.pitch};
    }
    if(feature->feature_kind==document::FeatureKind::Hole&&feature->hole.thread_enabled){
        const auto& h=feature->hole;
        if(h.type!=document::HoleType::MetricThread||h.left_hand_thread)throw std::runtime_error(bad_size);
        return Size{h.thread_nominal_diameter,h.thread_pitch};
    }
    return {};
}
inline std::optional<Size> bore_thread(const Workspace& live,const Assembly& doc,const Reference& axis){
    if(axis.kind!="face"||axis.instance_path.empty())return {};
    const auto path=assembly::InstancePath::decode(axis.instance_path);
    if(path.occurrence_ids.size()!=1)return {};
    const auto* host=doc.find_occurrence(path.occurrence_ids.front());
    if(!host||host->source_kind!=assembly::ComponentSourceKind::Part||host->derived_copy)return {};
    const auto& id=host->source_document_id;
    if(const auto* opened=live.open_part(id))return bore_thread(opened->session.document(),axis.owner_id);
    if(const auto* cached=live.cached_part_source_document(host->source_path,id))return bore_thread(*cached,axis.owner_id);
    std::vector<kernel::BodyResult> bodies;
    return bore_thread(read_family_part(&live,host->source_path,id,bodies),axis.owner_id);
}

struct Result {
    Grip seat;
    std::array<Stack,2> stacks;
    double required{};
    const assembly::SetLayer* automatic{};
    std::optional<Size> thread;
};
template<class ReadMember>
inline Result solve(const Workspace& live,const Assembly& doc,const Set& set,bool choose,
                    const std::optional<Grip>& seat,ReadMember&& read){
    using namespace kernel::sheet_material;
    if(!seat)throw std::runtime_error(bad_seat);
    if(set.sides[0].empty()&&set.sides[1].empty())throw std::runtime_error(bad_ports);
    Result result{*seat};
    double size{},pitch{},screw{};
    result.required=seat->length;
    for(int side:{0,1}){
        std::vector<Layer> ports;
        for(const auto& item:set.sides[side]){
            const auto m=read(item);
            ports.push_back(m.ports);
            if((size&&m.size&&size!=m.size)||(pitch&&m.pitch&&pitch!=m.pitch))throw std::runtime_error(bad_size);
            if(m.size)size=m.size;
            if(m.pitch)pitch=m.pitch;
            if(m.length){
                if(screw||&item!=&set.sides[side].back())throw std::runtime_error(bad_size);
                screw=m.length;
                if(item.automatic_length)result.automatic=&item;
            }else{
                if(item.automatic_length)throw std::runtime_error(bad_size);
                result.required+=dot(sub(m.ports.outside.point,m.ports.contact.point),m.ports.outside.outward);
            }
        }
        auto placed=stack(side?seat->second:seat->first,ports);
        if(!placed)throw std::runtime_error(bad_ports);
        result.stacks[side]=std::move(*placed);
    }
    if(size&&pitch)result.thread=Size{size,pitch};
    if(screw){
        if(const auto tapped=bore_thread(live,doc,set.supports[1])){
            if(!result.thread||*result.thread!=*tapped)throw std::runtime_error(bad_size);
            result.seat.bore.reset(); // the core is not a clearance diameter
        }else if(size&&seat->bore&&*seat->bore<size)throw std::runtime_error(bad_size);
    }
    if(screw&&(!result.automatic||!choose)&&screw+1.e-7<result.required)throw std::runtime_error(bad_size);
    return result;
}

inline Result calculate(const Workspace& live,const Assembly& doc,const Set& set,bool choose=false){
    return solve(live,doc,set,choose,bearings(doc,set),[&](const assembly::SetLayer& item){
        const auto* part=doc.find_occurrence(item.occurrence);
        if(!part)throw std::runtime_error(missing);
        return member(live,*part,item);
    });
}
inline std::string fitted_row(const Assembly& doc,const Result& result,const std::vector<Option>& rows){
    const auto selected=select_screw(rows,result.thread,result.seat.bore,result.required,
        number(doc.document_precision.at("linear_tolerance")));
    if(!selected)throw std::runtime_error(bad_size);
    return rows[*selected].row;
}
inline bool apply(Assembly& doc,Set& set,const Result& result){
    bool changed=set.unresolved;
    for(int i:{0,1})for(std::size_t j=0;j<set.sides[i].size();++j){
        auto* part=doc.find_occurrence(set.sides[i][j].occurrence);
        const auto& pose=result.stacks[i].placements[j];
        changed|=part->placement!=pose||!part->placement_valid||!part->grounded;
        part->placement=pose;part->placement_valid=true;part->grounded=true;
    }
    set.unresolved=false;
    return changed;
}
inline bool invalidate(Assembly& doc,Set& set){
    bool changed=!set.unresolved;
    set.unresolved=true;
    for(const auto& side:set.sides)for(const auto& item:side)if(auto* p=doc.find_occurrence(item.occurrence)){
        changed|=p->placement_valid;p->placement_valid=false;
    }
    return changed;
}
} // namespace zima::workspace::component_set
