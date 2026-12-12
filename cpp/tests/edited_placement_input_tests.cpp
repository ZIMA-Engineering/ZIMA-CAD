#include "profile_solid_fixture.hpp"
#include <zima/document/document_session.hpp>
#include <zima/document/history_cursor_scope.hpp>
#include <zima/document/viewer_packet_json.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <zima/workspace/model_calculation.hpp>
#include <zima/workspace/placement_edit.hpp>
#include <zima/workspace/body_operations.hpp>
#include <zima/workspace/history_operations.hpp>
#include <zima/workspace/sketch_reference_operations.hpp>
#include <nlohmann/json.hpp>
#include <cstdlib>
#include <filesystem>
#include <iostream>

using namespace zima;
namespace {
void require(bool condition,const char* message) {
    if(!condition)throw std::runtime_error(message);
}
void near(double actual,double expected) {
    if(!std::isfinite(actual)||std::abs(actual-expected)>=1e-8)
        throw std::runtime_error("Expected "+std::to_string(expected)+", got "+std::to_string(actual));
}
void full_reference_input(bool full) {
#ifdef _WIN32
    _putenv_s("ZIMA_CPP_TEST_FULL_CONSTRUCTION_INPUT",full?"1":"");
#else
    if(full)setenv("ZIMA_CPP_TEST_FULL_CONSTRUCTION_INPUT","1",1);
    else unsetenv("ZIMA_CPP_TEST_FULL_CONSTRUCTION_INPUT");
#endif
}
void dependency_batches(bool enabled) {
#ifdef _WIN32
    _putenv_s("ZIMA_CPP_DISABLE_DEPENDENCY_BATCH",enabled?"":"1");
#else
    if(enabled)unsetenv("ZIMA_CPP_DISABLE_DEPENDENCY_BATCH");
    else setenv("ZIMA_CPP_DISABLE_DEPENDENCY_BATCH","1",1);
#endif
}
void verify_dependency_batches(const std::filesystem::path& directory) {
    auto doc=document::PartDocument::create_default();
    document::BodyHistoryGraph graph;const auto body_id=graph.create_body("Dependency batches");
    const auto rectangle=[&](kernel::Vec3 size) {
        auto sketch=sketcher::Sketch::create_default();
        static_cast<void>(sketch.add_rectangle(-size.x/2,-size.y/2,size.x/2,size.y/2));
        auto feature=document::PartDocument::create_feature_container(sketch.id);
        feature.feature.symmetric=true;feature.feature.sides[0].length=size.z/2;
        sketch.owner_container_id=feature.id;doc.sketches.push_back(std::move(sketch));return feature;
    };
    const auto append=[&](document::HistoryContainer feature) {
        graph.insert({document::PartHistoryKind::Feature,feature.id});
        doc.history.push_back(std::move(feature));doc.set_body_history(graph);
    };
    append(rectangle({80,40,10}));
    auto raised=rectangle({20,20,20});raised.placement.z=10;
    append(raised);
    auto beside=rectangle({10,20,20});beside.placement.x=20;beside.placement.z=10;
    append(beside);
    auto cutter=rectangle({5,5,50});cutter.placement.x=10;cutter.placement.y=10;
    cutter.combine_mode=document::CombineMode::Subtract;append(cutter);
    auto mirror=document::PartDocument::create_sketch_container();
    mirror.feature_kind=document::FeatureKind::DerivedCopy;mirror.combine_mode=document::CombineMode::Subtract;
    mirror.derived_copy.source_ids={cutter.id};
    mirror.derived_copy.reference={{},mirror.container_origin.id,"origin:plane:yz"};
    mirror.derived_copy.resolved_plane={{0,0,0},{1,0,0}};append(mirror);
    auto last=rectangle({5,5,10});last.placement.y=-10;last.placement.z=20;append(last);
    kernel::OcctKernel core;
    auto initial=workspace::calculate_part_with_resolved_references(core,doc);
    require(initial.size()==doc.history.size()&&initial.back().calculation_errors.empty(),"Batch fixture failed");
    workspace::PartState state{document::DocumentSession(doc,initial)};
    for(double depth:{25.,20.,28.}) {
        auto next=state.session.document();next.history[1].feature.sides[0].length=depth/2.;
        const auto before=state.session.document().serialized();
        auto expected_definition=next;kernel::OcctKernel reference_kernel;
        dependency_batches(false);
        auto expected=workspace::calculate_part_with_resolved_references(reference_kernel,expected_definition);
        dependency_batches(true);
        workspace::PartCalculationPolicy policy;policy.edited_document_id=doc.document_id;policy.edited_history_limit=1;
        const auto count=kernel::history_operation_calculation_count.load();
        workspace::commit_part_parameter_edit(state,core,std::move(next),raised.id,true,policy);
        const auto actual_count=kernel::history_operation_calculation_count.load()-count;
        const auto actual=state.session.calculated_boundaries();
        require(actual.size()==expected.size()&&actual.back().calculation_errors.empty(),"Prepared batch result failed");
        require(state.session.document().serialized()==expected_definition.serialized(),"Batch changed authored definitions");
        require(actual_count<=4,"Batch publication replayed prepared material");
        for(const auto index:{2u,3u,4u,5u}) {
            static_cast<void>(workspace::complete_part_history_boundary(
                reference_kernel,expected_definition,expected,index+1));
            auto a=actual[index],e=expected[index];
            require(!a.kernel_shape.empty(),"Batch omitted required rollback checkpoint");
            core.ensure_body_properties(a);reference_kernel.ensure_body_properties(e);near(a.volume,e.volume);
        }
        const auto after=state.session.document().serialized();
        require(state.session.undo()&&state.session.document().serialized()==before,"Batch Undo changed definitions");
        require(state.session.redo()&&state.session.document().serialized()==after,"Batch Redo changed definitions");
        const auto file=directory/"dependency-batches.prtz";
        state.session.document().save(file,state.session.calculated_boundaries());
        std::vector<kernel::BodyResult> restored;auto reopened=document::PartDocument::load(file,&restored);
        require(reopened.serialized()==after&&restored.size()==actual.size(),"Batch native readback changed");
        kernel::OcctKernel fresh;
        for(const auto index:{2u,3u,4u,5u}) {
            auto measured=restored[index],reference=expected[index];
            fresh.ensure_body_properties(measured);reference_kernel.ensure_body_properties(reference);near(measured.volume,reference.volume);
        }
        // A newly opened native snapshot is not a live calculation. Explicit
        // Regenerate must rebuild its prefix and batch the supported suffix,
        // preserving all required Cut checkpoints and exact definitions.
        workspace::Workspace cold;cold.add_part(reopened,restored);
        cold.activate(reopened.document_id);
        auto* reopened_state=cold.open_part(reopened.document_id);
        kernel::OcctKernel regeneration_kernel;
        require(!regeneration_kernel.has_current_calculation(restored),"Native fixture was already live");
        const auto regeneration_count=kernel::history_operation_calculation_count.load();
        static_cast<void>(workspace::regenerate_part(cold,regeneration_kernel,reopened.document_id));
        const auto cold_count=kernel::history_operation_calculation_count.load()-regeneration_count;
        require(cold_count>0&&cold_count<6,"Cold regeneration did not rebuild and batch material");
        require(reopened_state->session.document().serialized()==after,"Cold batch regeneration changed definitions");
        const auto regenerated=reopened_state->session.calculated_boundaries();
        require(regenerated.back().physical_properties_current,"Regeneration omitted physical analysis");
        require(regenerated.back().calculation_errors.empty(),"Cold batch regeneration lost references");
        for(const auto index:{2u,3u,4u,5u}) {
            auto measured=regenerated[index],reference=expected[index];
            require(!measured.kernel_shape.empty(),"Cold batch omitted a rollback checkpoint");
            regeneration_kernel.ensure_body_properties(measured);
            reference_kernel.ensure_body_properties(reference);near(measured.volume,reference.volume);
        }
        const auto warm_count=kernel::history_operation_calculation_count.load();
        const auto warm_revision=reopened_state->session.revision();
        static_cast<void>(workspace::regenerate_part(cold,regeneration_kernel,reopened.document_id));
        require(kernel::history_operation_calculation_count.load()==warm_count,"Unchanged warm regeneration replayed material");
        require(reopened_state->session.revision()==warm_revision,"Unchanged warm regeneration created Undo");
        std::cout<<"dependency depth="<<depth<<" operations="<<actual_count<<" cold="<<cold_count<<'\n';
    }
    dependency_batches(false);
}
void verify(double rotation,bool flip,const std::filesystem::path& directory) {
    kernel::OcctKernel kernel;
    auto doc=document::PartDocument::create_default();
    document::BodyHistoryGraph graph;
    const auto body_id=graph.create_body("Body");
    for(int row=0;row<4;++row) {
        auto feature=test::rectangular_feature(doc,row==0?kernel::Vec3{20,20,20}:kernel::Vec3{4,4,4});
        if(row==1)feature.placement.x=40;
        if(row==2) {
            document::ConstructionReference ref{{},doc.history.front().id,
                test::profile_key(doc,doc.history.front().id,"z_max"),1,flip};
            ref.supports_offset=true;ref.flip=flip;
            feature.placement.references={ref};
        }
        if(row==3) {
            feature.placement.y=30;
            document::ConstructionReference ref{{},doc.history.back().id+":origin","origin:plane:xy",2,false};
            ref.supports_offset=true;
            feature.placement.references={ref};
        }
        graph.insert({document::PartHistoryKind::Feature,feature.id});
        doc.history.push_back(std::move(feature));
    }
    auto body=*graph.find(body_id);
    body.scope.placement.rotation_y=body.scope.placement.absolute_rotation_y=rotation;
    body.scope.placement.x=12;
    graph.update_body(body);
    doc.set_body_history(std::move(graph));
    auto initial=workspace::calculate_part_with_resolved_references(kernel,doc);
    require(initial.size()==4&&initial.back().calculation_errors.empty(),"Initial fixture failed");
    document::DocumentSession session(doc,initial);
    for(const double depth:{15.,8.,12.}) {
        auto changed=session.document();
        changed.history.front().extrusion.length_forward=depth;
        auto baseline=changed;
        full_reference_input(true);
        const auto count=kernel::history_operation_calculation_count.load();
        auto baseline_bodies=workspace::calculate_part_with_resolved_references(
            kernel,baseline,&session.calculated_boundaries());
        const auto baseline_count=kernel::history_operation_calculation_count.load()-count;
        full_reference_input(false);
        workspace::PartState inline_state{document::DocumentSession(
            session.document(),session.calculated_boundaries())};
        const auto inline_count=kernel::history_operation_calculation_count.load();
        workspace::commit_part_parameter_edit(inline_state,kernel,changed,
            changed.history.front().id,true);
        require(kernel::history_operation_calculation_count.load()-inline_count<baseline_count,
            "Inline feature parameter omitted its edited history boundary");
        require(inline_state.session.document().serialized()==baseline.serialized(),
            "Inline feature parameter changed resolved definitions");
        workspace::PartCalculationPolicy policy;
        policy.edited_document_id=changed.document_id;policy.edited_history_limit=0;
        const auto prepared_count_before=kernel::history_operation_calculation_count.load();
        auto prepared=workspace::calculate_part_with_resolved_references(
            kernel,changed,&session.calculated_boundaries(),policy);
        const auto prepared_count=kernel::history_operation_calculation_count.load()-prepared_count_before;
        require(prepared.back().calculation_errors.empty(),"Prepared calculation failed");
        require(changed.serialized()==baseline.serialized(),"Scheduling changed native definitions");
        require(prepared.back().source_fingerprint==baseline_bodies.back().source_fingerprint,
            "Scheduling changed the calculated definition");
        require(document::serialize_viewer_reference_geometry(prepared.back().mesh.original_references)==
            document::serialize_viewer_reference_geometry(baseline_bodies.back().mesh.original_references),
            "Scheduling changed exact reference geometry or identity");
        require(prepared_count<baseline_count,"Dependent material was still calculated twice");
        near(changed.history[2].placement.z,depth+1);
        near(changed.history[3].placement.z,changed.history[2].placement.z+2);
        for(std::size_t row=0;row<changed.history.size();++row) {
            require(changed.history[row].placement.references==session.document().history[row].placement.references,
                "Scheduling changed authored references or side");
        }
        auto analyzed=prepared.back(),expected=baseline_bodies.back();
        kernel.ensure_body_properties(analyzed);kernel.ensure_body_properties(expected);
        near(analyzed.volume,expected.volume);
        const auto before=session.document().serialized();
        const auto after=changed.serialized();
        session.commit(std::move(changed),std::move(prepared));
        require(session.undo()&&session.document().serialized()==before,"Undo changed the original definition");
        require(session.redo()&&session.document().serialized()==after,"Redo changed the accepted definition");
        const auto file=directory/"prepared.prtz";
        session.document().save(file,session.calculated_boundaries());
        std::vector<kernel::BodyResult> reopened_bodies;
        auto reopened=document::PartDocument::load(file,&reopened_bodies);
        require(reopened.serialized()==after,"Native reopening changed resolved references");
        require(reopened_bodies.size()==4,"Native reopening lost calculated history");
        std::cout<<"rotation="<<rotation<<" flip="<<flip<<" depth="<<depth
            <<" baseline="<<baseline_count<<" prepared="<<prepared_count<<'\n';
    }
    // Losing an authored support still retains the last valid frame for
    // repair. A narrower packet must not turn a missing reference into an
    // unconstrained placement or silently fall back to another face.
    auto missing=session.document();
    missing.history[2].placement.references.front().semantic_key="missing-face";
    auto complete=missing;
    full_reference_input(true);
    const auto expected=workspace::calculate_part_with_resolved_references(
        kernel,complete,&session.calculated_boundaries());
    full_reference_input(false);
    const auto actual=workspace::calculate_part_with_resolved_references(
        kernel,missing,&session.calculated_boundaries());
    require(missing.serialized()==complete.serialized(),"Narrow input changed missing-reference repair state");
    require(!missing.history[2].placement.reference_valid,"Missing support became valid");
    near(missing.history[2].placement.z,session.document().history[2].placement.z);
    require(actual.back().calculation_errors==expected.back().calculation_errors,
        "Narrow input changed missing-reference diagnostics");
}

void verify_origin_planes() {
    const std::array<std::pair<const char*,kernel::Vec3>,3> planes{{
        {"origin:plane:xy",{0,0,1}}, {"origin:plane:xz",{0,1,0}},
        {"origin:plane:yz",{1,0,0}}}};
    for(const auto& [key,axis]:planes)for(bool own_origin:{false,true}) {
        kernel::OcctKernel kernel;
        auto doc=document::PartDocument::create_default();
        for(const auto size:{kernel::Vec3{20,30,40},kernel::Vec3{2,2,2}}) {
            auto feature=test::rectangular_feature(doc,size);
            doc.insert_history_entry(document::PartHistoryKind::Feature,feature.id);
            doc.history.push_back(std::move(feature));
        }
        auto mirror=document::PartDocument::create_sketch_container();
        mirror.feature_kind=document::FeatureKind::DerivedCopy;
        mirror.derived_copy.source_ids={doc.history.front().id};
        mirror.derived_copy.reference={{},own_origin?mirror.container_origin.id:
            doc.history[1].container_origin.id,key};
        mirror.derived_copy.resolved_plane={{},axis};
        doc.insert_history_entry(document::PartHistoryKind::Feature,mirror.id);
        doc.history.push_back(std::move(mirror));
        const auto reference=doc.history.back().derived_copy.reference;
        std::vector<kernel::BodyResult> bodies;
        for(double offset:{40.,50.,45.}) {
            for(const auto index:{1u,2u}) {
                auto& placement=doc.history[index].placement;
                placement.x=offset*axis.x;placement.y=offset*axis.y;placement.z=offset*axis.z;
            }
            bodies=workspace::calculate_part_with_resolved_references(kernel,doc,bodies.empty()?nullptr:&bodies);
            require(!bodies.empty()&&bodies.back().calculation_errors.empty(),"Origin plane update failed");
            require(doc.history.back().derived_copy.reference==reference,"Origin plane reference changed identity");
            const auto& plane=doc.history.back().derived_copy.resolved_plane;
            // The plane may use any anchor on its support; tangential anchor
            // coordinates are not part of the reflection equation.
            near(plane.point.x*axis.x+plane.point.y*axis.y+plane.point.z*axis.z,offset);
            near(std::abs(plane.normal.x),axis.x);near(std::abs(plane.normal.y),axis.y);near(std::abs(plane.normal.z),axis.z);
            auto measured=bodies.back();kernel.ensure_body_properties(measured);
            near(measured.volume,2.*20*30*40+2*2*2);
            const auto bounds=kernel::model_envelope(measured.mesh);
            require(bounds.valid,"Origin plane result has no visible material");
            const auto low=bounds.minimum,high=bounds.maximum;
            near(low.x,-10);near(low.y,-15);near(low.z,-20);
            near(high.x,10+2*offset*axis.x);near(high.y,15+2*offset*axis.y);near(high.z,20+2*offset*axis.z);
            const kernel::HistoryReferenceIdentity identity{reference.owner_id,reference.semantic_key,reference.instance_path};
            require(bodies[1].history_reference_coverage.contains(identity)!=own_origin,
                "Origin plane publication did not preserve the consumer boundary");
        }
    }
}

void verify_cursor_reference_validation(const std::filesystem::path& directory) {
    kernel::OcctKernel kernel;
    auto doc=document::PartDocument::create_default();
    document::BodyHistoryGraph graph;const auto body=graph.create_body("Cursor references");
    auto base=test::rectangular_feature(doc,{10,10,10});
    auto source=test::rectangular_feature(doc,{2,2,2});source.placement.x=20;
    doc.history={base,source};
    for(const auto& item:doc.history)graph.insert({document::PartHistoryKind::Feature,item.id});
    doc.set_body_history(graph);
    auto calculated=workspace::calculate_part_with_resolved_references(kernel,doc);
    const auto face=std::ranges::find_if(calculated.back().mesh.original_references.triangle_references,
        [&](const auto& reference){return reference.owner_id==source.id;});
    require(face!=calculated.back().mesh.original_references.triangle_references.end(),"Cursor source face missing");
    const auto source_reference=*face;
    auto target=test::rectangular_feature(doc,{1,1,1});
    target.placement.references={{{},source_reference.owner_id,source_reference.semantic_key}};
    doc.history.push_back(target);doc.insert_history_entry(document::PartHistoryKind::Feature,target.id);
    calculated=workspace::calculate_part_with_resolved_references(kernel,doc,&calculated);
    require(calculated.back().calculation_errors.empty(),"Cursor reference fixture failed");
    workspace::Workspace live;live.add_part(doc,calculated);auto* state=live.open_part(doc.document_id);
    static_cast<void>(workspace::set_body_history_cursor(live,kernel,doc.document_id,1,body));
    const auto definitions=state->session.document().serialized();
    const auto count=kernel::history_operation_calculation_count.load();
    const auto statuses=workspace::cached_history_placement_reference_status(state->session.document(),state->session.calculated_boundaries());
    require(!statuses.contains(target.id),"Deferred reference was evaluated against a prefix");
    require(kernel::history_operation_calculation_count.load()==count&&state->session.document().serialized()==definitions,
        "Tree reference inspection calculated or changed the document");
    auto measured=state->session.calculated_boundaries().back();kernel.ensure_body_properties(measured);near(measured.volume,1000);
    const auto file=directory/"cursor-reference.prtz";
    state->session.document().save(file,state->session.calculated_boundaries());
    std::vector<kernel::BodyResult> restored;auto reopened=document::PartDocument::load(file,&restored);
    require(restored.size()==1&&reopened.history.size()==3&&reopened.find_container(target.id)->placement==doc.find_container(target.id)->placement,
        "Prefix save lost deferred definition or last valid frame");
    require(!workspace::cached_history_placement_reference_status(reopened,restored).contains(target.id),"Reopen validated deferred reference");
    static_cast<void>(workspace::set_body_history_cursor(live,kernel,doc.document_id,3,body));
    const auto full=workspace::cached_history_placement_reference_status(state->session.document(),state->session.calculated_boundaries());
    require(full.contains(target.id)&&full.at(target.id).available.contains(source_reference.owner_id,source_reference.semantic_key,{}),
        "Forward cursor did not resume valid reference inspection");
    require(state->session.undo()&&!workspace::cached_history_placement_reference_status(state->session.document(),state->session.calculated_boundaries()).contains(target.id),
        "Cursor Undo validated deferred references");
    require(state->session.redo(),"Cursor Redo failed");
    auto invalid=state->session.document();invalid.find_container(target.id)->placement.references.front().semantic_key="missing-face";
    const auto broken=workspace::cached_history_placement_reference_status(invalid,state->session.calculated_boundaries());
    require(broken.contains(target.id)&&!broken.at(target.id).available.contains(source.id,"missing-face",{}),
        "Active missing reference was hidden");
    // Definition inspection must not compile a deferred, deliberately invalid
    // material input. Its repair data must survive unchanged until reactivated.
    reopened.find_container(target.id)->extrusion.length_forward=-1;
    const auto pending=reopened.serialized();
    require(!workspace::cached_history_placement_reference_status(reopened,restored).contains(target.id)&&reopened.serialized()==pending,
        "Deferred invalid material definition was evaluated or changed");
}

void verify_cursor_treatment(const std::filesystem::path& directory,
        document::EdgeTreatmentParameters::CalculationMethod method=document::EdgeTreatmentParameters::CalculationMethod::Zima) {
    kernel::OcctKernel kernel;
    auto doc=document::PartDocument::create_default();
    document::BodyHistoryGraph graph;const auto body=graph.create_body("Cursor treatment");
    auto base=test::rectangular_feature(doc,{20,20,20});
    doc.history.push_back(base);graph.insert({document::PartHistoryKind::Feature,base.id});doc.set_body_history(graph);
    auto input=workspace::calculate_part_with_resolved_references(kernel,doc);
    auto fillet=document::PartDocument::create_fillet_container({input.back().mesh.edges.front().reference});
    fillet.edge_treatment.primary_size=.5;fillet.edge_treatment.calculation_method=method;doc.history.push_back(fillet);
    doc.insert_history_entry(document::PartHistoryKind::Feature,fillet.id);
    auto calculated=workspace::calculate_part_with_resolved_references(kernel,doc,&input);
    require(calculated.back().calculation_errors.empty(),"Cursor treatment fixture failed");
    workspace::Workspace live;live.add_part(doc,calculated);auto* state=live.open_part(doc.document_id);
    for(bool global:{false,true})for(std::size_t cursor:{0u,1u}) {
        const auto move=[&](std::size_t target) {
            if(global)static_cast<void>(workspace::set_part_history_cursor(live,doc.document_id,kernel,target));
            else static_cast<void>(workspace::set_body_history_cursor(live,kernel,doc.document_id,target,body));
        };
        move(cursor);
        const auto before=state->session.document().serialized();
        const auto count=kernel::history_operation_calculation_count.load();
        move(2);
        require(kernel::history_operation_calculation_count.load()==count,
            "Unchanged forward cursor recalculated retained history");
        require(document::serialize_viewer_reference_geometry(state->session.calculated_boundaries().back().mesh.original_references)==
                document::serialize_viewer_reference_geometry(calculated.back().mesh.original_references),
            "Retained history changed exact reference geometry");
        const auto after=state->session.document().serialized();
        require(state->session.undo()&&state->session.document().serialized()==before,
            "Retained history lookup changed live Undo");
        require(state->session.redo()&&state->session.document().serialized()==after,
            "Retained history lookup changed live Redo");
    }
    for(std::size_t cursor:{0u,1u}) {
        static_cast<void>(workspace::set_body_history_cursor(live,kernel,doc.document_id,cursor,body));
        require(state->session.calculated_boundaries().size()==cursor,"Cursor retained deferred boundaries");
        for(double radius:{.75,.4}) {
            auto next=state->session.document();next.find_container(fillet.id)->edge_treatment.primary_size=radius;
            const auto operations=kernel::history_operation_calculation_count.load();
            workspace::commit_part_parameter_edit(*state,kernel,std::move(next),fillet.id,true);
            require(kernel::history_operation_calculation_count.load()==operations,"Deferred Fillet edit calculated material");
            require(state->session.document().find_container(fillet.id)->edge_treatment.routes==fillet.edge_treatment.routes,
                "Rollback changed a future Fillet reference");
            const auto file=directory/"rollback-fillet.prtz";
            state->session.document().save(file,state->session.calculated_boundaries());
            std::vector<kernel::BodyResult> restored;
            const auto reopened=document::PartDocument::load(file,&restored);
            if(cursor) {
                const auto native=reopened.serialized(restored);
                require(native.at("calculated_scope").at("operation_count")==cursor,"Missing native prefix scope");
                document::DocumentCopyIdentity copy{kernel::make_stable_id(),file,directory/"rollback-copy.prtz"};
                std::vector<kernel::BodyResult> copy_cache;
                const auto copied=document::PartDocument::from_serialized(reopened.serialized(restored,copy),&copy_cache);
                require(copied.document_id==copy.document_id&&copied.history==reopened.history&&copy_cache.size()==cursor,
                    "Save As lost deferred history or calculation scope");
                for(const auto& invalid:{nlohmann::json{{"kind","prefix"},{"operation_count",999u},{"last_owner",base.id}},
                        nlohmann::json{{"kind","prefix"},{"operation_count",1u},{"last_owner","wrong-owner"}},
                        nlohmann::json{{"kind","unknown"},{"operation_count",1u},{"last_owner",base.id}}}) {
                    auto broken=native;broken["calculated_scope"]=invalid;bool rejected=false;
                    try{static_cast<void>(document::PartDocument::from_serialized(broken));}catch(const std::exception&){rejected=true;}
                    require(rejected,"Malformed native calculation scope was accepted");
                }
            }
            workspace::PartState cold{document::DocumentSession(reopened,restored)};
            auto changed=reopened;changed.find_container(fillet.id)->edge_treatment.primary_size=radius+.1;
            kernel::OcctKernel cold_kernel;
            const auto count=kernel::history_operation_calculation_count.load();
            workspace::commit_part_parameter_edit(cold,cold_kernel,std::move(changed),fillet.id,true);
            require(kernel::history_operation_calculation_count.load()==count,"Reopened deferred Fillet calculated material");
            require(cold.session.undo()&&cold.session.document().serialized()==reopened.serialized(),"Deferred Fillet Undo changed references");
            require(cold.session.redo(),"Deferred Fillet Redo failed");
        }
        if(cursor==1) {
            auto next=state->session.document();next.find_container(base.id)->extrusion.length_forward=11;
            const auto operations=kernel::history_operation_calculation_count.load();
            workspace::commit_part_parameter_edit(*state,kernel,std::move(next),base.id,true);
            require(kernel::history_operation_calculation_count.load()-operations==1&&state->session.calculated_boundaries().size()==1,
                "Editing before cursor evaluated deferred Fillet");
            auto measured=state->session.calculated_boundaries().back();kernel.ensure_body_properties(measured);
            near(measured.volume,8800);
        }
        const auto revision=state->session.revision();
        const auto count=kernel::history_operation_calculation_count.load();
        static_cast<void>(workspace::regenerate_part(live,kernel,doc.document_id));
        require(state->session.calculated_boundaries().size()==cursor&&kernel::history_operation_calculation_count.load()==count,
            "Regenerate evaluated deferred history");
        require(state->session.revision()==revision,"Unchanged rollback regeneration created Undo");
        auto complete=state->session.document();complete.set_history_cursor(complete.history_order.size());
        kernel::OcctKernel independent;
        const auto expected=workspace::calculate_part_with_resolved_references(independent,complete);
        const auto forward_count=kernel::history_operation_calculation_count.load();
        static_cast<void>(workspace::set_body_history_cursor(live,kernel,doc.document_id,2,body));
        require(kernel::history_operation_calculation_count.load()>forward_count,
            "Changed Fillet inputs reused an obsolete full history");
        const auto& actual=state->session.calculated_boundaries();
        require(actual.size()==2&&actual.back().calculation_errors.empty(),"Forward cursor lost valid Fillet");
        auto a=actual.back(),e=expected.back();kernel.ensure_body_properties(a);independent.ensure_body_properties(e);
        near(a.volume,e.volume);
        auto actual_refs=document::serialize_viewer_reference_geometry(a.mesh.original_references);
        auto expected_refs=document::serialize_viewer_reference_geometry(e.mesh.original_references);
        // Mesh indexing can share vertices or store one vertex per corner.
        // Compare every oriented triangle coordinate and its stable owner;
        // exact curves/surfaces, sides and other reference data must match.
        const auto expanded=[](const kernel::ViewerReferenceGeometry& geometry) {
            std::vector<kernel::Vec3> corners;
            for(const auto index:geometry.triangles)corners.push_back(geometry.vertices.at(index));
            return corners;
        };
        require(expanded(a.mesh.original_references)==expanded(e.mesh.original_references),
            "Forward cursor changed reference triangle coordinates");
        for(const auto* key:{"vertices_binary","triangles_binary"}) {actual_refs.erase(key);expected_refs.erase(key);}
        require(actual_refs==expected_refs,"Forward cursor changed exact Fillet references");
    }
}

void verify_sketch_chain(bool locked,bool own_origin,const std::filesystem::path& directory) {
    kernel::OcctKernel kernel;
    auto doc=document::PartDocument::create_default();
    static_cast<void>(doc.body_history.create_body("Dependent profiles"));
    std::vector<kernel::BodyResult> bodies;
    std::string source_dimension;
    for(int row=0;row<4;++row) {
        auto feature=test::rectangular_feature(doc,row==0?kernel::Vec3{20,20,20}:kernel::Vec3{4,4,20.+10.*row});
        auto& sketch=doc.sketches.back();
        if(row)for(auto& point:sketch.points){point.x+=8;point.y+=8;}
        const auto first=std::ranges::min(sketch.points,{},[](const auto& p){return p.x+p.y;}).id;
        const auto last=std::ranges::max(sketch.points,{},[](const auto& p){return p.x+p.y;}).id;
        for(auto kind:{sketcher::DimensionKind::DistanceX,sketcher::DimensionKind::DistanceY}) {
            auto dimension=sketch.create_point_dimension(first,last,kind);
            dimension.locked=locked;
            if(!row&&kind==sketcher::DimensionKind::DistanceX)source_dimension=dimension.id;
            sketch.apply_dimension(dimension);
        }
        if(!row)sketch.set_point_fixed(first,true);
        else {
            auto reference=sketcher::Sketch::create_external_reference(sketcher::ExternalReferenceKind::Point);
            reference.source_document_id=doc.document_id;
            reference.source_owner_id=doc.history.back().id;
            reference.source_semantic_key=test::profile_key(doc,doc.history.back().id,"vertex:x_max:y_max:z_max");
            workspace::populate_external_reference_cache(sketch,reference,bodies.back().mesh.original_references);
            const auto reference_id=reference.id;
            sketch.add_external_reference(reference);
            static_cast<void>(sketch.add_point_reference_constraint(last,reference_id));
        }
        doc.history.push_back(feature);
        doc.insert_history_entry(document::PartHistoryKind::Feature,feature.id);
        bodies=workspace::calculate_part_with_resolved_references(kernel,doc,bodies.empty()?nullptr:&bodies);
        require(!bodies.empty()&&bodies.back().calculation_errors.empty(),"Dependent profile fixture failed");
    }
    // A later copy needs the source's standalone operand. Mirroring this
    // symmetric source through XY leaves the expected material unchanged,
    // while exercising retention across the earlier prepared prefixes.
    auto mirror=document::PartDocument::create_sketch_container();
    mirror.feature_kind=document::FeatureKind::DerivedCopy;
    mirror.derived_copy.source_ids={doc.history[1].id};
    mirror.derived_copy.reference={{},own_origin?mirror.container_origin.id:
        doc.history[1].container_origin.id,"origin:plane:xy"};
    mirror.derived_copy.resolved_plane={{0,0,0},{0,0,1}};
    doc.history.push_back(mirror);doc.insert_history_entry(document::PartHistoryKind::Feature,mirror.id);
    bodies=workspace::calculate_part_with_resolved_references(kernel,doc,&bodies);
    require(bodies.back().calculation_errors.empty(),"Dependent copy fixture failed");
    {
        workspace::Workspace rollback;
        rollback.add_part(doc,bodies);
        auto* state=rollback.open_part(doc.document_id);
        const auto body_id=doc.body_history.active_body_id();
        static_cast<void>(workspace::set_body_history_cursor(rollback,kernel,doc.document_id,1,body_id));
        for(double width:{3.,5.,4.}) {
            const auto before=state->session.document();
            auto next=before;
            auto& profile=next.sketches[1];
            const auto owner=profile.id;
            require(profile.set_dimension_value(profile.dimensions.front().id,width),
                "Deferred Sketch dimension edit failed");
            const auto count=kernel::history_operation_calculation_count.load();
            workspace::commit_part_parameter_edit(*state,kernel,std::move(next),owner,false);
            require(kernel::history_operation_calculation_count.load()==count,
                "An edit after the history cursor calculated material");
            require(state->session.calculated_boundaries().size()==1,
                "Rollback published downstream calculation as current");
            require(state->session.document().history==before.history,
                "Rollback resolved deferred feature definitions");
            const auto expected=state->session.document().serialized();
            const auto file=directory/"rollback.prtz";
            state->session.document().save(file,state->session.calculated_boundaries());
            std::vector<kernel::BodyResult> reopened;
            const auto restored=document::PartDocument::load(file,&reopened);
            require(restored.serialized()==expected&&reopened.size()==1,
                "Native rollback lost authored history or evaluated scope");
            require(!document::DocumentSession(restored,reopened).body_context_mesh().triangles.empty(),
                "Native rollback lost its visible input");
            require(state->session.undo()&&state->session.document().serialized()==before.serialized(),
                "Rollback dimension Undo changed its original definition");
            require(state->session.redo()&&state->session.document().serialized()==expected,
                "Rollback dimension Redo changed its accepted definition");
        }
        auto full=state->session.document();
        full.set_history_cursor(full.history_order.size());
        const auto expected=workspace::calculate_part_with_resolved_references(kernel,full);
        static_cast<void>(workspace::set_body_history_cursor(rollback,kernel,doc.document_id,
            doc.body_history.find(body_id)->entries.size(),body_id));
        require(state->session.calculated_boundaries().size()==bodies.size()&&
                state->session.calculated_boundaries().back().calculation_errors.empty(),
            "Advancing the history cursor did not evaluate deferred material");
        require(state->session.document().serialized()==full.serialized(),
            "Advancing the cursor changed resolved references");
        require(document::serialize_viewer_reference_geometry(
                state->session.calculated_boundaries().back().mesh.original_references)==
            document::serialize_viewer_reference_geometry(expected.back().mesh.original_references),
            "Advancing the cursor changed exact reference geometry");
    }
    document::DocumentSession session(doc,bodies);
    for(double width:{25.,20.,28.}) {
        auto changed=session.document();
        require(changed.sketches.front().set_dimension_value(source_dimension,width),"Source dimension edit failed");
        auto baseline=changed;
        const auto before_count=kernel::history_operation_calculation_count.load();
        auto expected=workspace::calculate_part_with_resolved_references(kernel,baseline,&session.calculated_boundaries());
        const auto baseline_count=kernel::history_operation_calculation_count.load()-before_count;
        workspace::PartState inline_state{document::DocumentSession(
            session.document(),session.calculated_boundaries())};
        const auto inline_count=kernel::history_operation_calculation_count.load();
        workspace::commit_part_parameter_edit(inline_state,kernel,changed,
            changed.sketches.front().id,false);
        require(kernel::history_operation_calculation_count.load()-inline_count==changed.history.size(),
            "Inline Sketch dimension did not schedule its owning feature once");
        require(inline_state.session.document().serialized()==baseline.serialized(),
            "Inline Sketch dimension changed resolved definitions");
        require(document::serialize_viewer_reference_geometry(
                inline_state.session.calculated_boundaries().back().mesh.original_references)==
            document::serialize_viewer_reference_geometry(expected.back().mesh.original_references),
            "Inline Sketch dimension changed exact geometry or reference identities");
        require(inline_state.session.undo()&&
                inline_state.session.document().serialized()==session.document().serialized(),
            "Inline dimension Undo changed its original definition");
        require(inline_state.session.redo()&&
                inline_state.session.document().serialized()==baseline.serialized(),
            "Inline dimension Redo changed its accepted definition");
        const auto inline_file=directory/"inline-sketch-chain.prtz";
        inline_state.session.document().save(inline_file,inline_state.session.calculated_boundaries());
        require(document::PartDocument::load(inline_file).serialized()==baseline.serialized(),
            "Inline dimension changed after native reopening");
        workspace::PartCalculationPolicy policy;
        policy.edited_document_id=changed.document_id;policy.edited_history_limit=0;
        const auto ordered_count=kernel::history_operation_calculation_count.load();
        auto actual=workspace::calculate_part_with_resolved_references(kernel,changed,&session.calculated_boundaries(),policy);
        require(actual.back().calculation_errors.empty(),"Ordered Sketch input calculation failed");
        const auto& mirror_ref=changed.history.back().derived_copy.reference;
        const kernel::HistoryReferenceIdentity mirror_identity{
            mirror_ref.owner_id,mirror_ref.semantic_key,mirror_ref.instance_path};
        require(actual[actual.size()-2].history_reference_coverage.contains(mirror_identity)!=own_origin,
            "Origin demand did not distinguish authored self-reference from another feature");
        require(kernel::history_operation_calculation_count.load()-ordered_count<baseline_count,
            "Dependent Sketch chain still recalculated downstream material");
        require(kernel::history_operation_calculation_count.load()-ordered_count==changed.history.size(),
            "Planned copy source made an already calculated prefix run again");
        require(changed.serialized()==baseline.serialized(),"Ordered Sketch inputs changed native definitions");
        require(document::serialize_viewer_reference_geometry(actual.back().mesh.original_references)==
            document::serialize_viewer_reference_geometry(expected.back().mesh.original_references),
            "Ordered Sketch inputs changed exact geometry or reference identities");
        auto measured=actual.back();kernel.ensure_body_properties(measured);
        near(measured.volume,width*20*20+16*30);
        for(std::size_t row=1;row<changed.sketches.size();++row) {
            const auto& sketch=changed.sketches[row];
            near(std::ranges::max(sketch.points,{},&sketcher::SketchPoint::x).x,width-10);
            near(std::ranges::min(sketch.points,{},&sketcher::SketchPoint::x).x,width-14);
            near(std::ranges::max(sketch.points,{},&sketcher::SketchPoint::y).y,10);
            near(std::ranges::min(sketch.points,{},&sketcher::SketchPoint::y).y,6);
            require(sketch.external_references.front().source_semantic_key==session.document().sketches[row].external_references.front().source_semantic_key,
                "Dependent projection changed its source identity");
            auto dragged=sketch;
            const auto anchor=std::ranges::max(dragged.points,{},[](const auto& p){return p.x+p.y;}).id;
            static_cast<void>(dragged.move_point(anchor,100,100));
            require(dragged.points==sketch.points,"Fully constrained dependent profile escaped its constraints");
        }
        const auto before=session.document().serialized(),after=changed.serialized();
        session.commit(std::move(changed),std::move(actual));
        require(session.undo()&&session.document().serialized()==before,"Sketch chain Undo changed references");
        require(session.redo()&&session.document().serialized()==after,"Sketch chain Redo changed references");
        const auto file=directory/"sketch-chain.prtz";
        session.document().save(file,session.calculated_boundaries());
        require(document::PartDocument::load(file).serialized()==after,"Sketch chain changed after reopening");
    }
}
}
int main() {
    try {
        const auto parent=std::filesystem::canonical(std::filesystem::temp_directory_path());
        const auto directory=parent/("zima-edited-placement-"+document::PartDocument::create_default().document_id);
        std::filesystem::create_directory(directory);
        if(std::getenv("ZIMA_TEST_CURSOR_ONLY")){verify_cursor_reference_validation(directory);verify_cursor_treatment(directory);return 0;}
        if(std::getenv("ZIMA_TEST_DEPENDENCY_ONLY")){verify_dependency_batches(directory);return 0;}
        for(const auto rotation:{0.,35.})for(const bool flip:{false,true})verify(rotation,flip,directory);
        verify_origin_planes();
        for(bool locked:{false,true})for(bool own_origin:{false,true})
            verify_sketch_chain(locked,own_origin,directory);
        require(std::filesystem::canonical(directory).parent_path()==parent,"Unexpected temporary directory");
        verify_cursor_reference_validation(directory);
        verify_cursor_treatment(directory);
        verify_cursor_treatment(directory,document::EdgeTreatmentParameters::CalculationMethod::Occt);
        verify_dependency_batches(directory);
        std::filesystem::remove_all(directory);
        std::cout<<"Edited placement calculation scheduling passed\n";
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
