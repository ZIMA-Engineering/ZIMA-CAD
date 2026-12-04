#include <zima/workspace/sketch_properties.hpp>
#include <zima/workspace/history_operations.hpp>
#include <zima/workspace/sketch_operations.hpp>
#include <zima/workspace/part_transactions.hpp>
#include <zima/document/feature_sketches.hpp>
#include <zima/document/general_surface.hpp>
#include <zima/document/helical_geometry.hpp>
#include <zima/document/bend.hpp>
#include <algorithm>

namespace zima::workspace {
void apply_sketch_geometry(sketcher::Sketch& draft,const SketchMutation& mutation) {
    mutation(draft);draft.refresh_curve_dependencies();draft.validate();
}
namespace {
template<class Document> void store_feature_sketch(Document& document,document::HistoryContainer& container,
    std::size_t stage,std::string& data,sketcher::Sketch sketch) {
    if constexpr(requires{document.history;})if(container.feature_kind==document::FeatureKind::Bend) {
        const auto start=std::ranges::find(document.sketches,container.bend.sketch_id,&sketcher::Sketch::id);
        if(start==document.sketches.end())throw std::invalid_argument("Bend start profile is missing.");
        document::accept_bend_sketch(container,*start,stage,std::move(sketch),document::sheet_metal_defaults(document));return;
    }
    if(container.feature_kind==document::FeatureKind::HelicalSweep&&stage==1) {
        document::helical_geometry::accept_guide_sketch(container,sketch);return;
    }
    data=sketch.serialized();
}
template<class Document,class Visitor> void visit_sketches(const Document& document,const Visitor& visit) {
    for(const auto& sketch:document.sketches)if(!visit(sketch))return;
    bool more=true;
    const auto feature=[&](const auto& container) {
        if((container.feature_kind==document::FeatureKind::GeneralSurface||container.feature_kind==document::FeatureKind::Loft)) {
            for(const auto& boundary:container.feature_kind==document::FeatureKind::Loft?container.loft.sketches:container.general_surface.boundaries)
                if(more&&boundary.sketch_feature)more=visit(document::general_surface_display_sketch(container,boundary));
            return;
        }
        document::visit_feature_sketches(container,[&](const auto& data,std::size_t) {
            if(more)more=visit(sketcher::Sketch::from_serialized(data));
        });
    };
    if constexpr(requires{document.history;})for(const auto& container:document.history) {if(!more)return;feature(container);}
    if constexpr(requires{document.cuts;})for(const auto& cut:document.cuts) {if(!more)return;feature(cut.definition);}
    const auto copy=[&](const auto& value) {
        if(more&&value&&value->pattern&&value->pattern->path&&!value->path_sketch.empty())
            more=visit(sketcher::Sketch::from_serialized(value->path_sketch));
    };
    if constexpr(requires{document.body_history;})for(const auto& body:document.body_history.bodies())copy(body.derived_copy);
    if constexpr(requires{document.components;})for(const auto& component:document.components)copy(component.derived_copy);
    if(more)for(const auto& section:document.sections)if(!visit(section.sketch))return;
}
template<class Document> bool update_sketches(Document& document,const std::function<bool(sketcher::Sketch&)>& update) {
    bool changed=false;
    for(auto& sketch:document.sketches)changed=update(sketch)||changed;
    const auto feature=[&](auto& container) {
        document::visit_feature_sketches(container,[&](auto& data,std::size_t stage) {
            auto sketch=sketcher::Sketch::from_serialized(data);
            if(update(sketch)){store_feature_sketch(document,container,stage,data,std::move(sketch));changed=true;}
        });
    };
    if constexpr(requires{document.history;})for(auto& container:document.history)feature(container);
    if constexpr(requires{document.cuts;})for(auto& cut:document.cuts)feature(cut.definition);
    const auto copy=[&](auto& value) {
        if(!value||!value->pattern||!value->pattern->path||value->path_sketch.empty())return false;
        auto sketch=sketcher::Sketch::from_serialized(value->path_sketch);
        if(!update(sketch))return false;
        value->path_sketch=sketch.serialized();changed=true;return true;
    };
    if constexpr(requires{document.body_history;}) {
        auto graph=document.body_history;bool updated=false;
        for(auto body:document.body_history.bodies())if(copy(body.derived_copy)){graph.update_body(std::move(body));updated=true;}
        if(updated)document.set_body_history(std::move(graph));
    }
    if constexpr(requires{document.components;})for(auto& component:document.components)copy(component.derived_copy);
    for(auto& section:document.sections)changed=update(section.sketch)||changed;
    return changed;
}
void require_editable(const document::PartDocument& document,const std::string& owner) {
    if(const auto* body=document.body_owner_for_object(owner)) {
        if(body->derived_copy)throw SketchOperationError("read_only_body","A derived Body cannot be edited directly.");
        if(body->scope.id!=document.body_history.active_body_id())throw SketchOperationError("inactive_body","Activate the owning Body before editing its history.");
    }
}
void require_editable(const assembly::AssemblyDocument&,const std::string&) {}
template<class Document> bool mutate(Document& document,const std::string& id,const SketchMutation& mutation) {
    const auto apply=[&](sketcher::Sketch& sketch,const std::string& owner) {
        require_editable(document,owner);apply_sketch_geometry(sketch,mutation);
    };
    for(auto& sketch:document.sketches)if(sketch.id==id) {
        apply(sketch,sketch.owner_container_id.empty()?id:sketch.owner_container_id);return true;
    }
    bool found=false;
    const auto feature=[&](auto& container) {
        document::visit_feature_sketches(container,[&](auto& data,std::size_t stage) {
            if(found)return;auto sketch=sketcher::Sketch::from_serialized(data);
            if(sketch.id!=id)return;apply(sketch,container.id);store_feature_sketch(document,container,stage,data,std::move(sketch));found=true;
        });
    };
    if constexpr(requires{document.history;})for(auto& container:document.history)feature(container);
    if constexpr(requires{document.cuts;})for(auto& cut:document.cuts)feature(cut.definition);
    if(found)return true;
    // Section sketches require their section's explicit calculation transaction.
    // Their geometry is readable, but ordinary Sketch mutation cannot publish
    // an out-of-date cutting result.
    return false;
}
}
void visit_document_sketches(const Workspace& live,const std::string& id,const std::function<bool(const sketcher::Sketch&)>& visit) {
    if(const auto* part=live.open_part(id))visit_sketches(part->session.document(),visit);
    else if(const auto* assembly=live.open_assembly(id))visit_sketches(assembly->session.document(),visit);
    else throw SketchOperationError("unsupported_document","Sketch operations require an open Part or Assembly.");
}
void visit_document_sketches(const document::PartDocument& document,const std::function<bool(const sketcher::Sketch&)>& visit){visit_sketches(document,visit);}
void visit_document_sketches(const assembly::AssemblyDocument& document,const std::function<bool(const sketcher::Sketch&)>& visit){visit_sketches(document,visit);}
bool update_document_sketches(document::PartDocument& document,const std::function<bool(sketcher::Sketch&)>& update){return update_sketches(document,update);}
bool update_document_sketches(assembly::AssemblyDocument& document,const std::function<bool(sketcher::Sketch&)>& update){return update_sketches(document,update);}
sketcher::Sketch document_sketch(const Workspace& live,const std::string& id,const std::string& sketch_id) {
    std::optional<sketcher::Sketch> result;
    visit_document_sketches(live,id,[&](const auto& sketch) {if(sketch.id!=sketch_id)return true;result=sketch;return false;});
    if(!result)throw SketchOperationError("sketch_not_found","The requested Sketch does not exist.");
    return std::move(*result);
}
bool mutate_document_sketch(Workspace& live,const std::string& id,const std::string& sketch_id,const SketchMutation& mutation,const std::vector<kernel::DimensionLayoutEntry>& document_layouts) {
    const auto before=document_sketch(live,id,sketch_id).serialized();
    const auto change=[&](auto& next) {
        if(!mutate(next,sketch_id,mutation))throw SketchOperationError("unsupported_sketch","Edit this Sketch through its owning section operation.");
        for(const auto& entry:document_layouts) {
            if(entry.owner_id!=sketch_id)throw SketchOperationError("invalid_layout_reference","Dimension label layout must belong to the edited Sketch.");
            kernel::store_dimension_layout(next.dimension_layouts,{entry.owner_id,entry.semantic_key,{}},entry.layout);
        }
    };
    if(auto* part=live.open_part(id)) {
        auto next=part->session.document();change(next);
        std::string after;visit_sketches(next,[&](const auto& sketch){if(sketch.id!=sketch_id)return true;after=sketch.serialized();return false;});
        if(after==before && next.dimension_layouts==part->session.document().dimension_layouts)return false;
        commit_part_document(live,id,std::move(next),part->session.calculated_boundaries());return true;
    }
    auto* assembly=live.open_assembly(id);
    if(!assembly)throw SketchOperationError("unsupported_document","Sketch operations require an open Part or Assembly.");
    auto next=assembly->session.document();change(next);
    std::string after;visit_sketches(next,[&](const auto& sketch){if(sketch.id!=sketch_id)return true;after=sketch.serialized();return false;});
    if(after==before && next.dimension_layouts==assembly->session.document().dimension_layouts)return false;
    assembly->session.commit(std::move(next));return true;
}
void insert_new_sketch(document::PartDocument& document,sketcher::Sketch sketch,document::HistoryContainer container) {
    if(container.feature_kind!=document::FeatureKind::Sketch || sketch.owner_container_id!=container.id || container.id.empty())
        throw SketchOperationError("invalid_sketch_owner","A new Part Sketch must have its own Sketch container.");
    if(std::ranges::any_of(document.sketches,[&](const auto& existing){return existing.id==sketch.id;}) || document.find_container(container.id))
        throw SketchOperationError("duplicate_sketch","The Sketch identity already exists.");
    sketch.validate();document.insert_history_entry(document::PartHistoryKind::Feature,container.id);
    document.history.push_back(std::move(container));document.sketches.push_back(std::move(sketch));
}
void insert_new_sketch(assembly::AssemblyDocument& document,sketcher::Sketch sketch) {
    document.insert_sketch(std::move(sketch));
}
void delete_document_sketch(Workspace& live,const kernel::OcctKernel& kernel,
    const std::string& id,const std::string& sketch_id) {
    const auto sketch=document_sketch(live,id,sketch_id);
    if(const auto* part=live.open_part(id)) {
        const auto* owner=part->session.document().find_container(sketch.owner_container_id);
        if(!owner||owner->feature_kind!=document::FeatureKind::Sketch)
            throw SketchOperationError("profile_owned","Delete the owning feature instead of its internal Sketch.");
        delete_part_history(live,id,kernel,owner->id);return;
    }
    auto* assembly=live.open_assembly(id);
    if(!assembly)throw SketchOperationError("unsupported_document","Sketch operations require an open Part or Assembly.");
    const auto* owner=assembly->session.document().find_sketch_container(sketch.owner_container_id);
    if(!owner)throw SketchOperationError("profile_owned","Delete the owning feature instead of its internal Sketch.");
    const std::set<std::string> removed{sketch.id,owner->id,owner->feature_id,owner->container_origin.id};
    auto next=assembly->session.document();
    std::erase_if(next.sketch_containers,[&](const auto& value){return value.id==sketch.owner_container_id;});
    std::erase_if(next.sketches,[&](const auto& value){return value.id==sketch_id;});
    for(auto& other:next.sketches)for(auto& ref:other.external_references)
        if(removed.contains(ref.source_owner_id)&&ref.source_instance_path.empty()&&
            (ref.source_document_id.empty()||ref.source_document_id==id))ref.broken=true;
    next.resolve_constructions();
    next.validate_sketch_containers();
    assembly->session.commit(std::move(next));
}
std::string create_document_sketch(Workspace& live,const kernel::OcctKernel& kernel,const std::string& id,std::string name,sketcher::SketchPlane plane,bool plane_auto) {
    if(name.empty() || name.size()>1024)throw SketchOperationError("invalid_name","A Sketch name must contain 1 to 1024 UTF-8 bytes.");
    auto sketch=sketcher::Sketch::create_default();sketch.name=std::move(name);sketch.plane=plane;sketch.plane_auto=plane_auto;sketch.refresh_default_frame();
    const auto sketch_id=sketch.id;
    if(auto* part=live.open_part(id)) {
        auto container=document::PartDocument::create_sketch_container();container.name=sketch.name;sketch.owner_container_id=container.id;
        const auto placement=container.placement;
        static_cast<void>(commit_part_sketch_properties(live,kernel,id,std::move(sketch),placement,container));
        return sketch_id;
    }
    if(auto* assembly=live.open_assembly(id)) {
        auto container=document::PartDocument::create_sketch_container();sketch.owner_container_id=container.id;
        static_cast<void>(commit_sketch_properties(live,kernel,id,std::move(sketch),container.placement,container));
        return sketch_id;
    }
    throw SketchOperationError("unsupported_document","Sketch operations require an open Part or Assembly.");
}
}
