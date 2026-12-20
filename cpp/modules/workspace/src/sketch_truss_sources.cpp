#include <zima/workspace/sketch_truss.hpp>
#include <zima/workspace/workspace.hpp>
#include <zima/workspace/family_operations.hpp>
#include <zima/workspace/part_transactions.hpp>
#include <zima/document/physical_properties.hpp>
#include <algorithm>
#include <cmath>
#include <zima/kernel/dimension_layout.hpp>
#include <map>
#include <set>

namespace zima::workspace::truss {
namespace {
[[noreturn]] void unavailable(){throw std::invalid_argument("Unavailable truss sketch");}

template<class Accept>
std::vector<SketchInput> extract(const std::vector<sketcher::Sketch>& sketches,
    const std::vector<document::HistoryContainer>& owners, const Occurrence& source,
    const std::vector<kernel::KernelRigidPlacement>& frames, double mm, Accept accept) {
    std::vector<SketchInput> result;
    std::vector<kernel::ModelEnvelope> transforms;
    for(auto it=frames.rbegin();it!=frames.rend();++it)
        transforms.push_back(kernel::annotation_frame(it->translation,it->rotation_degrees));
    for(const auto& sketch:sketches) {
        if(sketch.suppressed || (sketch.segments.empty()&&sketch.arcs.empty()) ||
           std::ranges::any_of(sketch.external_references,[](const auto& r){return r.broken;}))continue;
        if(!sketch.owner_container_id.empty()){
            const auto owner=std::ranges::find(owners,sketch.owner_container_id,&document::HistoryContainer::id);
            if(owner==owners.end()||owner->suppressed||!owner->placement.reference_valid)continue;
        }
        auto body=kernel::annotation_frame({},{});
        SketchInput input{sketch.name,sketch.id,{},sketch.owner_container_id,{},{},{}};
        if(!accept(sketch,body,input))continue;
        std::map<std::string,Point> points;
        for(const auto& p:sketch.points){
            auto placed=body.world(sketch.world_point(p.x,p.y));
            for(const auto& frame:transforms)placed=frame.world(placed);
            points.emplace(p.id,Point{mm*placed.x,mm*placed.y,mm*placed.z});
        }
        for(const auto& edge:sketch.segments)if(!edge.construction&&!edge.centerline) {
            input.lines.push_back({{source.path,source.document,sketch.id,edge.id},
                points.at(edge.first_point_id),points.at(edge.second_point_id),edge.first_point_id,edge.second_point_id});
        }
        for(const auto& arc:sketch.arcs)if(!arc.construction&&!arc.centerline){
            using namespace kernel;
            const auto placed=[&](double x,double y){
                auto p=body.world(sketch.world_point(x,y));
                for(const auto& frame:transforms)p=frame.world(p);
                return p;
            };
            const auto origin=placed(0,0);
            const auto normal=dimension_unit(dimension_cross(dimension_sub(placed(1,0),origin),dimension_sub(placed(0,1),origin)));
            const auto center=points.at(arc.center_point_id);
            const auto a=points.at(arc.start_point_id);
            const auto r=dimension_sub(a,center);
            if(std::abs(std::hypot(r.x,r.y,r.z)-mm*arc.radius)>tolerance_mm||arc.end_angle==arc.start_angle)unavailable();
            input.lines.push_back({{source.path,source.document,sketch.id,arc.id},
                a,points.at(arc.end_point_id),arc.start_point_id,arc.end_point_id,
                {center,normal,arc.end_angle-arc.start_angle}});
        }
        if(!input.lines.empty())result.push_back(std::move(input));
    }
    return result;
}
}
std::vector<Occurrence> occurrences(const Workspace& live,const std::string& root){
    if(const auto* opened=live.open_part(root))return {{opened->session.document().name,{},root}};
    const auto* top=live.open_assembly(root);
    if(!top)unavailable();
    const auto& assembly=top->session.document();
    std::vector<Occurrence> result;
    if(!assembly.sketches.empty())result.push_back({assembly.name,{},root});
    const auto visit=[&](auto&& self,const assembly::OccurrenceSnapshot& node,
                         const assembly::InstancePath& parent,const std::string& label)->void {
        if(node.manually_suppressed||node.dependency_suppressed||node.source_missing||
           !node.placement_valid||node.invalid_imported_geometry)return;
        const auto instance=parent.child(node.occurrence_id);
        const auto title=label.empty()?node.name:label+" / "+node.name;
        if(node.source_kind==assembly::ComponentSourceKind::Part)
            result.push_back({title,instance.encoded(),node.source_document_id});
        else for(const auto& child:node.children)self(self,child,instance,title);
    };
    for(const auto& node:assembly.occurrence_snapshot())visit(visit,node,{},{});
    return result;
}

std::vector<SketchInput> sketches(const Workspace& live,const std::string& root,const Occurrence& source){
    std::vector<kernel::KernelRigidPlacement> frames;
    const auto* assembly=live.open_assembly(root);
    if(source.path.empty()){
        if(source.document!=root)unavailable();
        if(assembly){
            const auto& top=assembly->session.document();
            return extract(top.sketches,top.sketch_containers,source,frames,
                document::length_unit_mm(top.document_units.at("Length")),[&](const auto& sketch,auto&,SketchInput&){
                    return top.history_visible(sketch.owner_container_id.empty()?sketch.id:sketch.owner_container_id);
                });
        }
    }else{
        const auto path=assembly::InstancePath::decode(source.path);
        const auto address=live.resolve_occurrence(root,path);
        if(!assembly||!address||address->source_document_id!=source.document||
            address->source_kind!=assembly::ComponentSourceKind::Part)unavailable();
        frames=live.occurrence_placements(root,path);
    }
    const document::PartDocument* part=nullptr;
    std::optional<document::PartDocument> owned;
    if(const auto* state=live.open_part(source.document))part=&state->session.document();
    else if(!source.path.empty()){
        const auto file=live.occurrence_source_file(root,assembly::InstancePath::decode(source.path));
        if(!file)unavailable();
        part=live.cached_part_source_document(*file,source.document);
        if(!part){
            std::vector<kernel::BodyResult> boundaries;
            owned=read_family_part(&live,*file,source.document,boundaries);
            part=&*owned;
        }
    }
    if(!part||part->document_id!=source.document)unavailable();
    const auto mm=document::length_unit_mm(part->document_units.at("Length"));
    if(assembly&&document::length_unit_mm(assembly->session.document().document_units.at("Length"))!=mm)unavailable();
    auto choices=extract(part->sketches,part->history,source,frames,mm,[&](const auto& sketch,auto& frame,SketchInput& input){
        const auto& owner=sketch.owner_container_id.empty()?sketch.id:sketch.owner_container_id;
        if(part->reference_errors.contains(owner)||part->reference_errors.contains(sketch.id))return false;
        if(const auto* body=part->body_owner_for_object(owner)){
            if(body->suppressed||!body->scope.placement.reference_valid)return false;
            const auto row=std::ranges::find(body->entries,owner,&document::PartHistoryEntry::id);
            if(row==body->entries.end()||std::size_t(row-body->entries.begin())>=body->cursor)return false;
            input.body=body->scope.id;
            input.body_name=body->name;
            frame=kernel::annotation_frame(body->scope.translation(),body->scope.rotation_degrees());
        }else {
            const auto row=std::ranges::find(part->history_order,owner,&document::PartHistoryEntry::id);
            if(row!=part->history_order.end()&&std::size_t(row-part->history_order.begin())>=part->effective_history_cursor())return false;
        }
        return true;
    });
    std::set<std::string> indexed;
    for(auto& sk:choices)if(!sk.body.empty()&&indexed.insert(sk.body).second){
        if(const auto* body=part->body_history.find(sk.body))
            for(const auto& entry:body->entries)sk.body_features.push_back(entry.id);
    }
    return choices;
}
Edit prepare(const Workspace& live,const std::string& root,unsigned study_id) {
    const auto capture=[&](const auto& state){
        const auto& studies=state.session.document().sketch_trusses;
        if(!study_id)study_id=studies.empty()?1:studies.rbegin()->first+1;
        if(!study_id)unavailable();
        Edit edit{root,state.runtime_identity,state.session.data_generation(),std::nullopt,study_id};
        if(const auto found=studies.find(study_id);found!=studies.end())edit.initial=found->second;
        return edit;
    };
    if(const auto* part=live.open_part(root))return capture(*part);
    if(const auto* assembly=live.open_assembly(root))return capture(*assembly);
    unavailable();
}
bool commit(Workspace& live,const Edit& edit,const std::optional<Definition>& value) {
    if(!edit.study_id)unavailable();
    const auto current=prepare(live,edit.root,edit.study_id);
    if(current.identity!=edit.identity || current.generation!=edit.generation || edit.initial!=current.initial)
        unavailable();
    if(value==edit.initial)return false;
    auto* assembly=live.open_assembly(edit.root);
    if(value)document::validate_truss(*value,assembly!=nullptr);
    const auto update=[&](auto& next){
        if(value)next.sketch_trusses.insert_or_assign(edit.study_id,*value);
        else next.sketch_trusses.erase(edit.study_id);
    };
    if(assembly){
        auto next=assembly->session.document();update(next);
        assembly->session.commit(std::move(next));
    }else{
        auto next=live.open_part(edit.root)->session.document();update(next);
        commit_part_document_metadata(live,edit.root,std::move(next));
    }
    return true;
}
} // namespace zima::workspace::truss
