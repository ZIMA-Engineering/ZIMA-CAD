#include "profile_solid_fixture.hpp"
#include <zima/workspace/part_transactions.hpp>
#include <zima/workspace/sketch_reference_operations.hpp>
#include <zima/workspace/native_documents.hpp>
#include <zima/workspace/model_calculation.hpp>
#include <zima/document/viewer_packet_json.hpp>
#include <chrono>
#include <zima/workspace/workspace.hpp>
#include <zima/workspace/relation_operations.hpp>
#include <zima/document/file_path.hpp>
#include <zima/drawing/drawing_document.hpp>
#include <zima/document/legacy_library_path.hpp>
#include <zima/assembly/physical_properties.hpp>
#include <zima/assembly/component_placement_context.hpp>
#include <zima/kernel/occt_kernel.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>

#include <iostream>
#include <fstream>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <tuple>
#include <set>
#include <stdexcept>

namespace {
void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

void verify_relocated_library() {
    using namespace zima;
    namespace fs=std::filesystem;
    kernel::OcctKernel kernel;
    auto part=document::PartDocument::create_default();
    part.history.push_back(test::rectangular_feature(part,{4,5,6}));
    const auto shape=kernel.evaluate_history(part.kernel_operations());
    const auto root=fs::temp_directory_path()/("zima-lib-"+part.document_id);
    const auto old=root/"config/lib/02-NATIVE/01-FIGURES/example.prtz";
    const auto current=root/"config/lib/01-ZIMA-CAD/02-NATIVE/01-FIGURES/example.prtz";
    const auto owner=root/"top.asmz";
    const auto sheet=root/"sheet.drwz";
    require(fs::create_directories(current.parent_path()),"Library fixture exists");
    part.save(current,shape);
    auto check=old;
    document::resolve_legacy_library_path(check,owner);
    require(check==old,"A non-factory root was remapped");
    std::ofstream(root/"config/config.ini")<<"[Application]\n";
    auto top=assembly::AssemblyDocument::create_default();
    top.components.push_back(assembly::AssemblyDocument::create_part_occurrence(
        "Fixture",part.document_id,old,shape.back()));
    top.save(owner);
    auto drw=drawing::DrawingDocument::create_default();
    drw.add_data_source({part.document_id,old.lexically_relative(root),"Fixture"});
    drw.save(sheet);
    const auto reopened=assembly::AssemblyDocument::load(owner);
    require(reopened.components.front().source_path==current&&
            reopened.components.front().source_document_id==part.document_id&&
            std::abs(reopened.components.front().calculated_source->volume-120.)<1e-8,
            "The original Assembly cannot resolve a relocated Part");
    require(drawing::DrawingDocument::load(sheet).data_source_path(part.document_id)==current.lexically_relative(root),
            "Drawing failed to resolve a relative legacy factory path");
    fs::create_directories(old.parent_path());
    part.save(old,shape);
    require(assembly::AssemblyDocument::load(owner).components.front().source_path==old,
            "An existing custom library reference was redirected or the project rewritten");
    const auto bearings=root/"config/lib/02-ENGINEERING-TABLES/09-BEARINGS/02-ROLLING/01-BALL";
    const auto previous=bearings/"BB-ISO15-2RS-D25x52x15-generated.prtz";
    const auto renamed=bearings/"BB-ISO15-2RS-generated.prtz";
    fs::create_directories(bearings);
    part.save(renamed,shape);
    top.components.front().source_path=previous;
    top.save(owner);
    auto bearing_sheet=drawing::DrawingDocument::create_default();
    bearing_sheet.add_data_source({part.document_id,previous.lexically_relative(root),"Bearing"});
    bearing_sheet.save(sheet);
    require(assembly::AssemblyDocument::load(owner).components.front().source_path==renamed&&
            drawing::DrawingDocument::load(sheet).data_source_path(part.document_id)==renamed.lexically_relative(root),
            "Assembly or Drawing lost the original bearing source");
    part.save(previous,shape);
    require(assembly::AssemblyDocument::load(owner).components.front().source_path==previous,
            "An existing bearing file was redirected");
    fs::remove_all(root);
}

void verify_changed_assembly_branch() {
    using namespace zima;
    namespace fs=std::filesystem;
    kernel::OcctKernel kernel;
    auto part=document::PartDocument::create_default();
    part.history.push_back(test::rectangular_feature(part,{4,5,6}));
    auto shape=kernel.evaluate_history(part.kernel_operations());
    const auto directory=fs::temp_directory_path()/("zima-branch-"+part.document_id);
    fs::create_directories(directory);
    const auto file=directory/"a.prtz";
    part.save(file,shape);
    auto fixed=document::PartDocument::create_default();
    fixed.history.push_back(test::rectangular_feature(fixed,{2,3,7}));
    const auto other=kernel.evaluate_history(fixed.kernel_operations());
    fixed.save(directory/"b.prtz",other);

    auto changed=assembly::AssemblyDocument::create_default();
    changed.components.push_back(assembly::AssemblyDocument::create_part_occurrence(
        "A",part.document_id,"a.prtz",shape.back()));
    changed.save(directory/"a.asmz");
    auto stable=assembly::AssemblyDocument::create_default();
    stable.components.push_back(assembly::AssemblyDocument::create_part_occurrence(
        "B",fixed.document_id,"b.prtz",other.back()));
    stable.save(directory/"b.asmz");
    auto root=assembly::AssemblyDocument::create_default();
    for(int i=0;i<2;++i) {
        auto item=assembly::AssemblyDocument::create_assembly_occurrence(
            "A",changed.document_id,"a.asmz",changed);
        item.placement.x=i*37.;root.components.push_back(std::move(item));
    }
    root.components.push_back(assembly::AssemblyDocument::create_assembly_occurrence(
        "B",stable.document_id,"b.asmz",stable));
    // A reference-free solve still restores active validity. Suppressed
    // occurrences retain their last state, including rotation and translation.
    auto free=root;
    free.components[0].placement_valid=false;
    free.components[1].placement_valid=false;
    free.components[1].suppressed=true;
    free.components[2].grounded=true;
    free.components[2].placement.rotation_x=17.;
    auto full=free;
    assembly::ComponentPlacementContext(full).solve(full);
    free.calculate_placement_references();
    require(free.occurrence_snapshot()==full.occurrence_snapshot()&&
            free.components[0].placement_valid&&!free.components[1].placement_valid,
            "Reference-free placement differs from the full dependency graph");
    const auto owner=directory/"root.asmz";
    root.save(owner);
    workspace::Workspace live;
    const auto id=workspace::insert_native_document(live,workspace::read_native_document(owner));
    const auto scene=[](const auto& doc) {
        kernel::BodyResult result;result.mesh=doc.build_scene();
        return document::serialize_body_result(result);
    };
    const auto regenerate=[&](double volume) {
        const auto calls=kernel::body_calculation_count.load();
        const auto revision=live.open_assembly(id)->session.revision();
        workspace::regenerate_assembly(live,kernel,id);
        const auto result=live.open_assembly(id)->session.document();
        const auto& a=result.components[0].calculated_source;
        const auto& b=result.components[1].calculated_source;
        require(a.shares_with(b)&&std::abs(a->volume-volume)<1e-8&&
                std::abs(result.components[2].calculated_source->volume-42.)<1e-8&&
                result.components[1].placement.x==37.&&result.components[0].placement.x==0.,
            "A repeated occurrence lost its placement or displayed an old Part result");
        const auto rebuilt=live.prepare_assembly_calculation(id);
        require(scene(result)==scene(rebuilt)&&result.serialized()==rebuilt.serialized()&&
                kernel::body_calculation_count.load()==calls&&live.open_assembly(id)->session.revision()==revision,
            "Incremental regeneration changed the reference packet, model, history or kernel work");
        return result;
    };
    const auto first=regenerate(120.);
    const auto same=regenerate(120.);
    const auto shared=[](const auto& a,const auto& b,int i) {
        return a.components[i].calculated_source.shares_with(b.components[i].calculated_source);
    };
    require(shared(first,same,0)&&shared(first,same,2),"Unchanged native branches were rebuilt");
    auto* opened=live.open_part(part.document_id);
    if(!opened) {
        require(live.open_cached_part_source(file,part.document_id),"Cannot open the native source for editing");
        opened=live.open_part(part.document_id);
    }
    test::profile_dimension(part,part.history.front(),2)=10.;
    shape=kernel.evaluate_history(part.kernel_operations());
    opened->session.commit(part,shape);
    const auto edited=regenerate(200.);
    require(!shared(first,edited,0)&&shared(first,edited,2)&&shared(edited,regenerate(200.),0),
        "An unsaved edit invalidated the wrong source or was not reused");
    require(live.open_part(part.document_id)->session.undo(),"Cannot undo the Part change");
    require(shared(first,regenerate(120.),2),"Undo replaced an unrelated source");
    require(live.open_part(part.document_id)->session.redo(),"Cannot redo the Part change");
    require(shared(first,regenerate(200.),2),"Redo replaced an unrelated source");

    // An Assembly edit can change the scene while retaining every child body.
    if(!live.open_assembly(changed.document_id))
        require(live.open_cached_assembly_source(directory/"a.asmz",changed.document_id),"Cannot open the nested Assembly");
    auto& session=live.open_assembly(changed.document_id)->session;
    auto moved=session.document();moved.components.front().placement.z=19.;
    session.commit(std::move(moved));
    const auto relocated=regenerate(200.);
    require(relocated.components[0].nested_snapshot.front().placement.z==19.&&
        shared(relocated,regenerate(200.),0)&&shared(first,relocated,2),
        "A placement-only Assembly edit reused an old hierarchy or lost branch sharing");

    // Equal timestamps are only candidates for aliasing. Distinct files
    // must keep their native snapshots. An actual alias must bypass them.
    fs::last_write_time(owner,fs::last_write_time(file));
    workspace::Workspace closed;
    const auto reopened=workspace::insert_native_document(closed,workspace::read_native_document(owner));
    closed.regenerate_assembly_from_open_dependencies(reopened);
    const auto old=closed.open_assembly(reopened)->session.document();
    closed.regenerate_assembly_from_open_dependencies(reopened);
    require(shared(old,closed.open_assembly(reopened)->session.document(),0),
            "An unrelated open file with equal timestamp disabled branch reuse");
    {
        auto collision=closed;
        std::error_code ec;
        const auto alias=directory/"alias.prtz";
        fs::create_hard_link(file,alias,ec);
        // Some temporary filesystems do not support hard links.
        collision.add_part(document::PartDocument::create_default(),{},ec?file:alias);
        collision.regenerate_assembly_from_open_dependencies(reopened);
        const auto& result=collision.open_assembly(reopened)->session.document();
        require(!shared(old,result,0)&&shared(old,result,2)&&scene(old)==scene(result),
                "A conflicting open path reused a native packet or invalidated an unrelated branch");
        if(!ec)fs::remove(alias);
    }
    const auto old_time=fs::last_write_time(file);
    part.save(file,shape);
    fs::last_write_time(file,old_time+std::chrono::seconds(2));
    closed.regenerate_assembly_from_open_dependencies(reopened);
    const auto& updated=closed.open_assembly(reopened)->session.document();
    require(!shared(updated,old,0)&&shared(updated,old,2)&&
        std::abs(updated.components[1].calculated_source->volume-200.)<1e-8,
        "An external Part save did not update only the affected native branch");
    for(const auto* name:{"root.asmz","a.asmz","b.asmz","a.prtz","b.prtz"})fs::remove(directory/name);
    fs::remove(directory);
}

void verify_calculation_source_reuse() {
    using namespace zima;
    namespace fs=std::filesystem;
    kernel::OcctKernel kernel;
    auto part=document::PartDocument::create_default();
    part.history.push_back(test::rectangular_feature(part,{4,5,6}));
    auto boundaries=kernel.evaluate_history(part.kernel_operations());
    const auto directory=fs::temp_directory_path()/("zima-calculation-sources-"+part.document_id);
    fs::create_directories(directory);
    const auto file=directory/"source.prtz";
    part.save(file,boundaries);
    auto assembly=assembly::AssemblyDocument::create_default();
    for(int i=0;i<8;++i) {
        auto occurrence=assembly::AssemblyDocument::create_part_occurrence(
            "Repeated source",part.document_id,"source.prtz",boundaries.back());
        occurrence.placement={i*13.,i*-7.,i*5.,i*11.,i*3.,i*-9.};
        occurrence.visible=i!=6;occurrence.suppressed=i==7;
        assembly.components.push_back(std::move(occurrence));
    }
    workspace::Workspace live;
    live.add_assembly(assembly,directory/"owner.asmz");
    const auto original=live.open_assembly(assembly.document_id)->session.document().serialized();
    const auto revision=live.open_assembly(assembly.document_id)->session.revision();
    const auto calculate=[&] {
        const auto calls=kernel::body_calculation_count.load();
        auto result=live.prepare_assembly_calculation(assembly.document_id);
        require(kernel::body_calculation_count.load()==calls,"Source reuse recalculated Part material");
        require(live.open_assembly(assembly.document_id)->session.document().serialized()==original&&
            live.open_assembly(assembly.document_id)->session.revision()==revision,
            "Private source calculation changed the owning Assembly");
        for(const auto& occurrence:result.components)
            require(occurrence.calculated_source.shares_with(result.components.front().calculated_source),
                "Repeated closed Part occurrences did not share one calculated source");
        return result;
    };
    const auto first=calculate();
    require(live.documents().size()==1,"Dependency calculation opened source document tabs");
    workspace::Workspace oracle;
    std::vector<kernel::BodyResult> disk_boundaries;
    auto disk=document::PartDocument::load(file,&disk_boundaries);
    oracle.add_part(disk,disk_boundaries,file);
    oracle.add_assembly(assembly,directory/"owner.asmz");
    require(first.serialized()==oracle.prepare_assembly_calculation(assembly.document_id).serialized(),
        "Shared closed-Part sources differ from the current open-source result");
    const auto nested_file=directory/"nested.asmz";
    assembly.save(nested_file);
    auto root=assembly::AssemblyDocument::create_default();
    for(int i=0;i<2;++i) {
        auto occurrence=assembly::AssemblyDocument::create_assembly_occurrence(
            "Repeated nested source",assembly.document_id,"nested.asmz",assembly);
        occurrence.placement={i*37.,i*-19.,i*23.,i*17.,i*31.,i*-13.};
        root.components.push_back(std::move(occurrence));
    }
    root.components.push_back(assembly.components.front());
    workspace::Workspace nested_live,nested_oracle;
    nested_live.add_assembly(root,directory/"root.asmz");
    nested_oracle.add_part(disk,disk_boundaries,file);
    nested_oracle.add_assembly(root,directory/"root.asmz");
    const auto nested_calls=kernel::body_calculation_count.load();
    const auto nested_result=nested_live.prepare_assembly_calculation(root.document_id);
    require(nested_result.serialized()==nested_oracle.prepare_assembly_calculation(root.document_id).serialized()&&
        kernel::body_calculation_count.load()==nested_calls&&nested_live.documents().size()==1&&
        nested_live.open_assembly(root.document_id)->session.document().serialized()==root.serialized(),
        "Cross-level Part reuse changed nested geometry, occurrence identities or live state");
    const auto& left=nested_result.components[0];
    const auto& right=nested_result.components[1];
    require(left.calculated_source.shares_with(right.calculated_source)&&
        left.nested_snapshot==right.nested_snapshot&&left.nested_mass_kg==right.nested_mass_kg&&
        left.mass_volume_mm3==right.mass_volume_mm3&&left.placement!=right.placement&&
        left.occurrence_id!=right.occurrence_id,
        "Repeated Assemblies did not share the calculated source independently of their placements");
    auto wrong_identity=assembly;
    wrong_identity.components.back().source_document_id=document::PartDocument::create_default().document_id;
    workspace::Workspace rejected;rejected.add_assembly(wrong_identity,directory/"rejected.asmz");
    bool identity_rejected=false;
    try {static_cast<void>(rejected.prepare_assembly_calculation(wrong_identity.document_id));}
    catch(const std::exception&){identity_rejected=true;}
    require(identity_rejected&&rejected.open_assembly(wrong_identity.document_id)->session.document().serialized()==wrong_identity.serialized(),
        "A cached filename bypassed source identity validation or published a partial result");
    test::profile_dimension(part,part.history.front(),2)=10.;
    boundaries=kernel.evaluate_history(part.kernel_operations());part.save(file,boundaries);
    const auto changed=calculate();
    require(!changed.components.front().calculated_source.shares_with(first.components.front().calculated_source)&&
        std::abs(changed.components.front().calculated_source->volume-200.)<1e-8&&
        std::abs(first.components.front().calculated_source->volume-120.)<1e-8,
        "A later calculation reused an obsolete native Part or modified its previous snapshot");
    auto alternate=part;
    test::profile_dimension(alternate,alternate.history.front(),2)=12.;
    const auto alternate_boundaries=kernel.evaluate_history(alternate.kernel_operations());
    const auto alternate_file=directory/"alternate.prtz";alternate.save(alternate_file,alternate_boundaries);
    auto two_files=assembly;two_files.components.back().source_path="alternate.prtz";
    workspace::Workspace distinct;distinct.add_assembly(two_files,directory/"distinct.asmz");
    const auto distinct_result=distinct.prepare_assembly_calculation(two_files.document_id);
    require(std::abs(distinct_result.components.front().calculated_source->volume-200.)<1e-8&&
        std::abs(distinct_result.components.back().calculated_source->volume-240.)<1e-8&&
        !distinct_result.components.front().calculated_source.shares_with(distinct_result.components.back().calculated_source),
        "Source reuse aliased different native files sharing a document identity");
    live.add_part(part,boundaries,file);
    test::profile_dimension(part,part.history.front(),2)=14.;
    boundaries=kernel.evaluate_history(part.kernel_operations());
    live.open_part(part.document_id)->session.commit(part,boundaries);
    const auto source_revision=live.open_part(part.document_id)->session.revision();
    const auto unsaved=calculate();
    require(std::abs(unsaved.components.front().calculated_source->volume-280.)<1e-8&&
        live.open_part(part.document_id)->session.revision()==source_revision&&
        live.open_part(part.document_id)->session.is_dirty(),
        "Source reuse ignored or committed an authoritative unsaved Part");
    disk=document::PartDocument::load(file,&disk_boundaries);
    require(std::abs(disk_boundaries.back().volume-200.)<1e-8,
        "Dependency calculation saved the unsaved Part");
    fs::remove(file);fs::remove(alternate_file);fs::remove(nested_file);fs::remove(directory);
    std::cout<<"Assembly calculation source reuse: exact native oracle, eight occurrences, repeated nested Assemblies, saved/unsaved changes and source isolation passed\n";
}
}

