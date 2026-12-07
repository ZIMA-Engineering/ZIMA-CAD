#include <zima/workspace/render_operations.hpp>
#include <zima/workspace/calculated_body_source.hpp>
#include <zima/workspace/part_transactions.hpp>
#include <zima/document/placement_reference_geometry.hpp>
#include <zima/kernel/stable_id.hpp>
#include <algorithm>

namespace zima::workspace {
bool commit_render_images(Workspace& live,const std::string& document_id,const std::string& body_id,
        std::vector<document::RenderImage> images) {
    if(auto* assembly=live.open_assembly(document_id)) {
        const auto& scenes=assembly->session.document().renders;
        const auto found=std::ranges::find(scenes,body_id,&document::RenderScene::id);
        if(found==scenes.end())throw std::invalid_argument("The requested Render Body does not exist.");
        if(found->definition.images==images)return false;
        document::validate_render_images(images);
        auto next=assembly->session.document();
        next.renders[std::distance(scenes.begin(),found)].definition.images=std::move(images);
        assembly->session.commit(std::move(next));return true;
    }
    auto* state=live.open_part(document_id);
    const auto* body=state?state->session.document().body_history.find(body_id):nullptr;
    if(!body||!body->render)throw std::invalid_argument("The requested Render Body does not exist.");
    if(body->render->images==images)return false;
    document::validate_render_images(images);
    auto next=state->session.document();auto value=*body;value.render->images=std::move(images);
    auto graph=next.body_history;graph.update_body(std::move(value));next.set_body_history(std::move(graph));
    state->session.commit_metadata(std::move(next));return true;
}
BodyGraphEdit prepare_render_edit(const document::PartDocument& doc,const std::string& id) {
    if(!id.empty()&&(!doc.body_history.find(id)||!doc.body_history.find(id)->render))
        throw std::invalid_argument("The requested Render Body does not exist.");
    return {doc.document_id,id.empty()?kernel::make_stable_id():id,doc.body_history,doc.body_history};
}
std::vector<std::string> render_source_candidates(const document::DocumentSession& session,const BodyGraphEdit& edit) {
    return calculated_material_candidates(session,edit);
}
std::vector<std::pair<std::string,kernel::BodySnapshot>> read_render_sources(const document::DocumentSession& session,const std::string& id) {
    const auto& graph=session.document().body_history;
    if(graph.render_source_state(id)!=document::RenderSourceState::Available)
        throw std::invalid_argument("The Render source is missing or suppressed.");
    std::vector<std::pair<std::string,kernel::BodySnapshot>> result;
    for(const auto& source_id:graph.render_sources(id)) {
        const auto* source=calculated_material_source(session,source_id);
        if(!source)throw std::invalid_argument("Render requires valid calculated Bodies. Regenerate the sources first.");
        result.emplace_back(source_id,*source);
    }
    return result;
}
kernel::ViewerReferenceGeometry render_placement_geometry(const document::DocumentSession& session,const std::string& id) {
    kernel::ViewerReferenceGeometry geometry;
    // References remain valid when a material Body is hidden or excluded from
    // the image. Only preceding calculated material can position scene objects.
    for(const auto& source_id:calculated_material_candidates(session,prepare_render_edit(session.document(),id))) {
        const auto source=calculated_material_source(session,source_id);
        auto add=material_source_placement_geometry(session.document(),*source,source_id);
        const auto offset=static_cast<std::uint32_t>(geometry.vertices.size());
        geometry.vertices.insert(geometry.vertices.end(),add.vertices.begin(),add.vertices.end());
        for(auto t:add.triangles)geometry.triangles.push_back(t+offset);
        geometry.triangle_references.insert(geometry.triangle_references.end(),add.triangle_references.begin(),add.triangle_references.end());
        geometry.edges.insert(geometry.edges.end(),add.edges.begin(),add.edges.end());
        geometry.points.insert(geometry.points.end(),add.points.begin(),add.points.end());
        geometry.axes.insert(geometry.axes.end(),add.axes.begin(),add.axes.end());
    }
    document::append_cached_external_placement_geometry(session.document(),geometry);
    return geometry;
}
const document::RenderObject* find_render_object(const document::PartDocument& doc,const std::string& body_id,const std::string& id) {
    const auto* body=doc.body_history.find(body_id);if(!body||!body->render)return nullptr;
    const auto it=std::ranges::find(body->render->objects,id,&document::RenderObject::id);
    return it==body->render->objects.end()?nullptr:&*it;
}
bool commit_render(Workspace& live,const BodyGraphEdit& edit,document::BodyHistory value) {
    auto* state=live.open_part(edit.document_id);
    if(!state)throw BodyOperationError("body_history_changed","Body history changed while properties were open.");
    auto& session=state->session;validate_body_graph_edit(session,edit);
    if(value.scope.id!=edit.object_id||!value.render)throw std::invalid_argument("The requested Render Body does not exist.");
    const auto* initial=session.document().body_history.find(edit.object_id);
    if(initial&&!initial->render)throw std::invalid_argument("Cannot change the kind of an existing Body.");
    if(initial&&*initial==value)return false;
    if(!initial||initial->render->source_ids!=value.render->source_ids) {
        const auto candidates=render_source_candidates(session,edit);
        for(const auto& id:value.render->source_ids) {
            const bool retained=initial&&std::ranges::find(initial->render->source_ids,id)!=initial->render->source_ids.end();
            if(!retained&&std::ranges::find(candidates,id)==candidates.end())
                throw std::invalid_argument("Render requires valid calculated Bodies. Regenerate the sources first.");
        }
    }
    document::validate_render_definition(*value.render);
    auto geometry=render_placement_geometry(session,initial?edit.object_id:std::string{});
    std::vector<document::ConstructionReference> pending_references;
    for(const auto& object:value.render->objects)
        pending_references.insert(pending_references.end(),object.placement.references.begin(),object.placement.references.end());
    append_analysis_placement_inputs(edit.document_id,pending_references,geometry);
    for(auto& object:value.render->objects) {
        const auto* old=find_render_object(session.document(),edit.object_id,object.id);
        if(old&&old->kind!=object.kind)throw std::invalid_argument("Invalid Render definition.");
        if(old&&old->placement==object.placement)continue;
        auto resolved=object.placement;
        if(document::resolve_placement(resolved,geometry))object.placement=std::move(resolved);
        else {
            if(!old)throw std::invalid_argument("The Render object placement is unresolved.");
            object.placement=old->placement;object.placement.references=std::move(resolved.references);
            object.placement.reference_valid=false;
        }
    }
    auto next=session.document();auto graph=next.body_history;
    if(initial)graph.update_body(std::move(value));else static_cast<void>(graph.create_render(std::move(value)));
    if(graph==next.body_history)return false;
    next.set_body_history(std::move(graph));commit_part_document_metadata(live,edit.document_id,std::move(next));return true;
}
bool commit_render_object(Workspace& live,const BodyGraphEdit& edit,document::RenderObject object) {
    const auto* state=live.open_part(edit.document_id);
    const auto* body=state?state->session.document().body_history.find(edit.object_id):nullptr;
    if(!body||!body->render)throw std::invalid_argument("The requested Render Body does not exist.");
    auto value=*body;auto& objects=value.render->objects;
    const auto found=std::ranges::find(objects,object.id,&document::RenderObject::id);
    if(found==objects.end())objects.push_back(std::move(object));else *found=std::move(object);
    return commit_render(live,edit,std::move(value));
}
bool erase_render_object(Workspace& live,const BodyGraphEdit& edit,const std::string& id) {
    const auto* state=live.open_part(edit.document_id);
    const auto* body=state?state->session.document().body_history.find(edit.object_id):nullptr;
    if(!body||!body->render)throw std::invalid_argument("The requested Render Body does not exist.");
    auto value=*body;std::erase_if(value.render->objects,[&](const auto& object){return object.id==id;});
    return commit_render(live,edit,std::move(value));
}
const document::RenderDefinition* render_definition(const Workspace& live,const std::string& document_id,const std::string& id) {
    if(const auto* part=live.open_part(document_id)) {
        const auto* body=part->session.document().body_history.find(id);
        return body&&body->render?&*body->render:nullptr;
    }
    if(const auto* assembly=live.open_assembly(document_id)) {
        const auto& scenes=assembly->session.document().renders;
        const auto found=std::ranges::find(scenes,id,&document::RenderScene::id);
        if(found!=scenes.end())return &found->definition;
    }
    return nullptr;
}
std::optional<document::BodyHistory> render_body_value(const Workspace& live,const std::string& document_id,const std::string& id) {
    if(const auto* part=live.open_part(document_id)) {
        const auto* body=part->session.document().body_history.find(id);
        if(body&&body->render)return *body;
    }
    if(const auto* assembly=live.open_assembly(document_id))
        for(const auto& scene:assembly->session.document().renders)if(scene.id==id) {
            document::BodyHistory value;value.scope.id=id;value.name=scene.name;value.render=scene.definition;return value;
        }
    return {};
}
RenderEdit prepare_render_edit(const Workspace& live,const std::string& document_id,const std::string& id) {
    if(const auto* part=live.open_part(document_id)) {
        auto edit=prepare_render_edit(part->session.document(),id);
        return {document_id,edit.object_id,edit,part->session.data_generation(),part->runtime_identity};
    }
    const auto* assembly=live.open_assembly(document_id);
    if(!assembly||(!id.empty()&&!render_definition(live,document_id,id)))
        throw std::invalid_argument("The requested Render Body does not exist.");
    return {document_id,id.empty()?kernel::make_stable_id():id,{},assembly->session.data_generation(),assembly->runtime_identity};
}
std::vector<std::string> render_source_candidates(const Workspace& live,const RenderEdit& edit) {
    if(edit.part) {
        const auto* part=live.open_part(edit.document_id);
        return part?render_source_candidates(part->session,*edit.part):std::vector<std::string>{};
    }
    std::vector<std::string> result;
    if(const auto* assembly=live.open_assembly(edit.document_id)) {
        const auto& doc=assembly->session.document();const auto suppressed=doc.effectively_suppressed_occurrences();
        for(const auto& component:doc.components)
            if(!component.source_missing&&!suppressed.contains(component.occurrence_id)&&
                !component.calculated_source->mesh.triangles.empty())result.push_back(component.occurrence_id);
    }
    return result;
}
kernel::ViewerMesh assembly_render_mesh(const Workspace& live,const std::string& id,const document::RenderDefinition& definition) {
    const auto* state=live.open_assembly(id);
    if(!state)throw std::invalid_argument("The requested Render Body does not exist.");
    auto doc=state->session.document();
    const auto suppressed=doc.effectively_suppressed_occurrences();
    std::set<std::string> selected(definition.source_ids.begin(),definition.source_ids.end());
    for(auto& component:doc.components) {
        if(!definition.visible_bodies)component.visible=selected.erase(component.occurrence_id)!=0;
        if(component.visible&&(component.source_missing||suppressed.contains(component.occurrence_id))) {
            if(!definition.visible_bodies)throw std::invalid_argument("The Render source is missing or suppressed.");
            component.visible=false;
        }
    }
    if(!definition.visible_bodies&&!selected.empty())throw std::invalid_argument("The Render source is missing or suppressed.");
    // This existing publication transforms exact surface frames along with mesh
    // vertices. Renderer normals and embedded UVs must not use a leaf-local frame.
    return doc.build_drawing_scene();
}
kernel::ViewerReferenceGeometry render_placement_geometry(const Workspace& live,const RenderEdit& edit) {
    if(edit.part) {
        const auto* part=live.open_part(edit.document_id);
        if(!part)throw std::invalid_argument("The requested Render Body does not exist.");
        return render_placement_geometry(part->session,edit.part->original.find(edit.object_id)?edit.object_id:std::string{});
    }
    const auto* assembly=live.open_assembly(edit.document_id);
    if(!assembly)throw std::invalid_argument("The requested Render Body does not exist.");
    return assembly->session.document().render_placement_geometry();
}
namespace {
void validate_render_edit(const Workspace& live,const RenderEdit& edit) {
    const auto* assembly=live.open_assembly(edit.document_id);
    if(!assembly||assembly->runtime_identity!=edit.runtime.lock()||assembly->session.data_generation()!=edit.generation)
        throw BodyOperationError("render_changed","The document changed while Render properties were open. Reopen the properties.");
}
}
bool commit_render(Workspace& live,const RenderEdit& edit,document::BodyHistory value) {
    if(edit.part)return commit_render(live,*edit.part,std::move(value));
    validate_render_edit(live,edit);
    if(value.scope.id!=edit.object_id||!value.render||value.name.empty())throw std::invalid_argument("Invalid Render definition.");
    const auto initial=render_body_value(live,edit.document_id,edit.object_id);
    if(initial&&initial->name==value.name&&initial->render==value.render)return false;
    const auto candidates=render_source_candidates(live,edit);
    for(const auto& id:value.render->source_ids)
        if(std::ranges::find(candidates,id)==candidates.end()&&
            (!initial||std::ranges::find(initial->render->source_ids,id)==initial->render->source_ids.end()))
            throw std::invalid_argument("The Render source is missing or suppressed.");
    document::validate_render_definition(*value.render,true);
    std::optional<kernel::ViewerReferenceGeometry> geometry;
    for(auto& object:value.render->objects) {
        const document::RenderObject* old=nullptr;
        if(initial)for(const auto& item:initial->render->objects)if(item.id==object.id){old=&item;break;}
        if(old&&old->kind!=object.kind)throw std::invalid_argument("Invalid Render definition.");
        if(old&&old->placement==object.placement)continue;
        if(!geometry)geometry=render_placement_geometry(live,edit);
        auto resolved=object.placement;
        if(document::resolve_placement(resolved,*geometry))object.placement=std::move(resolved);
        else {
            if(!old)throw std::invalid_argument("The Render object placement is unresolved.");
            object.placement=old->placement;object.placement.references=std::move(resolved.references);object.placement.reference_valid=false;
        }
    }
    auto& session=live.open_assembly(edit.document_id)->session;auto next=session.document();
    document::RenderScene scene{value.scope.id,std::move(value.name),std::move(*value.render)};
    const auto found=std::ranges::find(next.renders,edit.object_id,&document::RenderScene::id);
    if(found==next.renders.end())next.renders.push_back(std::move(scene));else *found=std::move(scene);
    document::validate_render_scenes(next.renders);session.commit(std::move(next));return true;
}
bool commit_render_object(Workspace& live,const RenderEdit& edit,document::RenderObject object) {
    if(edit.part)return commit_render_object(live,*edit.part,std::move(object));
    auto value=render_body_value(live,edit.document_id,edit.object_id);
    if(!value)throw std::invalid_argument("The requested Render Body does not exist.");
    auto& objects=value->render->objects;const auto found=std::ranges::find(objects,object.id,&document::RenderObject::id);
    if(found==objects.end())objects.push_back(std::move(object));else *found=std::move(object);
    return commit_render(live,edit,std::move(*value));
}
bool erase_render_object(Workspace& live,const RenderEdit& edit,const std::string& id) {
    if(edit.part)return erase_render_object(live,*edit.part,id);
    auto value=render_body_value(live,edit.document_id,edit.object_id);
    if(!value)throw std::invalid_argument("The requested Render Body does not exist.");
    std::erase_if(value->render->objects,[&](const auto& object){return object.id==id;});
    return commit_render(live,edit,std::move(*value));
}
bool erase_assembly_render(Workspace& live,const RenderEdit& edit) {
    validate_render_edit(live,edit);auto& session=live.open_assembly(edit.document_id)->session;auto next=session.document();
    if(!std::erase_if(next.renders,[&](const auto& scene){return scene.id==edit.object_id;}))return false;
    session.commit(std::move(next));return true;
}
} // namespace zima::workspace
