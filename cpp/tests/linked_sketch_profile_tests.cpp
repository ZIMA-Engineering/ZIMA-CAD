#include <zima/document/part_document.hpp>
#include <zima/document/document_session.hpp>
#include <zima/document/feature_serialization.hpp>
#include <zima/document/file_relocation.hpp>
#include <zima/assembly/assembly_session.hpp>
#include <zima/workspace/linked_sketch_profiles.hpp>
#include <zima/workspace/document_dependencies.hpp>
#include <zima/sketcher/profile_transfer.hpp>
#include <nlohmann/json.hpp>
#include <iostream>

using namespace zima;
namespace {
void check(bool value,const char* text) {if(!value)throw std::runtime_error(text);}
template<class Action> void rejected(Action action) {
    bool failed=false;try{action();}catch(const std::exception&){failed=true;}
    check(failed,"Invalid linked Sketch was accepted");
}
document::PartDocument make_part() {
    auto part=document::PartDocument::create_default();
    document::BodyHistoryGraph graph;static_cast<void>(graph.create_body("Profiles"));
    part.set_body_history(graph);return part;
}
std::string add_profile(document::PartDocument& part,unsigned plane) {
    auto sketch=sketcher::Sketch::create_default();
    sketch.plane=static_cast<sketcher::SketchPlane>(plane);sketch.plane_auto=false;
    static_cast<void>(sketch.add_circle(9,-7,4));
    auto feature=document::PartDocument::create_feature_container(sketch.id);
    feature.feature.type=document::FeatureType::Sketch;
    feature.placement.x=11;feature.placement.y=-13;feature.placement.z=17;
    sketch.owner_container_id=feature.id;
    auto graph=part.body_history;graph.insert({document::PartHistoryKind::Feature,feature.id});
    part.sketches.push_back(sketch);part.history.push_back(feature);part.set_body_history(graph);
    part.resolve_constructions();return feature.id;
}
sketcher::Sketch& profile(document::PartDocument& part,const std::string& feature) {
    return *std::ranges::find(part.sketches,part.find_container(feature)->feature.sketch_id,&sketcher::Sketch::id);
}
void link(document::PartDocument& target,const std::string& feature,const document::PartDocument& source,
        const std::string& source_feature,const std::filesystem::path& file={}) {
    auto& p=target.find_container(feature)->feature;
    document::LinkedSketchSource binding;
    binding.document_id=source.document_id;binding.sketch_id=source.find_container(source_feature)->feature.sketch_id;
    binding.source_file=file;
    if(source.document_id!=target.document_id) {
        binding.context_assembly_id="assembly-context";
        binding.dependent_instance_path="dependent-occurrence";binding.source_instance_path="source-occurrence";
    }
    p.profile_source=document::ProfileSource::Internal;p.linked_sketch=std::move(binding);
}
void change_radius(document::PartDocument& part,const std::string& feature,double radius) {
    auto& sketch=profile(part,feature);auto dimension=sketch.create_circle_radius_dimension(sketch.circles.front().id);
    for(const auto& existing:sketch.dimensions)if(existing.geometry_id==dimension.geometry_id&&existing.kind==dimension.kind)dimension.id=existing.id;
    dimension.value=radius;dimension.driving=true;sketch.apply_dimension(dimension);
}
void native_local() {
    for(unsigned a=0;a<3;++a)for(unsigned b=0;b<3;++b) {
        auto part=make_part();const auto source=add_profile(part,a),target=add_profile(part,b),last=add_profile(part,(b+1)%3);
        link(part,target,part,source);link(part,last,part,target);
        const auto initial=profile(part,target);const auto source_before=profile(part,source).serialized();
        check(document::refresh_linked_sketch_profiles(part),"Initial link did not publish the source");
        check(profile(part,source).serialized()==source_before,"Refresh edited its source");
        check(profile(part,target).id==initial.id&&profile(part,target).normal()==initial.normal()&&
            profile(part,target).world_point(0,0)==initial.world_point(0,0),"Linked refresh replaced the target frame or identity");
        check(profile(part,target).circles==profile(part,source).circles,"Link changed native curve identity");
        check(!document::refresh_linked_sketch_profiles(part),"Unchanged source changed the linked profile");
        for(double radius:{8.,3.,5.}) {
            change_radius(part,source,radius);check(document::refresh_linked_sketch_profiles(part),"Source edit did not propagate");
            check(profile(part,last).circles==profile(part,source).circles,"Local linked chain used a stale source");
        }
        const auto saved=part.serialized();auto reopened=document::PartDocument::from_serialized(saved);
        check(reopened.find_container(target)->feature==part.find_container(target)->feature,"Native link did not round-trip");
        const auto copied_id=document::PartDocument::create_default().document_id;
        auto copied=document::PartDocument::from_serialized(part.serialized({},
            {copied_id,std::filesystem::path("original.prtz"),std::filesystem::path("copy.prtz")}));
        check(copied.find_container(target)->feature.linked_sketch->document_id==copied_id&&
            copied.find_container(last)->feature.linked_sketch->document_id==copied_id,"Document copy retained local links to its original document");
        change_radius(copied,source,6.);check(document::refresh_linked_sketch_profiles(copied)&&
            profile(copied,last).circles.front().radius==6.&&profile(part,last).circles.front().radius==5.,"Copied local chain changed its original source");
        document::DocumentSession session(part);auto detached=part;
        detached.find_container(target)->feature.linked_sketch.reset();
        detached.find_container(target)->feature.profile_source=document::ProfileSource::Internal;
        session.commit_metadata(detached);check(session.undo()&&session.document().find_container(target)->feature.linked_sketch.has_value(),"Undo lost source binding");
        check(session.redo()&&!session.document().find_container(target)->feature.linked_sketch,"Redo did not detach source binding");
        const auto retained=profile(part,target).serialized();
        part.find_container(source)->suppressed=true;
        check(document::refresh_linked_sketch_profiles(part)&&!part.find_container(target)->feature.linked_sketch->available&&
            !part.find_container(last)->feature.linked_sketch->available,"Suppression did not invalidate the linked chain");
        check(profile(part,target).serialized()==retained,"Source loss moved or erased the retained profile");
        part.find_container(source)->suppressed=false;document::refresh_linked_sketch_profiles(part);
        check(part.find_container(last)->feature.linked_sketch->available,"Source recovery did not repair the chain");
        auto invalid=part;link(invalid,source,invalid,last);rejected([&]{document::validate_linked_sketch_sources(invalid);});
        invalid=part;invalid.find_container(target)->feature.linked_sketch->sketch_id=profile(invalid,target).id;
        rejected([&]{document::validate_linked_sketch_sources(invalid);});
    }
}
void native_external() {
    auto source=make_part(),target=make_part();const auto from=add_profile(source,0),to=add_profile(target,1);
    const auto directory=std::filesystem::temp_directory_path()/("zima-linked-sketch-"+target.document_id);
    std::filesystem::create_directories(directory);const auto file=directory/"source.prtz",target_file=directory/"target.prtz";
    source.save(file);link(target,to,source,from,file);
    workspace::Workspace live;live.add_part(source,{},file);live.add_part(target,{},target_file);
    auto unsaved=source;change_radius(unsaved,from,7);
    live.open_part(source.document_id)->session.commit_metadata(std::move(unsaved));
    const auto source_before=live.open_part(source.document_id)->session.document().serialized();
    check(workspace::refresh_linked_sketch_profiles(live,target),"Open unsaved source did not refresh the target");
    check(profile(target,to).circles==live.open_part(source.document_id)->session.document().sketches.front().circles,"Refresh read the stale saved source");
    check(live.open_part(source.document_id)->session.document().serialized()==source_before,"Refresh modified the source document");
    check(!workspace::refresh_linked_sketch_profiles(live,target),"Unchanged linked refresh changed native data");
    target.save(target_file);auto reopened=document::PartDocument::load(target_file);
    check(profile(reopened,to).serialized()==profile(target,to).serialized(),"Standalone reopen lost retained profile");
    const auto copy_file=directory/"copy.prtz";const auto copy_id=document::PartDocument::create_default().document_id;
    target.save(copy_file,{},document::DocumentCopyIdentity{copy_id,target_file,copy_file});
    const auto copied=document::PartDocument::load(copy_file);
    check(copied.document_id==copy_id&&copied.find_container(to)->feature.linked_sketch==target.find_container(to)->feature.linked_sketch,
        "Native document copy changed an external linked source");
    std::filesystem::remove(copy_file);
    static_cast<void>(live.remove(source.document_id));
    check(workspace::refresh_linked_sketch_profiles(live,target),"Closed native source was not read");
    check(profile(target,to).circles==profile(source,from).circles,"Closed source did not use its saved geometry");
    const auto retained=profile(target,to).serialized();std::filesystem::remove(file);
    check(workspace::refresh_linked_sketch_profiles(live,target)&&!target.find_container(to)->feature.linked_sketch->available,"Missing source remained resolved");
    check(profile(target,to).serialized()==retained,"Missing source changed the last valid profile");
    target.find_container(to)->feature.type=document::FeatureType::Modeling;
    rejected([&]{static_cast<void>(target.kernel_operations());});
    source.save(file);check(workspace::refresh_linked_sketch_profiles(live,target)&&target.find_container(to)->feature.linked_sketch->available,"Native source repair failed");
    auto cyclic=source;link(cyclic,from,target,to,target_file);
    live.add_part(cyclic,{},file);rejected([&]{workspace::refresh_linked_sketch_profiles(live,target);});
    std::filesystem::remove(file);std::filesystem::remove(target_file);std::filesystem::remove(directory);
}
assembly::AssemblyDocument assembly_profiles(const document::PartDocument& part) {
    auto result=assembly::AssemblyDocument::create_default();result.document_id=part.document_id;
    result.sketches=part.sketches;
    for(auto feature:part.history) {
        feature.combine_mode=document::CombineMode::Subtract;
        result.cuts.push_back({feature,{}});
        result.insert_history_entry(assembly::AssemblyDocument::HistoryKind::Cut,feature.id);
    }
    result.synchronize_history();return result;
}
void native_assembly() {
    auto original=make_part();const auto first=add_profile(original,0),second=add_profile(original,1);
    link(original,second,original,first);auto local=assembly_profiles(original);
    workspace::Workspace live;
    check(workspace::refresh_linked_sketch_profiles(live,local),"Local Assembly Sketch link did not refresh");
    check(!workspace::refresh_linked_sketch_profiles(live,local),"Unchanged Assembly link changed native data");
    local.validate_sketch_containers();
    check(assembly::AssemblyDocument::from_serialized(local.serialized()).sketches.back().serialized()==local.sketches.back().serialized(),"Assembly link native roundtrip failed");
    auto source=make_part();const auto source_id=add_profile(source,2);
    const auto directory=std::filesystem::temp_directory_path()/("zima-linked-assembly-"+local.document_id);
    std::filesystem::create_directories(directory);const auto source_file=directory/"source.prtz",target_file=directory/"target.asmz";
    source.save(source_file);
    auto carrier=local.feature_document();link(carrier,second,source,source_id,source_file);
    auto& binding=*carrier.find_container(second)->feature.linked_sketch;
    binding.context_assembly_id=local.document_id;binding.dependent_instance_path.clear();
    local.find_cut(second)->definition=*carrier.find_container(second);
    live.add_part(source,{},source_file);live.add_assembly(local,target_file);
    check(workspace::refresh_linked_sketch_profiles(live,local),"Root Assembly cannot consume a Part Sketch");
    local.save(target_file);
    const auto reopened=assembly::AssemblyDocument::load(target_file,{},false);
    check(reopened.find_cut(second)->definition.feature.linked_sketch==local.find_cut(second)->definition.feature.linked_sketch,"Saved Assembly lost its source context");
    const auto retained=local.sketches.back().serialized();static_cast<void>(live.remove(source.document_id));std::filesystem::remove(source_file);
    check(workspace::refresh_linked_sketch_profiles(live,local)&&!local.find_cut(second)->definition.feature.linked_sketch->available,"Assembly did not retain an unavailable source");
    check(local.sketches.back().serialized()==retained,"Missing Assembly source changed the retained profile");
    source.save(source_file);check(workspace::refresh_linked_sketch_profiles(live,local),"Assembly link did not repair");
    // Closed Assembly sources use only native authored Sketch definitions.
    auto independent=make_part();const auto independent_id=add_profile(independent,0);
    const auto source_carrier=local.feature_document();link(independent,independent_id,source_carrier,first,target_file);
    static_cast<void>(live.remove(local.document_id));
    check(workspace::refresh_linked_sketch_profiles(live,independent),"Closed Assembly Sketch source was not read");
    check(profile(independent,independent_id).circles==profile(original,first).circles,"Closed Assembly source changed exact geometry");
    auto cycle=source;link(cycle,source_id,source_carrier,second,target_file);
    live.add_part(cycle,{},source_file);rejected([&]{workspace::refresh_linked_sketch_profiles(live,independent);});
    std::filesystem::remove(source_file);std::filesystem::remove(target_file);std::filesystem::remove(directory);
}
void native_relocation() {
    auto source=make_part();const auto from=add_profile(source,0);
    auto target=make_part();const auto to=add_profile(target,1);
    const auto root=std::filesystem::temp_directory_path();
    const auto old_file=root/"linked-source.prtz",new_file=root/"renamed-linked-source.prtz";
    link(target,to,source,from,old_file);
    const std::array moves{document::FileRelocation{source.document_id,old_file,new_file}};
    document::DocumentSession part(target);auto changed=target;changed.user_parameters["EDIT"]="1";
    part.commit_metadata(changed);changed.user_parameters["EDIT"]="2";part.commit_metadata(changed);
    check(part.undo(),"Part relocation Undo fixture failed");const auto revision=part.revision();
    part.rebase_native_files(moves);
    const auto part_link=[&]{return part.document().find_container(to)->feature.linked_sketch->source_file;};
    check(part.revision()==revision&&part_link()==new_file,"Part relocation omitted the linked Sketch or changed history");
    check(part.undo()&&part_link()==new_file&&part.redo()&&part_link()==new_file&&part.redo()&&part_link()==new_file,
        "Part Undo/Redo restored an obsolete linked Sketch path");
    assembly::AssemblySession assembly(assembly_profiles(target));
    auto group=assembly.document();group.name="first edit";assembly.commit(group);group.name="second edit";assembly.commit(group);
    check(assembly.undo(),"Assembly relocation Undo fixture failed");const auto assembly_revision=assembly.revision();
    assembly.rebase_native_files(moves,root/"target.asmz");
    const auto assembly_link=[&]{return assembly.document().find_cut(to)->definition.feature.linked_sketch->source_file;};
    check(assembly.revision()==assembly_revision&&assembly_link()==new_file,"Assembly relocation omitted the linked Sketch or changed history");
    check(assembly.undo()&&assembly_link()==new_file&&assembly.redo()&&assembly_link()==new_file&&assembly.redo()&&assembly_link()==new_file,
        "Assembly Undo/Redo restored an obsolete linked Sketch path");
}
}
#include "linked_sketch_owned_verification.inc"
int main() {
    try {native_local();native_external();native_assembly();native_relocation();native_owned_profiles();std::cout<<"Linked Sketch profiles: Part/Assembly local frame matrix, owned Surface/Loft, native chain edits, source loss/repair, standalone reopening, Undo/Redo, relocation and document cycles passed\n";return 0;}
    catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
