#include "profile_command_fixture.hpp"
#include "profile_solid_fixture.hpp"
#include "failed_history_measurement_fixture.hpp"
#include <zima/command_host/host.hpp>
#include <zima/workspace/body_properties_edits.hpp>
#include <zima/workspace/body_operations.hpp>
#include <zima/workspace/measurement_operations.hpp>
#include <zima/workspace/model_calculation.hpp>
#include <zima/workspace/save_properties.hpp>
#include <zima/document/viewer_packet_json.hpp>
#include <zima/document/physical_properties.hpp>
#include <zima/document/body_origin_attachment.hpp>
#include <zima/assembly/physical_properties.hpp>
#include <zima/kernel/stable_id.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <iostream>
#include <BRepTools.hxx>
#include <BRep_Builder.hxx>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <sstream>
using namespace zima;
using commands::Json;
namespace {
void check(bool condition,const char* message){if(!condition)throw std::runtime_error(message);}
void near(double value,double expected,const char* message){if(std::abs(value-expected)>1e-7*std::max(1.0,std::abs(expected)))throw std::runtime_error(std::string(message)+": "+std::to_string(value)+" != "+std::to_string(expected));}
Json run(command_host::Host& host,const char* name,Json args=Json::object()) {
    auto result=host.execute({{"command",name},{"arguments",args}});if(!result.ok)throw std::runtime_error(std::string(name)+": "+result.message);return result.data;
}
void geometry(const kernel::OcctKernel& kernel) {
    zima::test::ProfilePrism box{10,8,6};const auto bodies=kernel.evaluate_history({{"block",box}});const auto& b=bodies.back();
    check(b.volume_integrals.has_value(),"Kernel omitted volume integrals");const auto& p=*b.volume_integrals;
    near(b.volume,480,"block volume");near(p.centroid.x,5,"centroid x");near(p.centroid.y,4,"centroid y");near(p.centroid.z,3,"centroid z");
    near(p.inertia[0],4000,"Ixx");near(p.inertia[4],5440,"Iyy");near(p.inertia[8],6560,"Izz");near(p.inertia[1],0,"Ixy");
    const auto rotated=kernel::inertia_rotate(p.inertia,kernel::inertia_frame({0,0,90}),true);
    near(rotated[0],5440,"rotated Ixx");near(rotated[4],4000,"rotated Iyy");
    const auto packet=document::load_body_result(document::serialize_body_result(b));check(packet.volume_integrals==b.volume_integrals,"Native packet lost exact integrals");
    const auto mirror=kernel.mirror_body(b,{{0,0,0},{1,0,0}},"mirror");near(mirror.volume_integrals->centroid.x,-5,"mirror centroid");near(mirror.volume_integrals->inertia[4],5440,"mirror inertia");
    auto angled=box;angled.rotation_degrees={0,0,45};angled.translation={10,20,30};
    const auto rotated_body=kernel.evaluate_history({{"rotated",angled}}).back();
    near(rotated_body.volume_integrals->inertia[1],-720,"physical off-diagonal inertia");
    const auto reflected=kernel.mirror_body(rotated_body,{{0,0,0},{1,0,0}},"reflected");
    near(reflected.volume_integrals->inertia[1],720,"reflection changed tensor sign incorrectly");
    kernel::PatternRequest pattern;pattern.linear[0].count=3;pattern.linear[0].spacing=20;
    const auto copies=kernel.pattern_body(b,pattern,"copies");near(copies.volume,960,"pattern volume");
    near(copies.volume_integrals->centroid.x,35,"pattern centroid");near(copies.volume_integrals->inertia[4],2*5440+960*100,"pattern parallel axes");
    zima::test::ProfilePrism cutter{2,8,6};cutter.translation={8,0,0};
    const auto cut=kernel.evaluate_history({{"block",box},{"cut",cutter,kernel::BooleanOperation::Subtract}}).back();
    near(cut.volume,384,"cut volume");near(cut.volume_integrals->centroid.x,4,"cut centroid");near(cut.volume_integrals->inertia[8],384*(64+64)/12.,"cut inertia");
}

void deferred_analysis(const kernel::OcctKernel& kernel) {
    using E=kernel::ExtrusionRequest;
    auto request=zima::test::rectangular_request(10,8,6);
    const std::vector<kernel::HistoryOperation> analytic_operations{{"pending-analytic-box",request}};
    const auto analytic_complete=kernel.evaluate_history(analytic_operations).back();
    kernel::BodyResult analytic_pending;
    {
        kernel::AggregatePropertyScope scope(kernel::AggregatePropertyDemand::Deferred);
        analytic_pending=kernel.evaluate_history(analytic_operations).back();
    }
    check(!analytic_pending.physical_properties_current&&analytic_pending.has_solid()&&
            !analytic_pending.volume_integrals&&!analytic_pending.surface_centroid,
        "Analytic aggregate analysis was not deferred or lost solid classification");
    const auto analytic_shape=analytic_pending.kernel_shape.get();
    const auto analytic_faces=analytic_pending.mesh.triangle_references;
    kernel::OcctKernel analytic_worker;analytic_worker.ensure_body_properties(analytic_pending);
    check(analytic_pending.physical_properties_current&&
            analytic_pending.kernel_shape.get()==analytic_shape&&
            analytic_pending.mesh.triangle_references==analytic_faces,
        "Deferred analytic analysis changed geometry or identity");
    near(analytic_pending.volume,analytic_complete.volume,"Deferred analytic volume");
    near(analytic_pending.surface_area,analytic_complete.surface_area,"Deferred analytic area");
    for(int i=0;i<9;++i)near(analytic_pending.volume_integrals->inertia[i],
        analytic_complete.volume_integrals->inertia[i],"Deferred analytic tensor");
    E::BSplineCurve bottom;bottom.start={0,0,0};bottom.end={10,0,0};
    bottom.control_points={{0,0,0},{5,0,0},{10,0,0}};bottom.degree=2;
    request.outer_profile=E::CurvedProfile{{bottom,E::LineCurve{{10,0,0},{10,8,0}},
        E::LineCurve{{10,8,0},{0,8,0}},E::LineCurve{{0,8,0},{0,0,0}}}};
    const std::vector<kernel::HistoryOperation> operations{{"pending-box",request}};
    const auto complete=kernel.evaluate_history(operations).back();
    kernel::BodyResult pending;
    {
        kernel::AggregatePropertyScope scope(kernel::AggregatePropertyDemand::Deferred);
        pending=kernel.evaluate_history(operations).back();
    }
    check(!pending.physical_properties_current&&pending.has_solid()&&!pending.volume_integrals&&!pending.surface_centroid,
        "Adaptive analysis was not deferred or lost solid classification");
    const auto packet=document::serialize_body_result(pending);
    check(packet.at("volume").at("pending")==true&&packet.at("surface_area").is_null(),"Pending analysis serialized a false zero");
    auto restored=document::load_body_result(packet);
    check(!restored.physical_properties_current&&restored.has_solid(),"Native cache lost pending analysis");
    auto doc=document::PartDocument::create_default();
    const auto values=document::physical_values(doc,{restored});
    check(!values.contains("model.volume")&&!values.contains("model.area")&&!values.contains("model.mass"),"Pending analysis exposed false physical values");
    const auto solid=restored.kernel_shape.get();
    const auto faces=restored.mesh.triangle_references;
    kernel::OcctKernel reopened;reopened.ensure_body_properties(restored);
    check(restored.physical_properties_current&&restored.kernel_shape.get()==solid&&restored.mesh.triangle_references==faces,
        "Explicit analysis changed geometry or identity");
    near(restored.volume,complete.volume,"Deferred volume");near(restored.surface_area,complete.surface_area,"Deferred area");
    for(int i=0;i<9;++i)near(restored.volume_integrals->inertia[i],complete.volume_integrals->inertia[i],"Deferred tensor");
    check(document::load_body_result(document::serialize_body_result(restored)).physical_properties_current,"Completed analysis remained pending after save/reopen");
    const auto before=document::serialize_body_result(restored);reopened.ensure_body_properties(restored);
    check(document::serialize_body_result(restored)==before,"Repeated analysis modified a current packet");
    {
        std::vector<kernel::BodyPropertyAnalysis> analysis;
        auto first=pending;const auto count=kernel::body_property_integration_count.load();
        reopened.ensure_body_properties(first,analysis);
        auto alias=pending;alias.source_fingerprint+="/independent-reference-owner";
        reopened.ensure_body_properties(alias,analysis);
        check(kernel::body_property_integration_count.load()==count+1&&
            alias.volume_integrals==first.volume_integrals&&alias.volume==first.volume&&
            alias.surface_area==first.surface_area&&alias.source_fingerprint!=first.source_fingerprint,
            "Identical physical input was integrated twice or lost its own reference key");
        auto placed=pending;placed.source_fingerprint+="/translated";
        placed.kernel_placements.push_back({{50,0,0},{}});
        reopened.ensure_body_properties(placed,analysis);
        check(kernel::body_property_integration_count.load()==count+1,
            "Rigid placement unnecessarily repeated native integration");
        near(placed.volume_integrals->centroid.x,first.volume_integrals->centroid.x+50,
            "Placed physical centroid");
        const auto compare_placed=[&](const kernel::BodyResult& seed,
                const kernel::BodyResult& target) {
            std::vector<kernel::BodyPropertyAnalysis> memo;
            auto analyzed=seed;reopened.ensure_body_properties(analyzed,memo);
            auto expected=target;reopened.ensure_body_properties(expected);
            auto actual=target;const auto integrations=kernel::body_property_integration_count.load();
            reopened.ensure_body_properties(actual,memo);
            check(kernel::body_property_integration_count.load()==integrations,
                "Equivalent rigidly placed native geometry was reintegrated");
            near(actual.volume,expected.volume,"Shared placed volume");
            near(actual.surface_area,expected.surface_area,"Shared placed area");
            const auto point=[&](kernel::Vec3 a,kernel::Vec3 b,const char* label) {
                near(a.x,b.x,label);near(a.y,b.y,label);near(a.z,b.z,label);
            };
            point(actual.volume_integrals->centroid,expected.volume_integrals->centroid,"Shared placed volume centroid");
            point(*actual.surface_centroid,*expected.surface_centroid,"Shared placed surface centroid");
            for(int i=0;i<9;++i)near(actual.volume_integrals->inertia[i],
                expected.volume_integrals->inertia[i],"Shared placed inertia");
            check(actual.kernel_shape==target.kernel_shape&&actual.kernel_placements==target.kernel_placements&&
                actual.source_fingerprint==target.source_fingerprint,
                "Physical analysis changed an authored rigid placement or identity");
        };
        auto rotated=pending;rotated.kernel_placements={{{17,-23,31},{19,-31,47}}};
        auto chained=pending;chained.kernel_placements={{{31,8,-11},{13,29,-41}},{{-7,50,3},{-17,61,9}}};
        compare_placed(pending,rotated);
        compare_placed(rotated,pending);
        compare_placed(rotated,chained);
        const auto mode_count=kernel::body_property_integration_count.load();
        auto surface_mode=pending;surface_mode.source_fingerprint+="/surface-mode";
        auto bindings=surface_mode.kernel_faces.get();
        check(!bindings.empty(),"Physical input fixture has no face bindings");
        bindings.front().reference.surface_result=true;surface_mode.kernel_faces=std::move(bindings);
        reopened.ensure_body_properties(surface_mode,analysis);
        check(kernel::body_property_integration_count.load()==mode_count+1,
            "Different surface integration mode reused an incompatible analysis");
    }
    auto mixed=operations;mixed.front().body.id="material";
    kernel::BoundarySurfaceRequest surface;surface.region_id="surface-region";
    const std::array<kernel::Vec3,4> corners{{{0,0,0},{10,0,0},{10,8,0},{0,8,0}}};
    for(std::size_t i=0;i<corners.size();++i) {
        auto& edge=surface.boundaries[i];surface.source_owners[i]="surface-edge-"+std::to_string(i);
        edge.outer_profile=E::CurvedProfile{{E::LineCurve{corners[i],corners[(i+1)%4]}}};
        edge.outer_edge_source_ids={"curve"};edge.outer_vertex_source_ids={"start"};edge.open_profile_end_id="end";edge.direction={0,0,1};
    }
    mixed.push_back({"skin",surface});mixed.back().body.id="surface";
    const auto mixed_complete=kernel.evaluate_history(mixed).back();kernel::BodyResult mixed_pending;
    {kernel::AggregatePropertyScope demand(kernel::AggregatePropertyDemand::Deferred);mixed_pending=kernel.evaluate_history(mixed).back();}
    check(!mixed_pending.physical_properties_current,"Mixed Body analysis was not deferred");
    const auto mixed_archive=mixed_pending.kernel_shape.get();const auto mixed_faces=mixed_pending.mesh.triangle_references;
    reopened.ensure_body_properties(mixed_pending);
    near(mixed_pending.volume,mixed_complete.volume,"Mixed solid/surface volume");
    near(mixed_pending.surface_area,mixed_complete.surface_area,"Mixed solid/surface area");
    for(int i=0;i<9;++i)near(mixed_pending.volume_integrals->inertia[i],mixed_complete.volume_integrals->inertia[i],"Mixed tensor");
    check(mixed_pending.kernel_shape.get()==mixed_archive&&mixed_pending.mesh.triangle_references==mixed_faces,
        "Compound analysis changed mixed Body geometry or identity");
    kernel::AggregatePropertyScope scope(kernel::AggregatePropertyDemand::Deferred);
    auto changed=operations;std::get<E>(changed.front().primitive).direction={0,0,12};
    auto edited=kernel.evaluate_history_incremental(changed,{pending}).back();
    check(!edited.physical_properties_current&&edited.source_fingerprint!=pending.source_fingerprint,"Changed geometry reused stale analysis");
    reopened.ensure_body_properties(edited);near(edited.volume,960,"Changed deferred volume");
}

void deferred_assembly(const kernel::OcctKernel& kernel,const std::filesystem::path& directory) {
    auto doc=document::PartDocument::create_default();
    doc.relations="mass = model.mass\n";
    auto sketch=sketcher::Sketch::create_default();
    static_cast<void>(sketch.add_bspline({{0,0},{5,0},{10,0}},2));
    static_cast<void>(sketch.add_segment(10,0,10,8));static_cast<void>(sketch.add_segment(10,8,0,8));
    static_cast<void>(sketch.add_segment(0,8,0,0));
    auto feature=document::PartDocument::create_extrusion_container(sketch.id);
    sketch.owner_container_id=feature.id;feature.extrusion.length_forward=6;
    doc.history={feature};doc.sketches={sketch};document::BodyHistoryGraph graph;
    static_cast<void>(document::create_origin_bound_body(graph,doc.document_id,"Analysis source"));
    graph.insert({document::PartHistoryKind::Feature,feature.id});doc.set_body_history(graph);doc.resolve_constructions();
    doc.physical_parameters["MASS_DENSITY"]="7850";doc.physical_parameter_units["MASS_DENSITY"]="kg/m^3";
    auto calculated=workspace::calculate_part_with_resolved_references(kernel,doc);
    check(!calculated.back().physical_properties_current&&calculated.back().has_solid(),"Native adaptive Part did not defer analysis");
    {
        auto recorded=doc;document::BodyProperties row;
        auto placed=*recorded.body_history.find(recorded.body_history.active_body_id());
        placed.scope.placement.x=37;placed.scope.placement.y=-19;
        placed.scope.placement.rotation_z=placed.scope.placement.absolute_rotation_z=43;
        recorded.body_history.update_body(placed);
        row.id=kernel::make_stable_id();row.name="Deferred centroid";
        row.body_id=recorded.body_history.active_body_id();row.after_object_id=feature.id;
        recorded.body_properties={row};
        auto deferred=workspace::calculate_part_with_resolved_references(kernel,recorded,&calculated);
        check(!deferred.back().physical_properties_current,
            "Unreferenced centroid forced exact analysis into geometry calculation");
        const auto geometry_packet=document::serialize_body_result(deferred.back());
        const auto integrations=kernel::body_property_integration_count.load();
        check(workspace::complete_part_physical_analysis(kernel,recorded,deferred),
            "Private background analysis did not complete pending properties");
        check(kernel::body_property_integration_count.load()==integrations+1,
            "Final Body and its measurement integrated the same exact input twice");
        check(deferred.back().physical_properties_current&&recorded.body_properties.front().integrals&&
            recorded.body_properties.front().error.empty(),
            "Background analysis did not publish the exact centroid record");
        near(recorded.body_properties.front().volume,480,"Shared measurement volume");
        const auto completed_packet=document::serialize_body_result(deferred.back());
        check(!workspace::complete_part_physical_analysis(kernel,recorded,deferred)&&
            kernel::body_property_integration_count.load()==integrations+1&&
            document::serialize_body_result(deferred.back())==completed_packet,
            "Unchanged completed analysis recalculated or changed its packet");
        const auto saved_path=directory/"shared-measurement.prtz";recorded.save(saved_path,deferred);
        std::vector<kernel::BodyResult> saved_boundaries;
        auto saved_document=document::PartDocument::load(saved_path,&saved_boundaries);
        check(!workspace::complete_part_physical_analysis(kernel,saved_document,saved_boundaries)&&
            kernel::body_property_integration_count.load()==integrations+1,
            "Reopening completed physical analysis recalculated the same input");
        auto edited=recorded;edited.history.front().extrusion.length_forward=12;
        auto edited_boundaries=workspace::calculate_part_with_resolved_references(kernel,edited,&deferred);
        const auto edited_count=kernel::body_property_integration_count.load();
        check(workspace::complete_part_physical_analysis(kernel,edited,edited_boundaries)&&
            kernel::body_property_integration_count.load()==edited_count+1,
            "Changed source did not calculate exactly one new physical analysis");
        near(edited_boundaries.back().volume,960,"Changed source final volume");
        near(edited.body_properties.front().volume,960,"Changed source measured volume");
        check(document::serialize_body_result(deferred.back())==completed_packet,
            "Analyzing changed geometry modified the retained source snapshot");
        auto analyzed_packet=document::serialize_body_result(deferred.back());
        const auto erase_analysis=[&](const auto& self,nlohmann::json& value)->void {
            if(value.is_object()) {
                for(const auto* field:{"volume","surface_area","volume_integrals","surface_centroid","solid_present"})value.erase(field);
                for(auto& child:value.items())self(self,child.value());
            }else if(value.is_array())for(auto& child:value)self(self,child);
        };
        auto geometry_only=geometry_packet;erase_analysis(erase_analysis,geometry_only);
        erase_analysis(erase_analysis,analyzed_packet);
        check(analyzed_packet==geometry_only,
            "Background centroid analysis changed geometry or stable references");
    }
    {
        auto historical=doc;
        auto suppressed=document::PartDocument::create_fillet_container({calculated.back().mesh.edges.front().reference});
        suppressed.suppressed=true;historical.insert_history_entry(document::PartHistoryKind::Feature,suppressed.id);historical.history.push_back(suppressed);
        const auto history=workspace::calculate_part_with_resolved_references(kernel,historical);
        const auto path=directory/"historical-analysis.prtz";historical.save(path,history);
        std::vector<kernel::BodyResult> cached;auto reopened=document::PartDocument::load(path,&cached);
        workspace::Workspace inspection;inspection.add_part(reopened,cached,path);inspection.activate(reopened.document_id);
        kernel::OcctKernel fresh;
        // Enter the historical boundary through the user command's lifecycle:
        // compact native caches materialize here, before inspection starts.
        static_cast<void>(workspace::set_body_history_cursor(inspection,fresh,reopened.document_id,1,
            reopened.body_history.bodies().front().scope.id));
        const auto before=inspection.open_part(reopened.document_id)->session.document().serialized();
        const auto revision=inspection.open_part(reopened.document_id)->session.revision();
        const auto dirty=inspection.open_part(reopened.document_id)->session.is_dirty();
        auto draft=workspace::prepare_body_properties_edit(inspection,reopened.document_id);
        workspace::calculate_body_properties(inspection,fresh,reopened.document_id,draft.initial);
        draft=workspace::prepare_body_properties_edit(inspection,reopened.document_id);
        near(draft.initial.volume,480,"Native historical analysis");
        check(draft.initial.error.empty()&&inspection.open_part(reopened.document_id)->session.revision()==revision&&
            inspection.open_part(reopened.document_id)->session.is_dirty()==dirty&&
            inspection.open_part(reopened.document_id)->session.document().serialized()==before,
            "Native inspector regenerated geometry or changed authored history");
    }
    auto incomplete=calculated.back();incomplete.kernel_compound_bodies.clear();
    bool rejected=false;try{kernel.ensure_body_properties(incomplete);}catch(const std::invalid_argument&){rejected=true;}
    check(rejected&&!incomplete.physical_properties_current,"Missing analysis solids were reported as an empty measured body");
    auto partially_analyzed=calculated;kernel.ensure_body_properties(partially_analyzed.back());
    const auto completed=kernel.evaluate_history_incremental(doc.kernel_operations(),partially_analyzed);
    check(completed.back().physical_properties_current&&completed.back().source_fingerprint==calculated.back().source_fingerprint,
        "Current geometry cache bypassed requested analysis");
    for(const auto* bodies:{&completed.back().body_inputs,&completed.back().body_outputs})for(const auto& [body,value]:*bodies)
        check(value->physical_properties_current,"Graph cache left requested Body analysis pending");
    for(const auto& [body,values]:completed.back().body_boundaries)
        check(values.back().physical_properties_current,"Graph cache left requested local analysis pending");
    const auto repeated=kernel.evaluate_history_incremental(doc.kernel_operations(),completed);
    for(const auto& [body,values]:completed.back().body_boundaries)
        check(values.shares_with(repeated.back().body_boundaries.at(body)),"Completed analysis copied unchanged local history");
    doc.save(directory/"analysis-source.prtz",calculated);
    workspace::Workspace live;live.add_part(doc,calculated,directory/"analysis-source.prtz");
    auto child=assembly::AssemblyDocument::create_default();live.add_assembly(child,directory/"analysis-child.asmz");
    static_cast<void>(live.insert_open_part(child.document_id,doc.document_id,"Adaptive source"));
    auto root=assembly::AssemblyDocument::create_default();root.relations="mass = model.mass\n";
    live.add_assembly(root,directory/"analysis-root.asmz");
    static_cast<void>(live.insert_open_assembly(root.document_id,child.document_id,"Nested source"));
    const auto placement=live.open_assembly(root.document_id)->session.document().components.front().placement;
    const auto original=live.open_part(doc.document_id)->session.calculated_boundaries().back();
    check(!assembly::physical_values(live.open_assembly(root.document_id)->session.document()).contains("model.mass"),"Pending nested source exposed fake mass");
    workspace::regenerate_assembly(live,kernel,root.document_id);
    check(!assembly::physical_values(live.open_assembly(root.document_id)->session.document()).contains("model.mass"),
        "Assembly regeneration blocked on deferred source mass");
    const auto revision=live.open_assembly(root.document_id)->session.revision();
    const auto child_revision=live.open_assembly(child.document_id)->session.revision();
    const auto part_revision=live.open_part(doc.document_id)->session.revision();
    auto analyzed=live.open_assembly(root.document_id)->session.document();
    check(workspace::refresh_save_properties(analyzed,live,directory/"analysis-root.asmz"),
        "Private Assembly analysis did not complete pending sources");
    live.open_assembly(root.document_id)->session.update_source_geometry(std::move(analyzed));
    const auto values=assembly::physical_values(live.open_assembly(root.document_id)->session.document());
    near(values.at("model.volume"),480,"Nested explicit volume");near(values.at("model.mass"),480*7.85e-6,"Nested explicit mass");
    check(live.open_assembly(root.document_id)->session.revision()==revision&&
        live.open_assembly(child.document_id)->session.revision()==child_revision&&
        live.open_part(doc.document_id)->session.revision()==part_revision,"Analysis-only regeneration created an Undo transaction");
    check(live.open_assembly(root.document_id)->session.document().components.front().placement==placement,"Analysis repositioned an Assembly component");
    const auto& after=live.open_part(doc.document_id)->session.calculated_boundaries().back();
    check(after.kernel_shape==original.kernel_shape&&after.mesh.vertices==original.mesh.vertices&&
        after.mesh.triangle_references==original.mesh.triangle_references,"Analysis changed source geometry or identity");
}
void regeneration_reuses_analysis(const kernel::OcctKernel& kernel) {
    auto doc=document::PartDocument::create_default();
    auto sketch=sketcher::Sketch::create_default();
    static_cast<void>(sketch.add_bspline({{0,0},{5,0},{10,0}},2));
    static_cast<void>(sketch.add_segment(10,0,10,8));
    static_cast<void>(sketch.add_segment(10,8,0,8));
    static_cast<void>(sketch.add_segment(0,8,0,0));
    auto feature=document::PartDocument::create_extrusion_container(sketch.id);
    sketch.owner_container_id=feature.id;feature.extrusion.length_forward=6;
    doc.history={feature};doc.sketches={sketch};
    document::BodyHistoryGraph graph;
    static_cast<void>(document::create_origin_bound_body(graph,doc.document_id,"Regeneration source"));
    graph.insert({document::PartHistoryKind::Feature,feature.id});doc.set_body_history(graph);
    doc.resolve_constructions();doc.relations="mass = model.mass\n";
    doc.physical_parameters["MASS_DENSITY"]="7850";
    doc.physical_parameter_units["MASS_DENSITY"]="kg/m^3";
    auto calculated=workspace::calculate_part_with_resolved_references(kernel,doc);
    check(!calculated.back().physical_properties_current,"Regeneration fixture was already analyzed");
    const auto original_shape=calculated.back().kernel_shape;
    const auto original_faces=calculated.back().mesh.triangle_references;
    workspace::Workspace live;live.add_part(doc,calculated);live.activate(doc.document_id);
    const auto integrations=kernel::body_property_integration_count.load();
    const auto operations=kernel::history_operation_calculation_count.load();
    workspace::regenerate_part(live,kernel,doc.document_id);
    check(kernel::body_property_integration_count.load()==integrations+1,
        "Regenerate integrated unchanged input and output geometry twice");
    check(kernel::history_operation_calculation_count.load()==operations,
        "Analysis-only Regenerate replayed modeling history");
    const auto* part=live.open_part(doc.document_id);
    const auto& result=part->session.calculated_boundaries().back();
    near(result.volume,480,"Regenerated analysis volume");
    near(result.volume_integrals->inertia[4],5440,"Regenerated analysis inertia");
    check(result.kernel_shape==original_shape&&result.mesh.triangle_references==original_faces,
        "Regenerated analysis changed geometry or reference identities");
    const auto revision=part->session.revision();
    workspace::regenerate_part(live,kernel,doc.document_id);
    check(kernel::body_property_integration_count.load()==integrations+1&&
            live.open_part(doc.document_id)->session.revision()==revision,
        "Repeated unchanged Regenerate repeated analysis or created Undo");
    auto changed=live.open_part(doc.document_id)->session.document();
    changed.history.front().extrusion.length_forward=12;
    live.open_part(doc.document_id)->session.commit(changed,
        live.open_part(doc.document_id)->session.calculated_boundaries());
    workspace::regenerate_part(live,kernel,doc.document_id);
    const auto& updated=live.open_part(doc.document_id)->session.calculated_boundaries().back();
    check(kernel::body_property_integration_count.load()==integrations+2,
        "Changed Regenerate did not analyze exactly its new geometry");
    near(updated.volume,960,"Changed regenerated volume");
    near(document::physical_values(live.open_part(doc.document_id)->session.document(),
        live.open_part(doc.document_id)->session.calculated_boundaries()).at("model.mass"),
        960*7.85e-6,"Changed regenerated physical mass");
}

void sheet_integrals(const kernel::OcctKernel& kernel) {
    auto doc=document::PartDocument::create_default();
    auto bend=document::PartDocument::create_sketch_container();bend.feature_kind=document::FeatureKind::Bend;
    auto sketch=sketcher::Sketch::create_default();sketch.owner_container_id=bend.id;
    static_cast<void>(sketch.add_segment(0,0,40,0));bend.bend.sketch_id=sketch.id;
    bend.bend.thickness_override=true;bend.bend.thickness=2;
    bend.bend.radius_follows_thickness=false;bend.bend.radius=8;
    for(double angle:{30.,90.,180.}) {
        bend.bend.angle_degrees=angle;doc.history={bend};doc.sketches={sketch};doc.resolve_constructions();
        auto operations=doc.kernel_operations();
        operations.push_back({"unfold-inertia",kernel::SheetStateRequest{true,true,{}}});
        operations.push_back({"restore-inertia",kernel::SheetStateRequest{false,true,{}}});
        const auto results=kernel.evaluate_history(operations);
        for(const auto& result:results) {
            check(result.calculation_errors.empty()&&result.volume_integrals.has_value(),"Sheet inertia unavailable");
            TopoDS_Shape shape;BRep_Builder builder;std::istringstream input(result.kernel_shape);
            // Only the final boundary stores BRep; calculate each input prefix
            // independently below to compare the two integration algorithms.
            const auto index=&result-results.data();
            auto prefix=operations;prefix.resize(index+1);const auto actual=kernel.evaluate_history(prefix).back();
            std::istringstream native(actual.kernel_shape);BRepTools::Read(shape,native,builder);
            GProp_GProps expected;const auto error=BRepGProp::VolumePropertiesGK(shape,expected,1e-12,false,true,true,true);
            check(std::isfinite(error)&&error>=0,"Independent sheet inertia integration failed");
            const auto center=expected.CentreOfMass();const auto tensor=expected.MatrixOfInertia();
            near(result.volume,std::abs(expected.Mass()),"Sheet volume");
            near(result.volume_integrals->centroid.x,center.X(),"Sheet centroid X");
            near(result.volume_integrals->centroid.y,center.Y(),"Sheet centroid Y");
            near(result.volume_integrals->centroid.z,center.Z(),"Sheet centroid Z");
            for(int i=0;i<3;++i)for(int j=0;j<3;++j)
                near(result.volume_integrals->inertia[3*i+j],tensor.Value(i+1,j+1),"Sheet central tensor");
            const auto saved=document::load_body_result(document::serialize_body_result(result));
            check(saved.volume_integrals==result.volume_integrals,"Sheet native cache lost inertia");
        }
    }
    // A polynomial extrusion surface uses the same adaptive path as a rational
    // sheet face, while its exact box tensor supplies an analytical oracle.
    using E=kernel::ExtrusionRequest;auto request=zima::test::rectangular_request(10,8,6);
    E::BSplineCurve bottom;bottom.start={0,0,0};bottom.end={10,0,0};bottom.control_points={{0,0,0},{5,0,0},{10,0,0}};bottom.degree=2;
    request.outer_profile=E::CurvedProfile{{bottom,E::LineCurve{{10,0,0},{10,8,0}},E::LineCurve{{10,8,0},{0,8,0}},E::LineCurve{{0,8,0},{0,0,0}}}};
    const auto spline=kernel.evaluate_history({{"spline-box",request}}).back();
    check(spline.volume_integrals.has_value(),"Adaptive box inertia missing");
    near(spline.volume_integrals->centroid.x,5,"Adaptive box centroid");
    near(spline.volume_integrals->inertia[0],4000,"Adaptive box Ixx");
    near(spline.volume_integrals->inertia[4],5440,"Adaptive box Iyy");
    near(spline.volume_integrals->inertia[8],6560,"Adaptive box Izz");
}
void workflow(const kernel::OcctKernel& kernel,std::filesystem::path dir) {
    workspace::Workspace live;command_host::Options options;
    options.settings=[]{return command_host::Settings{{std::filesystem::absolute("config/templates"),"START_PART_mm.prtz","START_ASSEMBLY_mm.asmz","Body"},{}};};
    command_host::Host host(live,kernel,dir,options);
    run(host,"new",{{"type","part"},{"name","mass-model"}});const auto id=live.active_document_id();
    check(!host.execute({{"command","body_properties.create"},{"arguments",Json::object()}}).ok,"Empty model accepted body properties");
    const auto box=zima::test::rectangular_commands([&](const char* n,commands::Json a){return run(host,n,std::move(a));},{{"length_mm","10"},{"width_mm","8"},{"height_mm","6"}}).at("container").get<std::string>();
    auto* part=live.open_part(id);const auto body=part->session.document().body_history.active_body_id();
    auto doc=part->session.document();doc.physical_parameters["MASS_DENSITY"]="7850";doc.physical_parameter_units["MASS_DENSITY"]="kg/m^3";
    part->session.commit(doc,part->session.calculated_boundaries());
    const auto shape=part->session.calculated_boundaries().back().kernel_shape;
    auto row=run(host,"body_properties.create",{{"name","Before cut"}});const auto object=row.at("object").get<std::string>();
    check(row["body_id"]==body&&row["after_object_id"]==box,"Creation lost history position");near(row["volume_mm3"],480,"saved volume");
    const auto centroid_plane=[&] {
        return run(host,"measurement.evaluate",{{"references",Json::array({
            {{"kind","plane"},{"owner",object+":origin"},{"key","origin:plane:xy"}},
            {{"kind","plane"},{"owner",id+":origin"},{"key","origin:plane:xy"}}
        })}});
    };
    near(centroid_plane()["distance"]["value"]["value"],0,"Saved centroid plane is unavailable");
    run(host,"body_properties.set",{{"object",object},{"visible",false}});
    near(centroid_plane()["distance"]["value"]["value"],0,"Hidden centroid lost its stored measurement reference");
    run(host,"body_properties.set",{{"object",object},{"visible",true}});
    const auto measurement_edit=workspace::prepare_measurement_edit(live,id);
    auto measurement=measurement_edit.initial;
    measurement.references={{kernel::MeasurementKind::Plane,object+":origin","origin:plane:xy",{}},
        {kernel::MeasurementKind::Plane,id+":origin","origin:plane:xy",{}}};
    check(workspace::commit_measurement(live,measurement_edit,measurement),"Centroid measurement was not saved");
    run(host,"undo");check(part->session.document().measurements.empty(),"Measurement Undo lost transaction boundary");
    run(host,"redo");check(part->session.document().measurements.size()==1,"Measurement Redo lost centroid reference");
    const auto model_tree=command_host::model_tree(live,id,2000).at("items");
    check(std::ranges::any_of(model_tree,[&](const auto& item){return item.at("id")==object&&item.at("type")=="body-properties";}),"Model tree omitted the analysis feature");
    near(row["mass_kg"],.003768,"saved mass");near(row["inertia_kg_mm2"][0],.0314,"saved mass inertia");
    check(!row["body_calculated"].get<bool>()&&part->session.calculated_boundaries().back().kernel_shape==shape,"Properties recalculated a solid");
    const auto revision=part->session.revision();check(!run(host,"body_properties.set",{{"object",object}})["changed"].get<bool>(),"No-op created undo state");
    check(part->session.revision()==revision,"No-op changed revision");
    const auto rejected=host.execute({{"command","body_properties.set"},{"arguments",{{"object",object},{"rotation_degrees",{1,2}}}}});
    check(!rejected.ok&&part->session.revision()==revision,"Malformed edit changed history");
    run(host,"body_properties.set",{{"object",object},{"rotation_degrees",{0,0,90}}});
    row=run(host,"body_properties.get",{{"object",object}});near(row["inertia_kg_mm2"][0],.042704,"rotated saved tensor");
    run(host,"undo");row=run(host,"body_properties.get",{{"object",object}});near(row["rotation_degrees"][2],0,"undo rotation");run(host,"redo");
    const auto stale=workspace::prepare_body_properties_edit(live,id,object);
    const auto downstream=zima::test::rectangular_commands([&](const char* n,commands::Json a){return run(host,n,std::move(a));},{{"length_mm","2"},{"width_mm","2"},{"height_mm","2"}}).at("container").get<std::string>();
    row=run(host,"body_properties.get",{{"object",object}});near(row["volume_mm3"],480,"Downstream feature changed earlier measurement");
    try{static_cast<void>(workspace::commit_body_properties(live,stale,stale.initial));throw std::runtime_error("stale accepted");}
    catch(const workspace::MeasurementOperationError& e){check(std::string(e.code)=="stale_edit","Wrong stale error");}
    zima::test::resize_rectangular_commands([&](const char* n,commands::Json a){return run(host,n,std::move(a));},{{"container",box},{"length_mm","12"}});
    auto background_document=part->session.document();auto background_cache=part->session.calculated_boundaries();
    const auto missing_boundary=workspace::deferred_part_history_boundary(background_document,background_cache);
    check(missing_boundary&&workspace::complete_part_history_boundary(
            kernel,background_document,background_cache,*missing_boundary),
        "Upstream change did not queue its historical analysis boundary");
    const auto* stable_document=&part->session.document();
    const auto* stable_container=part->session.document().find_container(box);
    part->session.update_calculated_analysis(std::move(background_cache));
    check(&part->session.document()==stable_document&&
            part->session.document().find_container(box)==stable_container,
        "Background analysis invalidated document or container pointers");
    row=run(host,"body_properties.get",{{"object",object}});near(row["volume_mm3"],576,"Background history completion did not refresh the changed measurement");
    run(host,"body.cursor",{{"body",body},{"index",1}});
    auto middle=run(host,"body_properties.create",{{"name","At cursor"}});check(middle["after_object_id"]==box,"Creation used final history instead of cursor");
    const auto origins=document::body_properties_origins(part->session.document());check(origins.points.size()==2,"Historical COG origins missing");
    run(host,"body.activate");run(host,"body.cursor",{{"index",1}});
    const auto whole=run(host,"body_properties.create",{{"name","Whole part"}});check(whole["body_id"]==""&&whole["after_object_id"]==body,"Whole Part anchor incorrect");near(whole["volume_mm3"],576,"Whole Part wrong volume");
    run(host,"body.create",{{"name","Later body"}});zima::test::rectangular_commands([&](const char* n,commands::Json a){return run(host,n,std::move(a));},{{"length_mm","10"},{"width_mm","8"},{"height_mm","6"}});
    near(run(host,"body_properties.get",{{"object",whole.at("object")}})["volume_mm3"],576,"Later Body changed earlier whole-Part measurement");
    run(host,"body.activate");run(host,"body.cursor",{{"index",2}});
    const auto aggregate=run(host,"body_properties.create",{{"name","Both bodies"}});near(aggregate["volume_mm3"],1056,"Whole-Part aggregate ignored a Body");
    auto no_density=part->session.document();no_density.physical_parameters.erase("MASS_DENSITY");part->session.commit(no_density,part->session.calculated_boundaries());
    row=run(host,"body_properties.get",{{"object",object}});check(row["mass_kg"].is_null()&&row["inertia_kg_mm2"].is_null()&&!row["integrals"].is_null(),"Unknown density fabricated mass or removed geometry");
    run(host,"save");std::vector<kernel::BodyResult> restored;const auto loaded=document::PartDocument::load(dir/"mass-model.prtz",&restored);
    check(loaded.body_properties==part->session.document().body_properties,"Native document lost records");
    check(loaded.measurements==part->session.document().measurements,"Native document lost centroid measurement");
    workspace::Workspace reopened;reopened.add_part(loaded,restored);
    auto reopened_record=loaded.measurements.front();
    workspace::evaluate_measurement_references(reopened,loaded.document_id,reopened_record);
    check(reopened_record.distance.has_value(),"Reopened centroid plane cannot be measured");
    check(restored.back().volume_integrals.has_value(),"Native document lost kernel integrals");
    run(host,"body_properties.delete",{{"object",object}});run(host,"undo");check(run(host,"body_properties.get",{{"object",object}})["name"]=="Before cut","Delete Undo lost record");
    auto missing=part->session.document();missing.body_properties.front().after_object_id="missing";
    part->session.commit(missing,part->session.calculated_boundaries());row=run(host,"body_properties.get",{{"object",object}});
    check(!row["error"].get<std::string>().empty()&&row["integrals"].is_null(),"Missing anchor silently moved measurement to final body");
    check(!host.execute({{"command","measurement.evaluate"},{"arguments",{{"references",Json::array({
        {{"kind","plane"},{"owner",object+":origin"},{"key","origin:plane:xy"}}
    })}}}}).ok,"Broken centroid anchor still resolved a plane");
}
void retained_history(const kernel::OcctKernel& kernel,const std::filesystem::path& directory) {
    for(bool following_cut:{false,true}) {
        auto doc=test::failed_history_measurement(following_cut);
        const auto calculated=workspace::calculate_part_with_resolved_references(kernel,doc);
        check(calculated.back().calculation_errors.size()==1,"Retained measurement fixture did not fail exactly one feature");
        workspace::Workspace live;live.add_part(doc,calculated);
        const auto id=doc.document_id;auto* part=live.open_part(id);
        auto edit=workspace::prepare_body_properties_edit(live,id);
        const auto revision=part->session.revision();
        workspace::calculate_body_properties(live,kernel,id,edit.initial);
        edit=workspace::prepare_body_properties_edit(live,id);
        const auto& row=edit.initial;
        check(!row.error.empty()&&row.integrals&&row.volume>0&&row.area>0,"Retained geometry has no measured values and warning");
        near(row.volume,following_cut?384:480,"Retained measurement ignored the actual history boundary");
        near(row.centroid()->x,0,"Retained centroid X");near(row.centroid()->y,0,"Retained centroid Y");near(row.centroid()->z,0,"Retained centroid Z");
        check(part->session.revision()==revision&&part->session.document().body_properties.empty(),"Inspection changed document history");
        check(workspace::commit_body_properties(live,edit,row),"Retained measurement could not be saved");
        check(document::body_properties_reference_geometry(part->session.document()).points.empty(),"Failed history became a valid centroid reference");
        const auto file=directory/(following_cut?"retained-after-cut.prtz":"retained-before-cut.prtz");
        part->session.document().save(file,part->session.calculated_boundaries());
        std::vector<kernel::BodyResult> restored;auto reopened=document::PartDocument::load(file,&restored);
        check(reopened.body_properties.front()==row,"Retained values or warning changed during native round trip");
        document::refresh_body_properties(reopened,restored);
        check(reopened.body_properties.front()==row,"Reopened retained boundary changed its measurement");
        check(part->session.undo()&&part->session.document().body_properties.empty(),"Retained measurement Undo failed");
        check(part->session.redo()&&part->session.document().body_properties.front()==row,"Retained measurement Redo failed");
        auto unavailable=row;unavailable.after_object_id="missing-anchor";
        unavailable=document::evaluate_body_properties(doc,calculated,unavailable);
        check(!unavailable.error.empty()&&!unavailable.centroid()&&unavailable.volume==0,"Missing anchor retained misleading measured values");
    }
}
void placed_bodies(const kernel::OcctKernel& kernel) {
    auto doc=document::PartDocument::create_default();auto first=zima::test::rectangular_feature(doc,{10,8,6});
    auto second=zima::test::rectangular_feature(doc,{10,8,6});doc.history={first,second};
    document::BodyHistoryGraph graph;const auto a=graph.create_body("A");graph.insert({document::PartHistoryKind::Feature,first.id});
    auto def=*graph.find(a);def.scope.placement.x=100;def.scope.placement.y=200;def.scope.placement.z=300;def.scope.placement.rotation_z=90;graph.update_body(def);
    const auto b=graph.create_body("B");graph.insert({document::PartHistoryKind::Feature,second.id});
    def=*graph.find(b);def.scope.placement.x=120;def.scope.placement.y=200;def.scope.placement.z=300;def.scope.placement.rotation_z=90;graph.update_body(def);
    doc.set_body_history(graph);const auto calculated=kernel.evaluate_history(doc.kernel_operations());
    document::BodyProperties row;row.id="measurement";row.name="Placed";row.body_id=a;row.after_object_id=first.id;
    row=document::evaluate_body_properties(doc,calculated,row);check(row.integrals.has_value(),"Placed Body measurement unavailable");
    near(row.integrals->centroid.x,100,"placed centroid X");near(row.integrals->centroid.y,200,"placed centroid Y");near(row.integrals->centroid.z,300,"placed centroid Z");
    near(row.integrals->inertia[0],5440,"placed Body tensor X");near(row.integrals->inertia[4],4000,"placed Body tensor Y");
    {
        auto measured=doc;row.rotation_degrees={0,90,0};measured.body_properties={row};
        workspace::Workspace live;live.add_part(measured,calculated);
        const auto scene=workspace::measurement_scene(live,measured.document_id);
        check(std::ranges::any_of(scene.original_references.triangle_references,[&](const auto& ref){return ref.owner_id==row.id+":origin";}),
            "Preceding saved centroid missing from original reference geometry");
        const kernel::MeasurementReference centroid{kernel::MeasurementKind::Plane,row.id+":origin","origin:plane:xy",{}};
        const kernel::MeasurementReference root{kernel::MeasurementKind::Plane,measured.document_id+":origin","origin:plane:yz",{}};
        const auto revision=live.open_part(measured.document_id)->session.revision();
        const auto generation=live.open_part(measured.document_id)->session.data_generation();
        const auto a=workspace::resolve_measurement(live,measured.document_id,centroid,scene);
        const auto b=workspace::resolve_measurement(live,measured.document_id,root,scene);
        check(a&&b&&a->plane,"Rotated placed centroid plane unavailable");
        const auto distance=measurement::measure_distance(*a,*b);
        check(distance.has_value(),"Rotated centroid plane has no distance");
        near(distance->distance.value,100,"Centroid measurement ignored Body placement or frame rotation");
        check(revision==live.open_part(measured.document_id)->session.revision()&&
              generation==live.open_part(measured.document_id)->session.data_generation(),"Centroid inspection mutated document state");
        row.rotation_degrees={};
    }
    row.body_id.clear();row.after_object_id=b;row=document::evaluate_body_properties(doc,calculated,row);
    near(row.volume,960,"placed aggregate volume");near(row.integrals->centroid.x,110,"placed aggregate centroid");
    near(row.integrals->inertia[4],104000,"aggregate parallel-axis inertia");
    near(calculated.back().volume_integrals->centroid.x,110,"kernel aggregate centroid");
    near(calculated.back().volume_integrals->inertia[4],104000,"kernel aggregate tensor");
}
void centroid_placement(const kernel::OcctKernel& kernel,const std::filesystem::path& dir) {
    auto doc=document::PartDocument::create_default();
    auto source=test::rectangular_feature(doc,{10,8,6});source.placement.x=12;source.placement.y=7;source.placement.z=4;
    doc.history={source};
    document::BodyHistoryGraph graph;const auto body=graph.create_body("Centroid source");graph.insert({document::PartHistoryKind::Feature,source.id});
    auto definition=*graph.find(body);definition.scope.placement.x=100;definition.scope.placement.rotation_z=definition.scope.placement.absolute_rotation_z=90;graph.update_body(definition);
    doc.set_body_history(graph);
    workspace::PartCalculationPolicy initial_analysis;
    initial_analysis.refresh_physical_properties=true;
    auto calculated=workspace::calculate_part_with_resolved_references(
        kernel,doc,nullptr,initial_analysis);
    document::BodyProperties row;row.id="centroid-driver";row.name="Driver";row.body_id=body;row.after_object_id=source.id;row.rotation_degrees={0,0,90};
    row=document::evaluate_body_properties(doc,calculated,row);doc.body_properties={row};
    const auto centroid=row.id+":origin";
    auto target=test::rectangular_feature(doc,{2,2,2});target.placement.references={{{},centroid,"origin:point"}};
    for(const auto& [key,role]:std::array{std::pair{"origin:axis:y","front"},std::pair{"origin:axis:z","top"}}) {
        document::ConstructionReference orientation{{},centroid,key};orientation.orientation_only=true;orientation.orientation_role=role;orientation.orientation_drives_rotation=true;
        target.placement.references.push_back(orientation);
    }
    doc.insert_history_entry(document::PartHistoryKind::Feature,target.id);doc.history.push_back(target);
    const auto validate=[&](const document::PartDocument& value,double x) {
        const auto* placed=value.find_container(target.id);check(placed&&placed->placement.reference_valid,"Centroid placement unresolved");
        near(placed->placement.x,x,"Centroid placement Body-local X");near(placed->placement.y,7,"Centroid placement Body-local Y");near(placed->placement.z,4,"Centroid placement Body-local Z");
    };
    check(document::body_properties_reference_geometry(doc,source.id).points.empty(),"Centroid offered before its input boundary");
    check(!document::body_properties_reference_geometry(doc,target.id).points.empty(),"Centroid missing after its boundary");
    calculated=workspace::calculate_part_with_resolved_references(kernel,doc,&calculated);validate(doc,12);
    const auto geometry=doc.construction_reference_geometry_for(target.id,document::body_properties_reference_geometry(doc,target.id));
    for(bool flip:{false,true}) {
        document::Placement plane;plane.references={{{},centroid,"origin:plane:yz",0,true}};plane.references.front().flip=flip;
        check(document::resolve_placement(plane,geometry),"Centroid plane rejected zero-offset side");near(plane.x,12,"Rotated centroid plane not in Body frame");
        plane.references.front().offset=2;check(document::resolve_placement(plane,geometry),"Centroid plane offset rejected");
        near(plane.x,14,"Centroid plane signed offset");
        check(plane.references.front().flip==flip,"Centroid plane lost side identity");
    }
    // Both an individual Body measurement and an aggregate history boundary
    // may drive a later independent Body, with a persisted dependency edge.
    for(bool aggregate:{false,true}) {
        auto cross=doc;document::BodyHistoryGraph branches;
        const auto first=branches.create_body("Measured");branches.insert({document::PartHistoryKind::Feature,source.id});
        auto placed=*branches.find(first);placed.scope.placement=definition.scope.placement;branches.update_body(placed);
        const auto second=branches.create_body("Following");branches.insert({document::PartHistoryKind::Feature,target.id});
        cross.set_body_history(branches);
        cross.body_properties.front().body_id=aggregate?std::string{}:first;
        cross.body_properties.front().after_object_id=aggregate?first:source.id;
        cross.find_container(target.id)->placement.references={{{},centroid,"origin:point"}};
        auto result=workspace::calculate_part_with_resolved_references(kernel,cross);
        const auto* driven=cross.find_container(target.id);
        check(driven->placement.reference_valid,"Cross-Body centroid did not resolve");
        near(driven->placement.x,93,"Cross-Body centroid X");near(driven->placement.y,12,"Cross-Body centroid Y");
        const auto& dependencies=cross.body_history.find(second)->dependencies;
        check(std::ranges::find(dependencies,first)!=dependencies.end(),"Centroid Body dependency missing");
        cross.find_container(source.id)->placement.x=22;
        // Match the authored edit path: update the owned Sketch frame first.
        cross.resolve_constructions();
        result=workspace::calculate_part_with_resolved_references(kernel,cross,&result);
        near(cross.find_container(target.id)->placement.y,22,aggregate?"Aggregate centroid did not refresh":"Individual centroid did not refresh");
    }
    document::DocumentSession session(doc,calculated);
    auto edited=doc;edited.find_container(source.id)->placement.x=22;edited.body_properties.front().rotation_degrees.z=180;
    auto updated=workspace::calculate_part_with_resolved_references(kernel,edited,&calculated);validate(edited,22);
    near(edited.body_properties.front().centroid()->y,22,"Centroid did not refresh before downstream placement");
    near(edited.find_container(target.id)->placement.rotation_z,90,"Centroid FRONT/TOP did not follow frame rotation");
    session.commit(edited,updated);check(session.undo(),"Centroid edit Undo missing");validate(session.document(),12);
    check(session.redo(),"Centroid edit Redo missing");validate(session.document(),22);
    auto hidden=edited;hidden.body_properties.front().visible=false;
    auto hidden_result=workspace::calculate_part_with_resolved_references(kernel,hidden,&updated);validate(hidden,22);
    hidden.save(dir/"centroid-placement.prtz",hidden_result);
    std::vector<kernel::BodyResult> restored;auto loaded=document::PartDocument::load(dir/"centroid-placement.prtz",&restored);
    validate(loaded,22);check(loaded.find_container(target.id)->placement.references==hidden.find_container(target.id)->placement.references,"Centroid identity lost on reopen");
    auto cyclic=loaded;cyclic.find_container(source.id)->placement.references={{{},centroid,"origin:point"}};
    cyclic.resolve_constructions(document::body_properties_origin(cyclic.body_properties.front()).original_references);
    check(!cyclic.find_container(source.id)->placement.reference_valid,"Upstream centroid cycle accepted");
    auto missing=loaded;missing.body_properties.front().after_object_id="missing-anchor";
    document::refresh_body_properties(missing,restored);missing.resolve_constructions();
    check(!missing.find_container(target.id)->placement.reference_valid,"Missing centroid anchor retained a usable reference");
}
void surfaces(const kernel::OcctKernel& kernel) {
    auto doc=document::PartDocument::create_default();auto sketch=sketcher::Sketch::create_default();
    static_cast<void>(sketch.add_segment(0,0,10,0));
    static_cast<void>(sketch.add_segment(10,0,10,20));
    auto feature=document::PartDocument::create_extrusion_container(sketch.id);sketch.owner_container_id=feature.id;
    feature.extrusion.result_type=document::ProfileResultType::Surface;
    feature.extrusion.height=feature.extrusion.length_forward=10;
    doc.history={feature};doc.sketches={sketch};
    document::BodyHistoryGraph graph;const auto body=graph.create_body("Open surfaces");
    graph.insert({document::PartHistoryKind::Feature,feature.id});
    auto definition=*graph.find(body);definition.scope.placement.x=100;definition.scope.placement.rotation_z=90;
    graph.update_body(definition);doc.set_body_history(graph);
    doc.physical_parameters["MASS_DENSITY"]="0.00000785";
    const auto calculated=kernel.evaluate_history(doc.kernel_operations());
    document::BodyProperties row;row.id="area-center";row.name="Surface center";row.body_id=body;row.after_object_id=feature.id;
    row=document::evaluate_body_properties(doc,calculated,row);
    check(row.error.empty()&&row.surface_centroid&&!row.integrals,"Open surfaces did not offer an area centroid");
    near(row.volume,0,"Surface fabricated volume");near(row.area,300,"Surface area");
    near(row.surface_centroid->x,100-20./3,"Area-weighted rotated X");
    near(row.surface_centroid->y,25./3,"Area-weighted rotated Y");near(row.surface_centroid->z,5,"Surface Z");
    check(!document::body_properties_origin(row).points.empty(),"Surface centroid has no displayed Origin");
    check(document::parse_body_properties(document::serialize_body_properties({row})).front()==row,"Surface measurement persistence");
    const auto restored=document::load_body_result(document::serialize_body_result(calculated.back()));
    check(restored.surface_centroid==calculated.back().surface_centroid,"Surface centroid lost in calculation cache");
    const auto mirror=kernel.mirror_body(restored,{{0,0,0},{1,0,0}},"surface-mirror");
    near(mirror.surface_centroid->x,-restored.surface_centroid->x,"Mirrored surface centroid");
    kernel::PatternRequest pattern;pattern.linear[0].count=3;pattern.linear[0].spacing=20;
    const auto copies=kernel.pattern_body(restored,pattern,"surface-copies");
    near(copies.surface_centroid->x,restored.surface_centroid->x+30,"Pattern surface centroid");
}
}
int main(){try {
    kernel::OcctKernel kernel;
    std::cerr<<"body properties: regeneration reuse\n";regeneration_reuses_analysis(kernel);
    if(std::getenv("ZIMA_VERIFY_REGENERATION_ANALYSIS_ONLY"))return 0;
    std::cerr<<"body properties: geometry\n";geometry(kernel);
    std::cerr<<"body properties: deferred analysis\n";deferred_analysis(kernel);
    std::cerr<<"body properties: sheet integrals\n";sheet_integrals(kernel);
    std::cerr<<"body properties: placed bodies\n";placed_bodies(kernel);
    std::cerr<<"body properties: surfaces\n";surfaces(kernel);
    const auto parent=std::filesystem::canonical(std::filesystem::temp_directory_path());const auto dir=parent/("zima-body-properties-"+kernel::make_stable_id());
    std::filesystem::create_directory(dir);
    std::cerr<<"body properties: workflow\n";workflow(kernel,dir);
    std::cerr<<"body properties: centroid placement\n";centroid_placement(kernel,dir);
    std::cerr<<"body properties: deferred assembly\n";deferred_assembly(kernel,dir);
    std::cerr<<"body properties: retained history\n";retained_history(kernel,dir);
    check(std::filesystem::canonical(dir).parent_path()==parent,"Invalid test cleanup path");std::filesystem::remove_all(dir);
    std::cout<<"Body properties analytical, history, transaction and persistence checks passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
