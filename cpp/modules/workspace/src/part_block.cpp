#include <zima/workspace/part_block.hpp>
#include <zima/workspace/part_transactions.hpp>
#include <zima/workspace/document_dependencies.hpp>
#include <zima/document/placement_orientation.hpp>
#include <zima/kernel/stable_id.hpp>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <set>

namespace zima::workspace {
namespace {
using namespace zima::document;
using Json=nlohmann::json;
void require(bool ok) {
    if(!ok)throw std::invalid_argument("The first Body is not a self-contained block.");
}
// Each source identity maps to a stable, private identity of this insertion.
// Native names, free text and file paths are not reference keys.
std::string remap_key(std::string text,PartBlockParameters& block) {
    constexpr auto digits="0123456789abcdef";
    for(auto at=text.find_first_of(digits);at!=std::string::npos;) {
        const auto end=text.find_first_not_of(digits,at);
        if((end==std::string::npos?text.size():end)-at==32) {
            auto [entry,fresh]=block.identities.try_emplace(text.substr(at,32));
            if(fresh)entry->second=kernel::make_stable_id();
            text.replace(at,32,entry->second);
        }
        at=end==std::string::npos?end:text.find_first_of(digits,end);
    }
    return text;
}
void remap(Json& node,PartBlockParameters& block) {
    if(node.is_string())node=remap_key(node.get<std::string>(),block);
    else if(node.is_array())for(auto& item:node)remap(item,block);
    else if(node.is_object()) {
        Json copy=Json::object();
        for(auto& [key,item]:node.items()) {
            if(key!="name"&&key!="text"&&key!="label"&&key!="source_path"&&key!="user_parameters"&&
               key!="relations"&&key!="user_parameter_values")remap(item,block);
            copy[remap_key(key,block)]=std::move(item);
        }
        node=std::move(copy);
    }
}
void attach(Placement& placement,const std::string& origin,const std::string& body,const std::string& part) {
    if(placement.references.empty()) {
        placement.rotation_offset_x=placement.rotation_x;
        placement.rotation_offset_y=placement.rotation_y;
        placement.rotation_offset_z=placement.rotation_z;
        placement.references={{{},origin,"origin:plane:xy",placement.z,true},
                              {{},origin,"origin:plane:xz",placement.y,true},
                              {{},origin,"origin:plane:yz",placement.x,true}};
    } else for(auto& ref:placement.references) {
        require(ref.instance_path.empty());
        if(ref.owner_id==body||ref.owner_id==part)ref.owner_id=origin;
    }
}
void detach(PartBlockParameters& b) {
    b.source_document.clear();b.source_body.clear();b.source_path.clear();
    b.identities.clear();b.linked=false;
}
void replay(PartDocument& next,HistoryContainer parent,const BodyLinkSource& source) {
    auto& block=*parent.block;
    require(source.document.document_id==block.source_document&&block.source_document!=next.document_id);
    const auto* raw=source.document.body_history.find(block.source_body);
    require(raw&&raw->kind()==BodyKind::Material&&!raw->derived_copy&&!raw->suppressed&&!raw->link&&
        !raw->scale&&raw->copy_source_id.empty()&&raw->dependencies.empty()&&raw->cursor>0);
    auto json=source.document.serialized();
    remap(json,block);
    const auto src=PartDocument::from_serialized(json);
    const auto* body=src.body_history.find(block.identities.at(block.source_body));
    require(body!=nullptr);
    const auto* previous=next.find_container(parent.id);
    auto graph=next.body_history;
    const auto* target=previous?next.body_owner_for_object(parent.id):graph.find(graph.active_body_id());
    require(target&&!target->derived_copy&&!target->suppressed&&target->kind()==BodyKind::Material);
    auto host=*target;
    auto insertion=host.cursor;
    std::set<std::string> replaced;
    if(previous) {
        require(previous->block.has_value());
        const auto it=std::ranges::find(host.entries,parent.id,&PartHistoryEntry::id);
        require(it!=host.entries.end());
        insertion=it-host.entries.begin();
        replaced.insert(parent.id);
        replaced.insert(previous->block->members.begin(),previous->block->members.end());
        const auto count=std::count_if(host.entries.begin(),host.entries.begin()+host.cursor,
            [&](const auto& entry){return replaced.contains(entry.id);});
        host.cursor-=count;
        std::erase_if(host.entries,[&](const auto& entry){return replaced.contains(entry.id);});
        std::erase_if(next.history,[&](const auto& item){return replaced.contains(item.id);});
        std::erase_if(next.sketches,[&](const auto& item){return replaced.contains(item.owner_container_id)||replaced.contains(item.id);});
        std::erase_if(next.constructions,[&](const auto& item){return replaced.contains(item.id);});
        for(const auto& id:replaced)next.reference_errors.erase(id);
    }
    block.members.clear();
    std::vector<PartHistoryEntry> entries{{PartHistoryKind::Feature,parent.id}};
    const auto origin=parent.container_origin.id;
    for(std::size_t n=0;n<body->cursor;++n) {
        const auto& entry=body->entries[n];
        require(!src.reference_errors.contains(entry.id));
        entries.push_back(entry);
        block.members.push_back(entry.id);
        if(entry.kind==PartHistoryKind::Construction) {
            const auto c=std::ranges::find(src.constructions,entry.id,&ConstructionObject::id);
            require(c!=src.constructions.end());
            auto copy=*c;
            for(auto& ref:copy.references)if(ref.owner_id==body->origin().id||ref.owner_id==src.document_id+":origin")ref.owner_id=origin;
            next.constructions.push_back(std::move(copy));
        } else if(entry.kind==PartHistoryKind::Feature) {
            const auto* f=src.find_container(entry.id);
            require(f&&f->feature_kind!=FeatureKind::Block);
            auto copy=*f;
            attach(copy.placement,origin,body->origin().id,src.document_id+":origin");
            if(block.cut_tool) {
                require(body->cursor==1&&copy.feature_kind==FeatureKind::Feature);
                copy.combine_mode=CombineMode::Subtract;
            }
            next.history.push_back(std::move(copy));
        }
    }
    for(const auto& sketch:src.sketches)
        if(std::ranges::find(block.members,sketch.owner_container_id)!=block.members.end()||
           std::ranges::find(block.members,sketch.id)!=block.members.end())
            next.sketches.push_back(sketch);
    if(!block.linked)detach(block);
    next.history.push_back(std::move(parent));
    host.entries.insert(host.entries.begin()+insertion,entries.begin(),entries.end());
    if(insertion<=host.cursor)host.cursor+=entries.size();
    graph.update_body(std::move(host));
    next.set_body_history(std::move(graph));
}
}
document::HistoryContainer create_part_block() {
    auto marker=PartDocument::create_sketch_container();
    marker.feature_kind=FeatureKind::Block;
    marker.block.emplace();
    return marker;
}
void select_block_source(HistoryContainer& parent,const BodyLinkSource& source) {
    auto& block=*parent.block;
    const auto& bodies=source.document.body_history.bodies();
    const auto body=std::ranges::find_if(bodies,[](const auto& b){return b.kind()==BodyKind::Material;});
    require(body!=bodies.end());
    block.source_document=source.document.document_id;
    const auto utf8=source.path.generic_u8string();
    block.source_path.assign(utf8.begin(),utf8.end());
    block.source_body=body->scope.id;
    block.cut_tool=source.document.user_parameters.contains("block_operation")&&
        source.document.user_parameters.at("block_operation")=="SUBTRACT";
    block.linked=true;
}
const HistoryContainer* block_owner(const PartDocument& doc,const std::string& id) {
    for(const auto& f:doc.history)if(f.block&&std::ranges::find(f.block->members,id)!=f.block->members.end())return &f;
    return nullptr;
}
bool commit_part_block(Workspace& live,const kernel::OcctKernel& engine,const std::string& id,
        HistoryContainer parent,const BodyLinkSource* source) {
    auto* state=live.open_part(id);require(state&&parent.feature_kind==FeatureKind::Block);
    const auto& before=state->session.document();
    if(const auto* existing=before.find_container(parent.id);existing&&*existing==parent)return false;
    auto next=before;
    if(auto* old=next.find_container(parent.id)) {
        if(parent.block&&!parent.block->linked)detach(*parent.block);
        *old=std::move(parent);
    } else {
        require(parent.block&&source);
        if(parent.block->linked)require_acyclic_document_dependency(live,id,parent.block->source_document,source->path);
        replay(next,std::move(parent),*source);
    }
    PartCalculationPolicy policy;policy.reject_errors=true;
    auto result=calculate_part_with_resolved_references(engine,next,&state->session.calculated_boundaries(),policy);
    commit_part_document(live,id,std::move(next),std::move(result));
    return true;
}
bool explode_part_block(Workspace& live,const std::string& id,const std::string& target) {
    auto* state=live.open_part(id);if(!state)return false;
    auto next=state->session.document();
    auto* marker=next.find_container(target);
    if(!marker||!marker->block||next.reference_errors.contains(target))return false;
    marker->block.reset();
    commit_part_document_metadata(live,id,std::move(next));
    return true;
}
void refresh_part_blocks(const Workspace& live,PartDocument& next,const std::filesystem::path& file) {
    std::vector<std::string> blocks;
    for(const auto& item:next.history)if(item.block&&item.block->linked&&!item.suppressed)blocks.push_back(item.id);
    for(const auto& id:blocks) {
        auto parent=*next.find_container(id);
        const auto& b=*parent.block;
        try {
            auto path=std::filesystem::u8path(b.source_path);
            if(path.is_relative())path=file.parent_path()/path;
            require_acyclic_document_dependency(live,next.document_id,b.source_document,path);
            auto source=read_body_link_source(live,path,b.source_document);
            auto draft=next;
            replay(draft,parent,source);
            next=std::move(draft);
        } catch(const std::exception&) {
            next.reference_errors[id]="The block source is unavailable.";
            for(const auto& child:b.members)next.reference_errors[child]=next.reference_errors.at(id);
        }
    }
}
}
