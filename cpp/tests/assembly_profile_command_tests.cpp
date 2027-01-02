#include "profile_command_fixture.hpp"
#include "assembly_profile_test_support.hpp"
#include "profile_solid_fixture.hpp"
#include <zima/command_host/host.hpp>
#include <zima/workspace/profile_operations.hpp>
#include <zima/workspace/assembly_cut_operations.hpp>
#include <zima/workspace/family_operations.hpp>
#include <zima/workspace/engineering_metadata_operations.hpp>
#include <zima/workspace/placement_edit.hpp>
#include <zima/workspace/model_calculation.hpp>
#include <zima/workspace/component_source_operations.hpp>
#include <zima/workspace/native_documents.hpp>
#include <zima/document/feature_serialization.hpp>
#include <zima/document/viewer_packet_json.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <algorithm>
#include <cmath>
#include <iostream>
#include <numbers>
using namespace zima;
using commands::Json;
namespace fs = std::filesystem;
namespace {
using namespace assembly_profile_test;
void verify_datum_with_complete_sources(const assembly::AssemblyDocument& source,const std::string& id) {
    const auto* cut=source.find_cut(id);require(cut,"Full-source datum comparison has no feature");
    document::PartDocument carrier;
    carrier.document_id=source.document_id;carrier.document_precision=source.document_precision;
    carrier.user_parameters=source.user_parameters;carrier.relations=source.relations;
    carrier.sketches=source.sketches;carrier.constructions=source.constructions;
    carrier.history={cut->definition};
    auto geometry=source.build_drawing_scene().original_references;
    workspace::append_reference_geometry(geometry,source.origin_viewer_mesh().original_references);
    workspace::append_reference_geometry(geometry,source.construction_viewer_mesh().original_references);
    carrier.resolve_constructions(std::move(geometry));
    require(carrier.history.front().placement==cut->definition.placement,
        "Datum placement differs from the complete component-reference solution");
    for(const auto& sketch:source.sketches)if(sketch.owner_container_id==id) {
        const auto expected=std::ranges::find(carrier.sketches,sketch.id,&sketcher::Sketch::id);
        require(expected!=carrier.sketches.end()&&expected->serialized()==sketch.serialized(),
            "Datum owned Sketch differs from the complete component-reference solution");
    }
}
void reference_only_calculation_boundary(const kernel::OcctKernel& kernel,const fs::path& directory) {
    // An existing source diagnostic is not an input-material failure for a datum.
    // Seed a diagnostic on unchanged cached material, as accepted STEP imports
    // do, and keep the ordinary target list to cover GUI-created definitions.
    for(const auto type:{document::FeatureType::Point,document::FeatureType::Axis,
            document::FeatureType::Plane,document::FeatureType::Sketch}) {
        Fixture f(kernel,directory,"datum-source-diagnostic-"+std::to_string(static_cast<int>(type)));
        auto* source=f.live.open_part(f.source);
        auto calculated=source->session.calculated_boundaries();
        const std::string warning="Retained source diagnostic";
        calculated.back().calculation_errors[f.box]=warning;
        source->session.commit(source->session.document(),calculated);
        const auto source_before=source->session.document().serialized();
        auto sketch=sketcher::Sketch::create_default();sketch.plane_auto=false;
        if(type==document::FeatureType::Sketch)static_cast<void>(sketch.add_rectangle(-2,-3,4,5));
        auto feature=document::PartDocument::create_feature_container(sketch.id);
        feature.feature.type=type;feature.combine_mode=document::CombineMode::Subtract;
        feature.placement.references={{ {},f.owner+":origin","origin:plane:xy",3,true,"front",true }};
        const auto calls=kernel::body_calculation_count.load();
        workspace::commit_assembly_profile(f.live,kernel,f.owner,feature,{f.first},workspace::ProfileEditMode::Create,sketch);
        const auto accepted=f.doc().serialized();
        require(f.doc().find_cut(feature.id)->definition.placement.reference_valid&&
            kernel::body_calculation_count.load()==calls,"Source diagnostic blocked a datum or calculated material");
        verify_datum_with_complete_sources(f.doc(),feature.id);
        require(f.doc().find_occurrence(f.first)->calculated_source.get().calculation_errors.at(f.box)==warning&&
            source->session.document().serialized()==source_before,"Datum changed its source diagnostic or definition");
        const auto file=directory/("datum-diagnostic-"+std::to_string(static_cast<int>(type))+".asmz");
        f.doc().save(file);const auto reopened=assembly::AssemblyDocument::load(file);
        require(reopened.find_cut(feature.id)->definition==f.doc().find_cut(feature.id)->definition,
            "Datum with source diagnostic changed on native reopen");
        require(f.state().session.undo()&&!f.doc().find_cut(feature.id)&&f.state().session.redo()&&
            f.doc().serialized()==accepted,"Datum with source diagnostic lost Undo/Redo");
        if(type==document::FeatureType::Sketch) {
            auto cut=f.doc();auto& definition=cut.find_cut(feature.id)->definition;
            definition.feature.type=document::FeatureType::Modeling;
            definition.feature.sides[0].operation=document::FeatureSideOperation::Extrusion;
            bool rejected=false;try{workspace::calculate_resolved_assembly_cuts(kernel,cut,false,&f.live);}
            catch(const std::exception& e){rejected=std::string(e.what())==warning;}
            require(rejected&&kernel::body_calculation_count.load()==calls,
                "A material cut consumed a source carrying a calculation error");
        }
    }
    for(const bool closed:{false,true})for(const auto type:{document::FeatureType::Point,
            document::FeatureType::Axis,document::FeatureType::Plane,document::FeatureType::Sketch}) {
        const auto name="datum-calculation-"+std::to_string(closed)+"-"+std::to_string(static_cast<int>(type));
        Fixture f(kernel,directory,name);
        f.run("construction.create",{{"kind","point"},{"name","Local datum context"}});
        const auto source_file=f.live.open_part(f.source)->path;
        auto source=f.live.open_part(f.source)->session.document();
        test::profile_dimension(source,source.history.front(),2)=14.;
        const auto calculated=kernel.evaluate_history(source.kernel_operations());
        if(closed) {
            source.save(source_file,calculated);
            require(f.live.remove(f.source),"Cannot close datum fixture source");
        } else f.live.open_part(f.source)->session.commit(source,calculated);
        auto owner=f.doc();
        auto* moving=owner.find_occurrence(f.second);
        moving->placement={37,-9,11,0,0,0};
        moving->placement_references.push_back({assembly::MateKind::PointCoincident,
            {assembly::MateReferenceKind::Point,assembly::InstancePath{}.child(f.second),f.source+":origin","origin:point"},
            {assembly::MateReferenceKind::Point,{},f.owner+":origin","origin:point"}});
        const auto placement=moving->placement;
        f.state().session.commit(owner);
        auto undo_expected=f.doc();
        const auto revision=f.state().session.revision();
        const auto source_before=closed?Json{}:f.live.open_part(f.source)->session.document().serialized();
        const auto document_count=f.live.size();
        auto sketch=sketcher::Sketch::create_default();sketch.plane_auto=false;
        if(type==document::FeatureType::Sketch)
            static_cast<void>(sketch.add_rectangle(-7,-3,11,5));
        auto feature=document::PartDocument::create_feature_container(sketch.id);
        feature.feature.type=type;feature.combine_mode=document::CombineMode::Subtract;
        feature.placement.x=7;feature.placement.y=-3;feature.placement.z=4;
        const auto calls=kernel::body_calculation_count.load();
        workspace::commit_assembly_profile(f.live,kernel,f.owner,feature,{},workspace::ProfileEditMode::Create,sketch);
        const auto* stored=f.doc().find_cut(feature.id);
        require(stored&&f.state().session.revision()==revision+1&&
            kernel::body_calculation_count.load()==calls&&f.live.size()==document_count,
            "Datum creation calculated material, opened a source or lost its transaction");
        near(stored->definition.placement.x,7);near(stored->definition.placement.y,-3);near(stored->definition.placement.z,4);
        verify_datum_with_complete_sources(f.doc(),feature.id);
        require(f.doc().find_occurrence(f.second)->placement==placement&&
            f.doc().find_occurrence(f.second)->placement_references==owner.find_occurrence(f.second)->placement_references,
            "Creating a datum implicitly solved component placement");
        for(const auto& occurrence:f.doc().components) {
            near(test::measured_volume(kernel,occurrence.calculated_source.get()),1400.);
            const auto& input=stored->input_component_bodies.at(occurrence.occurrence_id);
            require(input.shares_with(occurrence.calculated_source)&&
                document::serialize_body_result(input.get())==document::serialize_body_result(occurrence.calculated_source.get()),
                "Datum rollback input did not retain the current source geometry");
        }
        if(!closed)require(f.live.open_part(f.source)->session.document().serialized()==source_before,
            "Datum creation modified its unsaved source");
        auto current=*stored;
        workspace::commit_assembly_profile(f.live,kernel,f.owner,current.definition,{},workspace::ProfileEditMode::Replace);
        require(f.state().session.revision()==revision+1&&kernel::body_calculation_count.load()==calls,
            "Unchanged datum confirmation recalculated or committed");
        const auto accepted=f.doc().serialized();
        // Retired dimension numbers intentionally survive Undo; only their
        // allocation ledger is retained in the otherwise exact old document.
        undo_expected.dimension_identifiers.retain(f.doc().dimension_identifiers);
        require(f.state().session.undo()&&f.doc().serialized()==undo_expected.serialized(),"Datum Undo did not restore the complete previous state");
        require(f.state().session.redo()&&f.doc().serialized()==accepted,"Datum Redo did not restore current source inputs");
        // A later reference edit uses the same source-only boundary.
        current.definition.placement.x=9.;
        workspace::commit_assembly_profile(f.live,kernel,f.owner,current.definition,{},workspace::ProfileEditMode::Replace);
        near(f.doc().find_cut(feature.id)->definition.placement.x,9.);
        require(f.doc().find_occurrence(f.second)->placement==placement&&kernel::body_calculation_count.load()==calls,
            "Editing a datum solved mates or calculated material");
        std::optional<document::Placement> previous_local;
        for(const double offset:{-4.,2.,0.}) {
            auto local=f.doc().find_cut(feature.id)->definition;
            local.placement.references={document::ConstructionReference{
                {},f.owner+":origin","origin:plane:xy",offset,true,"front",true}};
            workspace::commit_assembly_profile(f.live,kernel,f.owner,local,{},workspace::ProfileEditMode::Replace);
            const auto actual=f.doc().find_cut(feature.id)->definition.placement;
            require(actual.reference_valid&&actual.references.front().offset==offset,
                "Local Origin plane offset lost its authored value or validity");
            verify_datum_with_complete_sources(f.doc(),feature.id);
            if(previous_local)near(std::hypot(actual.x-previous_local->x,actual.y-previous_local->y,actual.z-previous_local->z),
                std::abs(offset-previous_local->references.front().offset));
            previous_local=actual;
            require(kernel::body_calculation_count.load()==calls&&f.doc().find_occurrence(f.second)->placement==placement,
                "Local datum offset edit recalculated material or solved mates");
        }
        auto invalid=f.doc().find_cut(feature.id)->definition;
        invalid.placement.references={document::ConstructionReference{{},"missing-source","origin:point"}};
        const auto before_rejection=f.doc().serialized();
        const auto rejection_revision=f.state().session.revision();
        bool rejected=false;
        try {workspace::commit_assembly_profile(f.live,kernel,f.owner,invalid,{},workspace::ProfileEditMode::Replace);}
        catch(const std::exception&){rejected=true;}
        require(rejected&&f.doc().serialized()==before_rejection&&f.state().session.revision()==rejection_revision&&
            kernel::body_calculation_count.load()==calls,"Rejected datum reference published a partial refresh");
        auto attached=f.doc().find_cut(feature.id)->definition;
        // A selected exact face must resolve identically to the complete
        // source packet in every box-face orientation and at signed offsets.
        // The symmetric extrusion retains both authored six-face side packets,
        // including their shared starting plane, rather than only final faces.
        std::set<std::pair<std::string,std::string>> faces;
        for(const auto& face:calculated.back().mesh.original_references.triangle_references)
            if(face.surface&&face.surface->kind==kernel::SurfaceGeometry::Kind::Plane)
                faces.emplace(face.owner_id,face.semantic_key);
        require(faces.size()==12,"Reference Feature fixture must expose both exact authored box-side packets");
        for(const auto& [owner,key]:faces)for(const double offset:{-2.,3.}) {
            attached=f.doc().find_cut(feature.id)->definition;
            attached.placement.references={document::ConstructionReference{
                assembly::InstancePath{}.child(f.second).encoded(),owner,key,offset,true,"front",true}};
            workspace::commit_assembly_profile(f.live,kernel,f.owner,attached,{},workspace::ProfileEditMode::Replace);
            verify_datum_with_complete_sources(f.doc(),feature.id);
            require(f.doc().find_cut(feature.id)->definition.placement.reference_valid&&
                f.doc().find_occurrence(f.second)->placement==placement&&kernel::body_calculation_count.load()==calls,
                "Exact face attachment lost validity, solved mates or calculated material");
        }
        attached=f.doc().find_cut(feature.id)->definition;
        attached.placement.references={document::ConstructionReference{
            assembly::InstancePath{}.child(f.second).encoded(),f.source+":origin","origin:point"}};
        workspace::commit_assembly_profile(f.live,kernel,f.owner,attached,{},workspace::ProfileEditMode::Replace);
        const auto& attached_placement=f.doc().find_cut(feature.id)->definition.placement;
        near(attached_placement.x,37.);near(attached_placement.y,-9.);near(attached_placement.z,11.);
        verify_datum_with_complete_sources(f.doc(),feature.id);
        require(attached_placement.reference_valid&&attached_placement.references==attached.placement.references&&
            kernel::body_calculation_count.load()==calls,"Datum attachment changed identity or calculated material");
        f.doc().save(directory/(name+".asmz"));
        require(fs::file_size(directory/(name+".asmz"))<100000,
            "Reference-only feature serialized its source material");
        const auto persisted=f.doc().serialized();
        for(const auto& row:persisted.at("cuts"))
            for(const auto& input:row.at("input_component_bodies"))
                require(input==document::serialize_body_result(kernel::BodyResult{}),
                    "Reference boundary duplicated an unmodified native source");
        auto hydrated=assembly::AssemblyDocument::load(directory/(name+".asmz"),workspace::native_source_resolver(f.live));
        for(const auto& occurrence:hydrated.components) {
            const auto& input=hydrated.find_cut(feature.id)->input_component_bodies.at(occurrence.occurrence_id);
            require(input.shares_with(occurrence.calculated_source),
                "Reopened reference feature did not share its current native input");
            near(test::measured_volume(kernel,input.get()),1400.);
        }
        require(hydrated.find_cut(feature.id)->definition==f.doc().find_cut(feature.id)->definition&&
            hydrated.sketches.front().serialized()==f.doc().sketches.front().serialized()&&
            kernel::body_calculation_count.load()==calls,
            "Compact datum save/reopen changed its definition or calculated geometry");
        const auto reopened=assembly::AssemblyDocument::load(directory/(name+".asmz"),{},false);
        require(reopened.find_cut(feature.id)->definition==f.doc().find_cut(feature.id)->definition&&
            reopened.find_occurrence(f.second)->placement==placement,
            "Native datum persistence lost its definition or retained component placement");
        // The mate remains actionable at the explicit regeneration boundary.
        const auto regenerated=f.live.prepare_assembly_calculation(f.owner);
        near(regenerated.find_occurrence(f.second)->placement.x,0.);
        near(regenerated.find_occurrence(f.second)->placement.y,0.);
        near(regenerated.find_occurrence(f.second)->placement.z,0.);
        require(f.doc().find_occurrence(f.second)->placement==placement,
            "Private regeneration leaked into the live datum document");
        // A later source refresh rebinds the live datum input without mutating
        // the immutable previous snapshot retained by an existing copy or Undo.
        const auto retained=f.doc();
        const auto retained_native=retained.serialized();
        const auto prior_input=retained.find_cut(feature.id)->input_component_bodies.at(f.first);
        require(prior_input.shares_with(f.doc().find_cut(feature.id)->input_component_bodies.at(f.first)),
            "Copying an Assembly copied its immutable rollback geometry");
        test::profile_dimension(source,source.history.front(),2)=18.;
        const auto changed_source=kernel.evaluate_history(source.kernel_operations());
        if(closed)source.save(source_file,changed_source);
        else f.live.open_part(f.source)->session.commit(source,changed_source);
        const auto refresh_calls=kernel::body_calculation_count.load();
        f.live.refresh_source_geometry();
        near(test::measured_volume(kernel,f.doc().find_occurrence(f.first)->calculated_source.get()),1800.);
        near(test::measured_volume(kernel,prior_input.get()),1400.);
        require(f.doc().find_cut(feature.id)->input_component_bodies.at(f.first).shares_with(
                f.doc().find_occurrence(f.first)->calculated_source)&&
            !prior_input.shares_with(f.doc().find_occurrence(f.first)->calculated_source)&&
            retained.serialized()==retained_native&&kernel::body_calculation_count.load()==refresh_calls,
            "Source refresh mutated an immutable operation input or calculated material");
    }
}
void reference_authoring(const kernel::OcctKernel& kernel,const fs::path& directory) {
    Fixture f(kernel,directory,"assembly-reference-authoring");
    const auto sketch=f.rectangle(1,1,2,2);
    const auto count=kernel::body_calculation_count.load();
    for(const auto operation:{"revolution"}) {
        auto parameters=zima::test::feature_profile_parameters(4);
        parameters["sides"][0]["operation"]=operation;
        f.reject("feature.create",{{"sketch",sketch},{"parameters",parameters},{"targets",{f.first}}},"unsupported_document");
    }
    require(kernel::body_calculation_count.load()==count,"Rejected Assembly modeling calculated geometry");
    for(const auto type:{"point","axis","plane","sketch"}) {
        auto parameters=zima::test::feature_profile_parameters(4);parameters["type"]=type;
        const auto created=f.run("feature.create",{{"sketch",sketch},{"parameters",parameters}});
        const auto id=created.at("container").get<std::string>();
        require(created.at("parameters").at("type")==type,"Assembly reference type was changed");
        near(f.volume(f.first),1000);near(f.volume(f.second),1000);
        f.reject_feature(id,[](auto& p){p["type"]="modeling";},"unsupported_document");
        f.run("undo");require(f.doc().find_sketch_container(id),"Reference creation Undo lost the Sketch");
        f.run("redo");f.run("save");
        const auto reopened=assembly::AssemblyDocument::load(directory/"assembly-reference-authoring.asmz");
        require(reopened.find_cut(id)->definition==f.doc().find_cut(id)->definition,
            "Assembly reference geometry lost its native definition");
        f.run("undo");
    }
}
void side_reversal(const kernel::OcctKernel& kernel,const fs::path& directory) {
    Fixture f(kernel,directory,"assembly-side-reversal");const auto source_before=f.live.open_part(f.source)->session.document().serialized();
    const auto sketch=f.rectangle(1,2,3,2);document::FeatureParameters p;
    p.sides[0].length=4;p.sides[1].operation=document::FeatureSideOperation::Extrusion;p.sides[1].length=1;
    const std::string id=f.create_feature(sketch,p,{{"targets",{f.first}}}).at("container");
    f.run("value_lock.set",{{"object",id},{"key","side0_length"},{"locked",true}});
    const auto before=f.doc().find_cut(id)->definition;
    const auto verify=[&](bool reversed) {
        near(f.volume(f.first),970);near(f.volume(f.second),1000);
        const auto& result=f.doc().find_occurrence(f.first)->calculated_source.get();
        require(result.volume_integrals.has_value(),"Assembly reversal has no current physical analysis");
        near(result.volume_integrals->centroid.z,(reversed?45.:-45.)/970.);
        const auto& current=f.doc().find_cut(id)->definition;
        require(current.feature.reversed_sides==reversed&&current.feature.sides==before.feature.sides&&current.value_locks==before.value_locks,
            "Assembly reversal moved definitions or locks between panels");
    };
    verify(false);f.set_feature(id,[](auto& parameters){parameters["reversed_sides"]=true;});verify(true);
    f.run("save");const auto reopened=assembly::AssemblyDocument::load(directory/"assembly-side-reversal.asmz");
    require(reopened.find_cut(id)->definition==f.doc().find_cut(id)->definition,"Assembly native persistence lost direction or side definitions");
    f.run("undo");verify(false);f.run("redo");verify(true);f.run("regenerate");verify(true);
    require(f.live.open_part(f.source)->session.document().serialized()==source_before,"Assembly reversal modified source Part");
}
void shared_feature(const kernel::OcctKernel& kernel,const fs::path& directory) {
    Fixture f(kernel,directory,"assembly-shared-feature");
    const auto sketch=f.rectangle(1,2,3,2);
    auto feature=workspace::profile_from_sketch(f.doc(),sketch,document::FeatureKind::Feature);
    feature.feature.sides[0].length=4;
    const auto id=feature.id;
    const auto created=f.seed_feature({{"sketch",sketch},{"parameters",zima::test::public_feature_parameters(feature.feature)},{"targets",{f.first}}});
    require(created.at("container")==id&&created.at("parameters").at("type")=="modeling","Feature CLI did not use the shared definition");
    near(f.volume(f.first),976);near(f.volume(f.second),1000);
    feature=f.doc().find_cut(id)->definition;
    const auto revision=f.state().session.revision();
    require(!f.run("feature.set",{{"container",id},{"parameters",zima::test::public_feature_parameters(feature.feature)}}).at("changed").get<bool>(),
        "Unchanged Feature CLI reported a change");
    require(f.state().session.revision()==revision,"Unchanged Assembly Feature committed or calculated");
    for(auto type:{document::FeatureType::Axis,document::FeatureType::Point,document::FeatureType::Plane,document::FeatureType::Sketch}) {
        feature=f.doc().find_cut(id)->definition;feature.feature.type=type;
        feature.feature.sides[0].length=7;feature.feature.sides[1].axis_enabled=false;
        f.run("feature.set",{{"container",id},{"parameters",zima::test::public_feature_parameters(feature.feature)}});
        near(f.volume(f.first),1000);near(f.volume(f.second),1000);
        const auto stored=f.doc().find_cut(id)->definition;
        require(stored.feature_id==feature.feature_id&&stored.feature.sketch_id==sketch,"Assembly Feature type replaced native identity");
        require(f.doc().find_cut(id)->input_component_bodies.size()==f.doc().components.size(),"Datum Feature lost its Properties input boundary");
        require(!f.doc().owns_component_result(f.first),"Datum Feature pinned historical Part geometry");
        if(type==document::FeatureType::Axis) {
            const auto mesh=f.doc().construction_viewer_mesh();
            const auto axis=std::ranges::find_if(mesh.axes,[&](const auto& value){return value.reference.owner_id==id&&value.reference.semantic_key=="axis";});
            require(axis!=mesh.axes.end(),"Assembly did not render its shared Axis Feature");near(axis->display_length,7);
        }
        f.run("save");const auto restored=assembly::AssemblyDocument::load(directory/"assembly-shared-feature.asmz");
        require(restored.find_cut(id)->definition==stored,"Assembly Feature did not round-trip the shared Part definition");
    }
    f.run("undo");require(f.doc().find_cut(id)->definition.feature.type==document::FeatureType::Plane,"Feature type Undo lost ownership");
    f.run("redo");require(f.doc().find_cut(id)->definition.feature.type==document::FeatureType::Sketch,"Feature type Redo lost ownership");
    f.run("value_lock.set",{{"object",id},{"key","side0_length"},{"locked",true}});
    auto locked=f.doc().find_cut(id)->definition.feature;locked.sides[0].length+=1;
    f.reject("feature.set",{{"container",id},{"parameters",zima::test::public_feature_parameters(locked)}},"value_locked");
    require(f.live.open_part(f.source)->session.document().history.size()==1,"Assembly Feature modified its source Part history");
}
void projected_extrusion(const kernel::OcctKernel& kernel,const fs::path& directory) {
    Fixture f(kernel,directory,"assembly-project");
    auto model=f.doc();model.find_occurrence(f.second)->placement.x=3;
    f.state().session.commit(std::move(model));
    const auto sketch=f.rectangle(-.5,-1,1,2);
    const auto made=f.run("feature.create",{{"sketch",sketch},{"parameters",zima::test::feature_profile_parameters(4)},{"targets",{f.first,f.second}}});
    const std::string id=made.at("container");
    const auto edit=[&](double length,bool project){
        auto op=f.doc().find_cut(id)->definition;
        op.feature.sides[0].length=length;
        workspace::commit_assembly_profile(f.live,kernel,f.owner,op,{f.first,f.second},workspace::ProfileEditMode::Replace,{},project);
    };
    const auto& source=[&]()->const auto&{return f.live.open_part(f.source)->session;};
    const auto size=source().document().history.size();
    edit(4,true);
    require(source().document().history.size()==size+1&&f.doc().find_cut(id)->project_to_parts,"Expected a single projected feature");
    const auto identity=source().document().history.back().id;
    const auto verify=[&](double volume){
        near(f.volume(f.first),volume);near(f.volume(f.second),volume);
        near(zima::test::measured_volume(kernel,source().calculated_boundaries().back()),volume);
    };
    verify(984);
    f.run("undo");require(source().document().history.size()==size,"Undo did not restore the Part");
    f.run("redo");verify(984);
    require(workspace::set_assembly_cut_suppressed(f.live,kernel,f.owner,id,true),"Cannot suppress projection");
    verify(1000);
    require(workspace::set_assembly_cut_suppressed(f.live,kernel,f.owner,id,false),"Cannot restore projection");
    verify(984);
    workspace::remove_assembly_cut(f.live,kernel,f.owner,id);
    require(!f.doc().find_cut(id),"Removed Assembly operation survived");
    verify(1000);
    f.run("undo");verify(984);
    require(source().document().history.back().id==identity,"Undo replaced projected feature");
    const auto revision=source().revision();
    f.run("regenerate");verify(984);
    require(source().revision()==revision,"Unchanged regeneration rewrote a projected Part");
    auto moved=f.doc();
    moved.find_occurrence(f.second)->placement.x=0;
    f.state().session.commit(std::move(moved));
    f.run("regenerate");verify(992);
    moved=f.doc();moved.find_occurrence(f.second)->placement.x=3;
    f.state().session.commit(std::move(moved));
    f.run("regenerate");verify(984);
    edit(2,true);verify(992);
    require(source().document().history.size()==size+1&&source().document().history.back().id==identity,"Duplicated projected feature");
    auto file=directory/"projected.prtz";
    source().document().save(file,source().calculated_boundaries());
    auto loaded=document::PartDocument::load(file);
    require(loaded.history.back().imported_step.cut_feature_id==id,"Lost the cutter link");
    require(assembly::AssemblyDocument::from_serialized(f.doc().serialized()).find_cut(id)->project_to_parts,"Lost the projection flag");
    edit(2,false);
    near(f.volume(f.first),996);near(f.volume(f.second),996);
    near(zima::test::measured_volume(kernel,source().calculated_boundaries().back()),1000);
    document::FamilyTable table;
    table.columns={"Cut"};
    table.bindings={{"Cut",{"feature",id,{}}}};
    table.instances={{"Off",{{"Cut","no"}}},{"On",{{"Cut","yes"}}}};
    require(workspace::set_family_table(f.live,f.owner,table),"Assembly Cut column rejected");
    for(const auto& [name,volume]:std::map<std::string,double>{{"Off",1000},{"On",996}}){
        auto member=workspace::open_family_instance(f.live,kernel,f.owner,name,false);
        const auto& instance=f.live.open_assembly(member)->session.document();
        near(zima::test::measured_volume(kernel,instance.find_occurrence(f.first)->calculated_source.get()),volume);
    }
}
void extrusion(const kernel::OcctKernel& kernel,const fs::path& directory) {
    Fixture f(kernel,directory,"assembly-extrusion");const auto sketch=f.rectangle(-1,-1.5,2,3);
    const auto source_revision=f.live.open_part(f.source)->session.revision();
    const auto made=f.run("feature.create",{{"sketch",sketch},{"parameters",zima::test::feature_profile_parameters(4)},{"targets",{f.first}}});
    const std::string cut=made.at("container");near(f.volume(f.first),976);near(f.volume(f.second),1000);
    near(f.doc().find_cut(cut)->input_component_bodies.at(f.first)->volume,1000);
    const auto packet=f.doc().serialized();
    require(!packet.at("components")[0].at("operation_geometry").is_null() && packet.at("components")[1].at("operation_geometry").is_null(),
        "Assembly did not separate its cut result from the untouched source occurrence");
    require(!packet.at("operation_geometries").empty() && !packet.contains("source_geometries"),"Assembly cut result was not persisted in its own geometry table");
    require(f.doc().sketches.front().owner_container_id==cut,"Cut did not acquire its own Sketch");
    require(f.live.open_part(f.source)->session.revision()==source_revision,"Assembly cut changed source Part history");
    near(f.live.open_part(f.source)->session.calculated_boundaries().back().volume,1000);
    f.run("undo");require(f.doc().cuts.empty()&&f.doc().find_sketch_container(f.doc().sketches.front().owner_container_id)!=nullptr,"Undo lost standalone profile");near(f.volume(f.first),1000);
    f.run("redo");near(f.volume(f.first),976);
    const auto generation=f.state().session.data_generation();
    require(f.run("assembly.cut.list").at("items").front().at("targets")==Json::array({f.first}),"Cut query lost target identity");
    require(f.run("feature.get",{{"container",cut}}).at("sketch")==sketch&&f.state().session.data_generation()==generation,"Cut query calculated geometry");
    f.set_feature(cut,[](auto& p){p["sides"][0]["length"]=2;},{{"targets",{f.first,f.second}}});near(f.volume(f.first),988);near(f.volume(f.second),988);
    f.reject("feature.set",{{"container",cut},{"targets",{f.first,f.first}}},"duplicate_target");
    f.reject("feature.set",{{"container",cut},{"targets",{"missing"}}},"invalid_cut_target");
    f.reject("feature.set",{{"container",cut},{"targets",{27}}},"invalid_arguments");
    f.reject("feature.set",{{"container",cut},{"combine","add"}},"invalid_arguments");
    f.reject("feature.create",{{"sketch",sketch}},"profile_owned");
    f.interaction.editing=true;f.reject_feature(cut,[](auto& p){p["sides"][0]["length"]=3;},"editing_in_progress");f.interaction={};
    // Resolve a source cap through its exact occurrence path and persisted metadata.
    const auto geometry=f.doc().build_scene().original_references;
    const auto face=std::ranges::find_if(geometry.triangle_references,[&](const auto& ref){return ref.instance_path==assembly::InstancePath{}.child(f.first).encoded()&&ref.surface&&ref.surface->kind==kernel::SurfaceGeometry::Kind::Plane&&ref.surface->axis.z>0.99&&!ref.surface->reversed;});
    require(face!=geometry.triangle_references.end(),"Missing original cap");
    f.set_feature(cut,[&](auto& p){p["sides"][0]["extrusion_extent"]="up_to";p["sides"][0]["targets"]=Json::array({{{"kind","face"},{"owner",face->owner_id},{"key",face->semantic_key},{"instance_path",face->instance_path},{"label",""},{"origin",{0,0,0}},{"normal",{0,0,1}},{"triangles",Json::array()}}});});
    near(f.volume(f.first),970);near(f.volume(f.second),970);
    require(f.doc().find_cut(cut)->definition.feature.sides[0].targets.front().reference.instance_path==face->instance_path,"End target lost occurrence identity");
    f.reject_feature(cut,[](auto& p){p["sides"][0]["targets"][0]["key"]="missing";},"missing_reference");
    f.set_feature(cut,[](auto& p){p["sides"][0]["extrusion_extent"]="length";p["sides"][0]["length"]=2;});
    auto draft=f.doc().sketches.front();for(auto& point:draft.points)point.x*=2;
    workspace::commit_assembly_profile(f.live,kernel,f.owner,f.doc().find_cut(cut)->definition,{f.first},workspace::ProfileEditMode::Replace,draft);
    near(f.volume(f.first),976);near(f.volume(f.second),1000);f.run("undo");near(f.volume(f.first),988);
    f.run("save");const auto loaded=assembly::AssemblyDocument::load(directory/"assembly-extrusion.asmz");
    require(loaded.cuts==f.doc().cuts&&loaded.sketches.front().serialized()==f.doc().sketches.front().serialized(),"Native cut lost definition or owned profile");near(loaded.find_occurrence(f.first)->calculated_source->volume,988);
    f.set_feature(cut,[](auto& p){p["sides"][0]["length"]=2;p["sides"][1]["operation"]="extrude";p["sides"][1]["length"]=1;});near(f.volume(f.first),982);
    f.set_feature(cut,[](auto& p){p["symmetric"]=true;p["sides"][0]["length"]=2;});near(f.volume(f.first),976);
    f.set_feature(cut,[](auto& p){p["symmetric"]=false;p["sides"][1]["operation"]="none";p["sides"][0]["extrusion_extent"]="through_all";});near(f.volume(f.first),970);
    f.set_feature(cut,[](auto& p){p["sides"][1]["operation"]="extrude";p["sides"][1]["extrusion_extent"]="through_all";});near(f.volume(f.first),940);
    f.set_feature(cut,[](auto& p){p["sides"][0]["extrusion_extent"]="length";p["sides"][0]["length"]=2;p["sides"][1]["operation"]="none";p["result_type"]="thin";p["thin_thickness"]=.25;p["thin_mode"]="symmetric";});near(f.volume(f.first),995);
    f.run("save");const auto thin=assembly::AssemblyDocument::load(directory/"assembly-extrusion.asmz");
    require(thin.find_cut(cut)->definition.feature==f.doc().find_cut(cut)->definition.feature,"Thin or extent parameters lost in Assembly format");
    f.set_feature(cut,[](auto& p){p["result_type"]="solid";});
    // The source may change without saving; failed edits must not expose a refresh.
    f.run("activate",{{"document",f.source}});zima::test::resize_rectangular_commands([&](const char* n,commands::Json a){return f.run(n,std::move(a));},{{"container",f.box},{"height_mm","20"}});f.run("activate",{{"document",f.owner}});
    f.reject_feature(cut,[](auto& p){p["sides"][0]["length"]=-1;},"invalid_arguments");
    f.set_feature(cut,[](auto& p){p["sides"][0]["length"]=3;});near(f.volume(f.first),1982);
    const auto& source_result=f.live.open_part(f.source)->session.calculated_boundaries().back();
    const auto source_shape=source_result.kernel_shape.get();auto analyzed_source=source_result;
    kernel.ensure_body_properties(analyzed_source);near(analyzed_source.volume,2000);
    require(analyzed_source.kernel_shape.get()==source_shape,"Source property analysis replaced Assembly input geometry");
    const std::string open=f.run("sketch.create",{{"name","Open profile"},{"plane","XY"}}).at("sketch");f.line(open,0,0,2,0);
    f.reject("feature.create",{{"sketch",open},{"targets",{f.first}}},"profile_rejected");
    f.run("new",{{"type","assembly"},{"name","nested-cut-target"}});const auto nested=f.live.active_document_id();
    const auto leaf=f.run("component.insert",{{"source",f.source}}).at("occurrence");f.run("save");f.run("activate",{{"document",f.owner}});
    const auto nested_occurrence=f.run("component.insert",{{"source",nested}}).at("occurrence");
    f.reject("feature.set",{{"container",cut},{"targets",{nested_occurrence}}},"invalid_cut_target");
    f.reject("feature.set",{{"container",cut},{"targets",{leaf}}},"invalid_cut_target");
    auto locked=f.doc().find_cut(cut)->definition;locked.value_locks.insert("side0_length");locked.placement.value_locks.insert("x");
    workspace::commit_assembly_profile(f.live,kernel,f.owner,locked,{f.first},workspace::ProfileEditMode::Replace);
    f.reject_feature(cut,[](auto& p){p["sides"][0]["length"]=4;},"value_locked");
    f.run("save");const auto locked_saved=assembly::AssemblyDocument::load(directory/"assembly-extrusion.asmz");
    require(locked_saved.find_cut(cut)->definition.value_locks==locked.value_locks&&locked_saved.find_cut(cut)->definition.placement.value_locks==locked.placement.value_locks,"Assembly format lost profile or placement locks");

}
void references(const kernel::OcctKernel& kernel,const fs::path& directory,bool extrusion) {
    const std::string prefix=extrusion?"extrusion":"revolution",name="assembly-"+prefix+"-references";
    Fixture f(kernel,directory,name);
    const auto second_path=assembly::InstancePath{}.child(f.second).encoded();
    const auto first_path=assembly::InstancePath{}.child(f.first).encoded();
    f.run("component.set",{{"instance_path",second_path},{"placement",{{"z_mm",2}}}});
    const auto sketch=extrusion?f.rectangle(-1,-1.5,2,3):f.rectangle(1,0,1,2);
    // This scenario follows reference planes; explicit XY in the generic
    // rectangle fixture now deliberately means a persistent manual plane.
    Json create={{"sketch",sketch},{"targets",{f.first}},{"profile_plane","AUTO"}};
    create["parameters"]=zima::test::feature_profile_parameters(4);
    if(!extrusion){create["parameters"]["sides"][0]["operation"]="revolution";create["parameters"]["sides"][0]["angle_degrees"]=360;}
    if(!extrusion) {
        const auto axis=f.line(sketch,0,0,0,4);
        f.run("sketch.segment.centerline",{{"sketch",sketch},{"segment",axis},{"centerline",true}});
    }
    const std::string cut=f.seed_feature(create).at("container");
    const std::string command="placement.reference.set";
    const auto source_revision=f.live.open_part(f.source)->session.revision();
    const auto* source_cache=f.live.open_part(f.source)->session.calculated_boundaries().data();
    const auto initial=*f.doc().find_cut(cut);
    Json request={{"object",cut},{"index",0},{"reference",{{"owner",f.owner+":origin"},{"key","origin:plane:xy"}}},{"offset_mm",1}};
    require(f.run(command.c_str(),request).at("changed")==true,"Assembly profile reference did not report its commit");
    near(f.doc().find_cut(cut)->definition.placement.z,1);
    near(f.volume(f.first),1000-(extrusion?24:6*std::numbers::pi));near(f.volume(f.second),1000);
    const auto assigned=*f.doc().find_cut(cut);
    const auto revision=f.state().session.revision(),generation=f.state().session.data_generation();
    require(f.run(command.c_str(),request).at("changed")==false&&f.state().session.revision()==revision&&
        f.state().session.data_generation()==generation&&!f.host.change(),"Repeated Assembly profile reference calculated or added history");
    f.run("undo");require(f.doc().find_cut(cut)->definition==initial.definition,"Assembly reference Undo changed its input");
    f.run("redo");require(f.doc().find_cut(cut)->definition==assigned.definition,"Assembly reference Redo changed native identities");
    const auto geometry=f.doc().build_scene().original_references;
    const auto face=std::ranges::find_if(geometry.triangle_references,[&](const auto& ref){return ref.instance_path==first_path&&ref.surface&&
        ref.surface->kind==kernel::SurfaceGeometry::Kind::Plane&&ref.surface->origin.z>4.99&&std::abs(ref.surface->axis.z)>.99;});
    require(face!=geometry.triangle_references.end(),"Assembly reference fixture has no original top face");
    request["reference"]={{"owner",face->owner_id},{"key",face->semantic_key},{"instance_path",first_path}};request["offset_mm"]=-4;
    // Replacing a positional source replaces its automatic orientation twin.
    // The old FRONT must not survive and conflict with the new source.
    f.run(command.c_str(),request);near(f.doc().find_cut(cut)->definition.placement.z,1);
    const auto replaced=*f.doc().find_cut(cut);
    require(std::ranges::all_of(replaced.definition.placement.references,[&](const auto& ref) {
        return ref.owner_id==face->owner_id&&ref.semantic_key==face->semantic_key&&ref.instance_path==first_path;
    }),"Replacing a source retained its obsolete orientation twin");
    f.run("undo");require(f.doc().find_cut(cut)->definition==assigned.definition,"Reference replacement Undo lost the previous source");
    f.run("redo");require(f.doc().find_cut(cut)->definition==replaced.definition,"Reference replacement Redo changed occurrence identity");
    f.run("undo");
    f.run("undo"); // Return to the original cutter with empty reference rows.
    request["derive_orientation"]=false;
    f.run(command.c_str(),request);near(f.doc().find_cut(cut)->definition.placement.z,1);
    request["reference"]["instance_path"]=second_path;
    f.run(command.c_str(),request);near(f.doc().find_cut(cut)->definition.placement.z,3);
    near(f.volume(f.first),1000-(extrusion?12:6*std::numbers::pi));near(f.volume(f.second),1000);
    if (extrusion) {
        f.run("feature.set",{{"container",cut},{"profile_plane","XY"}});
        near(f.volume(f.first),976);
        require(f.run("feature.get",{{"container",cut}}).at("profile_plane_auto")==false,
            "Assembly cut did not retain its manual work plane");
        f.run("feature.set",{{"container",cut},{"profile_plane","AUTO"}});
        near(f.volume(f.first),988);
    }
    require(f.doc().find_cut(cut)->definition.placement.references.front().instance_path==second_path,
        "Assembly profile reference merged repeated Part occurrences");
    auto bad=request;bad["reference"]["instance_path"]="missing";f.reject(command.c_str(),bad,"reference_not_found");
    bad=request;bad["reference"]={{"owner",sketch},{"key","sketch_origin"}};f.reject(command.c_str(),bad,"reference_not_available");
    bad=request;bad["index"]=1;f.reject(command.c_str(),bad,"duplicate_reference");
    bad=request;bad["index"]=4294967296LL;f.reject(command.c_str(),bad,"invalid_arguments");
    f.interaction.editing=true;f.reject(command.c_str(),request,"editing_in_progress");f.interaction={};
    // The same leaf ID beneath two instances of a subassembly is not one
    // reference. Both path levels must participate in lookup and persistence.
    f.run("new",{{"type","assembly"},{"name",name+"-nested"}});
    const auto nested=f.live.active_document_id();
    const std::string leaf=f.run("component.insert",{{"source",f.source}}).at("occurrence");f.run("save");
    f.run("activate",{{"document",f.owner}});
    // Insert reference sources before their consumer in the unified history.
    const auto history=f.doc().complete_history_order();
    const auto boundary=std::ranges::find(history,cut,&assembly::AssemblyDocument::HistoryEntry::id);
    require(boundary!=history.end(),"Reference consumer missing from history");
    f.run("history.cursor",{{"index",std::distance(history.begin(),boundary)}});
    const std::string parent1=f.run("component.insert",{{"source",nested}}).at("occurrence");
    const std::string parent2=f.run("component.insert",{{"source",nested}}).at("occurrence");
    f.run("component.set",{{"instance_path",assembly::InstancePath{}.child(parent2).encoded()},{"placement",{{"z_mm",2}}}});
    request["reference"]["instance_path"]=assembly::InstancePath{}.child(parent1).child(leaf).encoded();
    f.run(command.c_str(),request);near(f.doc().find_cut(cut)->definition.placement.z,1);
    near(f.volume(f.first),1000-(extrusion?24:6*std::numbers::pi));
    const auto nested_path=assembly::InstancePath{}.child(parent2).child(leaf).encoded();
    request["reference"]["instance_path"]=nested_path;
    f.run(command.c_str(),request);near(f.doc().find_cut(cut)->definition.placement.z,3);
    near(f.volume(f.first),1000-(extrusion?12:6*std::numbers::pi));near(f.volume(f.second),1000);
    require(f.doc().find_cut(cut)->definition.placement.references.front().instance_path==nested_path,
        "Assembly reference lost a parent occurrence from its path");
    bad=request;bad["reference"]["instance_path"]=assembly::InstancePath{}.child(leaf).encoded();
    f.reject(command.c_str(),bad,"reference_not_found");
    auto locked=f.doc().find_cut(cut)->definition;locked.placement.references.front().offset_locked=true;
    workspace::commit_assembly_profile(f.live,kernel,f.owner,locked,{f.first},workspace::ProfileEditMode::Replace);
    near(f.doc().find_cut(cut)->definition.placement.z,3);
    const auto edit_geometry=workspace::placement_edit_geometry(f.live,f.owner,cut);
    const auto& placement=f.doc().find_cut(cut)->definition.placement;
    const auto measured=document::measure_placement_reference_offset(placement.references.front(),
        edit_geometry,{placement.x,placement.y,placement.z});
    require(measured.has_value(),"Locked nested plane distance is unavailable");
    // The leaf cap is at Z=5, its parent adds 2, and the cutter stays at 3.
    near(*measured,3-(5+2));
    request["offset_mm"]=99;f.run(command.c_str(),request);near(f.doc().find_cut(cut)->definition.placement.z,3);
    require(f.doc().find_cut(cut)->definition.placement.references.front().offset_locked,"Reference input removed the locked offset");
    require(f.live.open_part(f.source)->session.revision()==source_revision&&
        f.live.open_part(f.source)->session.calculated_boundaries().data()==source_cache,
        "Assembly reference recalculated or edited its source Part");
    const auto bound=f.doc().find_cut(cut)->definition;const auto cut_volume=f.volume(f.first);
    require(f.run("placement.reference.remove",{{"object",cut},{"index",0}}).at("body_calculated")==true,"Assembly profile removal did not calculate its cutter");
    require(f.doc().find_cut(cut)->definition.placement.references.empty(),"Assembly profile retained removed source");near(f.volume(f.first),cut_volume);near(f.volume(f.second),1000);
    const auto freed=f.doc().find_cut(cut)->definition;f.run("undo");require(f.doc().find_cut(cut)->definition==bound,"Assembly removal Undo lost the exact original reference");f.run("redo");require(f.doc().find_cut(cut)->definition==freed,"Assembly removal Redo lost owned profile");
    require(f.live.open_part(f.source)->session.revision()==source_revision&&f.live.open_part(f.source)->session.calculated_boundaries().data()==source_cache,"Assembly removal modified its source Part");
    f.run("save");const auto saved=assembly::AssemblyDocument::load(directory/(name+".asmz"));
    require(saved.find_cut(cut)->definition==f.doc().find_cut(cut)->definition&&
        saved.find_cut(cut)->target_occurrence_ids==std::vector<std::string>{f.first}&&
        saved.sketches.front().id==sketch&&saved.sketches.front().owner_container_id==cut,
        "Native Assembly lost its reference, target or owned profile identity");
}
void revolution(const kernel::OcctKernel& kernel,const fs::path& directory) {
    Fixture f(kernel,directory,"assembly-revolution");const auto sketch=f.rectangle(1,0,1,4);
    document::FeatureParameters parameters;parameters.sides[0].operation=document::FeatureSideOperation::Revolution;parameters.sides[0].angle_degrees=360;
    auto initial=zima::test::public_feature_parameters(parameters);initial.erase("sketch_id");
    f.reject("feature.create",{{"sketch",sketch},{"parameters",initial}},"unsupported_document");
    const auto axis=f.line(sketch,0,0,0,4);f.run("sketch.segment.centerline",{{"sketch",sketch},{"segment",axis},{"centerline",true}});
    require(!std::ranges::find(f.doc().sketches,sketch,&sketcher::Sketch::id)->geometry_visible_in_3d(axis),
        "New Assembly construction axis is unexpectedly visible before rotation commit");
    const auto made=f.create_feature(sketch,parameters);const std::string cut=made.at("container");
    require(std::ranges::find(f.doc().sketches,sketch,&sketcher::Sketch::id)->geometry_visible_in_3d(axis),
        "Assembly rotation did not expose its selected Sketch axis in 3D");
    near(f.volume(f.first),1000-12*std::numbers::pi);near(f.volume(f.second),1000-12*std::numbers::pi);
    const auto wire=[&](const assembly::AssemblyDocument& value) {
        kernel::ViewerReferenceGeometry geometry;geometry.edges=value.find_cut(cut)->preview_wire;
        require(!geometry.edges.empty(),"Revolution did not persist its cutter wire");
        const auto& profile=*std::ranges::find(value.sketches,sketch,&sketcher::Sketch::id);
        const auto origin=profile.world_point(0,0),end=profile.world_point(0,4);
        const kernel::Vec3 axis{(end.x-origin.x)/4,(end.y-origin.y)/4,(end.z-origin.z)/4};
        for(const auto& edge:geometry.edges) {
            require(edge.reference.owner_id==cut&&edge.reference.instance_path.empty()&&!edge.parameter_seam,
                "Revolution preview contains component geometry or a seam");
            for(const auto& p:edge.points) {
                const kernel::Vec3 d{p.x-origin.x,p.y-origin.y,p.z-origin.z};
                const auto axial=d.x*axis.x+d.y*axis.y+d.z*axis.z;
                const auto radius=std::hypot(d.x-axial*axis.x,d.y-axial*axis.y,d.z-axial*axis.z);
                require(radius>=1-1e-6&&radius<=2+1e-6&&axial>=-1e-6&&axial<=4+1e-6,
                    "Revolution cutter wire escaped the independent profile envelope");
            }
        }
        return document::serialize_viewer_reference_geometry(geometry);
    };
    const auto full_wire=wire(f.doc());
    f.set_feature(cut,[](auto& p){p["sides"][0]["angle_degrees"]=180;},{{"targets",{f.second}}});near(f.volume(f.first),1000);near(f.volume(f.second),1000-6*std::numbers::pi);
    const auto half_wire=wire(f.doc());require(half_wire!=full_wire,"Revolution angle edit reused its old cutter wire");
    f.run("undo");require(wire(f.doc())==full_wire,"Revolution Undo lost its original cutter wire");
    f.run("redo");require(wire(f.doc())==half_wire,"Revolution Redo lost its changed cutter wire");
    const auto revision=f.state().session.revision();
    require(!f.set_feature(cut,[](auto& p){p["axis_segment_id"]="missing";}).at("changed").get<bool>()&&f.state().session.revision()==revision,"Resolving the same construction axis committed a change");
    f.reject_feature(cut,[](auto& p){p["sides"][0]["angle_degrees"]=361;},"invalid_arguments");
    f.run("save");const auto loaded=assembly::AssemblyDocument::load(directory/"assembly-revolution.asmz");
    require(wire(loaded)==half_wire,"Revolution cold reopen changed the stored cutter wire");
    require(loaded.find_cut(cut)->definition.feature.axis_segment_id==axis,"Native revolution lost axis");near(loaded.find_occurrence(f.second)->calculated_source->volume,1000-6*std::numbers::pi);
}
}
namespace {
#include "assembly_reference_input_source.inc"
}
int main(){try{
    const auto root=fs::canonical(fs::temp_directory_path());const auto directory=root/("zima-assembly-profile-"+document::PartDocument::create_default().document_id);
    require(fs::create_directory(directory),"Cannot create fixture directory");kernel::OcctKernel kernel;reference_input_source_refresh(kernel,directory);reference_only_calculation_boundary(kernel,directory);reference_authoring(kernel,directory);projected_extrusion(kernel,directory);extrusion(kernel,directory);revolution(kernel,directory);references(kernel,directory,true);references(kernel,directory,false);shared_feature(kernel,directory);side_reversal(kernel,directory);
    require(directory.parent_path()==root,"Unexpected cleanup path");fs::remove_all(directory);
    std::cout<<"Assembly profiles: exact cuts, source ownership, shared draft edits, original end targets, native files and history passed\n";return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
