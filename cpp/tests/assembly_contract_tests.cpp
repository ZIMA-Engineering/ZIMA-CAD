#include "profile_solid_fixture.hpp"
#include "../app/component_translation_control.hpp"
#include <zima/assembly/assembly_document.hpp>
#include <zima/assembly/assembly_session.hpp>
#include <zima/assembly/component_placement_context.hpp>
#include <zima/assembly/physical_properties.hpp>
#include <zima/kernel/occt_kernel.hpp>
#include <zima/kernel/dimension_layout.hpp>
#include <zima/kernel/exact_surface.hpp>
#include <zima/kernel/edge_midpoint_reference.hpp>
#include <zima/assembly/scene_reference_geometry.hpp>
#include <zima/assembly/scene_composition.hpp>
#include <zima/assembly/reference_instance_index.hpp>
#include <zima/document/placement_reference_geometry.hpp>
#include <zima/document/viewer_packet_json.hpp>
#include <zima/document/component_source.hpp>
#include <zima/document/native_read_capture.hpp>
#include <nlohmann/json.hpp>
#include <zima/viewer/picking.hpp>

#include <iostream>
#include <cmath>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <limits>
#include <set>
#include <stdexcept>
#include <thread>

namespace {
void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}
// These unit fixtures use synthetic, unsaved sources. Supply them through the
// same explicit resolver used for authoritative open documents. Disk-backed
// dependency hydration is covered by Workspace and import contracts.
zima::assembly::AssemblyDocument::SourceResolver fixture_sources(const zima::assembly::AssemblyDocument& document) {
    return [components=document.components](auto& component) {
        for(const auto& source:components)if(source.source_document_id==component.source_document_id && source.source_kind==component.source_kind) {
            component.calculated_source=source.calculated_source;
            component.nested_snapshot=source.nested_snapshot;
            component.body_color=source.body_color;component.face_colors=source.face_colors;
            component.appearance=source.appearance;component.density_kg_mm3=source.density_kg_mm3;
            component.nested_mass_kg=source.nested_mass_kg;component.mass_volume_mm3=source.mass_volume_mm3;
            return true;
        }
        return false;
    };
}
#include "assembly_surface_frame_tests.inc"
#include "assembly_sketch_input_tests.inc"
#include "assembly_deferred_scene_tests.inc"
#include "assembly_scene_reuse_tests.inc"
#include "reference_instance_index_tests.inc"
#include "assembly_mate_input_tests.inc"
#include "assembly_native_read_tests.inc"
#include "assembly_tangent_tests.inc"
}