int main() {
    try {
        verify_calculation_source_reuse();
        verify_relocated_library();
        verify_changed_assembly_branch();
#ifdef _WIN32
        {
            namespace fs=std::filesystem;
            const auto part=zima::document::PartDocument::create_default();
            const auto folder=fs::temp_directory_path()/("zima-file-identity-"+part.document_id);
            fs::create_directories(folder);
            const auto saved=folder/"UPPERCASE.PRTZ";part.save(saved);
            zima::workspace::Workspace workspace;workspace.add_part(part,{},saved);
            require(workspace.document_id_for_path(folder/"uppercase.prtz")==part.document_id,
                "Windows filename casing reopened the same document as a duplicate");
            require(!workspace.document_id_for_path(folder/"different.prtz"),"Missing file matched a different document");
            fs::remove(saved);fs::remove(folder);
        }
#endif
        {
            namespace fs=std::filesystem;
            auto part=zima::document::PartDocument::create_default();
            const auto directory=fs::temp_directory_path()/("zima-nested-open-"+part.document_id);
            fs::create_directories(directory/"nested");
            auto sub=zima::assembly::AssemblyDocument::create_default();
            auto leaf=zima::assembly::AssemblyDocument::create_part_occurrence("leaf",part.document_id,"leaf.prtz",{});
            sub.components.push_back(leaf);sub.save(directory/"nested/sub.asmz");
            auto top=zima::assembly::AssemblyDocument::create_default();
            auto group=zima::assembly::AssemblyDocument::create_assembly_occurrence("group",sub.document_id,"nested/sub.asmz",sub);
            top.components.push_back(group);
            zima::workspace::Workspace workspace;
            workspace.add_assembly(top,directory/"top.asmz");
            const zima::assembly::InstancePath path{{group.occurrence_id,leaf.occurrence_id}};
            require(workspace.occurrence_source_file(top.document_id,path)==directory/"nested/leaf.prtz",
                "Cannot resolve nested Part source through an unopened relative Assembly");
            require(workspace.documents().size()==1,"Source lookup opened or activated a dependency");
            sub.components.front().source_path="edited.prtz";
            workspace.add_assembly(sub,directory/"nested/sub.asmz");
            require(workspace.occurrence_source_file(top.document_id,path)==directory/"nested/edited.prtz",
                "Source lookup ignored the open owning document");
            fs::remove_all(directory);
        }
        {
            using namespace zima;
            auto part=document::PartDocument::create_default();
            part.physical_parameters["MASS_DENSITY"]="7850";part.physical_parameter_units["MASS_DENSITY"]="kg/m^3";
            part.relations="mass = model.mass\n";
            kernel::BodyResult body;body.volume=1'000'000;body.surface_area=60'000;
            auto unresolved=part;unresolved.history.push_back(zima::test::rectangular_feature(unresolved));
            require(!document::physical_values(unresolved,{}).contains("model.mass"),"Uncalculated geometry was assigned zero mass");
            auto relations=part;relations.relations="third = model.mass / 3\nrestored = third * 3\n";
            workspace::apply_relation_parameters(relations,{{"model.mass",1.0}});
            require(relations.user_parameters.at("restored")=="1","Dependent physical relations used a rounded intermediate value");
            workspace::apply_relation_parameters(part,document::physical_values(part,{body}));
            document::DocumentSession session(part,{body});
            require(session.document().user_parameters.at("mass")=="7.85","100 mm steel cube must weigh 7.85 kg");
            for(const auto& [unit,density]:std::map<std::string,std::string>{{"kg/mm^3","0.00000785"},{"g/cm^3","7.85"}}) {
                part.physical_parameters["MASS_DENSITY"]=density;part.physical_parameter_units["MASS_DENSITY"]=unit;
                require(std::abs(document::physical_values(part,{body}).at("model.mass")-7.85)<1e-10,"Density unit conversion failed");
            }
            part.document_units["Mass"]="g";part.document_units["Length"]="cm";
            workspace::apply_relation_parameters(part,document::physical_values(part,{body}));
            session.commit(part,{body});
            require(session.document().user_parameters.at("mass")=="7850","Document mass unit ignored");
            require(document::physical_values(part,{body}).at("model.volume")==1000,"Document volume unit ignored");
            require(session.undo() && session.document().user_parameters.at("mass")=="7.85","Physical relation Undo failed");
            auto assembly=assembly::AssemblyDocument::create_default();assembly.relations="mass = model.mass\n";
            auto item=assembly::AssemblyDocument::create_part_occurrence("steel",part.document_id,{},body);
            item.density_kg_mm3=document::material_density_kg_mm3(part);assembly.components.push_back(item);
            item.occurrence_id="second";item.visible=false;assembly.components.push_back(item);
            require(std::abs(assembly::physical_values(assembly).at("model.mass")-15.7)<1e-10,"Assembly must count hidden repeated occurrences");
            assembly.components.back().suppressed=true;
            require(std::abs(assembly::physical_values(assembly).at("model.mass")-7.85)<1e-10,"Suppressed component counted in mass");
            assembly.components.front().density_kg_mm3.reset();
            require(!assembly::physical_values(assembly).contains("model.mass"),"Missing density silently reported zero mass");
        }

        // Save As creates an independent model/drawing pair from unsaved
        // state, retaining the original tab, path, dirty state and identities.
        {
            namespace fs=std::filesystem;
            using zima::document::PartDocument;
            auto original=PartDocument::create_default();
            const auto directory=fs::temp_directory_path()/("zima-copy-test-"+original.document_id);
            fs::create_directory(directory);
            const auto source_path=directory/"original.prtz";
            const auto drawing_path=directory/"original.drwz";
            const auto target=directory/"variant.prtz";
            auto box=zima::test::rectangular_feature(original);
            original.history.push_back(box);
            zima::document::BodyHistoryGraph graph;
            const auto body_id=graph.create_body("Body");
            graph.insert({zima::document::PartHistoryKind::Feature,box.id});
            auto body=*graph.find(body_id);
            body.scope.placement.references.push_back({{},original.document_id+":origin","origin:plane:xy"});
            graph.update_body(body);
            original.set_body_history(graph);
            zima::kernel::OcctKernel copy_kernel;
            auto boundaries=copy_kernel.evaluate_history(original.kernel_operations());
            original.save(source_path,boundaries);
            auto drawing=zima::drawing::DrawingDocument::create_default();
            drawing.source_document_id=original.document_id;
            drawing.source_path=source_path;
            drawing.source_name="original";
            drawing.sheets.front().views.push_back(zima::drawing::DrawingDocument::create_view(
                original.document_id,source_path,boundaries.back().mesh,zima::drawing::ViewOrientation::Front));
            drawing.save(drawing_path);
            const auto bytes=[](const fs::path& path) {
                std::ifstream stream(path,std::ios::binary);
                return std::string(std::istreambuf_iterator<char>(stream),{});
            };
            const auto original_bytes=bytes(source_path),drawing_bytes=bytes(drawing_path);
            zima::workspace::Workspace copies;
            copies.add_part(original,boundaries,source_path);
            copies.add_drawing(drawing,drawing_path);
            auto edited=original;edited.name="Unsaved model";edited.user_parameters["UNSAVED"]="kept";edited.user_parameters["owner_id"]=original.document_id;
            copies.open_part(original.document_id)->session.commit(edited,boundaries);
            { auto edited=copies.open_drawing(drawing.document_id)->document(); edited.sheets.front().name="Unsaved sheet"; copies.open_drawing(drawing.document_id)->commit(std::move(edited)); }
            copies.activate(original.document_id);
            const auto revision=copies.open_part(original.document_id)->session.revision();
            const auto files=copies.save_copy(original.document_id,target,directory);
            std::vector<zima::kernel::BodyResult> copied_boundaries;
            const auto model_copy=PartDocument::load(target,&copied_boundaries);
            const auto drawing_copy=zima::drawing::DrawingDocument::load(directory/"variant.drwz");
            require(files.size()==2 && model_copy.document_id!=original.document_id &&
                    drawing_copy.document_id!=drawing.document_id && model_copy.name=="variant" &&
                    model_copy.user_parameters.at("UNSAVED")=="kept" &&
                    model_copy.user_parameters.at("owner_id")==original.document_id,
                    "Copy reused document identity or lost its filename");
            require(model_copy.body_history.find(body_id)->scope.placement.references.front().owner_id==
                    model_copy.document_id+":origin" && model_copy.history.front().id==box.id &&
                    !copied_boundaries.empty() && copied_boundaries.back().volume==boundaries.back().volume,
                    "Copied Body origin or cached geometry was detached");
            require(drawing_copy.source_document_id==model_copy.document_id && drawing_copy.source_path==target &&
                    drawing_copy.sheets.front().views.front().source_document_id==model_copy.document_id &&
                    drawing_copy.sheets.front().views.front().source_path==target &&
                    drawing_copy.sheets.front().name=="Unsaved sheet",
                    "Drawing copy lost unsaved changes or still references original model");
            require(copies.size()==2 && copies.active_document_id()==original.document_id &&
                    copies.open_part(original.document_id)->path==source_path &&
                    copies.open_part(original.document_id)->session.revision()==revision &&
                    copies.open_part(original.document_id)->session.is_dirty() &&
                    bytes(source_path)==original_bytes && bytes(drawing_path)==drawing_bytes,
                    "Save Copy retargeted or changed the original documents");
            copies.add_part(model_copy,copied_boundaries,target);
            copies.add_drawing(drawing_copy,directory/"variant.drwz");
            require(copies.size()==4,"Original and copy cannot be open together");
            bool rejected=false;
            { std::ofstream collision(directory/"collision.drwz");collision<<"keep"; }
            try { static_cast<void>(copies.save_copy(original.document_id,directory/"collision.prtz",directory)); }
            catch (const std::invalid_argument&) { rejected=true; }
            require(rejected && !fs::exists(directory/"collision.prtz") && bytes(directory/"collision.drwz")=="keep",
                    "Drawing collision left a partial model copy or overwrote a file");
            require(copies.remove(drawing.document_id),"Cannot close original drawing fixture");
            const auto closed_files=copies.save_copy(original.document_id,directory/"closed.prtz",directory);
            require(closed_files.size()==2 && zima::drawing::DrawingDocument::load(directory/"closed.drwz").sheets.front().name==drawing.sheets.front().name,
                    "Closed companion Drawing was not copied from disk");
            auto assembly=zima::assembly::AssemblyDocument::create_default();
            auto occurrence=zima::assembly::AssemblyDocument::create_part_occurrence(
                "Part",original.document_id,source_path,boundaries.back());
            zima::assembly::ComponentPlacementReference mate;
            mate.target_reference.owner_id=assembly.document_id+":origin";
            mate.target_reference.semantic_key="origin:point";
            mate.component_reference.owner_id=original.document_id+":origin";
            mate.component_reference.semantic_key="origin:point";
            occurrence.placement_references.push_back(mate);
            assembly.components.push_back(occurrence);
            copies.add_assembly(assembly,directory/"original.asmz");
            static_cast<void>(copies.save_copy(assembly.document_id,directory/"variant.asmz",directory));
            const auto assembly_copy=zima::assembly::AssemblyDocument::load(directory/"variant.asmz");
            require(assembly_copy.document_id!=assembly.document_id &&
                    assembly_copy.components.front().source_document_id==original.document_id &&
                    assembly_copy.components.front().placement_references.front().target_reference.owner_id==assembly_copy.document_id+":origin" &&
                    assembly_copy.components.front().placement_references.front().component_reference.owner_id==original.document_id+":origin",
                    "Assembly copy detached its mates or copied component identities");
            auto reverse_model=copies.open_part(model_copy.document_id)->session.document();
            reverse_model.user_parameters["REVERSE_UNSAVED"]="kept";
            copies.open_part(model_copy.document_id)->session.commit(reverse_model,copied_boundaries);
            const auto reverse_revision=copies.open_part(model_copy.document_id)->session.revision();
            auto reverse_drawing=copies.open_drawing(drawing_copy.document_id)->document();
            reverse_drawing.sheets.front().name="Reverse unsaved sheet";
            copies.open_drawing(drawing_copy.document_id)->commit(reverse_drawing);
            copies.activate(drawing_copy.document_id);
            const auto reverse_size=copies.size();
            const auto reverse_files=copies.save_copy(drawing_copy.document_id,directory/"drawing-only.drwz",directory);
            const auto drawing_only=zima::drawing::DrawingDocument::load(directory/"drawing-only.drwz");
            std::vector<zima::kernel::BodyResult> reverse_boundaries;
            const auto reverse_copy=PartDocument::load(directory/"drawing-only.prtz",&reverse_boundaries);
            require(reverse_files.size()==2&&drawing_only.document_id!=drawing_copy.document_id&&
                    reverse_copy.document_id!=model_copy.document_id&&
                    drawing_only.source_document_id==reverse_copy.document_id&&
                    drawing_only.source_path==directory/"drawing-only.prtz"&&
                    drawing_only.sheets.front().views.front().source_document_id==reverse_copy.document_id&&
                    drawing_only.sheets.front().views.front().source_path==directory/"drawing-only.prtz"&&
                    drawing_only.sheets.front().name=="Reverse unsaved sheet"&&
                    reverse_copy.user_parameters.at("REVERSE_UNSAVED")=="kept"&&
                    reverse_copy.body_history.find(body_id)->scope.placement.references.front().owner_id==reverse_copy.document_id+":origin"&&
                    reverse_boundaries.back().kernel_shape==copied_boundaries.back().kernel_shape,
                    "Drawing-originated copy lost its new owner, open edits, identity or native geometry");
            require(copies.size()==reverse_size&&copies.active_document_id()==drawing_copy.document_id&&
                    copies.open_part(model_copy.document_id)->session.revision()==reverse_revision&&
                    copies.open_part(model_copy.document_id)->session.is_dirty()&&
                    copies.open_drawing(drawing_copy.document_id)->document().document_id==drawing_copy.document_id,
                    "Drawing-originated copy changed or opened original documents");
            // The selected Drawing alone follows its primary owner. Extra
            // registered sources and other drawings are independent dependencies.
            reverse_drawing.sources.push_back({original.document_id,source_path,"Other source"});
            copies.open_drawing(drawing_copy.document_id)->commit(reverse_drawing);
            const auto multi_files=copies.save_copy(drawing_copy.document_id,directory/"multi-source.drwz",directory);
            const auto multi=zima::drawing::DrawingDocument::load(directory/"multi-source.drwz");
            require(multi_files.size()==2&&multi.sources.back().document_id==original.document_id&&
                    multi.sources.back().source_path==source_path,
                    "Drawing copy replaced an unrelated registered source");
            require(copies.remove(model_copy.document_id),"Cannot close reverse owner fixture");
            const auto closed_reverse_files=copies.save_copy(drawing_copy.document_id,directory/"closed-owner.drwz",directory);
            const auto closed_owner=PartDocument::load(directory/"closed-owner.prtz");
            require(closed_reverse_files.size()==2&&!closed_owner.user_parameters.contains("REVERSE_UNSAVED")&&
                    copies.find(model_copy.document_id)==nullptr&&
                    zima::drawing::DrawingDocument::load(directory/"closed-owner.drwz").source_document_id==closed_owner.document_id,
                    "Closed Drawing owner was not copied from its native cache without opening it");
            {std::ofstream collision(directory/"reverse-collision.prtz");collision<<"keep model";}
            rejected=false;
            try {static_cast<void>(copies.save_copy(drawing_copy.document_id,directory/"reverse-collision.drwz",directory));}
            catch(const std::invalid_argument&) {rejected=true;}
            require(rejected&&!fs::exists(directory/"reverse-collision.drwz")&&bytes(directory/"reverse-collision.prtz")=="keep model",
                    "Reverse copy collision published a partial pair or overwrote the model");
            auto orphan=zima::drawing::DrawingDocument::create_default();
            orphan.source_document_id="missing-source";orphan.source_path=directory/"missing.prtz";
            copies.add_drawing(orphan,directory/"orphan.drwz");
            rejected=false;
            try {static_cast<void>(copies.save_copy(orphan.document_id,directory/"missing-copy.drwz",directory));}
            catch(const std::exception&) {rejected=true;}
            require(rejected&&!fs::exists(directory/"missing-copy.drwz")&&!fs::exists(directory/"missing-copy.prtz"),
                    "Unavailable owner silently produced a detached Drawing copy");
            orphan.source_path=source_path;
            copies.open_drawing(orphan.document_id)->commit(orphan);
            rejected=false;
            try {static_cast<void>(copies.save_copy(orphan.document_id,directory/"wrong-owner.drwz",directory));}
            catch(const std::exception&) {rejected=true;}
            require(rejected&&!fs::exists(directory/"wrong-owner.drwz")&&!fs::exists(directory/"wrong-owner.prtz"),
                    "Mismatched source identity produced a copy");
            orphan.source_document_id.clear();orphan.source_path.clear();
            copies.open_drawing(orphan.document_id)->commit(orphan);
            require(copies.save_copy(orphan.document_id,directory/"empty-drawing.drwz",directory).size()==1,
                    "A Drawing without an owner cannot be copied independently");
            assembly.save(directory/"original.asmz");
            auto assembly_drawing=zima::drawing::DrawingDocument::create_default();
            assembly_drawing.source_document_id=assembly.document_id;assembly_drawing.source_path=directory/"original.asmz";
            copies.add_drawing(assembly_drawing,directory/"assembly.drwz");
            const auto assembly_pair=copies.save_copy(assembly_drawing.document_id,directory/"assembly-pair.drwz",directory);
            const auto assembly_pair_model=zima::assembly::AssemblyDocument::load(directory/"assembly-pair.asmz");
            require(assembly_pair.size()==2&&assembly_pair_model.document_id!=assembly.document_id&&
                    assembly_pair_model.components.front().source_document_id==original.document_id&&
                    zima::drawing::DrawingDocument::load(directory/"assembly-pair.drwz").source_document_id==assembly_pair_model.document_id,
                    "Assembly Drawing copy changed components or lost its owner");
            require(copies.remove(assembly.document_id),"Cannot close Assembly owner fixture");
            require(copies.save_copy(assembly_drawing.document_id,directory/"closed-assembly.drwz",directory).size()==2&&
                    copies.find(assembly.document_id)==nullptr,
                    "Closed Assembly owner copy did not preserve the editing context");
            const auto step_path=directory/"shape.step";
            copy_kernel.export_step({{boundaries.back(),{}, {}}},step_path.string());
            auto imported=PartDocument::create_default();
            auto imported_feature=PartDocument::create_imported_step_container("shape.step");
            const auto imported_geometry=copy_kernel.import_step_components({{
                step_path.string(),{},{},{},imported_feature.id,{}}});
            imported_feature.imported_step.frozen_brep=std::make_shared<const std::string>(imported_geometry.front().kernel_shape);
            imported_feature.imported_step.topology=imported_geometry.front().imported_step_topology;
            imported.history.push_back(imported_feature);
            zima::document::BodyHistoryGraph imported_graph;
            const auto imported_body=imported_graph.create_body("Imported");
            imported_graph.insert({zima::document::PartHistoryKind::Feature,imported_feature.id});
            imported.set_body_history(imported_graph);
            const auto imported_boundaries=copy_kernel.evaluate_history(imported.kernel_operations());
            copies.add_part(imported,imported_boundaries,directory/"imported.prtz");
            fs::create_directory(directory/"elsewhere");
            const auto imported_target=directory/"elsewhere"/"imported-copy.prtz";
            static_cast<void>(copies.save_copy(imported.document_id,imported_target,directory));
            std::vector<zima::kernel::BodyResult> imported_copy_boundaries;
            const auto imported_copy=PartDocument::load(imported_target,&imported_copy_boundaries);
            require(imported_copy.history.front().imported_step.source_path==step_path.generic_string() &&
                    imported_copy_boundaries.back().kernel_shape==imported_boundaries.back().kernel_shape &&
                    imported_copy_boundaries.back().body_boundaries.at(imported_body).size()==1,
                    "Copy to another directory lost frozen STEP geometry or its source path");
            const auto branch_ops=imported_copy.body_document(imported_body).kernel_operations();
            require(imported_copy_boundaries.back().body_boundaries.at(imported_body).back().source_fingerprint==
                    zima::kernel::history_fingerprint(branch_ops,branch_ops.size()),
                    "Copied STEP body cache kept the old relative-path fingerprint");
#ifdef _WIN32
            // A valid target can have a longer private copy-staging directory.
            // Keep logical references free of the Windows I/O namespace prefix.
            const auto long_directory=directory/std::wstring(248-directory.native().size(),L'x');
            require(long_directory.native().size()==249,"Unexpected copy path fixture length");
            fs::create_directory(zima::document::native_file_io_path(long_directory));
            const auto long_target=long_directory/L"\u017d-\u691c\u67fb.prtz";
            require(long_target.native().size()==259,"Unexpected copy target length");
            const auto long_files=copies.save_copy(original.document_id,long_target,directory);
            const auto long_model=PartDocument::load(long_target);
            auto long_drawing_path=long_target;long_drawing_path.replace_extension(".drwz");
            const auto long_drawing=zima::drawing::DrawingDocument::load(long_drawing_path);
            require(long_files.size()==2&&long_files.front()==long_target&&
                    long_model.document_id!=original.document_id&&
                    long_drawing.source_document_id==long_model.document_id&&
                    long_drawing.source_path==long_target,
                    "Long Unicode copy lost identity or persisted an internal I/O path");
            rejected=false;
            try {static_cast<void>(copies.save_copy(original.document_id,long_target,directory));}
            catch(const std::invalid_argument&) {rejected=true;}
            require(rejected&&PartDocument::load(long_target).document_id==long_model.document_id,
                    "Long copy collision overwrote the existing independent model");
            const auto reverse_long=long_directory/L"\u017d-\u691c\u67fb-2.drwz";
            require(copies.save_copy(drawing_copy.document_id,reverse_long,directory).size()==2,
                    "Drawing-originated long Unicode copy failed");
            for(const auto& entry:fs::directory_iterator(zima::document::native_file_io_path(long_directory)))
                require(entry.is_regular_file(),"Copy left a private staging directory behind");
            require(bytes(source_path)==original_bytes&&bytes(drawing_path)==drawing_bytes,
                    "Long copy modified an original document");
            fs::remove_all(zima::document::native_file_io_path(long_directory));
#endif
            fs::remove_all(directory);
        }
        zima::workspace::Workspace workspace;
        zima::kernel::OcctKernel kernel;
        auto part = zima::document::PartDocument::create_default();
        part.history.push_back(zima::test::rectangular_feature(part));
        part.constructions.push_back(zima::document::PartDocument::create_construction(
            zima::document::ConstructionKind::Point));
        part.constructions.push_back(zima::document::PartDocument::create_construction(
            zima::document::ConstructionKind::Axis));
        part.constructions.push_back(zima::document::PartDocument::create_construction(
            zima::document::ConstructionKind::Plane));
        auto part_calculation = kernel.evaluate_history(part.kernel_operations());
        auto assembly = zima::assembly::AssemblyDocument::create_default();
        const std::string part_id = part.document_id;
        const std::string assembly_id = assembly.document_id;
        workspace.add_part(std::move(part), part_calculation, "open-part.prtz");
        workspace.add_assembly(std::move(assembly));
        auto drawing = zima::drawing::DrawingDocument::create_default();
        const std::string drawing_id = drawing.document_id;
        workspace.add_drawing(std::move(drawing), "open-drawing.drwz");
        require(workspace.size() == 3 && workspace.open_part(part_id) != nullptr &&
                    workspace.open_assembly(assembly_id) != nullptr &&
                    workspace.open_drawing(drawing_id) != nullptr,
                "Workspace did not retain typed open documents");
        require(workspace.document_id_for_path("open-part.prtz") == part_id &&
                    !workspace.authoritative_viewer_mesh(part_id).triangles.empty(),
                "Workspace did not expose the authoritative open Drawing source");
        workspace.display_top_level(assembly_id);
        workspace.activate(part_id);
        require(workspace.active_document_id() == part_id &&
                    workspace.displayed_document_id() == assembly_id,
                "Part activation replaced the displayed top-level Assembly");
        workspace.activate(assembly_id);
        require(workspace.displayed_document_id() == assembly_id,
                "Assembly activation unexpectedly changed display ownership");
        const auto occurrence_id = workspace.insert_open_part(
            assembly_id, part_id, "Vložený díl");
        const auto repeated_occurrence_id = workspace.insert_open_part(
            assembly_id, part_id, "Druhý výskyt stejného dílu");
        require(repeated_occurrence_id != occurrence_id,
                "Repeated Part insertion reused occurrence identity");
        const auto* inserted = workspace.open_assembly(assembly_id)
            ->session.document().find_occurrence(occurrence_id);
        require(inserted != nullptr && inserted->source_document_id == part_id,
                "Workspace did not insert the authoritative open Part");
        const auto first_path = zima::assembly::InstancePath{}.child(occurrence_id);
        const auto repeated_path =
            zima::assembly::InstancePath{}.child(repeated_occurrence_id);
        const auto activated_repeated = workspace.activate_occurrence(
            assembly_id, repeated_path);
        require(activated_repeated &&
                    activated_repeated->instance_path == repeated_path &&
                    workspace.active_document_id() == part_id &&
                    workspace.displayed_document_id() == assembly_id,
                "Exact repeated occurrence activation replaced its top-level Assembly");
        const auto activated_first = workspace.activate_occurrence(
            assembly_id, first_path);
        require(activated_first && activated_first->instance_path == first_path,
                "Repeated source occurrences were ambiguous during activation");
        require(inserted->calculated_source->mesh.points.size() >= 1 &&
                    inserted->calculated_source->mesh.axes.size() >= 1 &&
                    std::any_of(
                        inserted->calculated_source->mesh.original_references
                            .triangle_references.begin(),
                        inserted->calculated_source->mesh.original_references
                            .triangle_references.end(),
                        [](const auto& reference) {
                            return reference.semantic_key == "plane";
                        }),
                "Part construction references were not captured by Assembly insertion");
        const double old_volume = inserted->calculated_source->volume;
        auto changed_part = workspace.open_part(part_id)->session.document();
        zima::test::profile_dimension(changed_part,changed_part.history.front(),0) *= 2.0;
        auto changed_calculation = kernel.evaluate_history(changed_part.kernel_operations());
        workspace.open_part(part_id)->session.commit(
            std::move(changed_part), changed_calculation);
        require(workspace.open_assembly(assembly_id)
                    ->session.document().find_occurrence(occurrence_id)
                    ->calculated_source->volume == old_volume,
                "Part edit implicitly regenerated its parent Assembly");
        const auto parent_revision=workspace.open_assembly(assembly_id)->session.revision();
        const auto parent_placement=workspace.open_assembly(assembly_id)->session.document().find_occurrence(occurrence_id)->placement;
        workspace.refresh_source_geometry();
        const auto displayed_source=workspace.open_assembly(assembly_id)->session.document().find_occurrence(occurrence_id)->calculated_source;
        require(displayed_source->volume==changed_calculation.back().volume &&
            workspace.open_assembly(assembly_id)->session.revision()==parent_revision &&
            workspace.open_assembly(assembly_id)->session.document().find_occurrence(occurrence_id)->placement==parent_placement,
            "Refreshing source geometry recalculated placement or retained an old Part");
        workspace.refresh_source_geometry();
        require(displayed_source.shares_with(workspace.open_assembly(assembly_id)->session.document().find_occurrence(occurrence_id)->calculated_source),
            "Unchanged tab refresh copied source geometry");
        workspace.regenerate_assembly_from_open_dependencies(assembly_id);
        require(workspace.open_assembly(assembly_id)
                    ->session.document().find_occurrence(occurrence_id)
                    ->calculated_source->volume == changed_calculation.back().volume,
                "Explicit Assembly Regenerate ignored authoritative in-memory Part");
        bool duplicate_rejected = false;
        try {
            workspace.add_part(
                workspace.open_part(part_id)->session.document());
        } catch (const std::invalid_argument&) {
            duplicate_rejected = true;
        }
        require(duplicate_rejected,
                "Workspace accepted duplicate document identity");

        auto subassembly = zima::assembly::AssemblyDocument::create_default();
        subassembly.name = "Podsestava";
        const std::string subassembly_id = subassembly.document_id;
        workspace.add_assembly(std::move(subassembly), "subassembly.asmz");
        const std::string nested_part_occurrence = workspace.insert_open_part(
            subassembly_id, part_id, "Vnitřní díl");
        auto placed_subassembly = workspace.open_assembly(subassembly_id)
            ->session.document();
        auto subassembly_datum =
            zima::assembly::AssemblyDocument::create_construction(
                zima::document::ConstructionKind::Point);
        subassembly_datum.origin = {4.0, 5.0, 6.0};
        const auto subassembly_datum_id = subassembly_datum.id;
        placed_subassembly.constructions.push_back(subassembly_datum);
        placed_subassembly.find_occurrence(nested_part_occurrence)->placement = {
            10.0, 0.0, 0.0, 0.0, 0.0, 90.0};
        workspace.open_assembly(subassembly_id)->session.commit(
            std::move(placed_subassembly));
        auto topassembly = zima::assembly::AssemblyDocument::create_default();
        topassembly.name = "Horní sestava";
        const std::string topassembly_id = topassembly.document_id;
        workspace.add_assembly(std::move(topassembly), "topassembly.asmz");
        const std::string subassembly_occurrence = workspace.insert_open_assembly(
            topassembly_id, subassembly_id, "Vložená podsestava");
        const std::string direct_part_occurrence = workspace.insert_open_part(
            topassembly_id, part_id, "Přímý kontextový díl");
        auto reference_part = zima::document::PartDocument::create_default();
        reference_part.name = "Zdroj externí reference";
        reference_part.history.push_back(
            zima::test::rectangular_feature(reference_part));
        zima::test::profile_dimension(reference_part,reference_part.history.front(),0) = 35.0;
        const std::string reference_part_id = reference_part.document_id;
        workspace.add_part(reference_part,
            kernel.evaluate_history(reference_part.kernel_operations()),
            "reference-part.prtz");
        const std::string reference_occurrence = workspace.insert_open_part(
            topassembly_id, reference_part_id, "Zdrojový díl");
        auto placed_topassembly = workspace.open_assembly(topassembly_id)
            ->session.document();
        placed_topassembly.find_occurrence(reference_occurrence)->placement.x = 200.0;
        workspace.open_assembly(topassembly_id)->session.commit(
            std::move(placed_topassembly));
        const auto* inserted_subassembly = workspace.open_assembly(topassembly_id)
            ->session.document().find_occurrence(subassembly_occurrence);
        require(inserted_subassembly != nullptr &&
                    inserted_subassembly->nested_snapshot.size() == 1 &&
                    inserted_subassembly->nested_snapshot.front().name ==
                        "open-part.prtz",
                "Assembly insertion did not capture its structural snapshot");
        const auto nested_scene = workspace.open_assembly(topassembly_id)
            ->session.document().build_scene();
        const std::string expected_nested_path =
            zima::assembly::InstancePath{}.child(subassembly_occurrence)
                .child(nested_part_occurrence).encoded();
        const std::string expected_subassembly_datum_path =
            zima::assembly::InstancePath{}.child(subassembly_occurrence).encoded();
        require(std::any_of(nested_scene.original_references.triangle_references.begin(),
                    nested_scene.original_references.triangle_references.end(),
                    [&](const auto& reference) {
                        return reference.instance_path == expected_nested_path;
                    }) &&
                    std::any_of(nested_scene.original_references.points.begin(),
                        nested_scene.original_references.points.end(),
                        [&](const auto& point) {
                            return point.reference.owner_id ==
                                    subassembly_datum_id + ":origin" &&
                                point.reference.instance_path ==
                                    expected_subassembly_datum_path;
                        }),
                "Nested Assembly flattened or lost its stable leaf instance path");
        const auto resolved_nested = workspace.resolve_occurrence(
            topassembly_id,
            zima::assembly::InstancePath::decode(expected_nested_path));
        require(resolved_nested.has_value() &&
                    resolved_nested->owner_assembly_document_id == subassembly_id &&
                    resolved_nested->occurrence_id == nested_part_occurrence &&
                    resolved_nested->source_document_id == part_id,
                "Workspace did not resolve exact nested occurrence ownership");
        const auto scene_point = workspace.occurrence_point_to_scene(
            topassembly_id,
            zima::assembly::InstancePath::decode(expected_nested_path),
            {1.0, 2.0, 3.0});
        require(std::abs(scene_point.x - 8.0) < 1.0e-9 &&
                    std::abs(scene_point.y - 1.0) < 1.0e-9 &&
                    std::abs(scene_point.z - 3.0) < 1.0e-9,
                "Nested occurrence point transform did not compose placements");
        const auto local_point = workspace.occurrence_point_from_scene(
            topassembly_id,
            zima::assembly::InstancePath::decode(expected_nested_path), scene_point);
        require(std::abs(local_point.x - 1.0) < 1.0e-9 &&
                    std::abs(local_point.y - 2.0) < 1.0e-9 &&
                    std::abs(local_point.z - 3.0) < 1.0e-9,
                "Nested occurrence point transform did not round-trip");
        const auto scene_direction = workspace.occurrence_direction_to_scene(
            topassembly_id,
            zima::assembly::InstancePath::decode(expected_nested_path),
            {1.0, 2.0, 0.0});
        const auto local_direction = workspace.occurrence_direction_from_scene(
            topassembly_id,
            zima::assembly::InstancePath::decode(expected_nested_path),
            scene_direction);
        require(std::abs(scene_direction.x + 2.0) < 1.0e-9 &&
                    std::abs(scene_direction.y - 1.0) < 1.0e-9 &&
                    std::abs(local_direction.x - 1.0) < 1.0e-9 &&
                    std::abs(local_direction.y - 2.0) < 1.0e-9,
                "Nested occurrence direction transform did not round-trip");
        auto moved_source_assembly = workspace.open_assembly(subassembly_id)
            ->session.document();
        moved_source_assembly.find_occurrence(nested_part_occurrence)->placement.x = 100.0;
        workspace.open_assembly(subassembly_id)->session.commit(
            std::move(moved_source_assembly));
        const auto persisted_scene_point = workspace.occurrence_point_to_scene(
            topassembly_id,
            zima::assembly::InstancePath::decode(expected_nested_path),
            {1.0, 2.0, 3.0});
        require(std::abs(persisted_scene_point.x - 8.0) < 1.0e-9 &&
                    std::abs(persisted_scene_point.y - 1.0) < 1.0e-9,
                "Open source placement leaked through the parent Assembly snapshot");
        const auto rollback_scene = workspace.build_scene_with_part_override(
            topassembly_id,
            zima::assembly::InstancePath::decode(expected_nested_path), {});
        const std::string direct_part_path = zima::assembly::InstancePath{}
            .child(direct_part_occurrence).encoded();
        const std::string reference_part_path = zima::assembly::InstancePath{}
            .child(reference_occurrence).encoded();
        const auto external_geometry =
            workspace.authoritative_external_reference_geometry(
                topassembly_id,
                zima::assembly::InstancePath::decode(expected_nested_path),
                reference_part_id);
        require(!external_geometry.edges.empty() &&
                    std::all_of(external_geometry.edges.begin(),
                        external_geometry.edges.end(), [&](const auto& edge) {
                            return edge.reference.instance_path == reference_part_path;
                        }),
                "Authoritative external geometry lost exact source occurrence identity");
        const auto authoritative_scene = workspace.open_assembly(topassembly_id)
            ->session.document().build_scene();
        const auto source_scene_edge = std::find_if(
            authoritative_scene.original_references.edges.begin(),
            authoritative_scene.original_references.edges.end(),
            [&](const auto& edge) {
                return edge.reference.instance_path == reference_part_path &&
                    edge.reference.owner_id ==
                        external_geometry.edges.front().reference.owner_id &&
                    edge.reference.semantic_key ==
                        external_geometry.edges.front().reference.semantic_key;
            });
        require(source_scene_edge !=
                    authoritative_scene.original_references.edges.end(),
                "External reference source edge is unavailable in Assembly scene");
        require(std::abs(external_geometry.edges.front().points.front().x -
                    source_scene_edge->points.front().x) > 1.0e-9 ||
                    std::abs(external_geometry.edges.front().points.front().y -
                    source_scene_edge->points.front().y) > 1.0e-9,
                "External reference geometry was not transformed into dependent Part space");
        const auto persisted_reference_scene = workspace.open_assembly(topassembly_id)
            ->session.document().build_scene();
        auto changed_reference_part = workspace.open_part(reference_part_id)
            ->session.document();
        zima::test::profile_dimension(changed_reference_part,changed_reference_part.history.front(),0) += 41.0;
        zima::test::profile_dimension(changed_reference_part,changed_reference_part.history.front(),1) += 13.0;
        auto changed_reference_calculation = kernel.evaluate_history(
            changed_reference_part.kernel_operations());
        workspace.open_part(reference_part_id)->session.commit(
            std::move(changed_reference_part),
            std::move(changed_reference_calculation));
        const auto refreshed_external_geometry =
            workspace.authoritative_external_reference_geometry(
                topassembly_id,
                zima::assembly::InstancePath::decode(expected_nested_path),
                reference_part_id);
        const auto point_tuples = [](const auto& points) {
            std::set<std::tuple<double, double, double>> result;
            for (const auto& point : points) {
                result.emplace(point.x, point.y, point.z);
            }
            return result;
        };
        require(point_tuples(refreshed_external_geometry.vertices) !=
                    point_tuples(external_geometry.vertices) &&
                    point_tuples(workspace.open_assembly(topassembly_id)
                        ->session.document().build_scene().vertices) ==
                    point_tuples(persisted_reference_scene.vertices),
                "Explicit external refresh did not use open unsaved source or mutated parent cache");
        const auto before_context_tests=workspace.open_part(part_id)->session.document();
        const auto add_context_reference=[&](const std::string& top,const zima::assembly::InstancePath& dependent,const zima::assembly::InstancePath& source) {
            const auto address=workspace.activate_occurrence(top,dependent);require(address.has_value(),"Context test activation failed");
            const auto origin=workspace.resolve_occurrence(top,source);require(origin.has_value(),"Context test source missing");
            auto next=workspace.open_part(address->source_document_id)->session.document();auto sketch=zima::sketcher::Sketch::create_default();
            const auto geometry=workspace.authoritative_external_reference_geometry(top,dependent,origin->source_document_id);
            const auto point=std::ranges::find_if(geometry.points,[&](const auto& p){return p.reference.instance_path==source.encoded();});
            require(point!=geometry.points.end(),"Context test source point missing");
            sketch.add_external_reference(zima::workspace::prepare_sketch_external_reference(workspace,address->source_document_id,sketch,
                zima::sketcher::ExternalReferenceKind::Point,point->reference.owner_id,point->reference.semantic_key,source.encoded()));
            next.sketches.push_back(std::move(sketch));
            zima::workspace::commit_part_document(workspace,address->source_document_id,std::move(next),workspace.open_part(address->source_document_id)->session.calculated_boundaries());
        };
        add_context_reference(
            topassembly_id,
            zima::assembly::InstancePath::decode(expected_nested_path),
            zima::assembly::InstancePath::decode(reference_part_path));
        require(std::any_of(workspace.open_assembly(topassembly_id)
                    ->session.document().dependencies.begin(),
                    workspace.open_assembly(topassembly_id)
                    ->session.document().dependencies.end(), [&](const auto& dependency) {
                        return dependency.dependent_occurrence_id ==
                                subassembly_occurrence &&
                            dependency.prerequisite_occurrence_id ==
                                reference_occurrence &&
                            dependency.kind == zima::assembly::
                                ComponentDependencyKind::ExternalSketchReference;
                    }),
                "External Sketch dependency was not stored at the common Assembly owner");
        const auto dependency_revision =
            workspace.open_assembly(topassembly_id)->session.revision();
        add_context_reference(
            topassembly_id,
            zima::assembly::InstancePath::decode(expected_nested_path),
            zima::assembly::InstancePath::decode(reference_part_path));
        require(workspace.open_assembly(topassembly_id)->session.revision() ==
                    dependency_revision,
                "Repeated external dependency created an intermediate transaction");
        bool reverse_external_cycle_rejected = false;
        try {
            add_context_reference(
                topassembly_id,
                zima::assembly::InstancePath::decode(reference_part_path),
                zima::assembly::InstancePath::decode(expected_nested_path));
        } catch (const std::exception&) {
            reverse_external_cycle_rejected = true;
        }
        require(reverse_external_cycle_rejected,
                "External Sketch dependency accepted an indirect occurrence cycle");
        require(workspace.open_assembly(topassembly_id)->session.revision() ==
                    dependency_revision,
                "Rejected external dependency partially changed the Assembly");
        bool repeated_source_cycle_rejected = false;
        try {
            add_context_reference(
                topassembly_id,
                zima::assembly::InstancePath::decode(direct_part_path),
                zima::assembly::InstancePath::decode(expected_nested_path));
        } catch (const std::exception&) {
            repeated_source_cycle_rejected = true;
        }
        require(repeated_source_cycle_rejected,
                "Repeated Part source accepted a contextual self-dependency");
        require(workspace.activate_occurrence(topassembly_id,zima::assembly::InstancePath::decode(expected_nested_path)).has_value(),"Cannot restore lifecycle context");
        zima::workspace::commit_part_document(workspace,part_id,before_context_tests,workspace.open_part(part_id)->session.calculated_boundaries());
        auto dependent_with_reference = workspace.open_part(part_id)->session.document();
        auto dependent_sketch = zima::sketcher::Sketch::create_default();
        auto lifecycle_reference = zima::sketcher::Sketch::create_external_reference(
            zima::sketcher::ExternalReferenceKind::Point);
        require(!external_geometry.points.empty(),
                "Context source has no persisted point for dependency lifecycle");
        lifecycle_reference.source_document_id = reference_part_id;
        lifecycle_reference.source_owner_id =
            external_geometry.points.front().reference.owner_id;
        lifecycle_reference.source_semantic_key =
            external_geometry.points.front().reference.semantic_key;
        lifecycle_reference.source_instance_path = reference_part_path;
        lifecycle_reference.context_assembly_document_id = topassembly_id;
        lifecycle_reference.context_instance_path = expected_nested_path;
        lifecycle_reference.cached_points.push_back(dependent_sketch.local_point(
            external_geometry.points.front().position));
        dependent_sketch.add_external_reference(lifecycle_reference);
        const auto lifecycle_coincident_point = dependent_sketch.add_point(
            lifecycle_reference.cached_points.front()[0] + 10.0,
            lifecycle_reference.cached_points.front()[1] + 10.0);
        static_cast<void>(dependent_sketch.add_point_reference_constraint(
            lifecycle_coincident_point, lifecycle_reference.id));
        const auto lifecycle_dimension_point = dependent_sketch.add_point(
            lifecycle_reference.cached_points.front()[0] + 8.0,
            lifecycle_reference.cached_points.front()[1]);
        auto lifecycle_dimension = dependent_sketch.create_point_dimension(
            lifecycle_dimension_point, lifecycle_reference.id);
        lifecycle_dimension.value = 5.0;
        dependent_sketch.apply_dimension(lifecycle_dimension);
        const std::string lifecycle_sketch_id = dependent_sketch.id;
        dependent_with_reference.sketches.push_back(std::move(dependent_sketch));
        zima::workspace::commit_part_document(workspace,part_id,std::move(dependent_with_reference),changed_calculation);
        const auto has_external_dependency = [&] {
            return std::any_of(workspace.open_assembly(topassembly_id)
                ->session.document().dependencies.begin(),
                workspace.open_assembly(topassembly_id)
                    ->session.document().dependencies.end(), [&](const auto& dependency) {
                    return dependency.kind == zima::assembly::
                            ComponentDependencyKind::ExternalSketchReference &&
                        dependency.dependent_occurrence_id == subassembly_occurrence &&
                        dependency.prerequisite_occurrence_id == reference_occurrence;
                });
        };
        require(has_external_dependency(),
                "Contextual Sketch reference did not retain its Assembly dependency");
        auto without_reference = workspace.open_part(part_id)->session.document();
        auto lifecycle_sketch = std::find_if(without_reference.sketches.begin(),
            without_reference.sketches.end(), [&](const auto& sketch) {
                return sketch.id == lifecycle_sketch_id;
            });
        lifecycle_sketch->remove_geometry(lifecycle_reference.id);
        zima::workspace::commit_part_document(workspace,part_id,std::move(without_reference),changed_calculation);
        require(!has_external_dependency(),
                "Removing the last external reference left an orphan dependency");
        require(zima::workspace::step_part_document_history(workspace,part_id,false),"External reference removal Undo failed");
        require(has_external_dependency(),
                "External reference Undo did not restore its dependency");
        const auto lifecycle_save_path = std::filesystem::temp_directory_path() /
            "zima-cad-cpp-external-reference-lifecycle.prtz";
        workspace.open_part(part_id)->session.document().save(
            lifecycle_save_path,
            workspace.open_part(part_id)->session.calculated_boundaries());
        const auto loaded_lifecycle_part = zima::document::PartDocument::load(
            lifecycle_save_path);
        std::filesystem::remove(lifecycle_save_path);
        const auto loaded_lifecycle_sketch = std::find_if(
            loaded_lifecycle_part.sketches.begin(),
            loaded_lifecycle_part.sketches.end(), [&](const auto& sketch) {
                return sketch.id == lifecycle_sketch_id;
            });
        require(loaded_lifecycle_sketch != loaded_lifecycle_part.sketches.end(),
                "Contextual external-reference Sketch did not survive Part save/load");
        const auto loaded_lifecycle_reference = std::find_if(
            loaded_lifecycle_sketch->external_references.begin(),
            loaded_lifecycle_sketch->external_references.end(),
            [&](const auto& reference) {
                return reference.id == lifecycle_reference.id;
            });
        require(loaded_lifecycle_reference !=
                    loaded_lifecycle_sketch->external_references.end() &&
                    loaded_lifecycle_reference->source_document_id ==
                        lifecycle_reference.source_document_id &&
                    loaded_lifecycle_reference->source_owner_id ==
                        lifecycle_reference.source_owner_id &&
                    loaded_lifecycle_reference->source_semantic_key ==
                        lifecycle_reference.source_semantic_key &&
                    loaded_lifecycle_reference->source_instance_path ==
                        lifecycle_reference.source_instance_path &&
                    loaded_lifecycle_reference->context_assembly_document_id ==
                        lifecycle_reference.context_assembly_document_id &&
                    loaded_lifecycle_reference->context_instance_path ==
                        lifecycle_reference.context_instance_path &&
                    loaded_lifecycle_sketch->constraints.size() == 1 &&
                    loaded_lifecycle_sketch->dimensions.size() == 1 &&
                    loaded_lifecycle_sketch->constraints.front()
                            .second_point_id == lifecycle_reference.id &&
                    loaded_lifecycle_sketch->dimensions.front()
                            .second_point_id == lifecycle_reference.id,
                "Exact contextual occurrence identity did not survive Part save/load");
        require(zima::workspace::step_part_document_history(workspace,part_id,true),"External reference removal Redo failed");
        require(!has_external_dependency(),
                "External reference Redo did not remove its dependency again");
        require(!rollback_scene.original_references.triangle_references.empty() &&
                    std::all_of(rollback_scene.original_references.triangle_references.begin(),
                        rollback_scene.original_references.triangle_references.end(),
                        [&](const auto& reference) {
                            return reference.semantic_key.starts_with("origin:") ||
                                reference.instance_path == direct_part_path ||
                                reference.instance_path == reference_part_path;
                        }),
                "Nested rollback changed passive sibling context or kept target body");
        const auto maximum_y = [](const zima::kernel::ViewerMesh& scene) {
            return std::max_element(scene.vertices.begin(), scene.vertices.end(),
                [](const auto& left, const auto& right) {
                    return left.y < right.y;
                })->y;
        };
        const double old_nested_maximum_y = maximum_y(nested_scene);
        auto changed_again = workspace.open_part(part_id)->session.document();
        zima::test::profile_dimension(changed_again,changed_again.history.front(),1) += 17.0;
        zima::test::profile_dimension(changed_again,changed_again.history.front(),0) += 19.0;
        zima::test::profile_dimension(changed_again,changed_again.history.front(),2) += 23.0;
        auto changed_again_calculation =
            kernel.evaluate_history(changed_again.kernel_operations());
        workspace.open_part(part_id)->session.commit(
            std::move(changed_again), changed_again_calculation);
        require(maximum_y(workspace.open_assembly(topassembly_id)
                    ->session.document().build_scene()) == old_nested_maximum_y,
                "Nested Part edit implicitly regenerated a top-level Assembly");
        auto live_boundary =
            workspace.open_part(part_id)->session.calculated_boundaries().back();
        for (auto& vertex : live_boundary.mesh.vertices) vertex.z += 7.0;
        for (auto& vertex : live_boundary.mesh.original_references.vertices) {
            vertex.z += 7.0;
        }
        const auto local_override_vertices=live_boundary.mesh.vertices;
        const auto local_override_triangles=live_boundary.mesh.triangles;
        zima::workspace::Workspace::SceneOverrideOffset live_offset;
        const auto live_nested_scene = workspace.build_scene_with_part_override(
            topassembly_id,
            zima::assembly::InstancePath::decode(expected_nested_path),
            std::move(live_boundary),&live_offset);
        for(std::size_t i=0;i<local_override_vertices.size();++i) {
            const auto expected=workspace.occurrence_point_to_scene(topassembly_id,
                zima::assembly::InstancePath::decode(expected_nested_path),local_override_vertices[i]);
            const auto actual=live_nested_scene.vertices.at(live_offset.first_vertex+i);
            require(std::hypot(expected.x-actual.x,expected.y-actual.y,expected.z-actual.z)<1e-10,
                "Nested override vertex range lost its exact occurrence transform");
        }
        for(std::size_t i=0;i<local_override_triangles.size();++i)
            require(live_nested_scene.triangles.at(live_offset.first_triangle*3+i)==
                    live_offset.first_vertex+local_override_triangles[i],
                "Nested override triangle range lost its local result indices");
        const auto vertices_for_path = [](const zima::kernel::ViewerMesh& scene,
                                           const std::string& instance_path) {
            std::set<std::tuple<double, double, double>> result;
            const auto& references = scene.original_references;
            for (std::size_t triangle = 0;
                 triangle < references.triangle_references.size(); ++triangle) {
                if (references.triangle_references[triangle].instance_path !=
                    instance_path) {
                    continue;
                }
                for (std::size_t corner = 0; corner < 3; ++corner) {
                    const auto& vertex =
                        references.vertices[
                            references.triangles[triangle * 3 + corner]];
                    result.emplace(vertex.x, vertex.y, vertex.z);
                }
            }
            return result;
        };
        require(vertices_for_path(live_nested_scene, expected_nested_path) !=
                    vertices_for_path(nested_scene, expected_nested_path),
                "Active nested Part occurrence did not display its live calculated state");
        require(std::any_of(live_nested_scene.original_references
                    .triangle_references.begin(),
                    live_nested_scene.original_references.triangle_references.end(),
                    [&](const auto& reference) {
                        return reference.instance_path == expected_nested_path;
                    }) &&
                std::any_of(live_nested_scene.original_references
                    .triangle_references.begin(),
                    live_nested_scene.original_references.triangle_references.end(),
                    [&](const auto& reference) {
                        return reference.instance_path == direct_part_path;
                    }),
                "Live nested Part display lost target or passive sibling identity");
        require(maximum_y(workspace.open_assembly(topassembly_id)
                    ->session.document().build_scene()) == old_nested_maximum_y,
                "Live nested Part display mutated the parent Assembly snapshot");
        auto renamed_subassembly = workspace.open_assembly(subassembly_id)
            ->session.document();
        renamed_subassembly.components.front().name = "Přejmenovaný vnitřní díl";
        workspace.open_assembly(subassembly_id)->session.commit(
            std::move(renamed_subassembly));
        require(workspace.open_assembly(topassembly_id)->session.document()
                    .find_occurrence(subassembly_occurrence)
                    ->nested_snapshot.front().name == "open-part.prtz",
                "Source Assembly edit leaked into parent structural snapshot");
        auto live_subassembly_preview = workspace.open_assembly(subassembly_id)
            ->session.document();
        live_subassembly_preview.components.front().placement.y += 37.0;
        live_subassembly_preview.calculate_placement_references();
        const auto parent_before_live_override = workspace.open_assembly(topassembly_id)
            ->session.document().build_scene();
        const auto live_assembly_override = workspace.build_scene_with_assembly_override(
            topassembly_id,
            zima::assembly::InstancePath{}.child(subassembly_occurrence),
            live_subassembly_preview);
        require(point_tuples(live_assembly_override.vertices) !=
                    point_tuples(parent_before_live_override.vertices) &&
                    point_tuples(workspace.open_assembly(topassembly_id)
                        ->session.document().build_scene().vertices) ==
                    point_tuples(parent_before_live_override.vertices) &&
                    std::any_of(live_assembly_override.original_references
                        .triangle_references.begin(),
                        live_assembly_override.original_references
                            .triangle_references.end(), [&](const auto& reference) {
                            return reference.instance_path == direct_part_path;
                        }),
                "Nested Assembly live override replaced passive top-level context or mutated its snapshot");
        workspace.regenerate_assembly_from_open_dependencies(topassembly_id);
        const auto regenerated_nested_scene = workspace.open_assembly(topassembly_id)
            ->session.document().build_scene();
        require(maximum_y(regenerated_nested_scene) > old_nested_maximum_y &&
                    std::any_of(regenerated_nested_scene.original_references
                        .triangle_references.begin(), regenerated_nested_scene
                        .original_references.triangle_references.end(),
                        [&](const auto& reference) {
                            return reference.instance_path == expected_nested_path;
                        }),
                "Top-level Regenerate did not pull nested geometry or preserve identity");
        require(workspace.open_assembly(topassembly_id)->session.document()
                    .find_occurrence(subassembly_occurrence)
                    ->nested_snapshot.front().name == "open-part.prtz",
                "Top-level Regenerate did not refresh nested structural snapshot");
        const auto nested_save_path = std::filesystem::temp_directory_path() /
            "zima-cad-cpp-nested-snapshot-contract.asmz";
        workspace.open_assembly(topassembly_id)->session.document().save(
            nested_save_path);
        const auto loaded_nested = zima::assembly::AssemblyDocument::load(
            nested_save_path,zima::workspace::native_source_resolver(workspace));
        std::filesystem::remove(nested_save_path);
        require(loaded_nested.find_occurrence(subassembly_occurrence)
                    ->nested_snapshot.front().name ==
                        "open-part.prtz" &&
                    std::abs(loaded_nested.find_occurrence(subassembly_occurrence)
                        ->nested_snapshot.front().placement.x - 100.0) < 1.0e-9,
                "Nested structural snapshot or placement did not survive save/load");
        auto missing_source_assembly = workspace.open_assembly(topassembly_id)
            ->session.document();
        std::erase_if(missing_source_assembly.dependencies,
            [&](const auto& dependency) {
                return dependency.dependent_occurrence_id == reference_occurrence ||
                    dependency.prerequisite_occurrence_id == reference_occurrence;
            });
        std::erase_if(missing_source_assembly.components,
            [&](const auto& occurrence) {
                return occurrence.occurrence_id == reference_occurrence;
            });
        workspace.open_assembly(topassembly_id)->session.commit(
            std::move(missing_source_assembly));
        const auto missing_external_geometry =
            workspace.authoritative_external_reference_geometry(
                topassembly_id,
                zima::assembly::InstancePath::decode(expected_nested_path),
                reference_part_id);
        require(missing_external_geometry.edges.empty() &&
                    missing_external_geometry.triangle_references.empty(),
                "Removed external source occurrence remained authoritative");
        auto missing_reference_sketch = zima::sketcher::Sketch::create_default();
        const auto cacheable_edge = std::find_if(
            external_geometry.edges.begin(), external_geometry.edges.end(),
            [&](const auto& edge) {
                if (edge.points.size() < 2) return false;
                const auto first = missing_reference_sketch.local_point(
                    edge.points.front());
                const auto last = missing_reference_sketch.local_point(
                    edge.points.back());
                return std::hypot(first[0] - last[0], first[1] - last[1]) > 1.0e-9;
            });
        require(cacheable_edge != external_geometry.edges.end(),
                "External geometry has no edge projectable into the test Sketch");
        auto missing_reference = zima::sketcher::Sketch::create_external_reference(
            zima::sketcher::ExternalReferenceKind::Edge);
        missing_reference.source_document_id = reference_part_id;
        missing_reference.source_owner_id =
            cacheable_edge->reference.owner_id;
        missing_reference.source_semantic_key =
            cacheable_edge->reference.semantic_key;
        missing_reference.source_instance_path = reference_part_path;
        missing_reference.context_assembly_document_id = topassembly_id;
        missing_reference.context_instance_path = expected_nested_path;
        for (const auto& point : cacheable_edge->points) {
            const auto local = missing_reference_sketch.local_point(point);
            if (missing_reference.cached_points.empty() ||
                std::hypot(local[0] - missing_reference.cached_points.back()[0],
                           local[1] - missing_reference.cached_points.back()[1]) >
                    1.0e-9) {
                missing_reference.cached_points.push_back(local);
            }
        }
        missing_reference_sketch.add_external_reference(missing_reference);
        const auto cached_missing_points = missing_reference.cached_points;
        auto contextual_document = zima::document::PartDocument::create_default();
        contextual_document.sketches.push_back(std::move(missing_reference_sketch));
        require(workspace.refresh_context_external_references(contextual_document) &&
                    contextual_document.sketches.front()
                        .external_references.front().broken &&
                    contextual_document.sketches.front()
                        .external_references.front().cached_points ==
                        cached_missing_points,
                "Missing contextual source did not preserve cache and mark reference broken");
        bool assembly_cycle_rejected = false;
        try {
            static_cast<void>(workspace.insert_open_assembly(
                subassembly_id, topassembly_id, "Zakázaný cyklus"));
        } catch (const std::invalid_argument&) {
            assembly_cycle_rejected = true;
        }
        require(assembly_cycle_rejected,
                "Workspace accepted an indirect nested Assembly cycle");

        // Exercise the complete headless document lifecycle using the same
        // Workspace APIs as the application open/save/close paths.
        const auto lifecycle_part_path = std::filesystem::current_path() /
            "zima-cpp-workspace-lifecycle.prtz";
        const auto lifecycle_subassembly_path = std::filesystem::current_path() /
            "zima-cpp-workspace-lifecycle-sub.asmz";
        const auto lifecycle_topassembly_path = std::filesystem::current_path() /
            "zima-cpp-workspace-lifecycle-top.asmz";
        const auto lifecycle_drawing_path = std::filesystem::current_path() /
            "zima-cpp-workspace-lifecycle.drwz";
        std::filesystem::remove(lifecycle_part_path);
        std::filesystem::remove(lifecycle_subassembly_path);
        std::filesystem::remove(lifecycle_topassembly_path);
        std::filesystem::remove(lifecycle_drawing_path);

        zima::workspace::Workspace lifecycle_workspace;
        auto lifecycle_part = zima::document::PartDocument::create_default();
        lifecycle_part.history.push_back(
            zima::test::rectangular_feature(lifecycle_part));
        zima::test::profile_dimension(lifecycle_part,lifecycle_part.history.front(),0) = 2.0;
        const auto lifecycle_part_id = lifecycle_part.document_id;
        auto lifecycle_calculation =
            kernel.evaluate_history(lifecycle_part.kernel_operations());
        lifecycle_workspace.add_part(
            std::move(lifecycle_part), lifecycle_calculation, lifecycle_part_path);

        auto lifecycle_subassembly =
            zima::assembly::AssemblyDocument::create_default();
        const auto lifecycle_subassembly_id = lifecycle_subassembly.document_id;
        lifecycle_workspace.add_assembly(
            std::move(lifecycle_subassembly), lifecycle_subassembly_path);
        static_cast<void>(lifecycle_workspace.insert_open_part(
            lifecycle_subassembly_id, lifecycle_part_id, "Lifecycle Part"));

        auto lifecycle_topassembly =
            zima::assembly::AssemblyDocument::create_default();
        const auto lifecycle_topassembly_id = lifecycle_topassembly.document_id;
        lifecycle_workspace.add_assembly(
            std::move(lifecycle_topassembly), lifecycle_topassembly_path);
        const auto lifecycle_subassembly_occurrence =
            lifecycle_workspace.insert_open_assembly(
                lifecycle_topassembly_id, lifecycle_subassembly_id,
                "Lifecycle Subassembly");
        const auto lifecycle_mesh_extent = [](const auto& occurrence) {
            return std::max_element(
                occurrence.calculated_source->mesh.vertices.begin(),
                occurrence.calculated_source->mesh.vertices.end(),
                [](const auto& left, const auto& right) {
                    return left.x < right.x;
                })->x;
        };
        const auto lifecycle_initial_extent = lifecycle_mesh_extent(
            *lifecycle_workspace.open_assembly(lifecycle_topassembly_id)
                ->session.document().find_occurrence(
                    lifecycle_subassembly_occurrence));

        auto lifecycle_drawing = zima::drawing::DrawingDocument::create_default();
        const auto lifecycle_drawing_id = lifecycle_drawing.document_id;
        lifecycle_workspace.add_drawing(
            std::move(lifecycle_drawing), lifecycle_drawing_path);

        auto lifecycle_edited_part =
            lifecycle_workspace.open_part(lifecycle_part_id)->session.document();
        zima::test::profile_dimension(lifecycle_edited_part,lifecycle_edited_part.history.front(),0) = 7.0;
        auto lifecycle_edited_calculation =
            kernel.evaluate_history(lifecycle_edited_part.kernel_operations());
        lifecycle_workspace.open_part(lifecycle_part_id)->session.commit(
            std::move(lifecycle_edited_part),
            lifecycle_edited_calculation);
        lifecycle_workspace.activate(lifecycle_part_id);
        lifecycle_workspace.display_top_level(lifecycle_topassembly_id);
        lifecycle_workspace.activate(lifecycle_topassembly_id);
        require(lifecycle_workspace.open_assembly(lifecycle_topassembly_id)
                    ->session.document().find_occurrence(
                        lifecycle_subassembly_occurrence)->calculated_source->mesh
                        .vertices.size() > 0 &&
                    lifecycle_mesh_extent(*lifecycle_workspace.open_assembly(
                        lifecycle_topassembly_id)->session.document()
                        .find_occurrence(lifecycle_subassembly_occurrence)) ==
                        lifecycle_initial_extent,
                "Tab switching implicitly regenerated a nested Assembly");

        lifecycle_workspace.regenerate_assembly_from_open_dependencies(
            lifecycle_topassembly_id);
        const auto* regenerated_subassembly =
            lifecycle_workspace.open_assembly(lifecycle_topassembly_id)
                ->session.document().find_occurrence(
                    lifecycle_subassembly_occurrence);
        require(regenerated_subassembly != nullptr &&
                    lifecycle_mesh_extent(*regenerated_subassembly) >
                        lifecycle_initial_extent,
                "Explicit Regenerate did not use the current in-memory Part");

        lifecycle_workspace.open_part(lifecycle_part_id)->session.document().save(
            lifecycle_part_path,
            lifecycle_workspace.open_part(lifecycle_part_id)
                ->session.calculated_boundaries());
        lifecycle_workspace.open_assembly(lifecycle_subassembly_id)
            ->session.document().save(lifecycle_subassembly_path);
        lifecycle_workspace.open_assembly(lifecycle_topassembly_id)
            ->session.document().save(lifecycle_topassembly_path);
        lifecycle_workspace.open_drawing(lifecycle_drawing_id)->document().save(lifecycle_drawing_path);
        lifecycle_workspace.open_part(lifecycle_part_id)->session.mark_saved();
        lifecycle_workspace.open_assembly(lifecycle_subassembly_id)
            ->session.mark_saved();
        lifecycle_workspace.open_assembly(lifecycle_topassembly_id)
            ->session.mark_saved();
        require(!lifecycle_workspace.open_part(lifecycle_part_id)->session.is_dirty() &&
                    !lifecycle_workspace.open_assembly(lifecycle_topassembly_id)
                        ->session.is_dirty(),
                "Saved lifecycle documents remained dirty");
        require(lifecycle_workspace.remove(lifecycle_topassembly_id) &&
                    lifecycle_workspace.remove(lifecycle_subassembly_id) &&
                    lifecycle_workspace.remove(lifecycle_part_id) &&
                    lifecycle_workspace.remove(lifecycle_drawing_id) &&
                    lifecycle_workspace.size() == 0,
                "Lifecycle close did not remove all open documents");

        std::vector<zima::kernel::BodyResult> reopened_boundaries;
        auto reopened_part = zima::document::PartDocument::load(
            lifecycle_part_path, &reopened_boundaries);
        auto reopened_subassembly =
            zima::assembly::AssemblyDocument::load(lifecycle_subassembly_path);
        auto reopened_topassembly =
            zima::assembly::AssemblyDocument::load(lifecycle_topassembly_path);
        auto reopened_drawing =
            zima::drawing::DrawingDocument::load(lifecycle_drawing_path);
        require(reopened_part.document_id == lifecycle_part_id &&
                    !reopened_boundaries.empty() &&
                    reopened_subassembly.document_id == lifecycle_subassembly_id &&
                    reopened_topassembly.document_id == lifecycle_topassembly_id &&
                    reopened_drawing.document_id == lifecycle_drawing_id &&
                    lifecycle_mesh_extent(*reopened_topassembly.find_occurrence(
                        lifecycle_subassembly_occurrence)) >
                        lifecycle_initial_extent,
                "Part, nested Assembly, or Drawing did not survive close/reopen");
        lifecycle_workspace.add_part(
            std::move(reopened_part), std::move(reopened_boundaries),
            lifecycle_part_path);
        lifecycle_workspace.add_assembly(
            std::move(reopened_subassembly), lifecycle_subassembly_path);
        lifecycle_workspace.add_assembly(
            std::move(reopened_topassembly), lifecycle_topassembly_path);
        lifecycle_workspace.add_drawing(
            std::move(reopened_drawing), lifecycle_drawing_path);
        require(lifecycle_workspace.document_id_for_path(lifecycle_topassembly_path) ==
                    lifecycle_topassembly_id &&
                    lifecycle_workspace.open_drawing(lifecycle_drawing_id) != nullptr,
                "Reopened documents were not restored to the Workspace");
        // A saved Part must refresh through a closed subassembly, too. The
        // in-memory Part remains authoritative even when its owner is closed.
        const auto closed_before = lifecycle_mesh_extent(*lifecycle_workspace.open_assembly(lifecycle_topassembly_id)->session.document().find_occurrence(lifecycle_subassembly_occurrence));
        auto disk_part = lifecycle_workspace.open_part(lifecycle_part_id)->session.document();
        auto disk_boundaries = lifecycle_workspace.open_part(lifecycle_part_id)->session.calculated_boundaries();
        zima::test::profile_dimension(disk_part,disk_part.history.front(),0) = 21.0;
        disk_boundaries = kernel.evaluate_history(disk_part.kernel_operations());
        disk_part.save(lifecycle_part_path, disk_boundaries);
        lifecycle_workspace.open_part(lifecycle_part_id)->session.mark_saved();
        require(lifecycle_workspace.remove(lifecycle_subassembly_id) && lifecycle_workspace.remove(lifecycle_part_id), "Could not close regeneration sources");
        lifecycle_workspace.regenerate_assembly_from_open_dependencies(lifecycle_topassembly_id);
        require(lifecycle_mesh_extent(*lifecycle_workspace.open_assembly(lifecycle_topassembly_id)->session.document().find_occurrence(lifecycle_subassembly_occurrence)) > closed_before,
                "Regenerate ignored saved Part through closed subassembly");
        require(!lifecycle_workspace.open_part(lifecycle_part_id) && !lifecycle_workspace.open_assembly(lifecycle_subassembly_id),
                "Regenerate unexpectedly opened source tabs");
        auto unsaved_part = disk_part;
        zima::test::profile_dimension(unsaved_part,unsaved_part.history.front(),0) = 35.0;
        lifecycle_workspace.add_part(unsaved_part, kernel.evaluate_history(unsaved_part.kernel_operations()), lifecycle_part_path);
        const auto saved_extent = lifecycle_mesh_extent(*lifecycle_workspace.open_assembly(lifecycle_topassembly_id)->session.document().find_occurrence(lifecycle_subassembly_occurrence));
        lifecycle_workspace.regenerate_assembly_from_open_dependencies(lifecycle_topassembly_id);
        require(lifecycle_mesh_extent(*lifecycle_workspace.open_assembly(lifecycle_topassembly_id)->session.document().find_occurrence(lifecycle_subassembly_occurrence)) > saved_extent,
                "Closed subassembly ignored an authoritative unsaved open Part");
        auto wrong_source = disk_part;
        wrong_source.document_id = zima::document::PartDocument::create_default().document_id;
        wrong_source.save(lifecycle_part_path, disk_boundaries);
        lifecycle_workspace.open_part(lifecycle_part_id)->session.mark_saved();
        require(lifecycle_workspace.remove(lifecycle_part_id), "Cannot close identity test Part");
        const auto before_bad_refresh = lifecycle_workspace.open_assembly(lifecycle_topassembly_id)->session.revision();
        bool wrong_identity = false;
        try { lifecycle_workspace.regenerate_assembly_from_open_dependencies(lifecycle_topassembly_id); }
        catch (const std::runtime_error&) { wrong_identity = true; }
        require(wrong_identity && lifecycle_workspace.open_assembly(lifecycle_topassembly_id)->session.revision() == before_bad_refresh,
                "Mismatched disk dependency was accepted or partially committed");

        std::filesystem::remove(lifecycle_part_path);
        std::filesystem::remove(lifecycle_subassembly_path);
        std::filesystem::remove(lifecycle_topassembly_path);
        std::filesystem::remove(lifecycle_drawing_path);

        workspace.display_top_level(topassembly_id);
        workspace.activate(part_id);
        require(workspace.remove(topassembly_id) &&
                    workspace.find(topassembly_id) == nullptr &&
                    workspace.active_document_id() == part_id &&
                    workspace.displayed_document_id() != topassembly_id,
                "Closing the displayed document lost independent edit activation");
        require(workspace.remove(part_id) &&
                    workspace.find(part_id) == nullptr &&
                    !workspace.active_document_id().empty() &&
                    workspace.find(workspace.active_document_id()) != nullptr,
                "Closing the active document did not choose a valid replacement");
        {
            namespace fs=std::filesystem;
            auto source=zima::document::PartDocument::create_default();
            source.history.push_back(zima::test::rectangular_feature(source));
            auto bodies=kernel.evaluate_history(source.kernel_operations());
            const auto directory=fs::temp_directory_path()/("zima-source-sync-"+source.document_id);
            fs::create_directories(directory);
            const auto part_file=directory/"source.prtz", nested_file=directory/"nested.asmz";
            source.save(part_file,bodies);
            auto nested=zima::assembly::AssemblyDocument::create_default();
            auto part_occurrence=zima::assembly::AssemblyDocument::create_part_occurrence(
                "Source",source.document_id,part_file,bodies.back());
            const auto leaf=part_occurrence.occurrence_id;
            nested.components.push_back(part_occurrence);nested.save(nested_file);
            auto top=zima::assembly::AssemblyDocument::create_default();
            top.components.push_back(zima::assembly::AssemblyDocument::create_assembly_occurrence(
                "First",nested.document_id,nested_file,nested));
            top.components.push_back(zima::assembly::AssemblyDocument::create_assembly_occurrence(
                "Second",nested.document_id,nested_file,nested));
            top.components[1].placement.x=1000;
            const auto top_file=directory/"top.asmz";
            top.save(top_file);
            const auto cold=zima::assembly::AssemblyDocument::load(top_file);
            require(cold.components[0].calculated_source.shares_with(cold.components[1].calculated_source),
                "Reopened repeated source geometry is not shared");
            nested.components.front().source_path=part_file.filename();nested.save(nested_file);
            auto relative_top=top;
            for(auto& component:relative_top.components)component.source_path=nested_file.filename();
            relative_top.save(directory/"relative.asmz");
            const auto relative_loaded=zima::assembly::AssemblyDocument::load(directory/"relative.asmz");
            require(std::abs(relative_loaded.components.front().calculated_source->body_outputs.at(leaf)->volume-bodies.back().volume)<1e-6,
                "Nested relative native sources were not resolved against their owning files");
            zima::workspace::Workspace live;live.add_assembly(top,directory/"top.asmz");
            live.refresh_source_geometry();
            const auto verify_current=[&](double expected) {
                const auto& assembly=live.open_assembly(top.document_id)->session.document();
                require(assembly.components[0].calculated_source.shares_with(assembly.components[1].calculated_source),
                    "Repeated closed subassembly lost shared geometry on source refresh");
                require(std::abs(assembly.components[0].calculated_source->body_outputs.at(leaf)->volume-expected)<1e-6 &&
                    assembly.components[1].placement.x==1000 &&
                    live.open_assembly(top.document_id)->session.revision()==0,
                    "Nested source display stayed stale or implicitly changed Assembly placement/history");
            };
            verify_current(bodies.back().volume);
            live.add_part(source,bodies,part_file);
            zima::test::profile_dimension(source,source.history.front(),0)*=2;
            bodies=kernel.evaluate_history(source.kernel_operations());
            live.open_part(source.document_id)->session.commit(source,bodies);
            live.refresh_source_geometry();verify_current(bodies.back().volume);
            zima::test::profile_dimension(source,source.history.front(),0)*=1.5;
            bodies=kernel.evaluate_history(source.kernel_operations());source.save(part_file,bodies);
            const auto current_disk=zima::assembly::AssemblyDocument::load(top_file);
            require(std::abs(current_disk.components[0].calculated_source->body_outputs.at(leaf)->volume-bodies.back().volume)<1e-6,
                "Reopened Assembly used an embedded old source instead of the current native Part");
            static_cast<void>(live.remove(source.document_id));
            live.refresh_source_geometry();verify_current(bodies.back().volume);
            const auto shared=live.open_assembly(top.document_id)->session.document().components[0].calculated_source;
            live.refresh_source_geometry();
            require(shared.shares_with(live.open_assembly(top.document_id)->session.document().components[0].calculated_source),
                "Unchanged nested refresh rebuilt the source scene");
            // Completed-source reuse lasts one refresh only. Missing/reappearing
            // files, unsaved metadata and Undo/Redo must be observed next time.
            fs::rename(nested_file,directory/"missing.asmz");
            live.refresh_source_geometry();
            for(const auto& component:live.open_assembly(top.document_id)->session.document().components)
                require(component.source_missing,"Repeated missing subassembly was not marked missing");
            fs::rename(directory/"missing.asmz",nested_file);
            live.refresh_source_geometry();
            for(const auto& component:live.open_assembly(top.document_id)->session.document().components)
                require(!component.source_missing,"Reappearing subassembly remained missing");
            live.add_part(source,bodies,part_file);
            auto colored=source;colored.body_color="#3F7652";colored.name="Unsaved source name";
            live.open_part(source.document_id)->session.commit(colored,bodies);
            live.add_assembly(nested,nested_file);
            auto edited_nested=nested;edited_nested.name="Unsaved subassembly name";
            edited_nested.components.front().placement.z=37;
            edited_nested.components.front().visible=false;
            live.open_assembly(nested.document_id)->session.commit(edited_nested);
            live.refresh_source_geometry();
            for(const auto& component:live.open_assembly(top.document_id)->session.document().components) {
                require(component.source_name==edited_nested.name&&component.nested_snapshot.front().placement.z==37&&
                    !component.nested_snapshot.front().visible&&component.nested_snapshot.front().source_name==colored.name,
                    "Repeated subassembly lost unsaved name, visibility or placement");
            }
            require(live.open_assembly(nested.document_id)->session.document().components.front().body_color==colored.body_color,
                "Nested refresh ignored unsaved Part appearance");
            require(live.open_assembly(nested.document_id)->session.revision()==1&&
                live.open_assembly(nested.document_id)->session.is_dirty()&&
                !live.open_assembly(top.document_id)->session.is_dirty(),"Display refresh changed source or owner dirty state");
            require(live.open_assembly(nested.document_id)->session.undo(),"Nested edit Undo unavailable");
            live.refresh_source_geometry();
            require(live.open_assembly(top.document_id)->session.document().components.back().nested_snapshot.front().placement.z==0,
                "Repeated source cache survived Undo");
            require(live.open_assembly(nested.document_id)->session.redo(),"Nested edit Redo unavailable");
            live.refresh_source_geometry();
            require(live.open_assembly(top.document_id)->session.document().components.back().nested_snapshot.front().placement.z==37,
                "Repeated source cache survived Redo");
            // Open documents may be reached both recursively and as workspace
            // roots. Cover three levels in both insertion orders.
            for(bool part_last:{false,true})for(bool parent_first:{false,true}) {
                auto outer=zima::assembly::AssemblyDocument::create_default();
                outer.components.push_back(zima::assembly::AssemblyDocument::create_assembly_occurrence(
                    "Top",top.document_id,top_file,top));
                zima::workspace::Workspace ordered;
                if(!part_last)ordered.add_part(source,bodies,part_file);
                if(parent_first) {ordered.add_assembly(outer,directory/"outer.asmz");ordered.add_assembly(top,top_file);}
                ordered.add_assembly(nested,nested_file);
                if(!parent_first) {ordered.add_assembly(top,top_file);ordered.add_assembly(outer,directory/"outer.asmz");}
                if(part_last)ordered.add_part(source,bodies,part_file);
                ordered.refresh_source_geometry();
                const auto stable=ordered.open_assembly(outer.document_id)->session.document().components.front().calculated_source;
                ordered.refresh_source_geometry();
                require(stable.shares_with(ordered.open_assembly(outer.document_id)->session.document().components.front().calculated_source),
                    "Open-root traversal rebuilt unchanged three-level source");
                auto changed=source;changed.name="Open-root unsaved source";
                zima::test::profile_dimension(changed,changed.history.front(),0)*=2;
                const auto changed_bodies=kernel.evaluate_history(changed.kernel_operations());
                ordered.open_part(source.document_id)->session.commit(changed,changed_bodies);
                const auto verify=[&](double volume) {
                    ordered.refresh_source_geometry();
                    const auto& result=ordered.open_assembly(outer.document_id)->session.document().components.front();
                    require(std::abs(result.calculated_source->body_outputs.at(top.components.front().occurrence_id)->body_outputs.at(leaf)->volume-volume)<1e-6,
                        "Open-root traversal retained stale nested geometry");
                    for(const auto& id:{outer.document_id,top.document_id,nested.document_id}) {
                        const auto& session=ordered.open_assembly(id)->session;
                        require(session.revision()==0&&!session.is_dirty()&&!session.can_undo(),"Open-root refresh changed edit history");
                    }
                };
                verify(changed_bodies.back().volume);
                require(ordered.open_part(source.document_id)->session.undo(),"Open-root source Undo missing");verify(bodies.back().volume);
                require(ordered.open_part(source.document_id)->session.redo(),"Open-root source Redo missing");verify(changed_bodies.back().volume);
            }
            // A completed-source cache must never replace the active recursion
            // stack: even an already displayed source can acquire a cycle.
            auto cyclic=live.open_assembly(nested.document_id)->session.document();
            auto self=top.components.front();self.occurrence_id="cycle-test";
            cyclic.components.push_back(self);
            live.open_assembly(nested.document_id)->session.commit(cyclic);
            bool cycle_rejected=false;
            try { live.refresh_source_geometry(); }
            catch(const std::runtime_error& error) {cycle_rejected=std::string(error.what())=="Cyclic Assembly source dependency";}
            require(cycle_rejected,"Completed source reuse hid a dependency cycle");
            require(live.open_assembly(nested.document_id)->session.undo(),"Cycle fixture Undo unavailable");
            live.refresh_source_geometry();verify_current(bodies.back().volume);
            fs::remove_all(directory);
        }
        std::cout << "C++ Workspace contracts passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
