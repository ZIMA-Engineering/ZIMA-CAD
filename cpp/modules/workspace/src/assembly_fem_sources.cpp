#include <zima/workspace/assembly_fem_sources.hpp>
#include <zima/assembly/weld_support.hpp>
#include <gp_Quaternion.hxx>
#include <numbers>
#include <zima/workspace/assembly_fem_welds.hpp>
#include <zima/workspace/assembly_weld.hpp>
#include <zima/workspace/family_operations.hpp>
#include <zima/assembly/scene_composition.hpp>
#include <zima/document/physical_properties.hpp>
#include <algorithm>
#include <map>

namespace zima::workspace {
namespace {
[[noreturn]] void unavailable() {
    throw std::invalid_argument("The Assembly FEM source is unavailable. Check its occurrence and Body selection.");
}
[[noreturn]] void stale() {
    throw std::invalid_argument("The Assembly FEM source has changed. Regenerate the Assembly before calculating FEM.");
}
struct PublishedLeaf {
    assembly::FemSourceSelection source;
    std::string name;
    kernel::BodySnapshot body;
    bool available{};
    bool pattern{};
};
std::vector<PublishedLeaf> published_leaves(const assembly::AssemblyDocument& doc) {
    std::vector<PublishedLeaf> result;
    const auto visit=[&](auto&& self,const assembly::OccurrenceSnapshot& node,
            const kernel::BodySnapshot& body,const assembly::InstancePath& parent,bool available)->void {
        const auto path=parent.child(node.occurrence_id);
        available=available&&!node.manually_suppressed&&!node.dependency_suppressed&&
            !node.source_missing&&node.placement_valid&&!node.invalid_imported_geometry;
        if(node.source_kind==assembly::ComponentSourceKind::Part) {
            result.push_back({{path.encoded(),node.source_document_id,{}},node.name,body,available});return;
        }
        for(const auto& child:node.children) {
            const auto found=body->body_outputs.find(child.occurrence_id);
            if(found!=body->body_outputs.end())self(self,child,found->second,path,available);
        }
    };
    for(const auto& node:doc.occurrence_snapshot()) {
        const auto* component=doc.find_occurrence(node.occurrence_id);
        if(!component)continue;
        if(node.source_kind!=assembly::ComponentSourceKind::Pattern) {
            visit(visit,node,component->calculated_source,{},true);
            continue;
        }
        // Pattern packets bake all copies into one display compound. FEM
        // needs each individual native domain with its own occurrence path.
        if(node.manually_suppressed||node.dependency_suppressed||node.source_missing||
           !node.placement_valid||node.invalid_imported_geometry||!component->derived_copy||
           !component->calculated_source->calculation_errors.empty())continue;
        const auto append=[&](assembly::InstancePath suffix,const auto& name) {
            const auto* seed=assembly::weld_source(doc,*component,suffix.encoded());
            if(!seed||seed->calculated_source->invalid_imported_geometry)return;
            const auto path=assembly::InstancePath{{node.occurrence_id}}.encoded()+suffix.encoded();
            result.push_back({{path,seed->source_document_id,{}},name,seed->calculated_source,true,true});
        };
        for(const auto& copy:node.children) {
            const auto suffix=assembly::InstancePath{{copy.occurrence_id}};
            if(component->derived_copy->source_ids.size()==1)append(suffix,copy.name);
            else for(const auto& seed:copy.children)append(suffix.child(seed.occurrence_id),copy.name+" / "+seed.name);
        }
    }
    return result;
}
std::vector<kernel::KernelRigidPlacement> source_frames(const Workspace& live,const std::string& id,
        const assembly::InstancePath& path,bool pattern) {
    if(!pattern)return live.occurrence_placements(id,path);
    const auto frame=live.occurrence_appearance_frame(id,path);
    if(!frame)unavailable();
    const auto& [x,y,z]=frame->axes;
    const gp_Mat matrix(x.x,y.x,z.x,x.y,y.y,z.y,x.z,y.z,z.z);
    double rx,ry,rz;
    gp_Quaternion(matrix).GetEulerAngles(gp_Extrinsic_XYZ,rx,ry,rz);
    constexpr double degrees=180./std::numbers::pi;
    return {{frame->origin,{rx*degrees,ry*degrees,rz*degrees}}};
}
bool material_body(const kernel::BodyResult& body) {
    return body.solid_present&&!body.kernel_shape.empty()&&!body.source_fingerprint.empty()&&
        body.calculation_errors.empty()&&!body.invalid_imported_geometry;
}
std::vector<std::string> resulting_bodies(const kernel::BodyResult& body) {
    std::vector<std::string> result;
    for(const auto& id:body.kernel_compound_bodies) {
        const auto found=body.body_outputs.find(id);
        if(found!=body.body_outputs.end()&&material_body(found->second))result.push_back(id);
    }
    return result;
}
bool same_geometry(const kernel::BodySnapshot& a,const kernel::BodySnapshot& b) {
    if(a.shares_with(b))return true;
    const auto bindings=[](const auto& x,const auto& y) {
        return x.shares_with(y)||std::ranges::equal(x,y,[](const auto& p,const auto& q) {
            return p.locator==q.locator&&p.reference==q.reference;
        });
    };
    if(a->source_fingerprint!=b->source_fingerprint||a->kernel_shape!=b->kernel_shape||
            a->kernel_placements!=b->kernel_placements||a->solid_present!=b->solid_present||
            a->calculation_errors!=b->calculation_errors||
            a->kernel_compound_bodies!=b->kernel_compound_bodies||
            !bindings(a->kernel_faces,b->kernel_faces)||!bindings(a->kernel_edges,b->kernel_edges)||
            !bindings(a->kernel_vertices,b->kernel_vertices))return false;
    for(const auto& id:a->kernel_compound_bodies) {
        const auto x=a->body_outputs.find(id),y=b->body_outputs.find(id);
        if(x==a->body_outputs.end()||y==b->body_outputs.end()||!same_geometry(x->second,y->second))return false;
    }
    return true;
}
kernel::BodyResult place_body(const kernel::BodyResult& local,const assembly::InstancePath& path,
        const std::vector<kernel::KernelRigidPlacement>& frames) {
    auto placed=local;
    // Prefix bindings on every compound leaf; transform only the root archive.
    const auto prefix=[&](auto&& self,kernel::BodyResult& body)->void {
        kernel::ReferencePathPrefix paths(path.encoded());
        const auto bindings=[&](auto& rows) {
            auto next=rows.get();for(auto& row:next)row.reference.instance_path=paths(row.reference.instance_path);
            rows=std::move(next);
        };
        bindings(body.kernel_faces);bindings(body.kernel_edges);bindings(body.kernel_vertices);
        for(const auto& id:body.kernel_compound_bodies) {
            auto child=body.body_outputs.at(id).get();self(self,child);body.body_outputs[id]=std::move(child);
        }
    };
    prefix(prefix,placed);
    placed.kernel_placements.insert(placed.kernel_placements.end(),frames.rbegin(),frames.rend());
    auto mesh=local.mesh;
    for(std::size_t i=frames.size();i>0;--i) {
        const auto& frame=frames[i-1];assembly::PartOccurrence occurrence;
        occurrence.occurrence_id=path.occurrence_ids[i-1];
        occurrence.placement={frame.translation.x,frame.translation.y,frame.translation.z,
            frame.rotation_degrees.x,frame.rotation_degrees.y,frame.rotation_degrees.z};
        kernel::ViewerMesh transformed;
        assembly::append_occurrence_mesh(transformed,mesh,occurrence,nullptr,false);mesh=std::move(transformed);
    }
    placed.mesh=std::move(mesh);return placed;
}
struct CurrentPart {
    document::PartDocument document;
    kernel::BodySnapshot result;
};
const document::PartDocument* cached_source_labels(const Workspace& live,const std::string& id,
        const assembly::InstancePath& path) {
    const auto* top=live.open_assembly(id);if(!top)return nullptr;
    const auto* owner=&top->session.document();auto owner_file=top->path;
    // Labels must not hydrate closed subassemblies merely to show a dialog.
    // Missing/stale caches use the ordinary localized Body-number fallback.
    try {for(std::size_t i=0;i<path.occurrence_ids.size();++i) {
        const auto* occurrence=owner->find_occurrence(path.occurrence_ids[i]);
        if(!occurrence||occurrence->source_path.empty())return nullptr;
        auto file=occurrence->source_path;
        if(file.is_relative())file=owner_file.parent_path()/file;
        file=file.lexically_normal();
        if(i+1==path.occurrence_ids.size())return live.cached_part_source_document(file,occurrence->source_document_id);
        if(const auto* opened=live.open_assembly(occurrence->source_document_id)) {
            owner=&opened->session.document();owner_file=opened->path.empty()?file:opened->path;
        }else {
            owner=live.cached_assembly_source_document(file,occurrence->source_document_id);
            if(!owner)return nullptr;owner_file=file;
        }
    }}catch(const std::filesystem::filesystem_error&){}
    return nullptr;
}
void validate_nested_placements(const Workspace& live,const std::string& id,
        const assembly::InstancePath& path,const std::vector<kernel::KernelRigidPlacement>& frames,bool load=true) {
    auto prefix=assembly::InstancePath{};
    for(std::size_t depth=0;depth+1<path.occurrence_ids.size();++depth) {
        prefix=prefix.child(path.occurrence_ids[depth]);
        const auto address=live.resolve_occurrence(id,prefix);
        if(!address||address->source_kind!=assembly::ComponentSourceKind::Assembly)unavailable();
        const assembly::AssemblyDocument* document{};
        std::optional<assembly::AssemblyDocument> loaded;
        if(const auto* opened=live.open_assembly(address->source_document_id))document=&opened->session.document();
        else {
            // A displayed result follows the last published closed source.
            // File reads and freshness checks belong to explicit calculation.
            if(!load)continue;
            const auto file=live.occurrence_source_file(id,prefix);if(!file)unavailable();
            document=live.cached_assembly_source_document(*file,address->source_document_id);
            if(!document){loaded=read_family_assembly(&live,*file,address->source_document_id,false);document=&*loaded;}
        }
        const auto child_path=prefix.child(path.occurrence_ids[depth+1]);
        const auto published=live.resolve_occurrence(id,child_path);
        const auto* child=document->find_occurrence(path.occurrence_ids[depth+1]);
        if(!child||!published||child->source_document_id!=published->source_document_id||
                child->source_kind!=published->source_kind||child->suppressed||!child->placement_valid||
                document->effectively_suppressed_occurrences().contains(child->occurrence_id))stale();
        const auto& p=child->placement;
        if(frames[depth+1]!=kernel::KernelRigidPlacement{{p.x,p.y,p.z},{p.rotation_x,p.rotation_y,p.rotation_z}})stale();
    }
}
CurrentPart current_part(const Workspace& live,const std::string& assembly_id,
        const assembly::FemSourceSelection& source) {
    const auto* opened=live.open_part(source.source_document_id);
    if(opened) {
        const auto& boundaries=opened->session.calculated_boundaries();if(boundaries.empty())unavailable();
        return {opened->session.document(),boundaries.back()};
    }
    const auto file=live.occurrence_source_file(assembly_id,assembly::InstancePath::decode(source.instance_path));
    if(!file)unavailable();
    if(const auto* cached=live.cached_part_source_session(*file,source.source_document_id)) {
        if(cached->calculated_boundaries().empty())unavailable();
        return {cached->document(),cached->calculated_boundaries().back()};
    }
    std::vector<kernel::BodyResult> boundaries;
    auto part=read_family_part(&live,*file,source.source_document_id,boundaries);
    if(part.document_id!=source.source_document_id||boundaries.empty())unavailable();
    return {std::move(part),std::move(boundaries.back())};
}
}
kernel::BodyResult assembly_fem_aggregate(std::span<const kernel::BodySnapshot> bodies) {
    kernel::BodyResult result;result.kernel_shape=kernel::kernel_body_compound;
    result.solid_present=!bodies.empty();result.physical_properties_current=false;
    const auto append=[](auto& target,const auto& source) {
        const auto offset=static_cast<std::uint32_t>(target.vertices.size());
        target.vertices.insert(target.vertices.end(),source.vertices.begin(),source.vertices.end());
        for(const auto index:source.triangles)target.triangles.push_back(offset+index);
        target.triangle_references.append_transformed(source.triangle_references,[](auto&){});
        target.edges.insert(target.edges.end(),source.edges.begin(),source.edges.end());
        target.points.insert(target.points.end(),source.points.begin(),source.points.end());
        target.axes.insert(target.axes.end(),source.axes.begin(),source.axes.end());
    };
    for(std::size_t i=0;i<bodies.size();++i) {
        const auto& body=bodies[i];const auto key=std::to_string(i);
        result.kernel_compound_bodies.push_back(key);result.body_outputs.emplace(key,body);
        append(result.mesh,body->mesh);append(result.mesh.original_references,body->mesh.original_references);
    }
    return result;
}
std::vector<AssemblyFemSourceCandidate> assembly_fem_source_candidates(const Workspace& live,const std::string& id) {
    const auto* state=live.open_assembly(id);if(!state)unavailable();
    std::vector<AssemblyFemSourceCandidate> result;
    for(const auto& leaf:published_leaves(state->session.document()))if(leaf.available) {
        auto bodies=resulting_bodies(leaf.body);if(!bodies.empty())result.push_back({leaf.source,leaf.name,std::move(bodies)});
    }
    return result;
}
std::vector<AssemblyFemPublishedBody> assembly_fem_published_bodies(const Workspace& live,const std::string& id) {
    const auto* state=live.open_assembly(id);if(!state)unavailable();
    std::vector<AssemblyFemPublishedBody> result;
    for(const auto& leaf:published_leaves(state->session.document()))if(leaf.available) {
        const auto path=assembly::InstancePath::decode(leaf.source.instance_path);
        const auto frames=source_frames(live,id,path,leaf.pattern);
        const document::PartDocument* document{};
        if(const auto* opened=live.open_part(leaf.source.source_document_id))document=&opened->session.document();
        else document=cached_source_labels(live,id,path);
        for(const auto& body:resulting_bodies(leaf.body)) {
            auto source=leaf.source;source.body_id=body;std::string name;
            if(document) {
                if(const auto* authored=document->body_history.find(body))name=authored->name;
                else if(const auto* operation=document->body_history.find_boolean(body))name=operation->name;
            }
            result.push_back({std::move(source),leaf.name,std::move(name),
                place_body(leaf.body->body_outputs.at(body),path,frames)});
        }
    }
    return result;
}
AssemblyFemSources read_assembly_fem_sources(const Workspace& live,const std::string& id,const assembly::FemStudy& study) {
    assembly::validate_fem_study(study);
    const auto* state=live.open_assembly(id);if(!state)unavailable();
    const auto leaves=published_leaves(state->session.document());
    std::map<std::string,CurrentPart> parts;
    AssemblyFemSources result;
    for(const auto& selected:study.sources) {
        const auto leaf=std::ranges::find_if(leaves,[&](const auto& value) {
            return value.source.instance_path==selected.instance_path&&value.source.source_document_id==selected.source_document_id;
        });
        if(leaf==leaves.end()||!leaf->available)unavailable();
        // A whole Part must never silently omit a failed/missing final Body.
        // An explicitly selected unaffected Body remains independently usable.
        if(selected.body_id.empty()&&(!leaf->body->calculation_errors.empty()||
                resulting_bodies(leaf->body)!=leaf->body->kernel_compound_bodies))unavailable();
        auto current=parts.find(selected.source_document_id);
        if(current==parts.end())current=parts.emplace(selected.source_document_id,current_part(live,id,selected)).first;
        const auto& part=current->second;const auto available=resulting_bodies(leaf->body);
        auto bodies=selected.body_id.empty()?available:std::vector<std::string>{selected.body_id};
        if(bodies.empty())unavailable();
        if(selected.body_id.empty()&&available!=resulting_bodies(part.result))stale();
        const auto path=assembly::InstancePath::decode(selected.instance_path);
        const auto frames=source_frames(live,id,path,leaf->pattern);
        if(!leaf->pattern)validate_nested_placements(live,id,path,frames);
        for(const auto& body:bodies) {
            if(std::ranges::find(available,body)==available.end())unavailable();
            const auto found=part.result->body_outputs.find(body);
            const auto* authored=part.document.body_history.find(body);
            const auto* boolean=part.document.body_history.find_boolean(body);
            if((authored&&authored->suppressed)||(boolean&&boolean->suppressed)||(!authored&&!boolean))stale();
            const auto local=leaf->body->body_outputs.at(body);
            if(found==part.result->body_outputs.end()||!same_geometry(local,found->second))stale();
            auto source=selected;source.body_id=body;
            auto placed=place_body(local,path,frames);
            result.bodies.push_back({std::move(source),local,std::move(placed),
                document::body_material(part.document,body),frames});
        }
    }
    std::vector<kernel::BodySnapshot> placed;for(const auto& body:result.bodies)placed.push_back(body.placed);
    const auto& doc=state->session.document();
    for(const auto& selected:study.welds) {
        const auto it=std::ranges::find(doc.welds,selected.weld_id,&assembly::Weld::id);
        if(it==doc.welds.end()||!doc.history_visible(it->id)||it->suppressed||!it->calculated()||!it->route)
            throw std::invalid_argument("The selected weld is unavailable. Repair it or clear it in the FEM study.");
        if(selected.spot!=it->definition.resistance()||selected.material!=it->definition.material)
            throw std::invalid_argument("The weld material changed. Select the weld again in FEM properties.");
        const auto supports=fem_weld_supports(study,*it,result.bodies,
            [](const auto& body)->const kernel::BodyResult&{return body.local.get();});
        if(it->definition.is_spot()) {
            if(it->removed())unavailable();
            result.welds.push_back({selected,it->definition,{},supports,{},it->spots});
            if(it->trimmed_spots)result.welds.back().patches=*it->trimmed_spots;
            continue;
        }
        if(it->removed())unavailable();
        if(it->trimmed_solid||it->definition.limited()||it->definition.is_seam()||it->definition.to_rim||it->definition.is_flare()||it->route->angle>0||it->route->radii[1]>0||!it->definition.continuation.empty()) {
            auto patches=weld_contact_patches(doc,*it);
            if(patches.empty())unavailable();
            result.welds.push_back({selected,it->definition,it->solid.value_or(kernel::BodySnapshot{}),supports,{},{},
                std::move(patches),it->interface_only,it->seam_patch});
            if(it->solid)placed.push_back(*it->solid);
            continue;
        }
        auto contacts=weld_contacts(*it);
        if(contacts.empty())unavailable();
        result.welds.push_back({selected,it->definition,*it->solid,supports,std::move(contacts)});
        placed.push_back(*it->solid);
    }
    result.aggregate=assembly_fem_aggregate(placed);result.aggregate.source_fingerprint=study.id;
    return result;
}
bool assembly_fem_sources_current(const Workspace& live,const std::string& id,const assembly::FemStudy& study,const AssemblyFemSources& cached) {
    const auto* state=live.open_assembly(id);if(!state)return false;
    try {
        const auto leaves=published_leaves(state->session.document());std::size_t count=0;
        for(const auto& selected:study.sources) {
            const auto leaf=std::ranges::find_if(leaves,[&](const auto& value){return value.source.instance_path==selected.instance_path&&value.source.source_document_id==selected.source_document_id;});
            if(leaf==leaves.end()||!leaf->available)return false;
            const auto ids=selected.body_id.empty()?resulting_bodies(leaf->body):std::vector{selected.body_id};
            if(selected.body_id.empty()&&(!leaf->body->calculation_errors.empty()||ids!=leaf->body->kernel_compound_bodies))return false;
            const auto path=assembly::InstancePath::decode(selected.instance_path);const auto frames=source_frames(live,id,path,leaf->pattern);
            if(!leaf->pattern)validate_nested_placements(live,id,path,frames,false);
            const auto* open=live.open_part(selected.source_document_id);
            if(open&&open->session.calculated_boundaries().empty())return false;
            if(open&&selected.body_id.empty()&&resulting_bodies(open->session.calculated_boundaries().back())!=ids)return false;
            for(const auto& body:ids) {
                if(count>=cached.bodies.size())return false;const auto& previous=cached.bodies[count++];
                auto expected=selected;expected.body_id=body;
                const auto found=leaf->body->body_outputs.find(body);
                if(previous.source!=expected||previous.occurrence_frames!=frames||found==leaf->body->body_outputs.end()||!same_geometry(previous.local,found->second))return false;
                if(open) {
                    const auto& output=open->session.calculated_boundaries().back().body_outputs;const auto current=output.find(body);
                    if(current==output.end()||!same_geometry(previous.local,current->second))return false;
                }
            }
        }
        if(count!=cached.bodies.size()||study.welds.size()!=cached.welds.size())return false;
        const auto& doc=state->session.document();
        for(std::size_t i=0;i<study.welds.size();++i) {
            const auto& previous=cached.welds[i];
            const auto& selected=study.welds[i];
            if(previous.selection!=selected)return false;
            const auto it=std::ranges::find(doc.welds,selected.weld_id,&assembly::Weld::id);
            if(it==doc.welds.end()||!doc.history_visible(it->id)||it->suppressed||!it->calculated()||!it->route||
               it->definition!=previous.definition||it->spots!=previous.spots||
               it->interface_only!=previous.interface_only||it->seam_patch!=previous.seam_patch||
               (!selected.spot&&!it->interface_only&&(!it->solid||!same_geometry(*it->solid,previous.solid))))return false;
        }
        return true;
    }catch(const std::invalid_argument&){return false;}
}
document::MaterialData assembly_fem_current_material(const Workspace& live,const AssemblyFemSourceBody& source) {
    if(const auto* opened=live.open_part(source.source.source_document_id)) {
        return document::body_material(opened->session.document(),source.source.body_id);
    }
    return source.material;
}
}