#include <zima/assembly/assembly_measurement.hpp>
#include "assembly_transform_contract.inc"
#include "assembly_scene_validation_contract.inc"
static void assembly_measurement_contract() {
    using namespace zima;
    using namespace zima::assembly;
    kernel::BodyResult data;
    data.volume=20;data.surface_area=30;
    data.volume_integrals=kernel::VolumeIntegrals{{1,0,0},{1,0,0,0,2,0,0,0,3}};
    auto child=AssemblyDocument::create_default();
    auto first=AssemblyDocument::create_part_occurrence("First","source",{},data);
    first.density_kg_mm3=.1;first.placement.rotation_z=90;
    auto second=AssemblyDocument::create_part_occurrence("Second","source",{},first.calculated_source);
    second.visible=false;second.density_kg_mm3=.2;second.placement={2,1,0};
    auto omitted=AssemblyDocument::create_part_occurrence("Disabled","source",{},data);
    omitted.suppressed=true;
    child.components={first,second,omitted};
    auto parent=AssemblyDocument::create_default();
    auto nested=AssemblyDocument::create_assembly_occurrence("Group",child.document_id,{},child);
    nested.placement.rotation_z=90;nested.placement.x=10;
    parent.components.push_back(nested);
    const auto result=measure_assembly(parent);
    require(result.complete&&result.count==2&&result.area==60&&result.volume==40&&result.mass_kg==6,
            "Nested measurement omitted a hidden occurrence or included a suppressed one");
    require(result.mass_center&&result.volume_center&&std::abs(result.mass_center->x-9)<1e-9&&
        std::abs(result.mass_center->y-2)<1e-9&&std::abs(result.volume_center->y-1.5)<1e-9,
        "Rotated mixed-density center was not weighted by mass");
    // The local centroids become (9,0,0) and (9,3,0). The parallel-axis
    // contribution is 2*4 + 4*1 in the X and Z moments.
    require(result.inertia_kg_mm2&&std::abs((*result.inertia_kg_mm2)[0]-12.5)<1e-9&&
        std::abs((*result.inertia_kg_mm2)[4]-.4)<1e-9&&std::abs((*result.inertia_kg_mm2)[8]-12.9)<1e-9,
        "Assembly central inertia rotation or parallel-axis shift failed");
    child.components[1].density_kg_mm3.reset();
    const auto missing=measure_assembly(child);
    require(missing.complete&&missing.volume_center&&!missing.mass_kg&&!missing.mass_center&&!missing.inertia_kg_mm2,
        "A missing density fabricated mass or inertia");
    child.components[1].source_missing=true;
    const auto partial=measure_assembly(child);
    require(!partial.complete&&partial.count==1&&partial.excluded==1&&partial.first_excluded==second.name&&
            partial.volume==20&&partial.area==30&&!partial.mass_kg&&!partial.inertia_kg_mm2,
            "Missing source presented partial assembly totals");
    child.components[1].source_missing=false;data.physical_properties_current=false;
    child.components[1].calculated_source=data;
    require(!measure_assembly(child).complete,"Deferred physical data presented as zero");
}
int main(int argc,char** argv) {
    try {
        assembly_measurement_contract();
        if(argc==3&&std::string(argv[1])=="--robot-joints") {
            using namespace zima::assembly;
            const auto original=AssemblyDocument::load(std::filesystem::u8path(argv[2]));
            std::cout<<"Robot components="<<original.components.size()<<" mechanisms="<<original.mechanisms.size()<<std::endl;
            const auto scene=original.build_scene();
            for(const auto& item:original.components)for(std::size_t row=0;row<item.placement_references.size();++row) {
                const auto& reference=item.placement_references[row];
                if(reference.mate_type!=MateKind::PlaneAngle)continue;
                const auto key="placement-reference:"+item.occurrence_id+":"+std::to_string(row)+":handle";
                const auto dimension=std::ranges::find_if(scene.dimensions,[&](const auto& d){return d.reference.semantic_key==key;});
                std::cout<<"Joint "<<item.name<<" source="<<item.source_path.filename().string()<<" row="<<row
                    <<" angle="<<reference.offset<<" locked="<<reference.offset_locked
                    <<" arm="<<(dimension!=scene.dimensions.end()&&dimension->rotation_handle)<<std::endl;
                for(const double angle:{reference.offset-1.,reference.offset+1.,0.,-15.,15.})for(bool followers:{false,true}) {
                    auto pending=original;pending.find_occurrence(item.occurrence_id)->placement_references[row].offset=angle;
                    const auto start=std::chrono::steady_clock::now();
                    try {
                        const auto visited=ComponentPlacementContext(pending).solve(pending,item.occurrence_id,followers);
                        const auto& changed=*pending.find_occurrence(item.occurrence_id);
                        const auto measured=pending.measure_placement_reference(changed.placement_references[row]);
                        require(measured&&std::abs(std::remainder(*measured-angle,360.))<1e-6,"Robot angle equation failed");
                        std::cout<<"  angle="<<angle<<" followers="<<followers<<" visited="<<visited<<" OK";
                    }catch(const std::exception& e){std::cout<<"  angle="<<angle<<" followers="<<followers<<" REJECTED "<<e.what();}
                    std::cout<<" ms="<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()<<std::endl;
                }
            }
            return 0;
        }
        verify_assembly_tangent_mates();
        if(argc==2 && std::string(argv[1])=="--tangent-only")return 0;
        if(argc==3&&std::string(argv[1])=="--reference-instance-profile")
            return profile_reference_instances(std::filesystem::u8path(argv[2]));
        verify_assembly_scene_validation();
        const auto start_assembly_template =
            zima::assembly::AssemblyDocument::load(
                std::filesystem::current_path() /
                "config/templates/START_ASSEMBLY_mm.asmz");
        require(!start_assembly_template.document_id.empty() &&
                    start_assembly_template.components.empty() &&
                    start_assembly_template.sketches.empty() &&
                    start_assembly_template.cuts.empty() &&
                    start_assembly_template.constructions.empty() &&
                    start_assembly_template.dependencies.empty() &&
                    start_assembly_template.user_parameters.contains("mass") &&
                    !start_assembly_template.user_parameters.contains("material") &&
                    start_assembly_template.relations == "mass = model.mass\n",
                "Start Assembly template is stale or incomplete");
        zima::kernel::OcctKernel kernel;
        verify_assembly_native_reads(kernel);
        const auto fixture_body=kernel.evaluate_history({
            {"fixture-source",zima::test::ProfilePrism{4,5,6},zima::kernel::BooleanOperation::Add}}).back();
        verify_repeated_assembly_surface_frames(fixture_body);
        verify_assembly_sketch_inputs(fixture_body);
        verify_assembly_deferred_scene(fixture_body);
        verify_assembly_scene_reuse(fixture_body);
        verify_reference_instance_index(fixture_body);
        verify_assembly_mate_input_preparation(fixture_body);
        {
            using namespace zima::assembly;
            auto exact=AssemblyDocument::create_default();
            auto first=AssemblyDocument::create_part_occurrence("Exact plane", "exact-plane-source", {}, fixture_body);
            first.placement={17,-9,23,21,32,-14};first.grounded=true;
            auto second=first;second.occurrence_id="exact-plane-moving";second.grounded=false;
            second.placement={-13,27,4,-18,11,42};exact.components={first,second};
            const auto& faces=fixture_body.mesh.original_references.triangle_references;
            const auto found=std::ranges::find_if(faces,[](const auto& face){return face.surface&&face.surface->kind==zima::kernel::SurfaceGeometry::Kind::Plane;});
            require(found!=faces.end(),"Exact mate fixture has no analytic plane");
            const auto reference=[&](const auto& item){return MateReference{MateReferenceKind::Face,InstancePath{}.child(item.occurrence_id),found->owner_id,found->semantic_key};};
            const auto before=exact.resolve_plane(reference(first));
            require(before.status==MateStatus::Valid,"Exact planar support did not resolve");
            auto altered=fixture_body;
            for(auto& point:altered.mesh.original_references.vertices) {
                point.x+=3.25*point.y;point.y-=7.75*point.z;point.z=point.x*point.x+123.;
            }
            // Deliberately invalid display samples retain exact surface data
            // and semantic tags. Neither solving nor measurement may read them.
            for(auto& component:exact.components)component.calculated_source=altered;
            const auto after=exact.resolve_plane(reference(first));
            require(after.status==MateStatus::Valid&&after.plane.point==before.plane.point&&after.plane.normal==before.plane.normal,
                "Assembly plane changed with display triangles");
            exact.components[1].placement_references={{MateKind::PlaneCoincident,reference(second),reference(first),2.5,false}};
            for(double offset:{2.5,-4.,0.,8.5}) {
                exact.components[1].placement_references[0].offset=offset;exact.calculate_placement_references();
                const auto a=exact.resolve_plane(reference(second)),b=exact.resolve_plane(reference(first));
                const auto& n=b.plane.normal;const auto& p=a.plane.point;const auto& q=b.plane.point;
                require(std::abs((p.x-q.x)*n.x+(p.y-q.y)*n.y+(p.z-q.z)*n.z-offset)<1e-7,
                    "Plane mate used tessellation or lost its signed offset");
                auto restored=AssemblyDocument::from_serialized(exact.serialized());restored.hydrate_sources({},fixture_sources(exact));
                require(restored.components[1].placement_references==exact.components[1].placement_references,
                    "Exact mate changed its persisted face identity");
            }
            for(auto& face:altered.mesh.original_references.triangle_references){face.surface.reset();face.contour_surface.reset();}
            exact.components[0].calculated_source=altered;
            require(exact.resolve_plane(reference(first)).status==MateStatus::UnsupportedGeometry,
                "Missing exact support fell back to display triangles");
        }
        {
            using namespace zima::assembly;
            auto doc = AssemblyDocument::create_default();
            auto reference = AssemblyDocument::create_part_occurrence("Misleading alias", "skeleton-source",
                "ZE026-0100-0000_SKELETON.PRTZ", fixture_body);
            auto real = AssemblyDocument::create_part_occurrence("Alias", "real-source", "real.prtz", fixture_body);
            reference.density_kg_mm3 = real.density_kg_mm3 = 0.001;
            doc.components = {reference, real};
            require(is_skeleton(reference) && !is_skeleton(real), "Skeleton classification must use the source filename");
            require(doc.occurrence_snapshot().at(0).name == "ZE026-0100-0000_SKELETON.PRTZ" &&
                doc.occurrence_snapshot().at(1).name == "real.prtz", "Occurrence snapshots must display full filenames");
            require(occurrence_mass_kg(reference) == 0, "Skeleton contributed mass");
            const auto all = physical_values(doc);
            auto physical_only = doc; physical_only.components.erase(physical_only.components.begin());
            require(all == physical_values(physical_only), "Skeleton contributed physical totals");
            const auto nested = AssemblyDocument::create_assembly_occurrence("Nested", doc.document_id, "nested.asmz", doc);
            require(std::abs(nested.calculated_source->volume - fixture_body.volume) < 1e-7,
                "Nested Assembly counted Skeleton volume");
            const auto solid = calculate_component_body(nested, kernel);
            require(std::abs(solid.volume - fixture_body.volume) < 1e-7 &&
                solid.mesh.triangles.size() == fixture_body.mesh.triangles.size(), "Skeleton entered the nested physical compound");
            bool rejected = false;
            try { static_cast<void>(calculate_component_body(reference, kernel)); } catch(const std::runtime_error&) { rejected = true; }
            require(rejected, "Skeleton accepted as a body operand");
            auto duplicate = reference; duplicate.occurrence_id = "second-skeleton"; duplicate.source_missing = true;
            doc.components.push_back(duplicate); rejected = false;
            try { static_cast<void>(doc.build_scene()); } catch(const std::runtime_error&) { rejected = true; }
            require(rejected, "Missing Skeleton did not reserve the single Skeleton slot");
            doc.components.pop_back();
            auto restored = AssemblyDocument::from_serialized(doc.serialized());
            restored.hydrate_sources({}, fixture_sources(doc));
            require(is_skeleton(restored.components.front()), "Skeleton role was lost through serialization");
            AssemblySession edits(doc); auto hidden = doc; hidden.components.front().visible = false;
            edits.commit(hidden);
            require(!edits.document().components.front().visible && edits.undo() && edits.document().components.front().visible &&
                edits.redo() && !edits.document().components.front().visible, "Skeleton visibility lost Undo/Redo");
        }
        auto fixture_inner=zima::assembly::AssemblyDocument::create_default();
        fixture_inner.components.push_back(zima::assembly::AssemblyDocument::create_part_occurrence(
            "Fixture Part","part-fixture-001",{},fixture_body));
        auto fixture_assembly=zima::assembly::AssemblyDocument::create_default();
        fixture_assembly.document_id="assembly-fixture-001";fixture_assembly.name="Fixture Assembly";
        fixture_assembly.components.push_back(zima::assembly::AssemblyDocument::create_assembly_occurrence(
            "Fixture Subassembly",fixture_inner.document_id,{},fixture_inner));
        require(fixture_assembly.document_id == "assembly-fixture-001" &&
                    fixture_assembly.name == "Fixture Assembly" &&
                    fixture_assembly.components.size() == 1 &&
                    fixture_assembly.components.front().nested_snapshot.size() == 1 &&
                    fixture_assembly.components.front().nested_snapshot.front()
                        .source_document_id == "part-fixture-001",
                "Native nested Assembly fixture lost occurrence identity");
        const zima::assembly::InstancePath nested_path{{"top", "sub", "part"}};
        const auto parent_path = nested_path.parent();
        require(parent_path &&
                    parent_path->occurrence_ids ==
                        std::vector<std::string>{"top", "sub"} &&
                    parent_path->parent() &&
                    parent_path->parent()->occurrence_ids ==
                        std::vector<std::string>{"top"} &&
                    !parent_path->parent()->parent(),
                "Select Parent did not move exactly one instance-path level");


        // Edit/regenerate/reopen: append a new Part occurrence to the
        // native nested Assembly fixture, save it, and reopen it to
        // prove the fixture also survives an explicit edit-regenerate-reopen
        // cycle, matching the Part-level coverage in contract_tests.cpp.
        auto edited_fixture_assembly = fixture_assembly;
        const auto fixture_edit_source = kernel.evaluate_history({
            {"fixture-edit-source-container",
             zima::test::ProfilePrism{6.0, 6.0, 6.0},
             zima::kernel::BooleanOperation::Add},
        });
        auto fixture_edit_occurrence =
            zima::assembly::AssemblyDocument::create_part_occurrence(
                "Fixture Edit Part", "part-fixture-001", "part.prtz",
                fixture_edit_source.back());
        fixture_edit_occurrence.placement.x = 12.0;
        const auto fixture_edit_occurrence_id =
            fixture_edit_occurrence.occurrence_id;
        edited_fixture_assembly.components.push_back(
            std::move(fixture_edit_occurrence));
        const auto fixture_edit_assembly_path =
            std::filesystem::temp_directory_path() /
            "zima-cad-fixture-assembly-edit-regenerate-reopen-contract.asmz";
        edited_fixture_assembly.save(fixture_edit_assembly_path);
        const auto reopened_fixture_assembly =
            zima::assembly::AssemblyDocument::load(fixture_edit_assembly_path,fixture_sources(edited_fixture_assembly));
        std::filesystem::remove(fixture_edit_assembly_path);
        require(reopened_fixture_assembly.document_id == "assembly-fixture-001" &&
                    reopened_fixture_assembly.components.size() == 2 &&
                    reopened_fixture_assembly.components.back().occurrence_id ==
                        fixture_edit_occurrence_id &&
                    reopened_fixture_assembly.components.back()
                        .source_document_id == "part-fixture-001" &&
                    reopened_fixture_assembly.components.back().placement.x == 12.0 &&
                    std::abs(reopened_fixture_assembly.components.back()
                        .calculated_source->volume - 216.0) < 1.0e-6,
                "Edited native Assembly fixture did not survive "
                "regenerate/save/reopen");

        auto source = kernel.evaluate_history({
            {"same-source-container", zima::test::ProfilePrism{10.0, 10.0, 10.0},
             zima::kernel::BooleanOperation::Add},
        });
        verify_prepared_component_transforms(source.back());
        {
            // Source Sketch glyphs must follow the same complete occurrence
            // transform as their geometry, including nested Assemblies.
            using namespace zima::assembly;
            auto marked=source.back();
            marked.mesh.constraint_markers.push_back({{1,2,3},"C",
                {"source-sketch","constraint:point-contact"},{"point:a","curve:b"}});
            auto inner=AssemblyDocument::create_default();
            auto occurrence=AssemblyDocument::create_part_occurrence(
                "Marked source","marker-source","marker.prtz",marked);
            const auto child_id=occurrence.occurrence_id;
            occurrence.placement.x=10;occurrence.placement.rotation_z=90;
            inner.components.push_back(occurrence);
            const auto direct=inner.build_scene();
            require(direct.constraint_markers.size()==1,"Assembly dropped source point constraints");
            const auto& marker=direct.constraint_markers.front();
            require(std::abs(marker.position.x-8)<1e-12&&
                std::abs(marker.position.y-1)<1e-12&&marker.position.z==3&&
                marker.reference.instance_path==InstancePath{}.child(child_id).encoded()&&
                marker.reference.owner_id=="source-sketch"&&marker.label=="C"&&
                marker.participant_semantic_keys==std::vector<std::string>{"point:a","curve:b"},
                "Assembly changed transformed constraint geometry or native identity");
            auto outer=AssemblyDocument::create_default();
            auto nested=AssemblyDocument::create_assembly_occurrence(
                "Nested","marker-assembly","marker.asmz",inner);
            const auto parent_id=nested.occurrence_id;
            nested.placement.y=20;nested.placement.rotation_z=90;
            outer.components.push_back(nested);
            const auto nested_scene=outer.build_scene();
            require(nested_scene.constraint_markers.size()==1,"Nested Assembly dropped constraints");
            const auto& transformed=nested_scene.constraint_markers.front();
            require(std::abs(transformed.position.x+1)<1e-12&&
                std::abs(transformed.position.y-28)<1e-12&&transformed.position.z==3&&
                transformed.reference.instance_path==InstancePath{}.child(parent_id).child(child_id).encoded(),
                "Nested constraint glyph lost its occurrence transform or path");
            require(marked.mesh.constraint_markers.front().position.x==1&&
                marked.mesh.constraint_markers.front().reference.instance_path.empty(),
                "Assembly modified read-only source constraints");
        }
        // Explicit datum axes belong to this synthetic Assembly source.
        // A profile solid does not imply three primitive-generated axes.
        for (const auto& [key,direction] : std::vector<std::pair<std::string,zima::kernel::Vec3>>{
                {"fixture-axis:x",{1,0,0}}, {"fixture-axis:z",{0,0,1}}})
            source.back().mesh.original_references.axes.push_back(
                {{5,5,5},direction,10,{"same-source-container",key,{}}});
        auto assembly = zima::assembly::AssemblyDocument::create_default();
        auto first = zima::assembly::AssemblyDocument::create_part_occurrence(
            "První", "same-part-document", "same.prtz", source.back());
        auto second = zima::assembly::AssemblyDocument::create_part_occurrence(
            "Druhý", "same-part-document", "same.prtz", source.back());
        first.placement.z = 5.0;
        second.placement.z = 30.0;
        const std::string first_id = first.occurrence_id;
        const std::string second_id = second.occurrence_id;
        assembly.components.push_back(std::move(first));
        assembly.components.push_back(std::move(second));
        const auto scene = assembly.build_scene();
        {
            std::map<std::string,zima::kernel::ReferencePath> published_paths;
            for(const auto& ref:scene.original_references.triangle_references) {
                if(ref.instance_path.empty()||ref.semantic_key.starts_with("origin:"))continue;
                const auto [it,inserted]=published_paths.emplace(ref.instance_path.get(),ref.instance_path);
                require(inserted||it->second.shares_with(ref.instance_path),
                    "Occurrence publication duplicated immutable path storage per face");
            }
            require(published_paths.size()==2,"Reference path pool merged repeated Part occurrences");
            auto snapshot=scene;
            for(std::size_t i=0;i<scene.original_references.triangle_references.size();++i)
                require(snapshot.original_references.triangle_references[i].instance_path.shares_with(
                        scene.original_references.triangle_references[i].instance_path),
                    "Scene snapshot copied immutable path text");
            const auto original=scene.original_references.triangle_references.front().instance_path.get();
            snapshot.original_references.triangle_references.front().instance_path="/changed-occurrence";
            require(scene.original_references.triangle_references.front().instance_path==original,
                "Editing a snapshot changed the source occurrence identity");
        }
        const std::set<std::string> expected_instance_paths{
            zima::assembly::InstancePath{}.child(first_id).encoded(),
            zima::assembly::InstancePath{}.child(second_id).encoded()};
        std::set<std::string> display_wire_paths;
        std::size_t component_wire_count = 0;
        for (const auto& edge : scene.edges) {
            if (!expected_instance_paths.contains(edge.reference.instance_path) ||
                edge.reference.semantic_key.starts_with("origin:")) continue;
            ++component_wire_count;
            require(edge.reference.valid() &&
                        edge.reference.owner_id == "same-source-container",
                    "Assembly display wire lost its stable Part source identity");
            require(edge.display_owner_id == "same-source-container",
                    "Assembly display wire lost its viewer-only source owner");
            display_wire_paths.insert(edge.reference.instance_path);
        }
        require(component_wire_count == source.back().mesh.edges.size() * 2 &&
                    display_wire_paths == expected_instance_paths,
                "Assembly display wires do not carry their exact occurrence paths");
        std::set<std::string> display_triangle_paths;
        std::size_t component_triangle_count = 0;
        for (const auto& reference : scene.triangle_references) {
            if (!expected_instance_paths.contains(reference.instance_path) ||
                reference.semantic_key.starts_with("origin:")) continue;
            ++component_triangle_count;
            require(reference.valid() &&
                        reference.owner_id == "same-source-container",
                    "Assembly display fragment lost its stable Part source identity");
            display_triangle_paths.insert(reference.instance_path);
        }
        require(component_triangle_count ==
                    source.back().mesh.triangle_references.size() * 2 &&
                    display_triangle_paths == expected_instance_paths,
                "Assembly display triangles do not carry their exact occurrence paths");
        std::set<std::string> instance_paths;
        for (const auto& reference : scene.original_references.triangle_references) {
            if (reference.semantic_key.starts_with("origin:")) continue;
            require(reference.owner_id == "same-source-container" &&
                        !reference.instance_path.empty(),
                    "Assembly changed source ownership or lost occurrence identity");
            instance_paths.insert(reference.instance_path);
        }
        require(instance_paths.size() == 2,
                "Repeated source Part occurrences collapsed into one identity");
        std::set<std::string> assembly_axis_paths;
        for (const auto& axis : scene.original_references.axes) {
            if (axis.reference.owner_id == assembly.document_id + ":origin") continue;
            assembly_axis_paths.insert(axis.reference.instance_path);
        }
        require(assembly_axis_paths == instance_paths,
                "Assembly did not transform and distinguish occurrence axes");

        for (const auto& path : expected_instance_paths) {
            for (const auto* semantic : {"origin:axis:x", "origin:axis:y", "origin:axis:z"}) {
                require(std::ranges::count_if(scene.axes, [&](const auto& axis) {
                    return axis.reference.owner_id == "same-part-document:origin" &&
                        axis.reference.instance_path == path && axis.reference.semantic_key == semantic;
                }) == 1, "Each Part occurrence must display exactly its own Origin axes");
            }
        }

        // A circular Sketch extrusion publishes a persisted primary axis.
        // Insert two occurrences of that Part into an Assembly and mate the
        // published axes end-to-end, proving the complete Part insertion ->
        // Assembly scene -> stable axis reference -> solver path.
        auto extruded_part = zima::document::PartDocument::create_default();
        auto circular_profile = zima::sketcher::Sketch::create_default();
        static_cast<void>(circular_profile.add_circle(0.0, 0.0, 4.0));
        const auto circular_profile_id = circular_profile.id;
        extruded_part.sketches.push_back(std::move(circular_profile));
        auto circular_extrusion =
            zima::document::PartDocument::create_extrusion_container(
                circular_profile_id);
        circular_extrusion.extrusion.height = 20.0;
        const auto circular_extrusion_id = circular_extrusion.id;
        extruded_part.history.push_back(std::move(circular_extrusion));
        const auto extruded_boundaries =
            kernel.evaluate_history(extruded_part.kernel_operations());
        require(extruded_boundaries.size() == 1 &&
                    std::any_of(extruded_boundaries.back().mesh
                            .original_references.axes.begin(),
                        extruded_boundaries.back().mesh
                            .original_references.axes.end(),
                        [&](const auto& axis) {
                            return axis.reference.owner_id ==
                                    circular_extrusion_id &&
                                axis.reference.semantic_key == "axis:primary";
                        }),
                "Circular Part extrusion did not publish its stable primary axis");
        auto extruded_assembly =
            zima::assembly::AssemblyDocument::create_default();
        auto extruded_first =
            zima::assembly::AssemblyDocument::create_part_occurrence(
                "Vytažení A", extruded_part.document_id,
                "extruded.prtz", extruded_boundaries.back());
        auto extruded_second =
            zima::assembly::AssemblyDocument::create_part_occurrence(
                "Vytažení B", extruded_part.document_id,
                "extruded.prtz", extruded_boundaries.back());
        const auto extruded_first_id = extruded_first.occurrence_id;
        const auto extruded_second_id = extruded_second.occurrence_id;
        extruded_second.placement.x = 35.0;
        extruded_assembly.components.push_back(std::move(extruded_first));
        extruded_assembly.components.push_back(std::move(extruded_second));
        extruded_assembly.components.back().placement_references.push_back(
            {zima::assembly::MateKind::AxisCoincident,
             {zima::assembly::MateReferenceKind::Axis,
              zima::assembly::InstancePath{}.child(extruded_second_id),
              circular_extrusion_id, "axis:primary"},
             {zima::assembly::MateReferenceKind::Axis,
              zima::assembly::InstancePath{}.child(extruded_first_id),
              circular_extrusion_id, "axis:primary"},
             0.0, false});
        extruded_assembly.calculate_placement_references();
        const auto extruded_dependent = extruded_assembly.resolve_axis(
            extruded_assembly.components.back().placement_references.front()
                .component_reference);
        const auto extruded_target = extruded_assembly.resolve_axis(
            extruded_assembly.components.back().placement_references.front()
                .target_reference);
        require(extruded_dependent.status == zima::assembly::MateStatus::Valid &&
                    extruded_target.status == zima::assembly::MateStatus::Valid &&
                    std::abs(extruded_dependent.axis.point.x -
                        extruded_target.axis.point.x) < 1.0e-7 &&
                    std::abs(extruded_dependent.axis.point.y -
                        extruded_target.axis.point.y) < 1.0e-7,
                "Inserted circular-extrusion Parts could not mate by their "
                "published primary axes");
        const auto extruded_assembly_path =
            std::filesystem::temp_directory_path() /
            "zima-cad-cpp-extruded-axis-assembly-contract.asmz";
        extruded_assembly.save(extruded_assembly_path);
        const auto loaded_extruded_assembly =
            zima::assembly::AssemblyDocument::load(extruded_assembly_path,fixture_sources(extruded_assembly));
        std::filesystem::remove(extruded_assembly_path);
        require(loaded_extruded_assembly.components.size() == 2 &&
                    loaded_extruded_assembly.resolve_axis(
                        loaded_extruded_assembly.components.back()
                            .placement_references.front().component_reference)
                            .status == zima::assembly::MateStatus::Valid,
                "Inserted Part primary-axis mate did not survive Assembly save/load");
        const auto rollback_scene = assembly.build_scene_with_part_override(
            first_id, zima::kernel::BodyResult{});
        std::set<std::string> rollback_paths;
        for (const auto& reference : rollback_scene.original_references.triangle_references) {
            if (reference.semantic_key.starts_with("origin:")) continue;
            rollback_paths.insert(reference.instance_path);
        }
        require(rollback_paths.size() == 1 && rollback_paths.contains(
                    zima::assembly::InstancePath{}.child(second_id).encoded()),
                "Part rollback replaced more than the exact active occurrence");
        require(instance_paths.contains(
                    zima::assembly::InstancePath{}.child(first_id).encoded()) &&
                    instance_paths.contains(
                        zima::assembly::InstancePath{}.child(second_id).encoded()),
                "Assembly scene does not use stable occurrence paths");
        const auto candidates = zima::viewer::filter_candidates(
            zima::viewer::ordered_viewer_candidates(
                scene, {5.0, 5.0, 100.0}, {0.0, 0.0, -1.0}, 0.1),
            {zima::viewer::CandidateKind::Container});
        require(candidates.size() == 2 &&
                    candidates[0].instance_path != candidates[1].instance_path &&
                    candidates[0].owner_id == candidates[1].owner_id &&
                    candidates[0].geometry ==
                        zima::viewer::CandidateGeometry::Display &&
                    candidates[1].geometry ==
                        zima::viewer::CandidateGeometry::Display,
                "Viewer did not distinguish repeated occurrences of one source owner");
        const auto occurrence_candidates = zima::viewer::filter_candidates(
            zima::viewer::ordered_viewer_candidates(
                scene, {5.0, 5.0, 100.0}, {0.0, 0.0, -1.0}, 0.1),
            {zima::viewer::CandidateKind::Occurrence});
        require(occurrence_candidates.size() == 2 &&
                    occurrence_candidates[0].owner_id.empty() &&
                    occurrence_candidates[0].instance_path !=
                        occurrence_candidates[1].instance_path,
                "Assembly default selection did not offer leaf Part occurrences");
        const auto nested = zima::assembly::InstancePath{}
            .child("a:b").child("c").encoded();
        require(nested == "3:a:b1:c",
                "Length-prefixed instance path encoding is ambiguous");
        require(zima::assembly::InstancePath::decode(nested).occurrence_ids ==
                    std::vector<std::string>{"a:b", "c"},
                "Length-prefixed instance path did not round-trip");
        bool malformed_path_rejected = false;
        try {
            static_cast<void>(zima::assembly::InstancePath::decode("4:abc"));
        } catch (const std::invalid_argument&) {
            malformed_path_rejected = true;
        }
        require(malformed_path_rejected,
                "Malformed instance path was accepted");
        const auto assembly_path = std::filesystem::temp_directory_path() /
            "zima-cad-cpp-assembly-contract.asmz";
        assembly.user_parameters = {{"clearance", "0.15 mm"}};
        assembly.user_parameter_order = {"clearance"};
        assembly.user_parameter_labels["clearance"]["en"] = "Clearance";
        assembly.user_parameter_values["clearance"][""] = "0.15 mm";
        assembly.relations = "double_clearance = clearance * 2\n";
        assembly.document_units["Length"] = "in";
        assembly.document_precision["mesh_deflection"] = "0.05";
        assembly.family_table = R"({"columns":[],"instances":[]})";
        auto assembly_sketch = zima::sketcher::Sketch::create_default();
        auto cut_definition = zima::document::PartDocument::create_extrusion_container(
            assembly_sketch.id);
        assembly_sketch.owner_container_id = cut_definition.id;
        assembly.sketches.push_back(assembly_sketch);
        cut_definition.combine_mode = zima::document::CombineMode::Subtract;
        cut_definition.extrusion.extent = zima::document::ExtrusionExtent::ThroughAll;
        assembly.cuts.push_back({cut_definition, {first_id, second_id}});
        assembly.cuts.back().input_component_bodies.emplace(
            first_id, assembly.components.front().calculated_source);
        assembly.cuts.back().input_component_bodies.emplace(
            second_id, assembly.components.back().calculated_source);
        const auto shared_inputs=assembly;
        for(const auto& occurrence:assembly.components) {
            const auto& input=shared_inputs.cuts.back().input_component_bodies.at(occurrence.occurrence_id);
            require(input.shares_with(occurrence.calculated_source)&&
                zima::document::serialize_body_result(input.get())==
                    zima::document::serialize_body_result(occurrence.calculated_source.get()),
                "Copied Assembly input is not the identical current native snapshot");
        }
        assembly.save(assembly_path);
        std::ifstream assembly_file(assembly_path);
        const std::string assembly_text(
            std::istreambuf_iterator<char>(assembly_file), {});
        require(assembly_text.find("[Document]\n") != std::string::npos &&
                    assembly_text.find("format_version=52\n") != std::string::npos &&
                    assembly_text.find("[DocumentUnits]\n") != std::string::npos &&
                    assembly_text.find("[DocumentPrecision]\n") != std::string::npos &&
                    assembly_text.find("[Material]\n") == std::string::npos &&
                    assembly_text.find("[UserParameters]\n") != std::string::npos &&
                    assembly_text.find("[UserParameterLabels]\n") != std::string::npos &&
                    assembly_text.find("[UserParameterValues]\n") != std::string::npos &&
                    assembly_text.find("[Relations]\n") != std::string::npos &&
                    assembly_text.find("[Containers]\n") != std::string::npos &&
                    assembly_text.find("[CachedBodies]\n") != std::string::npos &&
                    assembly_text.find("[Container." + assembly.document_id + "]\n") !=
                        std::string::npos &&
                    assembly_text.find("[Container." + first_id + "]\n") !=
                        std::string::npos &&
                    assembly_text.find("[Container." + second_id + "]\n") !=
                        std::string::npos &&
                    assembly_text.find("[Entity." + cut_definition.feature_id + "]\n") !=
                        std::string::npos &&
                    assembly_text.find("[Children." + cut_definition.id + "]\n") !=
                        std::string::npos &&
                    !assembly_text.empty() && assembly_text.front() == '[',
                "Assembly save did not produce native INI sections");
        const auto loaded = zima::assembly::AssemblyDocument::load(assembly_path,fixture_sources(assembly));
        assembly_file.close();
        const auto occurrence_section = assembly_text.find("[Container." + first_id + "]");
        require(occurrence_section != std::string::npos,"Occurrence metadata missing");
        const auto occurrence_end = assembly_text.find("\n[",occurrence_section+1);
        require(assembly_text.substr(occurrence_section,occurrence_end-occurrence_section).find("param.cpp_data=")==std::string::npos,
                "Occurrence stores a second complete geometry packet");
        std::filesystem::remove(assembly_path);
        require(loaded.document_id == assembly.document_id &&
                    loaded.components.size() == 2 &&
                    loaded.components.front().occurrence_id == first_id &&
                    loaded.components.back().occurrence_id == second_id &&
                    loaded.components.back().source_document_id == "same-part-document" &&
                    loaded.components.back().source_kind ==
                        zima::assembly::ComponentSourceKind::Part &&
                    loaded.components.back().placement.z == 30.0 &&
                    loaded.user_parameters == assembly.user_parameters &&
                    loaded.user_parameter_order == assembly.user_parameter_order &&
                    loaded.user_parameter_labels == assembly.user_parameter_labels &&
                    loaded.user_parameter_values == assembly.user_parameter_values &&
                    loaded.relations == assembly.relations &&
                    loaded.document_units == assembly.document_units &&
                    loaded.document_precision == assembly.document_precision &&
                    loaded.family_table == assembly.family_table &&
                    loaded.sketches.size() == 1 &&
                    loaded.sketches.front().serialized() ==
                        assembly.sketches.front().serialized() &&
                    loaded.cuts == assembly.cuts &&
                    loaded.cuts.front().input_component_bodies.size() == 2 &&
                    loaded.cuts.front().input_component_bodies.at(first_id)->volume ==
                        assembly.components.front().calculated_source->volume &&
                    loaded.find_cut(cut_definition.id) != nullptr,
                "Assembly identity and placement did not survive save/load");
        const auto loaded_scene = loaded.build_scene();
        std::set<std::string> loaded_paths;
        for (const auto& reference : loaded_scene.original_references.triangle_references) {
            if (reference.semantic_key.starts_with("origin:")) continue;
            loaded_paths.insert(reference.instance_path);
        }
        require(loaded_paths == instance_paths,
                "Assembly save/load changed stable occurrence paths");
        auto nested_source = zima::assembly::AssemblyDocument::create_default();
        nested_source.components.push_back(
            zima::assembly::AssemblyDocument::create_part_occurrence(
                "Vnořený díl", "nested-part-document", "nested.prtz",
                source.back()));
        auto nested_parent = zima::assembly::AssemblyDocument::create_default();
        auto nested_occurrence =
            zima::assembly::AssemblyDocument::create_assembly_occurrence(
                "Vnořená sestava", "nested-assembly-document", "nested.asmz",
                nested_source);
        const auto nested_occurrence_id = nested_occurrence.occurrence_id;
        nested_parent.components.push_back(std::move(nested_occurrence));
        const auto nested_file_path = std::filesystem::current_path() /
            "zima-cad-cpp-nested-assembly-contract.asmz";
        nested_parent.save(nested_file_path);
        std::ifstream nested_file(nested_file_path);
        const std::string nested_text(
            std::istreambuf_iterator<char>(nested_file), {});
        const auto loaded_nested =
            zima::assembly::AssemblyDocument::load(nested_file_path,fixture_sources(nested_parent));
        nested_file.close();
        std::filesystem::remove(nested_file_path);
        require(nested_text.find("[Container." + nested_occurrence_id + "]\n") !=
                    std::string::npos &&
                    loaded_nested.components.size() == 1 &&
                    loaded_nested.components.front().source_kind ==
                        zima::assembly::ComponentSourceKind::Assembly &&
                    loaded_nested.components.front().nested_snapshot.size() == 1 &&
                    loaded_nested.components.front().nested_snapshot.front()
                            .source_document_id == "nested-part-document",
                "Nested Assembly occurrence did not survive INI save/load");
        auto repeated_inner = zima::assembly::AssemblyDocument::create_default();
        auto inner_part_a = zima::assembly::AssemblyDocument::create_part_occurrence(
            "Repeated inner part A", "repeated-part-document", "repeated.prtz",
            source.back());
        auto inner_part_b = zima::assembly::AssemblyDocument::create_part_occurrence(
            "Repeated inner part B", "repeated-part-document", "repeated.prtz",
            source.back());
        inner_part_a.placement.x = 10.0;
        inner_part_b.placement.x = 30.0;
        repeated_inner.components.push_back(std::move(inner_part_a));
        repeated_inner.components.push_back(std::move(inner_part_b));

        auto repeated_middle = zima::assembly::AssemblyDocument::create_default();
        auto middle_inner_a =
            zima::assembly::AssemblyDocument::create_assembly_occurrence(
                "Repeated inner assembly A", "repeated-inner-document",
                "repeated-inner.asmz", repeated_inner);
        auto middle_inner_b =
            zima::assembly::AssemblyDocument::create_assembly_occurrence(
                "Repeated inner assembly B", "repeated-inner-document",
                "repeated-inner.asmz", repeated_inner);
        middle_inner_a.placement.y = 20.0;
        middle_inner_b.placement.y = 40.0;
        const auto middle_inner_a_id = middle_inner_a.occurrence_id;
        const auto middle_inner_b_id = middle_inner_b.occurrence_id;
        repeated_middle.components.push_back(std::move(middle_inner_a));
        repeated_middle.components.push_back(std::move(middle_inner_b));

        auto repeated_top = zima::assembly::AssemblyDocument::create_default();
        auto top_middle_a =
            zima::assembly::AssemblyDocument::create_assembly_occurrence(
                "Repeated middle assembly A", "repeated-middle-document",
                "repeated-middle.asmz", repeated_middle);
        auto top_middle_b =
            zima::assembly::AssemblyDocument::create_assembly_occurrence(
                "Repeated middle assembly B", "repeated-middle-document",
                "repeated-middle.asmz", repeated_middle);
        top_middle_a.placement.x = 100.0;
        top_middle_b.placement.x = 200.0;
        const auto top_middle_a_id = top_middle_a.occurrence_id;
        const auto top_middle_b_id = top_middle_b.occurrence_id;
        repeated_top.components.push_back(std::move(top_middle_a));
        repeated_top.components.push_back(std::move(top_middle_b));

        auto cut_target_a = zima::assembly::AssemblyDocument::create_part_occurrence(
            "Cut target A", "repeated-part-document", "repeated.prtz", source.back());
        auto cut_target_b = zima::assembly::AssemblyDocument::create_part_occurrence(
            "Cut target B", "repeated-part-document", "repeated.prtz", source.back());
        auto cut_excluded = zima::assembly::AssemblyDocument::create_part_occurrence(
            "Excluded target", "repeated-part-document", "repeated.prtz", source.back());
        cut_target_a.placement.x = 0.0;
        cut_target_b.placement.x = 30.0;
        cut_excluded.placement.x = 60.0;
        const auto cut_target_a_id = cut_target_a.occurrence_id;
        const auto cut_target_b_id = cut_target_b.occurrence_id;
        const auto cut_excluded_id = cut_excluded.occurrence_id;
        repeated_top.components.push_back(std::move(cut_target_a));
        repeated_top.components.push_back(std::move(cut_target_b));
        repeated_top.components.push_back(std::move(cut_excluded));

        const auto repeated_scene = repeated_top.build_scene();
        std::set<std::string> repeated_paths;
        for (const auto& reference :
             repeated_scene.original_references.triangle_references) {
            if (reference.owner_id == "same-source-container") {
                repeated_paths.insert(reference.instance_path);
            }
        }
        require(repeated_paths.size() == 11,
                "Nested repeated sources did not retain distinct occurrence paths");
        for (const auto& path : repeated_paths) {
            require(zima::assembly::InstancePath::decode(path).occurrence_ids.size() ==
                        3 ||
                    zima::assembly::InstancePath::decode(path).occurrence_ids.size() ==
                        1,
                "Nested occurrence path did not preserve its hierarchy");
        }
        const auto& middle_snapshot =
            repeated_top.components.front().nested_snapshot;
        require(middle_snapshot.size() == 2 &&
                    middle_snapshot.front().placement.x == 0.0 &&
                    middle_snapshot.back().placement.x == 0.0 &&
                    middle_snapshot.front().children.size() == 2 &&
                    middle_snapshot.front().children.front().placement.x == 10.0 &&
                    middle_snapshot.front().children.back().placement.x == 30.0 &&
                    repeated_top.find_occurrence(top_middle_a_id)->placement.x == 100.0 &&
                    repeated_top.find_occurrence(top_middle_b_id)->placement.x == 200.0,
                "Parent Assembly took ownership of nested internal placement");
        auto cut_sketch = zima::sketcher::Sketch::create_default();
        auto repeated_cut =
            zima::document::PartDocument::create_extrusion_container(cut_sketch.id);
        cut_sketch.owner_container_id = repeated_cut.id;
        repeated_top.sketches.push_back(cut_sketch);
        repeated_cut.combine_mode = zima::document::CombineMode::Subtract;
        repeated_cut.extrusion.extent = zima::document::ExtrusionExtent::ThroughAll;
        repeated_top.cuts.push_back({
            std::move(repeated_cut), {cut_target_a_id, cut_target_b_id}, {}});
        repeated_top.cuts.back().input_component_bodies.emplace(
            cut_target_a_id, repeated_top.find_occurrence(cut_target_a_id)
                ->calculated_source);
        repeated_top.cuts.back().input_component_bodies.emplace(
            cut_target_b_id, repeated_top.find_occurrence(cut_target_b_id)
                ->calculated_source);
        static_cast<void>(repeated_top.build_scene());

        const auto cutter = zima::test::profile_body(kernel,{50.0, 20.0, 5.0});
        std::map<std::string, zima::kernel::BodyResult> cut_results;
        for (const auto& target_id : repeated_top.cuts.back().target_occurrence_ids) {
            const auto* target = repeated_top.find_occurrence(target_id);
            require(target != nullptr && target_id != cut_excluded_id,
                    "Assembly cut target list did not exclude the exception occurrence");
            cut_results.emplace(target_id, kernel.subtract_bodies(
                target->calculated_source, cutter,
                {target->placement.x, target->placement.y, target->placement.z},
                {target->placement.rotation_x, target->placement.rotation_y,
                 target->placement.rotation_z}));
        }
        require(cut_results.size() == 2 &&
                    cut_results.at(cut_target_a_id).volume <
                        repeated_top.find_occurrence(cut_target_a_id)
                            ->calculated_source->volume &&
                    cut_results.at(cut_target_b_id).volume <
                        repeated_top.find_occurrence(cut_target_b_id)
                            ->calculated_source->volume &&
                    repeated_top.find_occurrence(cut_excluded_id)
                            ->calculated_source->volume == source.back().volume,
                "Assembly cut changed a non-target occurrence");
        bool nested_cut_rejected = false;
        repeated_top.cuts.back().target_occurrence_ids.push_back(top_middle_a_id);
        try {
            static_cast<void>(repeated_top.build_scene());
        } catch (const std::runtime_error&) {
            nested_cut_rejected = true;
        }
        require(!nested_cut_rejected,
                "Assembly cut rejected a nested Assembly component occurrence");
        repeated_top.cuts.back().target_occurrence_ids.pop_back();
        require(middle_inner_a_id != middle_inner_b_id &&
                    top_middle_a_id != top_middle_b_id,
                "Repeated Assembly sources reused occurrence identity");
        auto broken_cut_target = loaded;
        broken_cut_target.cuts.front().definition.extrusion.extent =
            zima::document::ExtrusionExtent::UpToPlane;
        broken_cut_target.cuts.front().definition.extrusion.target_face = {
            "missing-owner", "missing-face",
            zima::assembly::InstancePath{}.child(first_id).encoded()};
        bool broken_cut_target_rejected = false;
        try {
            static_cast<void>(broken_cut_target.build_scene());
        } catch (const std::runtime_error&) {
            broken_cut_target_rejected = true;
        }
        require(broken_cut_target_rejected,
                "Assembly accepted a cut with a missing persisted target face");
        const auto point_for_path = [&](const std::string& path) {
            const auto found = std::find_if(
                loaded_scene.original_references.points.begin(),
                loaded_scene.original_references.points.end(),
                [&](const auto& point) {
                    return point.reference.instance_path == path;
                });
            if (found == loaded_scene.original_references.points.end()) {
                throw std::runtime_error("Original solid point reference is missing");
            }
            return *found;
        };
        const auto dependent_point_source =
            point_for_path(zima::assembly::InstancePath{}.child(second_id).encoded());
        const auto prerequisite_point_source =
            point_for_path(zima::assembly::InstancePath{}.child(first_id).encoded());

        // Embedded placement-reference table (component.placement_references,
        // the Python-style reference stored directly on the occurrence rather
        // than a separate top-level Mate object): PointCoincident row placed
        // on the second occurrence, referencing the first occurrence's point,
        // solved via calculate_placement_references() and round-tripped
        // through save/load exactly like the top-level mates vector above.
        auto placement_reference_assembly = loaded;
        auto placement_second_it = std::find_if(
            placement_reference_assembly.components.begin(),
            placement_reference_assembly.components.end(),
            [&](const auto& component) { return component.occurrence_id == second_id; });
        require(placement_second_it != placement_reference_assembly.components.end(),
                "Second occurrence missing before placement-reference test");
        auto* placement_second = &*placement_second_it;
        placement_second->placement_references.push_back(
            zima::assembly::ComponentPlacementReference{
                zima::assembly::MateKind::PointCoincident,
                {zima::assembly::MateReferenceKind::Point,
                 zima::assembly::InstancePath{}.child(second_id),
                 dependent_point_source.reference.owner_id,
                 dependent_point_source.reference.semantic_key},
                {zima::assembly::MateReferenceKind::Point,
                 zima::assembly::InstancePath{}.child(first_id),
                 prerequisite_point_source.reference.owner_id,
                 prerequisite_point_source.reference.semantic_key},
                0.0, false});
        placement_reference_assembly.calculate_placement_references();
        auto placement_solved_it = std::find_if(
            placement_reference_assembly.components.begin(),
            placement_reference_assembly.components.end(),
            [&](const auto& component) { return component.occurrence_id == second_id; });
        const auto* placement_solved = placement_solved_it !=
            placement_reference_assembly.components.end() ? &*placement_solved_it : nullptr;
        require(placement_solved != nullptr &&
                    std::abs(placement_solved->placement.x - first.placement.x) < 1.0e-7 &&
                    std::abs(placement_solved->placement.y - first.placement.y) < 1.0e-7 &&
                    std::abs(placement_solved->placement.z - first.placement.z) < 1.0e-7,
                "calculate_placement_references() did not align the occurrence "
                "with its embedded PointCoincident reference");
        const auto placement_reference_path = std::filesystem::temp_directory_path() /
            "zima-cad-cpp-placement-reference-contract.asmz";
        placement_reference_assembly.save(placement_reference_path);
        const auto loaded_placement_reference =
            zima::assembly::AssemblyDocument::load(placement_reference_path,fixture_sources(placement_reference_assembly));
        std::filesystem::remove(placement_reference_path);
        auto reloaded_placement_component_it = std::find_if(
            loaded_placement_reference.components.begin(),
            loaded_placement_reference.components.end(),
            [&](const auto& component) { return component.occurrence_id == second_id; });
        const auto* reloaded_placement_component = reloaded_placement_component_it !=
            loaded_placement_reference.components.end() ? &*reloaded_placement_component_it : nullptr;
        require(reloaded_placement_component != nullptr &&
                    reloaded_placement_component->placement_references ==
                        placement_solved->placement_references,
                "Embedded placement_references did not survive save/load");
        // The removed top-level add_mate() ownership rejection no longer
        // applies: per-component rows have no shared Assembly-wide mate ID /
        // parent-ownership validation layer to reject nested storage up front.
        const auto resolved_dependent_point =
            placement_reference_assembly.resolve_point(
                placement_solved->placement_references.front().component_reference);
        const auto resolved_prerequisite_point =
            placement_reference_assembly.resolve_point(
                placement_solved->placement_references.front().target_reference);
        require(std::abs(resolved_dependent_point.point.x -
                             resolved_prerequisite_point.point.x) < 1.0e-7 &&
                    std::abs(resolved_dependent_point.point.y -
                             resolved_prerequisite_point.point.y) < 1.0e-7 &&
                    std::abs(resolved_dependent_point.point.z -
                             resolved_prerequisite_point.point.z) < 1.0e-7 &&
                    placement_reference_assembly.remaining_degrees_of_freedom(second_id) == 3,
                "Point placement reference did not align persisted original-solid points");
        auto redundant_point_assembly = placement_reference_assembly;
        auto redundant_point_it = std::find_if(
            redundant_point_assembly.components.begin(),
            redundant_point_assembly.components.end(),
            [&](const auto& component) { return component.occurrence_id == second_id; });
        require(redundant_point_it != redundant_point_assembly.components.end(),
                "Second occurrence missing before redundant point-reference test");
        redundant_point_it->placement_references.push_back(
            placement_solved->placement_references.front());
        redundant_point_it->placement_references.back().id=zima::kernel::make_stable_id();
        redundant_point_assembly.calculate_placement_references();
        require(redundant_point_assembly.remaining_degrees_of_freedom(second_id) == 3,
                "Redundant placement reference was counted as three new constraints");

        auto placement_reference_angle_assembly = loaded;
        auto placement_angle_component_it = std::find_if(
            placement_reference_angle_assembly.components.begin(),
            placement_reference_angle_assembly.components.end(),
            [&](const auto& component) { return component.occurrence_id == second_id; });
        require(placement_angle_component_it !=
                    placement_reference_angle_assembly.components.end(),
                "Second occurrence missing before placement-reference dimension test");
        placement_angle_component_it->placement_references.clear();
        placement_angle_component_it->placement_references.push_back(
            {zima::assembly::MateKind::PlaneAngle,
             {zima::assembly::MateReferenceKind::Face,
              zima::assembly::InstancePath{}.child(second_id),
              "same-source-container", "start:from:6:region"},
             {zima::assembly::MateReferenceKind::Face,
              zima::assembly::InstancePath{}.child(first_id),
              "same-source-container", "start:from:6:region"},
             45.0, false});
        placement_reference_angle_assembly.calculate_placement_references();
        const auto placement_angle_scene =
            placement_reference_angle_assembly.build_scene();
        const std::string expected_placement_dimension_key =
            "placement-reference:" + second_id + ":0";
        auto placement_dimension_it = std::find_if(
            placement_angle_scene.dimensions.begin(),
            placement_angle_scene.dimensions.end(),
            [&](const auto& dimension) {
                return dimension.reference.semantic_key ==
                    expected_placement_dimension_key;
            });
        require(placement_dimension_it != placement_angle_scene.dimensions.end() &&
                    placement_dimension_it->unit_suffix == " °" &&
                    std::abs(placement_dimension_it->value - 45.0) < 1.0e-7,
                "build_scene() did not emit a dimension overlay for the "
                "embedded PlaneAngle placement reference");
        {
            auto own_origin=placement_reference_angle_assembly;
            auto& row=own_origin.components.back().placement_references.front();
            row.target_reference={zima::assembly::MateReferenceKind::Face,{},own_origin.document_id+":origin","origin:plane:xy"};
            own_origin.calculate_placement_references();
            const auto displayed=own_origin.build_scene();
            require(std::ranges::any_of(displayed.dimensions,[&](const auto& dimension){return dimension.reference.semantic_key==expected_placement_dimension_key&&dimension.kind==zima::kernel::ViewerDimensionKind::Angular;}),"Angle to Assembly origin has no visible dimension");
        }
        {
            auto hinged = placement_reference_angle_assembly;
            auto& source = hinged.components.front();
            auto& moving = hinged.components.back();
            zima::kernel::ViewerAxis axis;
            axis.reference = {"hinge", "axis", {}};
            axis.point = {12,34,56};
            axis.direction = placement_dimension_it->plane_normal;
            // Put the hinge packet in the Assembly frame to isolate annotation
            // placement from the already tested component solver.
            source.placement = {};
            auto snapshot=source.calculated_source.get();
            snapshot.mesh.original_references.axes.push_back(axis);
            source.calculated_source=std::move(snapshot);
            moving.placement_references.push_back({zima::assembly::MateKind::AxisCoincident,
                {zima::assembly::MateReferenceKind::Axis, zima::assembly::InstancePath{}.child(second_id), "hinge", "axis"},
                {zima::assembly::MateReferenceKind::Axis, zima::assembly::InstancePath{}.child(first_id), "hinge", "axis"},0,false});
            const auto original_placement=moving.placement;
            const auto shown=hinged.build_scene();
            const auto dim=std::ranges::find(shown.dimensions,expected_placement_dimension_key,
                [](const auto& value){return value.reference.semantic_key;});
            require(dim!=shown.dimensions.end() && std::hypot(dim->witness_first.x-12,dim->witness_first.y-34,dim->witness_first.z-56)<1e-8,
                "Plane-angle arc is not centered at the hinge axis");
            require(moving.placement == original_placement && dim->value==45,
                "Annotation changed angle or component placement");
        }
        placement_angle_component_it->placement_references.front().offset = 0.0;
        placement_reference_angle_assembly.calculate_placement_references();
        const auto zero_angle_scene =
            placement_reference_angle_assembly.build_scene();
        require(std::none_of(zero_angle_scene.dimensions.begin(),
                    zero_angle_scene.dimensions.end(),
                    [&](const auto& dimension) {
                        return dimension.reference.semantic_key ==
                            expected_placement_dimension_key;
                    }),
                "Zero-valued angular Assembly placement reference still "
                "created a viewer dimension");

        auto angled_assembly = loaded;
        auto angled_component_it = std::find_if(
            angled_assembly.components.begin(), angled_assembly.components.end(),
            [&](const auto& component) { return component.occurrence_id == second_id; });
        require(angled_component_it != angled_assembly.components.end(),
                "Second occurrence missing before plane-angle test");
        angled_component_it->placement_references.push_back(
            {zima::assembly::MateKind::PlaneAngle,
             {zima::assembly::MateReferenceKind::Face,
              zima::assembly::InstancePath{}.child(second_id),
              "same-source-container", "start:from:6:region"},
             {zima::assembly::MateReferenceKind::Face,
              zima::assembly::InstancePath{}.child(first_id),
              "same-source-container", "start:from:6:region"},
             60.0, false, 30.0, 90.0});
        angled_assembly.calculate_placement_references();
        const auto angled_dependent = angled_assembly.resolve_plane(
            angled_component_it->placement_references.front().component_reference);
        const auto angled_prerequisite = angled_assembly.resolve_plane(
            angled_component_it->placement_references.front().target_reference);
        const double angle_alignment =
            angled_dependent.plane.normal.x * angled_prerequisite.plane.normal.x +
            angled_dependent.plane.normal.y * angled_prerequisite.plane.normal.y +
            angled_dependent.plane.normal.z * angled_prerequisite.plane.normal.z;
        require(std::abs(angle_alignment - 0.5) < 1.0e-7 &&
                    angled_assembly.remaining_degrees_of_freedom(second_id) == 5,
                "Plane angle placement reference did not reach its requested angle");
        for(const bool flip:{false,true})for(const double angle:{-1080.,-725.,-540.,-450.,-360.,-181.,-180.,-0.,0.,180.,181.,360.,450.,540.,725.,1080.}) {
            auto turns=angled_assembly;auto* component=turns.find_occurrence(second_id);
            auto& row=component->placement_references.front();row.offset=angle;row.flip=flip;row.lower_limit=-1440.;row.upper_limit=1440.;
            turns.calculate_placement_references();
            const auto measured=turns.measure_placement_reference(row);
            require(measured&&std::abs(*measured-angle)<1e-6,"Multi-turn mate lost its authored angle branch");
            const auto a=turns.resolve_plane(row.component_reference).plane.normal,b=turns.resolve_plane(row.target_reference).plane.normal;
            const double expected=std::cos(std::remainder(angle,360.)*std::acos(-1.)/180.)*(flip?-1.:1.);
            require(std::abs(a.x*b.x+a.y*b.y+a.z*b.z-expected)<1e-7,"Multi-turn plane equation differs from exact oriented normals");
            require(row.offset==angle&&std::signbit(row.offset)==std::signbit(angle)&&row.lower_limit==-1440.&&row.upper_limit==1440.,"Solver rewrote authored turns, zero side or limits");
            if(angle==450.||angle==-725.) {
                const auto file=std::filesystem::temp_directory_path()/"zima-mate-multiple-turns.asmz";turns.save(file);
                auto restored=zima::assembly::AssemblyDocument::load(file,fixture_sources(turns));restored.calculate_placement_references();
                const auto verify_turn=[&](const auto& value,double expected){const auto& saved=value.find_occurrence(second_id)->placement_references.front();const auto measured=value.measure_placement_reference(saved);require(saved.offset==expected&&saved.flip==flip&&saved.lower_limit==-1440.&&saved.upper_limit==1440.&&measured&&std::abs(*measured-expected)<1e-6,"Persistence or Undo/Redo lost a multi-turn mate");};
                verify_turn(restored,angle);zima::assembly::AssemblySession history(restored);
                auto changed=restored;changed.find_occurrence(second_id)->placement_references.front().offset+=360.;changed.calculate_placement_references();history.commit(std::move(changed));
                require(history.undo(),"Multi-turn Undo failed");verify_turn(history.document(),angle);
                require(history.redo(),"Multi-turn Redo failed");verify_turn(history.document(),angle+360.);std::filesystem::remove(file);
            }
        }
        const auto angled_placement = angled_assembly.components.back().placement;
        angled_assembly.calculate_placement_references();
        require(angled_assembly.components.back().placement.rotation_x ==
                    angled_placement.rotation_x &&
                    angled_assembly.components.back().placement.rotation_y ==
                    angled_placement.rotation_y &&
                    angled_assembly.components.back().placement.rotation_z ==
                    angled_placement.rotation_z,
                "Plane angle placement reference was not idempotent");
        const auto angled_scene = angled_assembly.build_scene();
        require(angled_scene.dimensions.size() == 1 &&
                    angled_scene.dimensions.front().reference.owner_id ==
                        angled_assembly.document_id &&
                    angled_scene.dimensions.front().reference.semantic_key ==
                        "placement-reference:" + second_id + ":0" &&
                    angled_scene.dimensions.front().unit_suffix == " °" &&
                    angled_scene.dimensions.front().value == 60.0,
                "Plane angle placement reference did not create its editable viewer dimension");
        const auto limited_mate_path = std::filesystem::temp_directory_path() /
            "zima-cad-cpp-limited-mate-contract.asmz";
        angled_assembly.save(limited_mate_path);
        const auto loaded_limited_mate =
            zima::assembly::AssemblyDocument::load(limited_mate_path,fixture_sources(angled_assembly));
        std::filesystem::remove(limited_mate_path);
        const auto& loaded_limited_reference =
            loaded_limited_mate.components.back().placement_references.front();
        require(loaded_limited_reference.lower_limit == 30.0 &&
                    loaded_limited_reference.upper_limit == 90.0,
                "Placement reference absolute limits did not survive save/load");
        auto value_edit = loaded_limited_mate;
        auto& limited_value_row =
            value_edit.components.back().placement_references.front();
        limited_value_row.offset = 75.0;
        value_edit.calculate_placement_references();
        require(limited_value_row.offset == 75.0,
                "Placement reference value edit did not preserve the requested offset");
        const auto valid_value_placement = value_edit.components.back().placement;
        limited_value_row.offset = 100.0;
        value_edit.calculate_placement_references();
        require(limited_value_row.offset == 100.0 &&
                    value_edit.components.back().placement.rotation_x !=
                        valid_value_placement.rotation_x &&
                    value_edit.components.back().placement.rotation_y ==
                        valid_value_placement.rotation_y,
                "Placement reference edit outside persisted limits did not re-solve as stored");
        limited_value_row.offset = 75.0;
        value_edit.calculate_placement_references();
        require(std::abs(value_edit.components.back().placement.rotation_x-valid_value_placement.rotation_x)<1e-7 &&
                    std::abs(value_edit.components.back().placement.rotation_y-valid_value_placement.rotation_y)<1e-7 &&
                    std::abs(value_edit.components.back().placement.rotation_z-valid_value_placement.rotation_z)<1e-7,
                "Restoring a valid placement-reference value did not restore the valid solve");
        require(std::abs(zima::assembly::AssemblyDocument::project_linear_drag_value(
                    {0.0, 0.0, 0.0}, {0.0, 0.0, 1.0},
                    {5.0, 0.0, 7.0}, {-1.0, 0.0, 0.0}) - 7.0) < 1.0e-9 &&
                    std::abs(zima::assembly::AssemblyDocument::project_linear_drag_value(
                    {0.0, 0.0, 0.0}, {0.0, 0.0, 1.0},
                    {0.0, 0.0, 7.0}, {0.0, 0.0, 1.0}) - 7.0) < 1.0e-9,
                "Assembly linear drag ray was not projected onto the mate axis");
        require(std::abs(
                    zima::assembly::AssemblyDocument::project_angular_drag_value(
                        {0.0, 0.0, 0.0}, {1.0, 0.0, 0.0}, {0.0,0.0,1.0},
                        {0.0, 10.0, 10.0}, {0.0, 0.0, -1.0}) - 90.0) < 1.0e-9 &&
                    std::abs(
                        zima::assembly::AssemblyDocument::project_angular_drag_value(
                            {0.0, 0.0, 0.0}, {1.0, 0.0, 0.0}, {0.0,0.0,1.0},
                            {10.0, 0.0, 10.0}, {0.0, 0.0, -1.0})) < 1.0e-9,
                "Assembly angular drag ray did not produce a stable signed value");
        require(std::abs(zima::assembly::AssemblyDocument::project_angular_drag_value(
            {0,0,0},{1,0,0},{0,0,1},{0,-10,10},{0,0,-1})+90)<1e-9,
            "Angular dragging discarded the negative side of its oriented plane");
        auto plane_angled_assembly = loaded;
        auto plane_angle_component_it = std::find_if(
            plane_angled_assembly.components.begin(),
            plane_angled_assembly.components.end(),
            [&](const auto& component) { return component.occurrence_id == second_id; });
        require(plane_angle_component_it != plane_angled_assembly.components.end(),
                "Second occurrence missing before plane-angle test");
        plane_angle_component_it->placement_references.push_back(
            {zima::assembly::MateKind::PlaneAngle,
             {zima::assembly::MateReferenceKind::Face,
              zima::assembly::InstancePath{}.child(second_id),
              "same-source-container", "start:from:6:region"},
             {zima::assembly::MateReferenceKind::Face,
              zima::assembly::InstancePath{}.child(first_id),
              "same-source-container", "end:from:6:region"},
             45.0, false});
        plane_angled_assembly.calculate_placement_references();
        const auto plane_angled_dependent = plane_angled_assembly.resolve_plane(
            plane_angle_component_it->placement_references.front().component_reference);
        const auto plane_angled_prerequisite = plane_angled_assembly.resolve_plane(
            plane_angle_component_it->placement_references.front().target_reference);
        const double plane_angle_alignment =
            plane_angled_dependent.plane.normal.x *
                plane_angled_prerequisite.plane.normal.x +
            plane_angled_dependent.plane.normal.y *
                plane_angled_prerequisite.plane.normal.y +
            plane_angled_dependent.plane.normal.z *
                plane_angled_prerequisite.plane.normal.z;
        require(std::abs(plane_angle_alignment - std::sqrt(0.5)) < 1.0e-7 &&
                    plane_angled_assembly.remaining_degrees_of_freedom(second_id) == 5,
                "Plane angle placement reference did not reach its requested angle");
        auto mated_assembly = loaded;
        auto mated_component_it = std::find_if(
            mated_assembly.components.begin(), mated_assembly.components.end(),
            [&](const auto& component) { return component.occurrence_id == second_id; });
        require(mated_component_it != mated_assembly.components.end(),
                "Second occurrence missing before plane-coincident test");
        mated_component_it->placement_references.push_back(
            {zima::assembly::MateKind::PlaneCoincident,
             {zima::assembly::MateReferenceKind::Face,
              zima::assembly::InstancePath{}.child(second_id),
              "same-source-container", "start:from:6:region"},
             {zima::assembly::MateReferenceKind::Face,
              zima::assembly::InstancePath{}.child(first_id),
              "same-source-container", "end:from:6:region"},
             2.5, false});
        const auto dependent_plane = mated_assembly.resolve_plane(
            mated_component_it->placement_references.front().component_reference);
        const auto prerequisite_plane = mated_assembly.resolve_plane(
            mated_component_it->placement_references.front().target_reference);
        require(dependent_plane.status == zima::assembly::MateStatus::Valid &&
                    prerequisite_plane.status == zima::assembly::MateStatus::Valid &&
                    std::abs(dependent_plane.plane.point.z - 30.0) < 1.0e-7 &&
                    std::abs(prerequisite_plane.plane.point.z - 15.0) < 1.0e-7,
                "Persisted viewer packet did not resolve the selected planes");
        auto missing_reference =
            mated_component_it->placement_references.front().component_reference;
        missing_reference.semantic_key = "missing-face";
        require(mated_assembly.resolve_plane(missing_reference).status ==
                    zima::assembly::MateStatus::MissingReference,
                "Missing persisted face reference was not detected");
        mated_assembly.calculate_placement_references();
        const auto calculated_dependent = mated_assembly.resolve_plane(
            mated_component_it->placement_references.front().component_reference);
        const auto calculated_prerequisite = mated_assembly.resolve_plane(
            mated_component_it->placement_references.front().target_reference);
        const auto& calculated_normal = calculated_prerequisite.plane.normal;
        const double calculated_offset =
            (calculated_dependent.plane.point.x - calculated_prerequisite.plane.point.x) *
                calculated_normal.x +
            (calculated_dependent.plane.point.y - calculated_prerequisite.plane.point.y) *
                calculated_normal.y +
            (calculated_dependent.plane.point.z - calculated_prerequisite.plane.point.z) *
                calculated_normal.z;
        const auto calculated_placement = mated_assembly.components.back().placement;
        mated_assembly.calculate_placement_references();
        require(std::abs(calculated_offset - 2.5) < 1.0e-7 &&
                    mated_assembly.components.back().placement.x == calculated_placement.x &&
                    mated_assembly.components.back().placement.y == calculated_placement.y &&
                    mated_assembly.components.back().placement.z == calculated_placement.z,
                "Plane placement reference did not calculate its offset idempotently");
        const auto mated_scene = mated_assembly.build_scene();
        require(mated_scene.dimensions.size() == 1 &&
                    mated_scene.dimensions.front().reference.owner_id ==
                        mated_assembly.document_id &&
                    mated_scene.dimensions.front().reference.semantic_key ==
                        "placement-reference:" + second_id + ":0" &&
                    mated_scene.dimensions.front().unit_suffix == "mm" &&
                    mated_scene.dimensions.front().value == 2.5,
                "Plane placement reference did not create its editable viewer dimension");
        auto flipped_plane_assembly = loaded;
        auto flipped_component_it = std::find_if(
            flipped_plane_assembly.components.begin(),
            flipped_plane_assembly.components.end(),
            [&](const auto& component) { return component.occurrence_id == second_id; });
        require(flipped_component_it != flipped_plane_assembly.components.end(),
                "Second occurrence missing before flipped-plane test");
        flipped_component_it->placement_references.push_back(
            {zima::assembly::MateKind::PlaneCoincident,
             {zima::assembly::MateReferenceKind::Face,
              zima::assembly::InstancePath{}.child(second_id),
              "same-source-container", "start:from:6:region"},
             {zima::assembly::MateReferenceKind::Face,
              zima::assembly::InstancePath{}.child(first_id),
              "same-source-container", "end:from:6:region"},
             0.0, true});
        flipped_plane_assembly.calculate_placement_references();
        const auto flipped_dependent = flipped_plane_assembly.resolve_plane(
            flipped_component_it->placement_references.front().component_reference);
        const auto flipped_prerequisite = flipped_plane_assembly.resolve_plane(
            flipped_component_it->placement_references.front().target_reference);
        const double flipped_alignment =
            flipped_dependent.plane.normal.x * flipped_prerequisite.plane.normal.x +
            flipped_dependent.plane.normal.y * flipped_prerequisite.plane.normal.y +
            flipped_dependent.plane.normal.z * flipped_prerequisite.plane.normal.z;
        require(std::abs(flipped_alignment + 1.0) < 1.0e-7,
                "Flipped plane placement reference did not preserve opposite face orientation");
        for (const bool flip : {false, true, false, true}) {
            flipped_component_it->placement_references.front().flip = flip;
            flipped_plane_assembly.calculate_placement_references();
            const auto& row = flipped_component_it->placement_references.front();
            const auto a = flipped_plane_assembly.resolve_plane(row.component_reference).plane.normal;
            const auto b = flipped_plane_assembly.resolve_plane(row.target_reference).plane.normal;
            require(std::abs(a.x*b.x+a.y*b.y+a.z*b.z-(flip?-1.0:1.0)) < 1e-7,
                "Plane Flip failed to restore its absolute orientation on repeated toggles");
        }
        // At zero distance the explicit Flip flag still distinguishes the two
        // face orientations. Preserve the numeric sign too through native I/O.
        const auto side_path=std::filesystem::temp_directory_path()/"zima-assembly-zero-sides.asmz";
        for(const bool flip:{false,true})for(const double offset:{0.0,-0.0,2.5,-2.5}) {
            auto side_document=flipped_plane_assembly;
            auto* component=side_document.find_occurrence(second_id);
            component->placement_references.front().flip=flip;
            component->placement_references.front().offset=offset;
            const auto check_side=[&](const auto& model) {
                const auto& row=model.find_occurrence(second_id)->placement_references.front();
                require(row.flip==flip&&row.offset==offset&&std::signbit(row.offset)==std::signbit(offset),
                    "Assembly lost the authored side or signed offset");
                const auto a=model.resolve_plane(row.component_reference),b=model.resolve_plane(row.target_reference);
                require(a.status==zima::assembly::MateStatus::Valid&&b.status==zima::assembly::MateStatus::Valid,
                    "Assembly side test lost its plane reference");
                const auto& n=b.plane.normal;
                const auto alignment=a.plane.normal.x*n.x+a.plane.normal.y*n.y+a.plane.normal.z*n.z;
                const auto distance=(a.plane.point.x-b.plane.point.x)*n.x+
                    (a.plane.point.y-b.plane.point.y)*n.y+(a.plane.point.z-b.plane.point.z)*n.z;
                require(std::abs(alignment-(flip?-1.:1.))<1e-7&&std::abs(distance-offset)<1e-7,
                    "Assembly chose the wrong face side or signed separation");
            };
            side_document.calculate_placement_references();check_side(side_document);
            side_document.save(side_path);
            auto restored=zima::assembly::AssemblyDocument::load(side_path,fixture_sources(side_document));
            check_side(restored);restored.calculate_placement_references();check_side(restored);
            zima::assembly::AssemblySession side_session(restored);
            auto changed=restored;changed.find_occurrence(second_id)->placement_references.front().flip=!flip;
            changed.calculate_placement_references();side_session.commit(std::move(changed));
            require(side_session.undo(),"Cannot Undo Assembly side change");check_side(side_session.document());
            require(side_session.redo(),"Cannot Redo Assembly side change");
            const auto& changed_row=side_session.document().find_occurrence(second_id)->placement_references.front();
            const auto a=side_session.document().resolve_plane(changed_row.component_reference).plane.normal;
            const auto b=side_session.document().resolve_plane(changed_row.target_reference).plane.normal;
            require(changed_row.flip==!flip&&std::abs(a.x*b.x+a.y*b.y+a.z*b.z-(flip?1.:-1.))<1e-7,
                "Redo lost the opposite Assembly face side");
        }
        std::filesystem::remove(side_path);
        const auto zero_offset_scene = flipped_plane_assembly.build_scene();
        require(std::none_of(zero_offset_scene.dimensions.begin(),
                    zero_offset_scene.dimensions.end(),
                    [&](const auto& dimension) {
                        return dimension.reference.semantic_key ==
                            "placement-reference:" + second_id + ":0";
                    }),
                "Zero-valued linear Assembly placement reference still "
                "created a viewer dimension");
        const auto flipped_mate_path = std::filesystem::temp_directory_path() /
            "zima-cad-cpp-flipped-mate-contract.asmz";
        flipped_plane_assembly.save(flipped_mate_path);
        const auto loaded_flipped_mates =
            zima::assembly::AssemblyDocument::load(flipped_mate_path,fixture_sources(flipped_plane_assembly));
        std::filesystem::remove(flipped_mate_path);
        require(loaded_flipped_mates.components.back().placement_references.front().flip,
                "Placement reference Flip did not survive save/load");
        auto broken_mate_assembly = mated_assembly;
        broken_mate_assembly.components.back().placement_references.front()
            .component_reference.semantic_key = "missing-face";
        broken_mate_assembly.calculate_placement_references();
        require(broken_mate_assembly.effectively_suppressed_occurrences().empty(),
                "Broken placement reference unexpectedly suppressed its dependent component");
        broken_mate_assembly.components.back().placement_references.front()
            .component_reference.semantic_key = "start:from:6:region";
        broken_mate_assembly.calculate_placement_references();
        const auto mate_path = std::filesystem::temp_directory_path() /
            "zima-cad-cpp-mate-contract.asmz";
        mated_assembly.save(mate_path);
        const auto loaded_mates = zima::assembly::AssemblyDocument::load(mate_path,fixture_sources(mated_assembly));
        std::filesystem::remove(mate_path);
        require(loaded_mates.components.back().placement_references ==
                    mated_assembly.components.back().placement_references,
                "Placement reference did not survive save/load");
        auto lifecycle = loaded_mates;
        lifecycle.components.front().suppressed = true;
        lifecycle.calculate_placement_references();
        const auto suppressed_lifecycle =
            lifecycle.effectively_suppressed_occurrences();
        require(suppressed_lifecycle.contains(first_id) &&
                    !suppressed_lifecycle.contains(second_id),
                "Suppressed prerequisite component unexpectedly propagated through placement references");
        lifecycle.components.front().suppressed = false;
        lifecycle.components.back().placement_references.front().offset = 7.0;
        lifecycle.calculate_placement_references();
        require(lifecycle.components.back().placement_references.size() == 1 &&
                    lifecycle.components.back().placement_references.front().offset ==
                        7.0,
                "Editing a placement reference lost its row identity or calculation");
        lifecycle.components.back().placement_references.clear();
        require(lifecycle.components.back().placement_references.empty(),
                "Removing a placement reference left its row behind");
        zima::assembly::AssemblySession mate_session(mated_assembly);
        auto suppressed_revision = mate_session.document();
        suppressed_revision.components.back().placement_references.clear();
        suppressed_revision.calculate_placement_references();
        mate_session.commit(std::move(suppressed_revision));
        require(mate_session.revision() == 1 &&
                    mate_session.document().components.back().placement_references.empty() &&
                    mate_session.undo() &&
                    !mate_session.document().components.back().placement_references.empty() &&
                    mate_session.redo() &&
                    mate_session.document().components.back().placement_references.empty(),
                "Placement-reference row removal did not behave as one Undo/Redo revision");
        auto removed_revision = mate_session.document();
        removed_revision.components.back().placement_references.clear();
        mate_session.commit(std::move(removed_revision));
        require(mate_session.document().components.back().placement_references.empty() &&
                    mate_session.undo(),
                "Placement-reference removal did not restore its revision through Undo");
        auto freedom_document = loaded;
        auto& free_component = freedom_document.components.back();
        free_component.placement = {}; free_component.grounded = false;
        free_component.placement_references.clear();
        auto origin_part = zima::document::PartDocument::create_default();
        free_component.source_document_id = origin_part.document_id;

        const auto moving_origin = free_component.source_document_id + ":origin";
        const auto fixed_origin = freedom_document.document_id + ":origin";
        const auto make_origin_mate = [&](zima::assembly::MateReferenceKind kind, const char* semantic) {
            return zima::assembly::ComponentPlacementReference{
                kind == zima::assembly::MateReferenceKind::Point ? zima::assembly::MateKind::PointCoincident :
                kind == zima::assembly::MateReferenceKind::Axis ? zima::assembly::MateKind::AxisCoincident : zima::assembly::MateKind::PlaneCoincident,
                {kind, zima::assembly::InstancePath{}.child(second_id), moving_origin, semantic},
                {kind, {}, fixed_origin, semantic}};
        };
        free_component.placement_references.push_back(make_origin_mate(zima::assembly::MateReferenceKind::Axis,"origin:axis:z"));
        freedom_document.calculate_placement_references();
        const auto axial_freedom = freedom_document.component_constraint_state(second_id);
        require(axial_freedom.remaining_dof == 2 &&
            axial_freedom.coordinate_free == std::array{false,false,true,false,false,true},
            "Coaxial origins must retain only axial translation and rotation");
        free_component.placement_references.push_back(free_component.placement_references.front());
        free_component.placement_references.back().id=zima::kernel::make_stable_id();
        require(freedom_document.component_constraint_state(second_id).remaining_dof == 2,
            "Redundant coaxial rows removed additional freedoms");
        free_component.placement_references.pop_back();
        free_component.placement_references.push_back(make_origin_mate(zima::assembly::MateReferenceKind::Face,"origin:plane:xy"));
        freedom_document.calculate_placement_references();
        const auto planar_axial_freedom = freedom_document.component_constraint_state(second_id);
        require(planar_axial_freedom.remaining_dof == 1 &&
            planar_axial_freedom.coordinate_free == std::array{false,false,false,false,false,true},
            "Coaxial axes and an end plane must retain only axial rotation");
        free_component.placement_references = {
            make_origin_mate(zima::assembly::MateReferenceKind::Point,"origin:point"),
            make_origin_mate(zima::assembly::MateReferenceKind::Axis,"origin:axis:x"),
            make_origin_mate(zima::assembly::MateReferenceKind::Axis,"origin:axis:y")};
        freedom_document.calculate_placement_references();
        const auto fixed_freedom = freedom_document.component_constraint_state(second_id);
        require(fixed_freedom.remaining_dof == 0 && std::ranges::none_of(fixed_freedom.coordinate_free, [](bool free) { return free; }),
            "Coincident origin frames leave editable placement coordinates");

        free_component.placement_references = {make_origin_mate(zima::assembly::MateReferenceKind::Face,"origin:plane:xy")};
        free_component.placement_references[0].mate_type = zima::assembly::MateKind::PlaneAngle;
        require(freedom_document.component_constraint_state(second_id).remaining_dof == 4,
            "Zero-degree angular mate lost its two rotational constraints");

        auto rotated_axis_mate = loaded;
        rotated_axis_mate.components.back().placement.x = 25.0;
        rotated_axis_mate.components.back().placement.rotation_x = 90.0;
        rotated_axis_mate.components.back().placement_references.push_back(
            {zima::assembly::MateKind::AxisCoincident,
             {zima::assembly::MateReferenceKind::Axis,
              zima::assembly::InstancePath{}.child(second_id),
              "same-source-container", "fixture-axis:z"},
             {zima::assembly::MateReferenceKind::Axis,
              zima::assembly::InstancePath{}.child(first_id),
              "same-source-container", "fixture-axis:z"},
             0.0, false});
        rotated_axis_mate.calculate_placement_references();
        const auto rotated_axis_dependent = rotated_axis_mate.resolve_axis(
            rotated_axis_mate.components.back().placement_references.front()
                .component_reference);
        const auto rotated_axis_prerequisite = rotated_axis_mate.resolve_axis(
            rotated_axis_mate.components.back().placement_references.front()
                .target_reference);
        const double rotated_axis_alignment =
            rotated_axis_dependent.axis.direction.x *
                rotated_axis_prerequisite.axis.direction.x +
            rotated_axis_dependent.axis.direction.y *
                rotated_axis_prerequisite.axis.direction.y +
            rotated_axis_dependent.axis.direction.z *
                rotated_axis_prerequisite.axis.direction.z;
        const auto rotated_axis_placement = rotated_axis_mate.components.back().placement;
        rotated_axis_mate.calculate_placement_references();
        require(std::abs(std::abs(rotated_axis_alignment) - 1.0) < 1.0e-7 &&
                    std::abs(rotated_axis_mate.components.back().placement.rotation_x -
                             rotated_axis_placement.rotation_x) < 1.0e-7 &&
                    std::abs(rotated_axis_mate.components.back().placement.rotation_y -
                             rotated_axis_placement.rotation_y) < 1.0e-7 &&
                    std::abs(rotated_axis_mate.components.back().placement.rotation_z -
                             rotated_axis_placement.rotation_z) < 1.0e-7,
                "Axis placement reference did not rotate a perpendicular axis idempotently");
        const auto rotated_mate_path = std::filesystem::temp_directory_path() /
            "zima-cad-cpp-rotated-mate-contract.asmz";
        rotated_axis_mate.save(rotated_mate_path);
        const auto loaded_rotated_mate =
            zima::assembly::AssemblyDocument::load(rotated_mate_path,fixture_sources(rotated_axis_mate));
        std::filesystem::remove(rotated_mate_path);
        require(std::abs(loaded_rotated_mate.components.back().placement.rotation_x -
                         rotated_axis_placement.rotation_x) < 1.0e-7 &&
                    std::abs(loaded_rotated_mate.components.back().placement.rotation_y -
                             rotated_axis_placement.rotation_y) < 1.0e-7 &&
                    std::abs(loaded_rotated_mate.components.back().placement.rotation_z -
                             rotated_axis_placement.rotation_z) < 1.0e-7 &&
                    loaded_rotated_mate.components.back().placement_references.size() == 1,
                "Calculated rotational placement reference did not survive save/load");
        auto rotated_plane_mate = loaded;
        rotated_plane_mate.components.back().placement.rotation_y = 90.0;
        rotated_plane_mate.components.back().placement_references.push_back(
            {zima::assembly::MateKind::PlaneCoincident,
             {zima::assembly::MateReferenceKind::Face,
              zima::assembly::InstancePath{}.child(second_id),
              "same-source-container", "start:from:6:region"},
             {zima::assembly::MateReferenceKind::Face,
              zima::assembly::InstancePath{}.child(first_id),
              "same-source-container", "end:from:6:region"},
             4.0, false});
        rotated_plane_mate.calculate_placement_references();
        const auto rotated_plane_dependent = rotated_plane_mate.resolve_plane(
            rotated_plane_mate.components.back().placement_references.front()
                .component_reference);
        const auto rotated_plane_prerequisite = rotated_plane_mate.resolve_plane(
            rotated_plane_mate.components.back().placement_references.front()
                .target_reference);
        const double rotated_plane_alignment =
            rotated_plane_dependent.plane.normal.x *
                rotated_plane_prerequisite.plane.normal.x +
            rotated_plane_dependent.plane.normal.y *
                rotated_plane_prerequisite.plane.normal.y +
            rotated_plane_dependent.plane.normal.z *
                rotated_plane_prerequisite.plane.normal.z;
        const double rotated_plane_offset =
            (rotated_plane_dependent.plane.point.x -
             rotated_plane_prerequisite.plane.point.x) *
                rotated_plane_prerequisite.plane.normal.x +
            (rotated_plane_dependent.plane.point.y -
             rotated_plane_prerequisite.plane.point.y) *
                rotated_plane_prerequisite.plane.normal.y +
            (rotated_plane_dependent.plane.point.z -
             rotated_plane_prerequisite.plane.point.z) *
                rotated_plane_prerequisite.plane.normal.z;
        require(std::abs(std::abs(rotated_plane_alignment) - 1.0) < 1.0e-7 &&
                    std::abs(rotated_plane_offset - 4.0) < 1.0e-7,
                "Plane placement reference did not rotate and offset a perpendicular plane");
        auto combined_mates = loaded;
        combined_mates.components.back().placement.x = 20.0;
        combined_mates.components.back().placement_references.push_back(
            {zima::assembly::MateKind::AxisCoincident,
             {zima::assembly::MateReferenceKind::Axis,
              zima::assembly::InstancePath{}.child(second_id),
              "same-source-container", "fixture-axis:z"},
             {zima::assembly::MateReferenceKind::Axis,
              zima::assembly::InstancePath{}.child(first_id),
              "same-source-container", "fixture-axis:z"},
             0.0, false});
        combined_mates.components.back().placement_references.push_back(
            {zima::assembly::MateKind::PlaneCoincident,
             {zima::assembly::MateReferenceKind::Face,
              zima::assembly::InstancePath{}.child(second_id),
              "same-source-container", "start:from:6:region"},
             {zima::assembly::MateReferenceKind::Face,
              zima::assembly::InstancePath{}.child(first_id),
              "same-source-container", "end:from:6:region"},
             0.0, true});
        combined_mates.calculate_placement_references();
        const auto combined_axis_dependent = combined_mates.resolve_axis(
            combined_mates.components.back().placement_references.front()
                .component_reference);
        const auto combined_axis_prerequisite = combined_mates.resolve_axis(
            combined_mates.components.back().placement_references.front()
                .target_reference);
        require(combined_mates.components.back().placement_references.size() == 2 &&
                    std::abs(combined_axis_dependent.axis.point.x -
                             combined_axis_prerequisite.axis.point.x) < 1.0e-7 &&
                    std::abs(combined_axis_dependent.axis.point.y -
                             combined_axis_prerequisite.axis.point.y) < 1.0e-7,
                "Axis and plane mates did not preserve their independent constraints");
        auto two_plane_mates = loaded;
        two_plane_mates.components.back().placement = {23.0, 9.0, 14.0, 0.0, 0.0, 0.0};
        two_plane_mates.components.back().placement_references.push_back(
            {zima::assembly::MateKind::PlaneCoincident,
             {zima::assembly::MateReferenceKind::Face,
              zima::assembly::InstancePath{}.child(second_id),
              "same-source-container", "start:from:6:region"},
             {zima::assembly::MateReferenceKind::Face,
              zima::assembly::InstancePath{}.child(first_id),
              "same-source-container", "end:from:6:region"},
             0.0, false});
        two_plane_mates.components.back().placement_references.push_back(
            {zima::assembly::MateKind::PlaneCoincident,
             {zima::assembly::MateReferenceKind::Face,
              zima::assembly::InstancePath{}.child(second_id),
              "same-source-container", "generated:left"},
             {zima::assembly::MateReferenceKind::Face,
              zima::assembly::InstancePath{}.child(first_id),
              "same-source-container", "generated:right"},
             0.0, false});
        two_plane_mates.calculate_placement_references();
        require(two_plane_mates.components.back().placement_references.size() == 2,
                "Two independent plane placement references on one component were not preserved");
        auto two_axis_mates = loaded;
        two_axis_mates.components.back().placement = {23.0, 9.0, 14.0, 0.0, 0.0, 0.0};
        for (const auto* axis : {"fixture-axis:z", "fixture-axis:x"}) {
            two_axis_mates.components.back().placement_references.push_back(
                {zima::assembly::MateKind::AxisCoincident,
                 {zima::assembly::MateReferenceKind::Axis,
                  zima::assembly::InstancePath{}.child(second_id),
                  "same-source-container", axis},
                 {zima::assembly::MateReferenceKind::Axis,
                  zima::assembly::InstancePath{}.child(first_id),
                  "same-source-container", axis},
                 0.0, false});
        }
        two_axis_mates.calculate_placement_references();
        require(two_axis_mates.components.back().placement_references.size() == 2,
                "Two independent axis placement references on one component were not preserved");
        auto conflicting_mates = loaded;
        conflicting_mates.components.back().placement.x = 17.0;
        conflicting_mates.components.back().placement_references.push_back(
            {zima::assembly::MateKind::AxisCoincident,
             {zima::assembly::MateReferenceKind::Axis,
              zima::assembly::InstancePath{}.child(second_id),
              "same-source-container", "fixture-axis:z"},
             {zima::assembly::MateReferenceKind::Axis,
              zima::assembly::InstancePath{}.child(first_id),
              "same-source-container", "fixture-axis:z"},
             0.0, false});
        conflicting_mates.components.back().placement_references.push_back(
            {zima::assembly::MateKind::PlaneCoincident,
             {zima::assembly::MateReferenceKind::Face,
              zima::assembly::InstancePath{}.child(second_id),
              "same-source-container", "start:from:6:region"},
             {zima::assembly::MateReferenceKind::Face,
              zima::assembly::InstancePath{}.child(first_id),
              "same-source-container", "generated:right"},
             0.0, false});
        const auto before_conflict=conflicting_mates.components.back().placement;
        bool conflict_rejected=false;
        try { conflicting_mates.calculate_placement_references(); }
        catch(const std::runtime_error&) { conflict_rejected=true; }
        require(conflict_rejected && conflicting_mates.components.back().placement==before_conflict &&
                conflicting_mates.components.back().placement_references.size()==2,
                "Conflicting placement rows changed the previously valid component pose");
        // A planar angle consumes the hinge's remaining rotation; it must
        // preserve both the off-origin axis and the seated end face.
        auto hinge=loaded;
        auto& moving_hinge=hinge.components.back();moving_hinge.placement={23,9,14,0,0,0};
        const auto reference=[&](bool moving,zima::assembly::MateReferenceKind kind,const char* key) {
            return zima::assembly::MateReference{kind,zima::assembly::InstancePath{}.child(moving?second_id:first_id),"same-source-container",key};
        };
        moving_hinge.placement_references={
            {zima::assembly::MateKind::AxisCoincident,reference(true,zima::assembly::MateReferenceKind::Axis,"fixture-axis:z"),reference(false,zima::assembly::MateReferenceKind::Axis,"fixture-axis:z")},
            {zima::assembly::MateKind::PlaneCoincident,reference(true,zima::assembly::MateReferenceKind::Face,"start:from:6:region"),reference(false,zima::assembly::MateReferenceKind::Face,"end:from:6:region"),0.0,true}};
        hinge.calculate_placement_references();
        require(hinge.remaining_degrees_of_freedom(second_id)==1,"Seated hinge does not retain one physical rotation");
        // A bounded slider's display path follows the exact constrained axis,
        // including a rotated source, and never modifies its native definition.
        for(double tilt:{0.,37.,-61.}) {
            auto slider=hinge;
            slider.find_occurrence(first_id)->placement.rotation_y=tilt;
            auto* moving=slider.find_occurrence(second_id);
            auto& stroke=moving->placement_references[1];
            stroke.offset=2.5;stroke.lower_limit=-8.5;stroke.upper_limit=13.25;
            slider.calculate_placement_references();
            const auto before=moving->placement;
            const auto rows=moving->placement_references;
            const auto normal=slider.resolve_plane(stroke.target_reference).plane.normal;
            const auto norm=std::hypot(normal.x,normal.y,normal.z);
            const auto started=std::chrono::steady_clock::now();
            for(int repeat=0;repeat<32;++repeat) {
                const auto guides=zima::app::component_translation_guides(slider,*moving);
                require(guides.size()==1,"Bounded slider has no unique display path");
                const auto check_end=[&](auto point,double bound) {
                    const double amount=(bound-stroke.offset)/norm;
                    require(std::hypot(point.x-before.x-normal.x*amount,
                        point.y-before.y-normal.y*amount,point.z-before.z-normal.z*amount)<1e-7,
                        "Slider display endpoint disagrees with its exact bound and axis");
                };
                check_end(guides.front().first,*stroke.lower_limit);
                check_end(guides.front().second,*stroke.upper_limit);
            }
            require(moving->placement==before&&moving->placement_references==rows,
                "Preparing display paths modified the native slider");
            std::cout<<"Slider guide preparation (32 repetitions), tilt="<<tilt<<": "
                <<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count()<<" ms\n";
        }
        {
            auto free_hinge=hinge;
            const auto start=free_hinge.find_occurrence(second_id)->placement;
            for(double delta:{1.,-2.,15.,-30.,90.,-180.,106.}) {
                const auto rotated=free_hinge.component_axis_rotation(second_id,0,delta);
                require(rotated.has_value(),"Free hinge rotation was rejected");
                free_hinge.find_occurrence(second_id)->placement=*rotated;
                free_hinge.calculate_placement_references();
                const auto stable=free_hinge.find_occurrence(second_id)->placement;
                require(std::abs(stable.x-rotated->x)<1e-7&&std::abs(stable.y-rotated->y)<1e-7&&std::abs(stable.z-rotated->z)<1e-7,
                    "Off-origin lever rotation lost its exact pivot");
                require(std::ranges::none_of(free_hinge.build_scene().dimensions,[](const auto& d){return d.rotation_handle;}),
                    "Unbounded hinge exposes an ordinary Assembly control");
            }
            const auto finish=free_hinge.find_occurrence(second_id)->placement;
            require(std::abs(finish.x-start.x)<1e-6&&std::abs(finish.y-start.y)<1e-6&&std::abs(finish.z-start.z)<1e-6,
                "Repeated free hinge rotations did not return to the initial origin");
            free_hinge.find_occurrence(second_id)->grounded=true;
            require(!free_hinge.component_axis_rotation(second_id,0,1.),"Grounded hinge rotated");
        }
        moving_hinge.placement_references.push_back({zima::assembly::MateKind::PlaneAngle,
            reference(true,zima::assembly::MateReferenceKind::Face,"generated:left"),reference(false,zima::assembly::MateReferenceKind::Face,"generated:left")});
        require(std::ranges::none_of(hinge.build_scene().dimensions,[](const auto& d){return d.rotation_handle;}),
            "An unlocked angle without limits exposes a rotation arm");
        moving_hinge.placement_references[2].lower_limit=-180.;
        moving_hinge.placement_references[2].upper_limit=180.;
        const auto check_hinge=[&](const zima::assembly::AssemblyDocument& document,double requested) {
            const auto& rows=document.components.back().placement_references;
            const auto axis=document.resolve_axis(rows[0].component_reference).axis,target=document.resolve_axis(rows[0].target_reference).axis;
            const auto plane=document.resolve_plane(rows[1].component_reference).plane,seat=document.resolve_plane(rows[1].target_reference).plane;
            const auto phase=document.resolve_plane(rows[2].component_reference).plane,datum=document.resolve_plane(rows[2].target_reference).plane;
            const auto dot=[](const auto& a,const auto& b){return a.x*b.x+a.y*b.y+a.z*b.z;};
            const zima::kernel::Vec3 delta{axis.point.x-target.point.x,axis.point.y-target.point.y,axis.point.z-target.point.z};
            const double along=dot(delta,target.direction);
            const double transverse=std::hypot(delta.x-along*target.direction.x,delta.y-along*target.direction.y,delta.z-along*target.direction.z);
            const zima::kernel::Vec3 gap{plane.point.x-seat.point.x,plane.point.y-seat.point.y,plane.point.z-seat.point.z};
            require(transverse<1e-7 && std::abs(std::abs(dot(axis.direction,target.direction))-1)<1e-8 &&
                std::abs(dot(gap,seat.normal))<1e-7 && std::abs(std::abs(dot(plane.normal,seat.normal))-1)<1e-8 &&
                std::abs(dot(phase.normal,datum.normal)-std::cos(requested*std::acos(-1.0)/180))<1e-8,
                "Plane angle rotated outside the hinge freedom or broke an earlier mate");
            const auto freedom=document.component_constraint_state(second_id);
            require(freedom.remaining_dof==0 && std::ranges::none_of(freedom.coordinate_free,[](bool value){return value;}),
                "Fully constrained hinge exposes a physical/Euler freedom");
        };
        for(double angle:{0.0,15.0,-15.0,45.0,-45.0,90.0,-90.0,135.0,-135.0,180.0,-180.0,0.0}) {
            moving_hinge.placement_references[2].offset=angle;
            hinge.calculate_placement_references();check_hinge(hinge,angle);
            const auto scene=hinge.build_scene();
            const auto handle=std::ranges::find_if(scene.dimensions,[](const auto& d){return d.rotation_handle;});
            require(handle!=scene.dimensions.end(),"Hinge angle has no radial control (including zero angle)");
            const auto drawing=hinge.build_drawing_scene();
            require(std::ranges::none_of(drawing.dimensions,[](const auto& d){return d.rotation_handle;}),"Manipulation arm escaped into the Drawing scene");
            const auto angle_key="placement-reference:"+second_id+":2";
            require(std::ranges::any_of(drawing.dimensions,[&](const auto& d){return d.reference.semantic_key==angle_key;})==(angle!=0.),
                "Ordinary nonzero angle dimension was replaced by the manipulation arm");
            const auto axis=hinge.resolve_axis(moving_hinge.placement_references[0].target_reference).axis;
            require(std::hypot(std::hypot(handle->witness_first.x-axis.point.x,handle->witness_first.y-axis.point.y),handle->witness_first.z-axis.point.z)<1e-8,
                "Rotation control is not anchored on the hinge axis");
            const zima::kernel::Vec3 ray{handle->line_first.x-handle->witness_first.x,handle->line_first.y-handle->witness_first.y,handle->line_first.z-handle->witness_first.z};
            const auto normal=handle->plane_normal;
            const zima::kernel::Vec3 eye{handle->line_second.x+normal.x*10,handle->line_second.y+normal.y*10,handle->line_second.z+normal.z*10};
            const auto measured=zima::assembly::AssemblyDocument::project_angular_drag_value(handle->witness_first,ray,normal,eye,{-normal.x,-normal.y,-normal.z});
            require(std::abs(std::remainder(measured-angle,360.0))<1e-7,"Radial handle edits a different angle from its displayed endpoint");
            const auto stable=moving_hinge.placement;hinge.calculate_placement_references();
            require(moving_hinge.placement==stable,"Repeated hinge calculation drifted its solved pose");
        }
        for(double angle:{30.,-30.}) {
            auto locked_hinge=hinge;
            locked_hinge.components.back().placement_references[2].offset_locked=true;
            require(std::ranges::none_of(locked_hinge.build_scene().dimensions,[](const auto& d){return d.rotation_handle;}),
                "Locked angle still exposes a rotation control");
            moving_hinge.placement_references[2].offset=angle;hinge.calculate_placement_references();
            require(std::abs(hinge.measure_placement_reference(moving_hinge.placement_references[2]).value()-angle)<1e-7,"Hinge angle lost its signed reference orientation");
        }
        moving_hinge.placement_references[2].offset=45;moving_hinge.placement_references[2].flip=true;
        hinge.calculate_placement_references();check_hinge(hinge,135);
        auto reordered=hinge;
        std::reverse(reordered.components.back().placement_references.begin(),reordered.components.back().placement_references.end());
        reordered.components.back().placement={23,9,14,0,0,0};reordered.calculate_placement_references();
        std::reverse(reordered.components.back().placement_references.begin(),reordered.components.back().placement_references.end());
        check_hinge(reordered,135);

        // Identical fixed origin frames at Euler's singular orientation must
        // have zero physical freedoms, including at and across RY=90 degrees.
        auto singular=freedom_document;
        for(double angle:{89.999,90.0,90.001}) {
            auto& fixed=singular.components.front();auto& moving=singular.components.back();
            fixed.placement={0,0,0,0,angle,0};moving.placement=fixed.placement;
            moving.placement_references.clear();
            for(const auto& [kind,key]:std::array{
                std::pair{zima::assembly::MateReferenceKind::Point,"origin:point"},
                std::pair{zima::assembly::MateReferenceKind::Axis,"origin:axis:x"},
                std::pair{zima::assembly::MateReferenceKind::Axis,"origin:axis:y"}}) {
                moving.placement_references.push_back({kind==zima::assembly::MateReferenceKind::Point?zima::assembly::MateKind::PointCoincident:zima::assembly::MateKind::AxisCoincident,
                    {kind,zima::assembly::InstancePath{}.child(second_id),moving.source_document_id+":origin",key},
                    {kind,zima::assembly::InstancePath{}.child(first_id),fixed.source_document_id+":origin",key}});
            }
            singular.calculate_placement_references();const auto freedom=singular.component_constraint_state(second_id);
            require(freedom.remaining_dof==0 && std::ranges::none_of(freedom.coordinate_free,[](bool value){return value;}),
                "Euler singularity created a false degree of freedom on a fixed component");
        }

        // Origin dragging projects onto physical translation freedoms, including
        // oblique axes/planes; it never frees a constrained direction or rotates.
        auto drag_document=loaded;
        auto& drag_fixed=drag_document.components.front();
        auto& drag_moving=drag_document.components.back();
        drag_fixed.placement={0,0,0,20,35,40};drag_moving.placement=drag_fixed.placement;
        drag_moving.placement_references.clear();
        const zima::kernel::Vec3 requested_drag{17,-8,13};
        const auto close_vector=[](const auto& a,const auto& b) {
            return std::hypot(a.x-b.x,a.y-b.y,a.z-b.z)<1e-7;
        };
        require(close_vector(drag_document.component_drag_translation(second_id,requested_drag),requested_drag),
            "Free origin drag lost a translation direction");
        drag_moving.value_locks={"placement:x"};
        require(close_vector(drag_document.component_drag_translation(second_id,requested_drag),zima::kernel::Vec3{0,-8,13}),
            "Origin drag bypassed a locked coordinate");
        require(drag_document.component_constraint_state(second_id).remaining_dof==6,
            "An editing lock changed the physical degree-of-freedom count");
        drag_moving.value_locks.clear();
        const auto drag_ref=[&](bool moving,zima::assembly::MateReferenceKind kind,const char* key) {
            const auto& component=moving?drag_moving:drag_fixed;
            return zima::assembly::MateReference{kind,zima::assembly::InstancePath{}.child(component.occurrence_id),
                component.source_document_id+":origin",key};
        };
        drag_moving.placement_references={{zima::assembly::MateKind::AxisCoincident,
            drag_ref(true,zima::assembly::MateReferenceKind::Axis,"origin:axis:z"),
            drag_ref(false,zima::assembly::MateReferenceKind::Axis,"origin:axis:z")}};
        const auto direction=drag_document.resolve_axis(drag_moving.placement_references[0].target_reference).axis.direction;
        const double along=requested_drag.x*direction.x+requested_drag.y*direction.y+requested_drag.z*direction.z;
        require(close_vector(drag_document.component_drag_translation(second_id,requested_drag),
            zima::kernel::Vec3{direction.x*along,direction.y*along,direction.z*along}),"Oblique axis drag escaped its single sliding freedom");
        drag_moving.value_locks={"placement:x"};
        require(close_vector(drag_document.component_drag_translation(second_id,requested_drag),zima::kernel::Vec3{}),
            "Sliding along an oblique axis bypassed a locked world coordinate");
        drag_moving.value_locks.clear();
        drag_moving.placement_references={{zima::assembly::MateKind::PlaneCoincident,
            drag_ref(true,zima::assembly::MateReferenceKind::Face,"origin:plane:xy"),
            drag_ref(false,zima::assembly::MateReferenceKind::Face,"origin:plane:xy")}};
        require(close_vector(drag_document.component_drag_translation(second_id,requested_drag),
            zima::kernel::Vec3{requested_drag.x-direction.x*along,requested_drag.y-direction.y*along,requested_drag.z-direction.z*along}),
            "Plane drag changed its normal offset");
        drag_moving.placement_references={{zima::assembly::MateKind::PointCoincident,
            drag_ref(true,zima::assembly::MateReferenceKind::Point,"origin:point"),
            drag_ref(false,zima::assembly::MateReferenceKind::Point,"origin:point")}};
        require(close_vector(drag_document.component_drag_translation(second_id,requested_drag),zima::kernel::Vec3{}),
            "Point coincidence allowed the origin to move");
        drag_moving.placement_references.clear();drag_moving.grounded=true;
        require(close_vector(drag_document.component_drag_translation(second_id,requested_drag),zima::kernel::Vec3{}),
            "Grounded component moved through origin drag");

        drag_moving.grounded=false;drag_moving.placement={3,4,15,37,0,0};drag_fixed.placement={};
        zima::assembly::ComponentPlacementReference measured_row{zima::assembly::MateKind::PlaneCoincident,
            drag_ref(true,zima::assembly::MateReferenceKind::Face,"origin:plane:xy"),
            drag_ref(false,zima::assembly::MateReferenceKind::Face,"origin:plane:xy")};
        require(std::abs(drag_document.measure_placement_reference(measured_row).value_or(-999)-15)<1e-8,
            "Captured assembly offset has the wrong distance/sign");
        auto captured_document=drag_document;
        measured_row.offset=*drag_document.measure_placement_reference(measured_row);
        captured_document.find_occurrence(second_id)->placement_references={measured_row};
        captured_document.calculate_placement_references();
        const auto captured_pose=captured_document.find_occurrence(second_id)->placement;
        require(close_vector(zima::kernel::Vec3{captured_pose.x,captured_pose.y,captured_pose.z},zima::kernel::Vec3{3,4,15}),
            "Capturing a tilted plane moved the component origin during normal alignment");
        for(const double offset:{-15.0,15.0}) for(const double rotation:{0.0,37.0,90.0}) {
            auto annotated=captured_document;
            annotated.find_occurrence(first_id)->placement.rotation_y=rotation;
            auto* moving=annotated.find_occurrence(second_id);
            moving->placement_references.front().offset=offset;
            annotated.calculate_placement_references();
            const auto before=moving->placement;
            const auto scene=annotated.build_scene();
            const auto key="placement-reference:"+second_id+":0";
            const auto it=std::ranges::find_if(scene.dimensions,[&](const auto& d){return d.reference.semantic_key==key;});
            require(it!=scene.dimensions.end(),"Missing plane-distance annotation");
            const auto axis=zima::kernel::dimension_sub(it->witness_second,it->witness_first);
            const auto normal=zima::kernel::dimension_unit(it->plane_normal);
            require(std::abs(std::sqrt(zima::kernel::dimension_dot(axis,axis))-std::abs(offset))<1e-7,
                "Plane-distance annotation measured unrelated face vertices instead of normal separation");
            for(const auto point:{it->witness_second,it->line_first,it->line_second})
                require(std::abs(zima::kernel::dimension_dot(zima::kernel::dimension_sub(point,it->witness_first),normal))<1e-7,
                    "Plane-distance label and witnesses do not share the dimension plane");
            require(moving->placement==before&&it->value==offset,
                "Plane-distance presentation modified placement or the signed offset");
        }
        if(std::getenv("ZIMA_BENCH_COMPONENT_PREVIEW")) {
            auto benchmark=captured_document;
            for(int i=0;i<48;++i) {
                auto copy=benchmark.components.front();
                copy.occurrence_id="preview-benchmark-"+std::to_string(i);
                copy.placement.x=100+i*20;
                benchmark.components.push_back(std::move(copy));
            }
            for(const bool drag:{false,true}) {
                const auto start=std::chrono::steady_clock::now();
                for(int i=0;i<30;++i) {
                    auto preview=benchmark;
                    auto* moving=preview.find_occurrence(second_id);
                    if(drag) {
                        const auto delta=benchmark.component_drag_translation(second_id,{double(i),double(i),0});
                        moving->placement.x+=delta.x;moving->placement.y+=delta.y;moving->placement.z+=delta.z;
                    } else moving->placement_references.front().offset=15+i;
                    preview.calculate_placement_references();
                    static_cast<void>(preview.component_constraint_state(second_id));
                    const auto scene=preview.build_scene();
                    require(!scene.triangles.empty(),"Preview benchmark lost its geometry");
                }
                std::cout<<"Component preview "<<(drag?"drag":"offset")<<" (50 occurrences), ms/sample: "
                    <<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()/30<<'\n';
            }
        }
        measured_row.mate_type=zima::assembly::MateKind::PlaneAngle;
        require(std::abs(drag_document.measure_placement_reference(measured_row).value_or(-999)-37)<1e-8,
            "Captured assembly angle does not describe the current orientation");
        measured_row.flip=true;
        require(std::abs(drag_document.measure_placement_reference(measured_row).value_or(-999)+143)<1e-8,
            "Flipped assembly angle has the wrong convention");
        measured_row.offset_locked=true;drag_moving.placement_references={measured_row};
        drag_moving.value_locks={"placement:x","placement:rotation_y"};
        const auto lock_path=std::filesystem::current_path()/"Projects/test/assembly-value-locks.asmz";
        drag_document.save(lock_path);const auto locked_assembly=zima::assembly::AssemblyDocument::load(lock_path,fixture_sources(drag_document));
        require(locked_assembly.components.back().value_locks==drag_moving.value_locks &&
            locked_assembly.components.back().placement_references.front().offset_locked,
            "Assembly save/load lost numeric or reference locks");

        auto state_document = loaded;
        state_document.components.front().suppressed = true;
        state_document.components.front().grounded = true;
        state_document.components.front().body_color = "#3F7652";
        state_document.components.front().body_color_override = "#806B5A8E";
        state_document.components.front().face_colors = {
            {"feature-a::side:curve-1", "#FF336699"}};
        state_document.components.back().visible = false;
        require(state_document.build_scene().triangles.empty() &&
                    state_document.components.size() == 2 &&
                    !state_document.components.front().calculated_source->mesh.vertices.empty(),
                "Suppression/hide deleted component data or left it displayed");
        const auto state_path = std::filesystem::temp_directory_path() /
            "zima-cad-cpp-assembly-state-contract.asmz";
        state_document.save(state_path);
        const auto loaded_state = zima::assembly::AssemblyDocument::load(state_path,fixture_sources(state_document));
        std::filesystem::remove(state_path);
        require(loaded_state.components.front().suppressed &&
                    loaded_state.components.front().grounded &&
                    loaded_state.components.front().body_color == "#3F7652" &&
                    loaded_state.components.front().body_color_override ==
                        std::optional<std::string>{"#806B5A8E"} &&
                    loaded_state.components.front().face_colors ==
                        state_document.components.front().face_colors &&
                    loaded_state.remaining_degrees_of_freedom(first_id) == 0 &&
                    !loaded_state.components.back().visible,
                "Assembly suppression, visibility or grounding were not persisted separately");
        auto dependent_assembly = loaded;
        auto third = zima::assembly::AssemblyDocument::create_part_occurrence(
            "Třetí", "third-part-document", "third.prtz", source.back());
        third.placement.z = 60.0;
        const std::string third_id = third.occurrence_id;
        dependent_assembly.components.push_back(std::move(third));
        dependent_assembly.add_dependency(
            zima::assembly::AssemblyDocument::create_dependency(
                second_id, first_id,
                zima::assembly::ComponentDependencyKind::PlacementReference));
        dependent_assembly.add_dependency(
            zima::assembly::AssemblyDocument::create_dependency(
                third_id, second_id,
                zima::assembly::ComponentDependencyKind::ExternalSketchReference));
        dependent_assembly.components.front().suppressed = true;
        const auto all_suppressed =
            dependent_assembly.effectively_suppressed_occurrences();
        require(all_suppressed.size() == 3 &&
                    all_suppressed.contains(first_id) &&
                    all_suppressed.contains(second_id) &&
                    all_suppressed.contains(third_id) &&
                    dependent_assembly.build_scene().triangles.empty(),
                "Explicit component suppression did not cascade transitively");
        dependent_assembly.components.front().suppressed = false;
        dependent_assembly.components.front().visible = false;
        require(dependent_assembly.effectively_suppressed_occurrences().empty() &&
                    !dependent_assembly.build_scene().triangles.empty(),
                "Display visibility incorrectly cascaded as model suppression");
        dependent_assembly.components.front().visible = true;
        dependent_assembly.components[1].suppressed = true;
        const auto branch_suppressed =
            dependent_assembly.effectively_suppressed_occurrences();
        require(branch_suppressed.size() == 2 &&
                    !branch_suppressed.contains(first_id) &&
                    branch_suppressed.contains(second_id) &&
                    branch_suppressed.contains(third_id),
                "Component suppression propagated against dependency direction");
        const auto dependency_snapshot = dependent_assembly.occurrence_snapshot();
        require(dependency_snapshot.size() == 3 &&
                    !dependency_snapshot[0].dependency_suppressed &&
                    dependency_snapshot[1].manually_suppressed &&
                    dependency_snapshot[2].dependency_suppressed,
                "Occurrence snapshot lost manual/dependency suppression distinction");
        bool component_cycle_rejected = false;
        try {
            dependent_assembly.add_dependency(
                zima::assembly::AssemblyDocument::create_dependency(
                    first_id, third_id,
                    zima::assembly::ComponentDependencyKind::PlacementReference));
        } catch (const std::invalid_argument&) {
            component_cycle_rejected = true;
        }
        require(component_cycle_rejected,
                "Component dependency graph accepted an indirect cycle");
        const auto dependency_path = std::filesystem::temp_directory_path() /
            "zima-cad-cpp-component-dependency-contract.asmz";
        dependent_assembly.save(dependency_path);
        const auto loaded_dependencies =
            zima::assembly::AssemblyDocument::load(dependency_path,fixture_sources(dependent_assembly));
        std::filesystem::remove(dependency_path);
        require(loaded_dependencies.dependencies.size() == 2 &&
                    loaded_dependencies.dependencies[0].kind ==
                        zima::assembly::ComponentDependencyKind::PlacementReference &&
                    loaded_dependencies.dependencies[1].kind ==
                        zima::assembly::ComponentDependencyKind::ExternalSketchReference &&
                    loaded_dependencies.effectively_suppressed_occurrences() ==
                        branch_suppressed,
                "Component dependency identity or suppression changed on save/load");
        zima::assembly::DependencyGraph dependencies;
        dependencies.add_dependency("top", "sub-a");
        dependencies.add_dependency("sub-a", "sub-b");
        require(dependencies.would_create_cycle("sub-b", "top") &&
                    dependencies.would_create_cycle("top", "top") &&
                    !dependencies.would_create_cycle("top", "part"),
                "Dependency graph did not detect direct/indirect cycle conditions");
        bool cycle_rejected = false;
        try {
            dependencies.add_dependency("sub-b", "top");
        } catch (const std::invalid_argument&) {
            cycle_rejected = true;
        }
        require(cycle_rejected,
                "Dependency graph accepted an indirect Assembly cycle");
        auto datum_assembly = assembly;
        auto datum_plane = zima::assembly::AssemblyDocument::create_construction(
            zima::document::ConstructionKind::Plane);
        datum_plane.name = "Montážní rovina";
        datum_plane.origin = {0.0, 0.0, 50.0};
        datum_plane.direction = {0.0, 0.0, 1.0};
        datum_plane.display_size = 80.0;
        const auto datum_id = datum_plane.id;
        const auto datum_plane_entity_id = datum_plane.entity_id;
        auto datum_point = zima::assembly::AssemblyDocument::create_construction(
            zima::document::ConstructionKind::Point);
        auto datum_axis = zima::assembly::AssemblyDocument::create_construction(
            zima::document::ConstructionKind::Axis);
        const auto datum_point_id = datum_point.id;
        const auto datum_axis_id = datum_axis.id;
        const auto datum_axis_entity_id = datum_axis.entity_id;
        datum_assembly.constructions = {datum_point, datum_axis, datum_plane};
        const auto datum_scene = datum_assembly.build_scene();
        require(datum_assembly.find_construction(datum_id) != nullptr &&
                    std::any_of(datum_scene.original_references.triangle_references.begin(),
                        datum_scene.original_references.triangle_references.end(),
                        [&](const auto& reference) {
                            return reference.instance_path.empty() &&
                                reference.owner_id == datum_plane_entity_id &&
                                reference.semantic_key == "plane";
                        }) &&
                    std::any_of(datum_scene.original_references.points.begin(),
                        datum_scene.original_references.points.end(),
                        [&](const auto& point) {
                            return point.reference.instance_path.empty() &&
                                point.reference.owner_id ==
                                    datum_point_id + ":origin";
                        }) &&
                    std::any_of(datum_scene.original_references.axes.begin(),
                        datum_scene.original_references.axes.end(),
                        [&](const auto& axis) {
                            return axis.reference.instance_path.empty() &&
                                axis.reference.owner_id == datum_axis_entity_id;
                        }),
                "Assembly-owned point, axis or plane lost viewer identity");

        auto datum_axis_mate = assembly;
        datum_axis_mate.constructions = {datum_axis};
        datum_axis_mate.components.back().placement.x = 27.0;
        datum_axis_mate.components.back().placement.y = 13.0;
        datum_axis_mate.components.back().placement_references.push_back(
            {zima::assembly::MateKind::AxisCoincident,
             {zima::assembly::MateReferenceKind::Axis,
              zima::assembly::InstancePath{}.child(second_id),
              "same-source-container", "fixture-axis:z"},
             {zima::assembly::MateReferenceKind::Axis, {},
              datum_axis_entity_id, "axis"},
             0.0, false});
        datum_axis_mate.calculate_placement_references();
        const auto resolved_component_axis = datum_axis_mate.resolve_axis(
            datum_axis_mate.components.back().placement_references.back()
                .component_reference);
        const auto resolved_assembly_axis = datum_axis_mate.resolve_axis(
            datum_axis_mate.components.back().placement_references.back()
                .target_reference);
        require(resolved_component_axis.status ==
                    zima::assembly::MateStatus::Valid &&
                    resolved_assembly_axis.status ==
                    zima::assembly::MateStatus::Valid &&
                    std::abs(resolved_component_axis.axis.point.x -
                        resolved_assembly_axis.axis.point.x) < 1.0e-7 &&
                    std::abs(resolved_component_axis.axis.point.y -
                        resolved_assembly_axis.axis.point.y) < 1.0e-7,
                "Component axis could not mate to an Assembly-owned Axis container");

        auto assembly_curve =
            zima::assembly::AssemblyDocument::create_construction(
                zima::document::ConstructionKind::Curve3D);
        assembly_curve.curve_type =
            zima::document::Curve3DType::InterpolatingSpline;
        auto assembly_curve_first =
            zima::assembly::AssemblyDocument::create_construction(
                zima::document::ConstructionKind::Point);
        auto assembly_curve_second =
            zima::assembly::AssemblyDocument::create_construction(
                zima::document::ConstructionKind::Point);
        assembly_curve_first.parent_construction_id = assembly_curve.id;
        assembly_curve_second.parent_construction_id = assembly_curve.id;
        assembly_curve_first.origin = {0.0, 0.0, 0.0};
        assembly_curve_second.origin = {30.0, 10.0, 5.0};
        const auto assembly_curve_id = assembly_curve.id;
        const auto assembly_curve_first_id = assembly_curve_first.id;
        assembly_curve.curve_points = {
            std::move(assembly_curve_first), std::move(assembly_curve_second)};
        auto curve_assembly =
            zima::assembly::AssemblyDocument::create_default();
        curve_assembly.constructions.push_back(std::move(assembly_curve));
        curve_assembly.resolve_constructions();
        const auto curve_assembly_scene = curve_assembly.build_scene();
        require(curve_assembly.find_construction(assembly_curve_first_id) != nullptr &&
                    std::any_of(curve_assembly_scene.edges.begin(),
                        curve_assembly_scene.edges.end(),
                        [&](const auto& edge) {
                            return edge.display_owner_id == assembly_curve_id;
                        }),
                "Assembly 3D-Curve did not expose its nested Point or viewer path");
        const auto curve_assembly_path =
            std::filesystem::temp_directory_path() /
            "zima-cad-cpp-assembly-curve3d-contract.asmz";
        curve_assembly.save(curve_assembly_path);
        auto loaded_curve_assembly =
            zima::assembly::AssemblyDocument::load(curve_assembly_path,fixture_sources(curve_assembly));
        std::filesystem::remove(curve_assembly_path);
        loaded_curve_assembly.resolve_constructions();
        const auto* loaded_assembly_curve =
            loaded_curve_assembly.find_construction(assembly_curve_id);
        require(loaded_assembly_curve != nullptr &&
                    loaded_assembly_curve->kind ==
                        zima::document::ConstructionKind::Curve3D &&
                    loaded_assembly_curve->curve_points.size() == 2 &&
                    loaded_curve_assembly.find_construction(
                        assembly_curve_first_id) != nullptr,
                "Shared construction codec did not round-trip an Assembly 3D-Curve");
        const auto dependent_face_it = std::find_if(
            datum_scene.original_references.triangle_references.begin(),
            datum_scene.original_references.triangle_references.end(),
            [&](const auto& reference) {
                return reference.instance_path ==
                    zima::assembly::InstancePath{}.child(first_id).encoded() &&
                    (reference.semantic_key == "start:from:6:region" ||
                        reference.semantic_key == "end:from:6:region");
            });
        require(dependent_face_it!=datum_scene.original_references.triangle_references.end(),"Assembly datum fixture cap identity missing");
        const auto dependent_face=*dependent_face_it;
        auto associative_assembly = assembly;
        auto referenced_plane =
            zima::assembly::AssemblyDocument::create_construction(
                zima::document::ConstructionKind::Plane);
        referenced_plane.definition =
            zima::document::ConstructionDefinition::PlaneReference;
        referenced_plane.references = {{
            zima::assembly::InstancePath{{first_id}}.encoded(),
            dependent_face.owner_id, dependent_face.semantic_key}};
        // The per-reference offset (not the vestigial object-level
        // ConstructionObject::offset, which the new generic
        // resolve_construction() no longer reads -- see
        // placement_solve_position()'s `+ reference.offset`) shifts the
        // resolved origin along the picked face's normal.
        referenced_plane.references.front().offset = 7.0;
        associative_assembly.constructions.push_back(referenced_plane);
        auto second_referenced_plane = referenced_plane;
        second_referenced_plane.id += "-second-occurrence";
        second_referenced_plane.entity_id =
            second_referenced_plane.id + ":entity";
        second_referenced_plane.entity_parent_id = second_referenced_plane.id;
        second_referenced_plane.container_origin =
            zima::document::create_container_origin(second_referenced_plane.id);
        second_referenced_plane.references.front().instance_path =
            zima::assembly::InstancePath{{second_id}}.encoded();
        associative_assembly.constructions.push_back(second_referenced_plane);
        associative_assembly.resolve_constructions();
        // A single Face/plane pick only constrains the origin along that
        // face's own normal (see resolve_construction()'s generic
        // placement_solve_position() -- an intentional design matching
        // Python's _solve_point_constraints(), leaving the two in-plane
        // axes at their prior/default value); which world axis that is
        // depends on which face of the box was matched first, so compare
        // the whole resolved origin rather than assuming Z specifically.
        const auto datum_references=associative_assembly.construction_viewer_mesh().original_references.triangle_references;
        require(associative_assembly.constructions.front().reference_valid &&
                    associative_assembly.constructions.back().reference_valid &&
                    !(associative_assembly.constructions.front().origin ==
                        associative_assembly.constructions.back().origin) &&
                    std::ranges::count_if(datum_references,[&](const auto& face){
                        return face.owner_id==referenced_plane.entity_id||face.owner_id==second_referenced_plane.entity_id;
                    }) == 4,
                "Assembly datum plane did not distinguish repeated occurrence paths");
        const auto associative_path = std::filesystem::temp_directory_path() /
            "zima-cad-cpp-associative-assembly-datum.asmz";
        associative_assembly.save(associative_path);
        auto loaded_associative =
            zima::assembly::AssemblyDocument::load(associative_path,fixture_sources(associative_assembly));
        std::filesystem::remove(associative_path);
        loaded_associative.resolve_constructions();
        require(loaded_associative.constructions.size() == 2 &&
                    loaded_associative.constructions.front().references.front()
                        .instance_path ==
                        zima::assembly::InstancePath{{first_id}}.encoded() &&
                    loaded_associative.constructions.back().reference_valid,
                "Associative Assembly datum references changed on save/load");
        datum_assembly.components.front().placement_references.push_back(
            {zima::assembly::MateKind::PlaneCoincident,
             {zima::assembly::MateReferenceKind::Face,
              zima::assembly::InstancePath{{first_id}}, dependent_face.owner_id,
              dependent_face.semantic_key},
             {zima::assembly::MateReferenceKind::Face, {},
              datum_plane_entity_id, "plane"},
             0.0, false});
        datum_assembly.calculate_placement_references();
        require(datum_assembly.dependencies.empty(),
                "Component datum placement reference unexpectedly created a dependency edge");
        const auto datum_path = std::filesystem::temp_directory_path() /
            "zima-cad-cpp-assembly-datum-contract.asmz";
        datum_assembly.save(datum_path);
        const auto loaded_datum =
            zima::assembly::AssemblyDocument::load(datum_path,fixture_sources(datum_assembly));
        std::filesystem::remove(datum_path);
        require(loaded_datum.constructions.size() == 3 &&
                    loaded_datum.constructions.back().id == datum_id &&
                    loaded_datum.constructions.back().name == "Montážní rovina" &&
                    loaded_datum.components.front().placement_references.back()
                        .target_reference.instance_path.occurrence_ids.empty(),
                "Assembly datum identity or placement-reference target changed on save/load");
        zima::assembly::AssemblySession session(loaded);
        auto placed = session.document();
        placed.components.front().placement.x = 42.0;
        session.commit(std::move(placed));
        require(session.revision() == 1 && session.is_dirty() && session.can_undo(),
                "Assembly placement did not create one dirty revision");
        session.mark_saved();
        require(!session.is_dirty(), "Assembly savepoint did not become clean");
        auto refreshed = session.document();
        auto snapshot=refreshed.components.front().calculated_source.get();
        snapshot.volume += 1.0;
        refreshed.components.front().calculated_source=std::move(snapshot);
        session.update_dependency_snapshots(std::move(refreshed));
        require(session.revision() == 1 && session.is_dirty(),
                "Dependency refresh created a model revision or stayed clean");
        require(session.undo() && session.document().components.front().placement.x == 0.0,
                "Assembly Undo did not restore component-owned placement");
        require(session.redo() && session.document().components.front().placement.x == 42.0,
                "Assembly Redo did not restore component-owned placement");
        zima::assembly::AssemblySession datum_session(assembly);
        auto with_axis = datum_session.document();
        with_axis.constructions.push_back(
            zima::assembly::AssemblyDocument::create_construction(
                zima::document::ConstructionKind::Axis));
        datum_session.commit(std::move(with_axis));
        require(datum_session.document().constructions.size() == 1 &&
                    datum_session.undo() &&
                    datum_session.document().constructions.empty() &&
                    datum_session.redo() &&
                    datum_session.document().constructions.size() == 1,
                "Assembly datum creation did not participate in Undo/Redo");
        std::cout << "C++ assembly occurrence contracts passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
