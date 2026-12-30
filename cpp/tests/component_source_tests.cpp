#include "profile_command_fixture.hpp"
#include <zima/command_host/host.hpp>
#include <zima/workspace/component_source_operations.hpp>
#include <zima/workspace/local_component_copy.hpp>
#include <zima/workspace/native_documents.hpp>
#include <zima/workspace/model_calculation.hpp>
#include <zima/workspace/sketch_properties.hpp>
#include <zima/assembly/physical_properties.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <zima/document/component_source.hpp>
#include <chrono>
#include <iostream>
#include <cmath>
using namespace zima;using commands::Json;namespace fs=std::filesystem;
namespace {
void require(bool yes,const char* message){if(!yes)throw std::runtime_error(message);}
commands::Result run(command_host::Host& host,const char* name,Json args=Json::object()) {
    auto result=host.execute({{"command",name},{"arguments",std::move(args)}});if(!result.ok)throw std::runtime_error(std::string(name)+": "+result.code+": "+result.message);return result;
}
void verify_local_copy(const fs::path& dir,const assembly::AssemblyDocument& middle,const assembly::AssemblyDocument& root) {
    const auto project=dir/"project";fs::create_directory(project);
    const auto file=project/"local.asmz";
    auto project_doc=root;
    auto repeated=project_doc.components.front();
    repeated.name="Custom occurrence";repeated.occurrence_id="other";repeated.placement.x=127;
    repeated.grounded=true;repeated.visible=false;
    project_doc.components.push_back(repeated);
    auto bolt=middle.components.front();
    project_doc.components.push_back(bolt);
    const auto branch=assembly::InstancePath{}.child(repeated.occurrence_id);
    const auto leaf=branch.child(bolt.occurrence_id);
    const auto direct=assembly::InstancePath{}.child(bolt.occurrence_id);
    assembly::ComponentPlacementReference mate;
    mate.component_reference={assembly::MateReferenceKind::Point,branch,middle.document_id+":origin","origin"};
    mate.target_reference={assembly::MateReferenceKind::Point,direct,bolt.source_document_id+":origin","origin"};
    project_doc.components[1].placement_references.push_back(mate);
    project_doc.save(file);
    const auto original=assembly::AssemblyDocument::load(file);
    const auto middle_file=dir/"source-middle.asmz",part_file=dir/"source-part.prtz";
    const auto stamp=fs::last_write_time(middle_file),part_stamp=fs::last_write_time(part_file);
    workspace::Workspace w;
    const auto parent=project_doc.document_id;
    w.add_assembly(original,file);w.activate(parent);
    const auto choice=workspace::local_copy_target(w,leaf,dir);
    require(choice&&choice->path==branch&&choice->directory==project,"Did not offer the first linked assembly");
    {
        auto wrapper=assembly::AssemblyDocument::create_default();
        const auto local=assembly::AssemblyDocument::create_assembly_occurrence("Local",parent,file,original);
        wrapper.components.push_back(local);
        workspace::Workspace outer;
        outer.add_assembly(wrapper,project/"outer.asmz");outer.activate(wrapper.document_id);
        outer.refresh_source_geometry();
        const auto link=assembly::InstancePath{}.child(local.occurrence_id).child(repeated.occurrence_id);
        const auto proposed=workspace::local_copy_target(outer,link.child(bolt.occurrence_id),dir);
        require(proposed&&proposed->path==link&&proposed->owner==parent&&!outer.open_assembly(parent),
            "Closed local owner hid the external ancestor or was implicitly opened");
    }
    auto& session=w.open_assembly(parent)->session;
    const auto rev=session.revision();
    const auto calculations=kernel::body_calculation_count.load();
    const auto reject=[&](auto task) {
        bool rejected=false;try{task();}catch(const std::exception&){rejected=true;}
        require(rejected,"A forbidden relink was accepted");
    };
    {
        auto other=w;
        static_cast<void>(workspace::activate_component_source(other,parent,branch));
        require(workspace::local_copy_target(other,leaf,dir)==choice,"Activation bypassed linked owner");
        workspace::LocalCopyTarget forged{leaf,middle.document_id,bolt.source_document_id,project,part_file};
        reject([&]{(void)workspace::copy_and_relink_component(other,forged,dir);});
        require(!other.open_assembly(middle.document_id)->session.can_undo(),"Linked Assembly was edited");
    }
    {
        auto other=w;
        reject([&]{(void)workspace::copy_and_relink_component(other,*choice,dir,[&](auto prepare){
            prepare();auto* current=other.open_assembly(parent);auto changed=current->session.document();
            changed.components.back().placement.y=22;current->session.commit(std::move(changed));
        });});
        require(other.open_assembly(parent)->session.document().components.back().placement.y==22,"Stale command replaced another edit");
    }
    {
        auto blocked=w;
        blocked.part_write_error=[&](const fs::path& path)->std::string {
            return path==file?"The destination is read-only or protected.":"";
        };
        require(!workspace::local_copy_target(blocked,leaf,dir),"Protected owner offered a local copy");
        reject([&]{(void)workspace::copy_and_relink_component(blocked,*choice,dir);});
        blocked.part_write_error={};
        const auto missing=dir/"missing-test.asmz";
        auto incomplete=middle;
        incomplete.components.front().source_path=dir/"missing-test.prtz";
        incomplete.save(missing);
        auto changed=original;
        for(auto& c:changed.components)if(c.source_document_id==middle.document_id)c.source_path=missing;
        blocked.open_assembly(parent)->session.commit(std::move(changed));
        const auto unavailable=workspace::local_copy_target(blocked,branch,dir);
        require(unavailable.has_value(),"Missing-source fixture was not eligible");
        reject([&]{(void)workspace::copy_and_relink_component(blocked,*unavailable,dir);});
        require(!fs::exists(project/missing.filename()),"Missing child published an incomplete Assembly");
    }
    const auto occupied=project/part_file.filename();
    reject([&]{(void)workspace::copy_and_relink_component(w,*choice,dir,[&](auto prepare){
        prepare();fs::copy_file(part_file,occupied);
    });});
    require(fs::exists(occupied)&&!fs::exists(project/middle_file.filename())&&session.revision()==rev,
        "An interrupted publication overwrote a file or published some of the copy");
    w.part_write_error=[&](const fs::path& path)->std::string {
        return path.parent_path()==dir?"The destination is read-only or protected.":"";
    };
    const auto result=workspace::copy_and_relink_component(w,*choice,dir);
    const auto& copied=session.document();
    const auto& first=copied.components.front();const auto& second=copied.components.at(1);
    require(result==project/middle_file.filename()&&first.source_document_id!=middle.document_id&&
        first.source_document_id==second.source_document_id&&first.source_path==result&&second.source_path==result&&
        first.occurrence_id==original.components[0].occurrence_id&&second.occurrence_id==repeated.occurrence_id&&
        second.name==repeated.name&&second.placement.x==127&&!second.visible&&second.grounded,
        "Repeated subassembly, placement or occurrence metadata changed");
    const auto group=assembly::AssemblyDocument::load(result);
    const auto& child=group.components.front();
    require(!child.source_missing&&child.source_document_id!=bolt.source_document_id&&
        child.source_document_id==first.nested_snapshot.front().source_document_id&&
        fs::equivalent(project/child.source_path,project/"source-part_2.prtz")&&
        copied.components.back().source_document_id==bolt.source_document_id&&
        document::PartDocument::load(occupied).document_id==bolt.source_document_id,
        "Subassembly did not own an isolated local link or overwrote an unrelated file");
    const auto& row=second.placement_references.front();
    require(row.component_reference.owner_id==first.source_document_id+":origin"&&row.target_reference==mate.target_reference,
        "Origin ownership leaked into a different branch");
    require(!workspace::local_copy_target(w,branch,dir)&&session.undo()&&!session.can_undo()&&
        session.document().components.front().source_document_id==middle.document_id&&session.redo(),
        "Local copy did not use a single history entry");
    const auto part=workspace::local_copy_target(w,direct,dir);
    require(part&&workspace::copy_and_relink_component(w,*part,dir)==project/"source-part_3.prtz",
        "Direct link collided with the previously copied branch");
    session.document().save(file);
    const auto reopened=assembly::AssemblyDocument::load(file);
    require(!reopened.components.front().source_missing&&!reopened.components.back().source_missing&&
        reopened.components[1].placement_references.front().target_reference.owner_id==reopened.components.back().source_document_id+":origin"&&
        fs::last_write_time(middle_file)==stamp&&fs::last_write_time(part_file)==part_stamp&&
        assembly::AssemblyDocument::load(middle_file).components.front().source_document_id==bolt.source_document_id&&
        kernel::body_calculation_count.load()==calculations,"Copy changed originals, lost references or calculated geometry");
    std::cout<<"Local copy, linked-owner guard, shared occurrences, collision, delayed edit, history and reopen passed\n";
}
void verify(const kernel::OcctKernel& kernel,fs::path dir) {
    {
        auto part=document::PartDocument::create_default();
        if(part.body_history.bodies().empty())static_cast<void>(part.body_history.create_body("Material"));
        auto sketch=sketcher::Sketch::create_default();
        auto owner=document::PartDocument::create_feature_container(sketch.id);
        owner.feature.type=document::FeatureType::Sketch;
        sketch.owner_container_id=owner.id;
        static_cast<void>(sketch.add_segment(2,3,7,11));
        part.sketches.push_back(sketch);part.history.push_back(owner);
        part.insert_history_entry(document::PartHistoryKind::Feature,owner.id);
        const auto count=[&](const auto& edges) {
            return std::ranges::count_if(edges,[&](const auto& edge) {
                return edge.reference.owner_id==sketch.id && edge.reference.semantic_key.starts_with("segment:");
            });
        };
        const auto packet=document::component_source(part,{}).mesh;
        require(count(packet.edges)==1 && count(packet.original_references.edges)==
            count(part.sketch_placement_reference_geometry().edges),"Passive Feature Sketch duplicated or lost its native profile");
        part.sketches.front().suppressed=true;
        require(!count(document::component_source(part,{}).mesh.edges),"Passive suppressed Sketch became visible");
        part.sketches.front().suppressed=false;
        part.history.front().feature.type=document::FeatureType::Modeling;
        part.history.front().feature.sides[0].operation=document::FeatureSideOperation::Extrusion;
        require(!count(document::component_source(part,{}).mesh.edges),"Passive material feature exposed an internal profile");
    }
    {
        kernel::ViewerMesh material,suffix;
        auto& original=material.original_references;
        kernel::FaceReference face{"body","exact-face","nested/part"};
        face.surface=std::make_shared<const kernel::SurfaceGeometry>();face.measured_area=12.;
        original.vertices={{0,0,0},{6,0,0},{0,4,0}};
        original.triangles={0,1,2};original.triangle_references.append_repeated(1,face);
        const auto snapshot=original.triangle_references;
        document::append_component_mesh(material,suffix);
        require(original.triangle_references.indexed()&&original.triangle_references.storage_identity()==snapshot.storage_identity(),
            "Empty annotations detached the material face records");
        suffix.original_references=original;
        suffix.original_references.triangle_references.transform_records([](auto& ref){ref.measured_area=17.;ref.surface_result=true;});
        document::append_component_mesh(material,suffix);
        require(original.triangle_references.indexed()&&original.triangles==std::vector<std::uint32_t>{0,1,2,3,4,5}&&
            kernel::SameFaceReferenceRecord{}(std::as_const(original.triangle_references)[0],snapshot[0])&&
            kernel::SameFaceReferenceRecord{}(std::as_const(original.triangle_references)[1],std::as_const(suffix.original_references.triangle_references)[0]),
            "Component annotation append changed coordinates, exact supports or per-face metadata");
    }
    workspace::Workspace live;command_host::Options options;options.settings=[] {return command_host::Settings{{fs::absolute("config/templates"),"START_PART_mm.prtz","START_ASSEMBLY_mm.asmz","Body"},{}};};
    command_host::Host host(live,kernel,dir,options);run(host,"new",{{"type","part"},{"name","source-part"}});const auto part_id=live.active_document_id();
    const auto box=zima::test::rectangular_commands([&](const char* n,commands::Json a){return run(host,n,std::move(a));},{{"length_mm","10"},{"width_mm","20"},{"height_mm","30"}}).data.at("container").get<std::string>();run(host,"save");
    run(host,"new",{{"type","assembly"},{"name","source-middle"}});const auto middle_id=live.active_document_id();const auto leaf=run(host,"component.insert",{{"source",part_id}}).data.at("occurrence").get<std::string>();run(host,"save");
    run(host,"new",{{"type","assembly"},{"name","source-top"}});const auto top=live.active_document_id();const auto root=run(host,"component.insert",{{"source",middle_id}}).data.at("occurrence").get<std::string>();run(host,"save");
    verify_local_copy(dir,live.open_assembly(middle_id)->session.document(),live.open_assembly(top)->session.document());
    const auto path=assembly::InstancePath{}.child(root).child(leaf);
    run(host,"close",{{"document",part_id}});run(host,"close",{{"document",middle_id}});
    const auto revision=live.open_assembly(top)->session.revision();
    live.refresh_source_geometry();
    const auto calculations=kernel::body_calculation_count.load();
    {
        // Opening an already displayed subassembly must promote its authored
        // definition and preserve the parent's exact current source packet.
        auto cached=live;
        const auto middle_path=assembly::InstancePath{}.child(root);
        const auto original=cached.open_assembly(top)->session.document().components.front().calculated_source;
        const auto generation=cached.open_assembly(top)->session.data_generation();
        const auto authored=cached.open_assembly(top)->session.authored_generation();
        cached.file_reservation=[](const auto&){throw std::runtime_error("test Assembly reservation refused");};
        bool rejected=false;
        try{static_cast<void>(workspace::open_component_source(cached,top,middle_path));}
        catch(const std::runtime_error&){rejected=true;}
        require(rejected&&!cached.open_assembly(middle_id),"Cached Assembly bypassed file reservation");
        cached.file_reservation={};
        for(int repeat=0;repeat<3;++repeat) {
            bool read=false;
            const auto opened=workspace::open_component_source(cached,top,middle_path,[&](auto load){read=true;load();});
            require(opened.opened&&!read&&cached.active_document_id()==top&&cached.displayed_document_id()==top,
                "Hydrated Assembly opening reread native data or changed context");
            cached.refresh_source_geometry();
            require(cached.open_assembly(top)->session.data_generation()==generation&&
                cached.open_assembly(top)->session.document().components.front().calculated_source.shares_with(original),
                "Opening an unchanged Assembly replaced the parent source packet");
            require(!cached.open_assembly(middle_id)->session.is_dirty()&&!cached.open_assembly(middle_id)->session.can_undo(),
                "Promoting an Assembly created an authored transaction");
            require(cached.remove(middle_id),"Cannot close promoted Assembly");cached.refresh_source_geometry();
            require(cached.open_assembly(top)->session.data_generation()==generation&&
                cached.open_assembly(top)->session.document().components.front().calculated_source.shares_with(original),
                "Closing an unchanged Assembly replaced the parent source packet");
        }
        static_cast<void>(workspace::open_component_source(cached,top,middle_path));
        auto moved=cached.open_assembly(middle_id)->session.document();
        moved.components.front().placement.x+=25;
        cached.open_assembly(middle_id)->session.commit(std::move(moved));
        cached.refresh_source_geometry();
        const auto& changed=cached.open_assembly(top)->session.document().components.front();
        require(!changed.calculated_source.shares_with(original)&&changed.nested_snapshot.front().placement.x==25,
            "Promoted Assembly ignored a current unsaved child placement");
        require(!original->mesh.vertices.empty()&&changed.calculated_source->mesh.vertices.size()==original->mesh.vertices.size()&&
            std::abs(changed.calculated_source->mesh.vertices.front().x-original->mesh.vertices.front().x-25)<1e-9&&
            changed.calculated_source->mesh.triangles==original->mesh.triangles,
            "Promoted Assembly changed topology or failed to display the exact child translation");
        require(cached.open_assembly(middle_id)->session.undo(),"Promoted Assembly Undo failed");cached.refresh_source_geometry();
        require(cached.open_assembly(top)->session.document().components.front().nested_snapshot.front().placement.x==0,
            "Promoted Assembly Undo retained an obsolete child placement");
        require(cached.remove(middle_id),"Cannot close edited Assembly");
        cached.refresh_source_geometry();
        require(cached.open_assembly(top)->session.document().components.front().calculated_source.shares_with(original)&&
                cached.open_assembly(top)->session.authored_generation()==authored,
            "Discard lost the exact on-disk Assembly packet or changed the parent's authored definition");
        static_cast<void>(workspace::open_component_source(cached,top,middle_path));
        auto renamed=cached.open_assembly(middle_id)->session.document();
        renamed.name="Private discarded name";
        cached.open_assembly(middle_id)->session.commit(std::move(renamed));cached.refresh_source_geometry();
        require(cached.open_assembly(top)->session.document().components.front().source_name=="Private discarded name",
            "Retaining the disk checkpoint hid an unsaved source name");
        require(cached.remove(middle_id),"Cannot discard renamed source");cached.refresh_source_geometry();
        require(cached.open_assembly(top)->session.document().components.front().calculated_source.shares_with(original)&&
                cached.open_assembly(top)->session.authored_generation()==authored,
            "Discarded source metadata did not restore the validated original packet");
        auto authored_copy=cached.open_assembly(top)->session;
        const auto before_authored=authored_copy.authored_generation();
        authored_copy.commit(authored_copy.document());
        require(authored_copy.authored_generation()>before_authored,"Authored commit did not invalidate retained scene evidence");
        const auto after_commit=authored_copy.authored_generation();
        require(authored_copy.undo()&&authored_copy.authored_generation()>after_commit,
            "Authored Undo did not invalidate retained scene evidence");
        const auto file=dir/"source-middle.asmz",backup=dir/"middle-cache-backup.asmz";
        const auto modified=fs::last_write_time(file);fs::copy_file(file,backup);
        auto disk=assembly::AssemblyDocument::load(file);disk.name="Newer native Assembly";disk.save(file);
        fs::last_write_time(file,modified+std::chrono::seconds(2));
        bool reread=false;
        static_cast<void>(workspace::open_component_source(cached,top,middle_path,[&](auto load){reread=true;load();}));
        require(reread&&cached.open_assembly(middle_id)->session.document().name==disk.name,
            "Changed Assembly file reused an obsolete hydrated definition");
        fs::copy_file(backup,file,fs::copy_options::overwrite_existing);fs::last_write_time(file,modified);
        require(kernel::body_calculation_count.load()==calculations,"Opening or editing reference placement calculated material");
    }
    {
        // A closed ancestor must retain its pre-edit packet while a deeper
        // source is open. Refreshing that ancestor must not overwrite the
        // checkpoint with the temporary descendant publication.
        auto deep=live;
        auto outer=assembly::AssemblyDocument::create_default();const auto outer_id=outer.document_id;
        auto inserted=assembly::AssemblyDocument::create_assembly_occurrence("Top",top,dir/"source-top.asmz",
            deep.open_assembly(top)->session.document());
        const auto middle_path=assembly::InstancePath{}.child(inserted.occurrence_id).child(root);
        outer.components.push_back(std::move(inserted));
        deep.add_assembly(std::move(outer),dir/"checkpoint-outer.asmz");
        require(deep.remove(top),"Cannot close intermediate checkpoint source");deep.refresh_source_geometry();
        const auto original=deep.open_assembly(outer_id)->session.document().components.front().calculated_source;
        for(int repeat=0;repeat<2;++repeat) {
            static_cast<void>(workspace::open_component_source(deep,outer_id,middle_path));
            auto edited=deep.open_assembly(middle_id)->session.document();
            edited.components.front().placement.x+=25+repeat;
            deep.open_assembly(middle_id)->session.commit(std::move(edited));deep.refresh_source_geometry();
            const auto changed=deep.open_assembly(outer_id)->session.document().components.front().calculated_source;
            require(!changed.shares_with(original)&&changed->mesh.vertices!=original->mesh.vertices,
                "Closed ancestor hid the current unsaved descendant placement");
            require(deep.remove(middle_id),"Cannot discard deep source edit");deep.refresh_source_geometry();
            require(deep.open_assembly(outer_id)->session.document().components.front().calculated_source.shares_with(original),
                "Closed ancestor overwrote the original source checkpoint during a descendant edit");
        }
    }
    live.file_reservation=[](const auto&){throw std::runtime_error("test reservation refused");};
    bool reservation_rejected=false;
    try {static_cast<void>(workspace::open_component_source(live,top,path));}
    catch(const std::runtime_error&){reservation_rejected=true;}
    require(reservation_rejected&&!live.open_part(part_id),"Cached source bypassed file reservation");
    live.file_reservation={};
    bool cached_read=false;
    auto opened=workspace::open_component_source(live,top,path,[&](auto read){cached_read=true;read();});
    require(!cached_read&&kernel::body_calculation_count.load()==calculations,
        "Hydrated current source was read or calculated again");
    require(opened.opened && opened.document_id==part_id && opened.source_instance_path==path && live.active_document_id()==top && live.displayed_document_id()==top && !live.open_assembly(middle_id),"Nested source open changed context or opened intermediate assemblies");
    require(live.open_assembly(top)->session.revision()==revision && std::abs(live.open_part(part_id)->session.calculated_boundaries().back().volume-6000)<1e-8,"Source open regenerated geometry or parent");
    live.refresh_source_geometry();
    const auto unchanged_generation=live.open_assembly(top)->session.data_generation();
    const auto unchanged_source=live.open_assembly(top)->session.document().components.front().calculated_source;
    for(const bool prior_error:{false,true}) {
        // A standalone annotation must not replace the exact calculated Body
        // snapshots. This identity is stronger than equal tessellation counts.
        auto probe=live;
        auto* part=probe.open_part(part_id);
        if(prior_error) {
            auto boundaries=part->session.calculated_boundaries();
            boundaries.back().calculation_errors[box]="Existing material diagnostic";
            part->session.commit(part->session.document(),std::move(boundaries));
        }
        const auto diagnostics=part->session.calculated_boundaries().back().calculation_errors;
        const auto previous=part->session.calculated_boundaries().back().body_outputs;
        auto owner=document::PartDocument::create_sketch_container();
        auto sketch=sketcher::Sketch::create_default();sketch.owner_container_id=owner.id;
        static_cast<void>(sketch.add_segment(2,3,7,11));
        const auto calculations_before_sketch=kernel::body_calculation_count.load();
        const auto* boundaries_before_sketch=&part->session.calculated_boundaries();
        require(workspace::commit_part_sketch_properties(probe,kernel,part_id,sketch,{},owner),
            "Standalone source Sketch did not commit");
        require(kernel::body_calculation_count.load()==calculations_before_sketch&&
                &part->session.calculated_boundaries()==boundaries_before_sketch,
            "Appending an independent Sketch recalculated or copied current material");
        const auto& current=part->session.calculated_boundaries().back().body_outputs;
        require(part->session.calculated_boundaries().back().calculation_errors==diagnostics,
            "Independent Sketch changed existing material diagnostics");
        require(!previous.empty()&&previous.size()==current.size(),"Source Sketch changed the calculated Body set");
        for(const auto& [id,body]:previous)
            require(current.at(id).shares_with(body),"Source Sketch replaced unchanged immutable Body material");
        require(part->session.undo(),"Source Sketch Undo failed");
        for(const auto& [id,body]:previous)
            require(part->session.calculated_boundaries().back().body_outputs.at(id).shares_with(body),
                "Source Sketch Undo lost its original immutable Body material");
        require(part->session.redo(),"Source Sketch Redo failed");
        for(const auto& [id,body]:previous)
            require(part->session.calculated_boundaries().back().body_outputs.at(id).shares_with(body),
                "Source Sketch Redo lost its shared immutable Body material");
        auto edited=sketch;
        static_cast<void>(edited.add_segment(13,17,19,23));
        require(workspace::commit_part_sketch_properties(probe,kernel,part_id,edited,{},std::nullopt),
            "Independent source Sketch edit did not commit");
        require(kernel::body_calculation_count.load()==calculations_before_sketch&&
                &part->session.calculated_boundaries()==boundaries_before_sketch&&
                part->session.calculated_boundaries().back().calculation_errors==diagnostics,
            "Independent Sketch edit recalculated material or changed diagnostics");
        require(part->session.undo()&&part->session.redo(),"Independent Sketch edit Undo/Redo failed");
        require(&part->session.calculated_boundaries()==boundaries_before_sketch,
            "Independent Sketch edit history lost the immutable material");
        const auto saved_sketch=part->session.document().sketches.back().serialized();
        const auto file=dir/(prior_error?"independent-sketch-error.prtz":"independent-sketch.prtz");
        static_cast<void>(part->session.document().save_with_native_cache(file,
            part->session.calculated_boundaries(),part->session.native_calculated_cache(),{},
            document::NativeCalculatedCacheReuse::UnchangedCalculatedPacket));
        std::vector<kernel::BodyResult> reopened_geometry;
        const auto reopened=document::PartDocument::load(file,&reopened_geometry);
        require(reopened.sketches.back().serialized()==saved_sketch&&!reopened_geometry.empty()&&
                reopened_geometry.back().calculation_errors==diagnostics&&
                reopened_geometry.back().mesh.vertices==part->session.calculated_boundaries().back().mesh.vertices&&
                reopened_geometry.back().mesh.triangles==part->session.calculated_boundaries().back().mesh.triangles,
            "Independent Sketch save/reopen changed its definition, material or diagnostics");
    }
    const auto part_source=*live.open_part(part_id)->source_geometry;
    for(int repeat=0;repeat<3;++repeat) {
        run(host,"close",{{"document",part_id}});
        live.refresh_source_geometry();
        require(live.open_assembly(top)->session.data_generation()==unchanged_generation&&
            live.open_assembly(top)->session.document().components.front().calculated_source.shares_with(unchanged_source),
            "Closing an unchanged Part replaced its Assembly source packet");
        bool reread=false;
        opened=workspace::open_component_source(live,top,path,[&](auto read){reread=true;read();});
        require(opened.opened&&!reread&&live.open_part(part_id)->source_geometry->shares_with(part_source)&&
            kernel::body_calculation_count.load()==calculations,
            "Reopening an unchanged Part discarded its hydrated source");
        live.refresh_source_geometry();
    }
    run(host,"activate",{{"document",part_id}});zima::test::resize_rectangular_commands([&](const char* n,commands::Json a){return run(host,n,std::move(a));},{{"container",box},{"height_mm","40"}});run(host,"activate",{{"document",top}});
    bool io=false;opened=workspace::open_component_source(live,top,path,[&](auto){io=true;});
    const auto& edited_vertices=live.open_part(part_id)->session.
        calculated_boundaries().back().mesh.vertices;
    double z_min=1e100,z_max=-1e100;
    for(const auto& vertex:edited_vertices) {
        z_min=std::min(z_min,vertex.z);
        z_max=std::max(z_max,vertex.z);
    }
    const double edited_height=z_max-z_min;
    if(opened.opened||io||edited_vertices.empty()||
            std::abs(edited_height-40.)>=1e-8)
        throw std::runtime_error("Opening an already edited source reloaded its file: opened="+
            std::to_string(opened.opened)+", io="+std::to_string(io)+
            ", height="+std::to_string(edited_height));
    live.refresh_source_geometry();
    const auto& changed_nested=live.open_assembly(top)->session.document().components.front().calculated_source;
    require(!changed_nested->physical_properties_current||std::abs(changed_nested->volume-8000.)<1e-8,
        "Changed descendant geometry reused obsolete subassembly physical analysis");
    const auto refresh_calculations=kernel::body_calculation_count.load();
    const auto top_revision=live.open_assembly(top)->session.revision();
    auto& source_session=live.open_part(part_id)->session;
    for(int repeat=0;repeat<3;++repeat)for(bool redo:{false,true}) {
        require(redo?source_session.redo():source_session.undo(),"Physical source history step failed");
        live.refresh_source_geometry();
        const auto& nested=live.open_assembly(top)->session.document().components.front().calculated_source;
        require(!nested->physical_properties_current||std::abs(nested->volume-(redo?8000.:6000.))<1e-8,
            "Source Undo/Redo reused another revision's physical analysis");
        const auto measures=assembly::physical_values(live.open_assembly(top)->session.document());
        require(nested->physical_properties_current||(!measures.contains("model.volume")&&
            !measures.contains("model.area")&&!measures.contains("model.mass")),
            "Pending descendant analysis was exposed as current Assembly measurements");
    }
    auto analyzed_document=source_session.document();
    auto analyzed_boundaries=source_session.calculated_boundaries();
    static_cast<void>(workspace::complete_part_physical_analysis(kernel,analyzed_document,analyzed_boundaries));
    source_session.update_calculated_boundaries(std::move(analyzed_boundaries));
    live.refresh_source_geometry();
    const auto& analyzed=live.open_assembly(top)->session.document().components.front().calculated_source;
    require(analyzed->physical_properties_current&&std::abs(analyzed->volume-8000.)<1e-8&&
        std::abs(assembly::physical_values(live.open_assembly(top)->session.document()).at("model.volume")-8000.)<1e-8,
        "Completed descendant analysis did not publish the exact new Assembly volume");
    require(kernel::body_calculation_count.load()==refresh_calculations&&
        live.open_assembly(top)->session.revision()==top_revision,
        "Source analysis refresh calculated material or changed Assembly history");
    run(host,"close",{{"document",part_id},{"discard",true}});
    // Prime the read-only cache, then replace only authored metadata on disk.
    // Opening must take the ordinary native reader and see the new definition.
    live.refresh_source_geometry();
    const auto source_file=dir/"source-part.prtz",backup=dir/"source-backup.prtz";
    fs::copy_file(source_file,backup);
    auto replacement=workspace::read_native_document(source_file);
    workspace::Workspace edited_source;
    static_cast<void>(workspace::insert_native_document(edited_source,std::move(replacement)));
    auto changed=edited_source.open_part(part_id)->session.document();changed.name="changed on disk";
    changed.save(source_file,edited_source.open_part(part_id)->session.calculated_boundaries());
    fs::last_write_time(source_file,fs::last_write_time(source_file)+std::chrono::seconds(2));
    bool stale_read=false;
    opened=workspace::open_component_source(live,top,path,[&](auto read){stale_read=true;read();});
    require(stale_read&&live.open_part(part_id)->session.document().name=="changed on disk",
        "Changed native source reused an obsolete hydrated definition");
    static_cast<void>(live.remove(part_id));
    fs::copy_file(backup,source_file,fs::copy_options::overwrite_existing);
    const auto fails=[&](const auto& runner,const char* code) {
        // These assertions exercise the delayed-read path, not a cache hit.
        fs::last_write_time(source_file,fs::last_write_time(source_file)+std::chrono::seconds(2));
        bool failed=false;try{static_cast<void>(workspace::open_component_source(live,top,path,runner));}catch(const workspace::ComponentOperationError& e){failed=e.code==std::string(code);}
        require(failed && !live.open_part(part_id),"Delayed source open was not rejected atomically");
    };
    fails([](auto){},"read_incomplete");
    fails([&](auto read){read();auto doc=live.open_assembly(top)->session.document();doc.name="changed";live.open_assembly(top)->session.commit(std::move(doc));},"document_changed");
    fails([&](auto read){read();auto doc=live.open_assembly(top)->session.document();static_cast<void>(live.remove(top));live.add_assembly(std::move(doc),dir/"source-top.asmz");},"document_changed");
    auto other=document::PartDocument::create_default();const auto other_id=other.document_id;live.add_part(std::move(other),{},dir/"other.prtz");
    fails([&](auto read){read();live.activate(other_id);live.display_top_level(other_id);},"document_changed");live.activate(top);live.display_top_level(top);
    document::PartDocument::create_default().save(source_file,{});
    fails([](auto read){read();},"dependency_identity");fs::copy_file(backup,source_file,fs::copy_options::overwrite_existing);
    fs::last_write_time(source_file,fs::last_write_time(source_file)+std::chrono::seconds(2));
    opened=workspace::open_component_source(live,top,path,[&](auto read){read();static_cast<void>(workspace::insert_native_document(live,workspace::read_native_document(source_file)));auto doc=live.open_part(part_id)->session.document();doc.name="already edited";live.open_part(part_id)->session.commit(std::move(doc),live.open_part(part_id)->session.calculated_boundaries());});
    require(!opened.opened && live.open_part(part_id)->session.document().name=="already edited","Source opened during reading was overwritten");
    // A copied subassembly redirects opening to its editable original occurrence.
    auto doc=live.open_assembly(top)->session.document();auto copy=doc.components.front();copy.occurrence_id="derived-occurrence";copy.name="Mirror";copy.derived_copy=document::DerivedCopyParameters{};copy.derived_copy->source_ids={root};doc.components.push_back(std::move(copy));live.open_assembly(top)->session.commit(std::move(doc));
    const auto copied=assembly::InstancePath{}.child("derived-occurrence").child(leaf);
    opened=workspace::open_component_source(live,top,copied);
    require(opened.document_id==part_id && opened.source_instance_path==path,"Derived occurrence did not open its editable original source");
    opened=workspace::activate_component_source(live,top,copied);
    require(live.active_document_id()==part_id&&live.displayed_document_id()==top&&live.active_occurrence_path()==path.encoded(),
        "Derived activation did not retain the original exact editable path");
    // A source read may pump GUI events. Changing only the occurrence of the
    // same active source must invalidate the pending activation as well.
    require(workspace::deactivate_component_source(live),"Cannot deactivate derived source");
    auto updated=live.open_assembly(top)->session.document();auto alternate=updated.components.front();alternate.occurrence_id="second-ordinary";updated.components.push_back(std::move(alternate));
    live.open_assembly(top)->session.commit(std::move(updated));
    const auto first_middle=assembly::InstancePath{}.child(root),second_middle=assembly::InstancePath{}.child("second-ordinary");
    static_cast<void>(workspace::activate_component_source(live,top,first_middle));
    static_cast<void>(live.remove(part_id));bool path_rejected=false;
    fs::last_write_time(source_file,fs::last_write_time(source_file)+std::chrono::seconds(2));
    try {static_cast<void>(workspace::activate_component_source(live,top,path,[&](auto read){read();static_cast<void>(live.activate_occurrence(top,second_middle));}));}
    catch(const workspace::ComponentOperationError& error){path_rejected=error.code=="document_changed";}
    require(path_rejected&&!live.open_part(part_id)&&live.active_document_id()==middle_id&&live.active_occurrence_path()==second_middle.encoded(),
        "Delayed activation overwrote a newer exact occurrence of the same source");

}
}
int main(){try{kernel::OcctKernel kernel;const auto parent=fs::canonical(fs::temp_directory_path());const auto dir=parent/("zima-component-source-"+document::PartDocument::create_default().document_id);fs::create_directory(dir);verify(kernel,dir);require(dir.parent_path()==parent,"Unsafe cleanup");fs::remove_all(dir);std::cout<<"Source opening, nested paths, identity checks, delayed reads and authoritative open documents passed\n";return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
