#include <zima/document/general_surface.hpp>
#include <zima/document/viewer_packet_json.hpp>
#include <zima/document/feature_material_wire.hpp>
#include <zima/document/profile_targets.hpp>
#include "../modules/kernel_occt/src/ordered_up_to.hpp"
#include <zima/workspace/general_surface_operations.hpp>
#include <zima/workspace/profile_operations.hpp>
#include <zima/workspace/model_calculation.hpp>
#include <zima/workspace/relation_operations.hpp>
#include <zima/workspace/family_operations.hpp>
#include <zima/workspace/engineering_metadata_operations.hpp>
#include <zima/workspace/history_operations.hpp>
#include <zima/kernel/feature_side_identity.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <QCoreApplication>
#include <BRepTools.hxx>
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <GeomLib_IsPlanarSurface.hxx>
#include <Geom_BSplineSurface.hxx>
#include <nlohmann/json.hpp>
#include <array>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <numbers>
#include <sstream>
#include <string_view>
#include <cstdlib>

using namespace zima;
namespace {
void check(bool yes,const char* text){if(!yes)throw std::runtime_error(text);}
void near(double actual,double expected){if(!std::isfinite(actual)||std::abs(actual-expected)>1e-5)
    throw std::runtime_error("Expected "+std::to_string(expected)+", got "+std::to_string(actual));}
std::vector<kernel::ViewerEdge> exact_draft(const workspace::PartState& state,const document::HistoryContainer& pending) {
    const auto before=state.session.document().serialized();const auto revision=state.session.revision();
    const auto& source=state.session.document();const auto* body=source.body_owner_for_object(pending.id);
    check(body,"Preview fixture has no Body");auto carrier=source.body_document(body->scope.id);
    const auto operation=workspace::feature_preview_operation(std::move(carrier),pending);
    kernel::OcctKernel private_kernel;
    auto wire=private_kernel.calculate_feature_preview(operation,workspace::feature_preview_part_sources(state.session,pending.id),
        {body->scope.translation(),body->scope.rotation_degrees()});
    check(!wire.empty(),"Exact draft returned no native operand edges");
    for(const auto& edge:wire)if(edge.reference.owner_id!=pending.id||edge.parameter_seam) {
        std::cerr<<"Preview edge owner="<<edge.reference.owner_id<<" expected="<<pending.id<<" key="<<edge.reference.semantic_key<<" seam="<<edge.parameter_seam<<'\n';
        throw std::runtime_error("Exact draft exposed another source or a parameter seam");
    }
    check(source.serialized()==before&&state.session.revision()==revision,"Exact draft modified its document or Undo revision");return wire;
}
void compare_accepted_wire(const workspace::PartState& state,const std::string& owner,const std::vector<kernel::ViewerEdge>& preview) {
    const auto feature=std::ranges::find(state.session.document().history,owner,&document::HistoryContainer::id);
    check(feature!=state.session.document().history.end(),"Accepted Feature definition is missing");
    const auto* body=state.session.document().body_owner_for_object(owner);
    const auto& result=state.session.calculated_boundaries().back();
    const auto& boundaries=result.body_boundaries.at(body->scope.id).get();
    std::vector<kernel::Vec3> expected;
    for(const auto& boundary:boundaries) {
        for(const auto& edge:boundary.mesh.original_references.edges)if(document::feature_material_wire_edge(*feature,edge))
            expected.insert(expected.end(),edge.points.begin(),edge.points.end());
        if(!expected.empty())break;
    }
    check(!expected.empty(),"Accepted Feature has no original operand wire");
    const auto distance=[](auto a,auto b){return std::hypot(a.x-b.x,a.y-b.y,a.z-b.z);};
    std::vector<kernel::Vec3> actual;for(const auto& edge:preview)actual.insert(actual.end(),edge.points.begin(),edge.points.end());
    for(const auto p:actual)check(std::ranges::any_of(expected,[&](auto q){return distance(p,q)<1e-5;}),"Exact preview differs from the accepted operand wire");
    for(const auto p:expected)check(std::ranges::any_of(actual,[&](auto q){return distance(p,q)<1e-5;}),"Exact preview omitted an accepted operand wire point");
}
unsigned assembly_through_all_input() {
    kernel::OcctKernel engine;kernel::ExtrusionRequest stock;
    stock.profile_region_id="stock-region";stock.outer_boundary_id="stock-boundary";stock.outer_edge_source_ids={"stock-circle"};
    stock.outer_profile=kernel::ExtrusionRequest::CircleProfile{{0,0,0},5};stock.direction={0,0,30};
    const auto body=engine.evaluate_history({{"stock",stock}}).back();
    kernel::ExtrusionRequest tool;tool.profile_region_id="tool-region";tool.outer_boundary_id="tool-boundary";tool.outer_edge_source_ids={"tool-circle"};
    tool.outer_profile=kernel::ExtrusionRequest::CircleProfile{{0,0,0},1};
    tool.direction={0,0,1};tool.extent=kernel::ExtrusionRequest::Extent::ThroughAll;
    kernel::FeatureGroupRequest group;group.children.push_back(tool);
    unsigned cases=0;
    for(bool rotate:{false,true})for(double z:{-40.,0.,5.,25.}) {
        auto document=assembly::AssemblyDocument::create_default();
        auto component=assembly::AssemblyDocument::create_part_occurrence("Selected","source","source.prtz",body);
        component.placement.z=z;component.placement.rotation_x=rotate?90.:0.;
        auto other=assembly::AssemblyDocument::create_part_occurrence("Unselected","other","other.prtz",body);
        other.placement.z=1000.;document.components={component,other};
        const auto input=workspace::feature_preview_assembly_input(document,{component.occurrence_id});
        check(input->body_outputs.size()==1&&input->body_outputs.at(component.occurrence_id)->body_outputs.at("source").shares_with(component.calculated_source),
            "Assembly preview copied or included an unselected native source");
        const auto wire=engine.calculate_feature_preview({"tool",group},{},{},input);
        double end=-1e100;for(const auto& edge:wire)for(const auto p:edge.points)end=std::max(end,p.z);
        near(end,std::max(0.,z+(rotate?5.:30.))+1.);
        auto accepted=engine.calculate_feature_tool({"tool",group},{},{},input,{});
        double accepted_end=-1e100;for(const auto& edge:accepted.mesh.original_references.edges)
            if(edge.reference.owner_id=="tool")for(const auto p:edge.points)accepted_end=std::max(accepted_end,p.z);
        near(accepted_end,end);
        engine.ensure_body_properties(accepted);near(accepted.volume,std::numbers::pi*end);
        check(document.components.front().calculated_source.shares_with(component.calculated_source),"Assembly preview rewrote its source snapshot");++cases;
    }
    std::cout<<"PASS "<<cases<<" Assembly Through-all preview inputs: selected targets, translation, rotation, negative bounds and shared immutable sources\n";
    return cases;
}
void verify_saved_tangent_case(kernel::OcctKernel& engine,const std::filesystem::path& file) {
    std::vector<kernel::BodyResult> geometry;auto part=document::PartDocument::load(file,&geometry);
    const auto found=std::ranges::find(part.history,std::string("Vytažení 004"),&document::HistoryContainer::name);
    check(found!=part.history.end(),"Saved tangent Feature is missing");const auto feature=*found;
    const auto* body=part.body_owner_for_object(feature.id);check(body,"Saved tangent Feature has no Body");
    workspace::Workspace live;live.add_part(part,geometry,file);live.activate(part.document_id);auto* state=live.open_part(part.document_id);
    const auto rollback=state->session.rollback_boundary(feature.id);check(rollback&&rollback->input_body,"Saved tangent input boundary is missing");
    const auto references=rollback->input_body->mesh.original_references.triangle_references;
    const auto unchanged=state->session.document().serialized();std::set<std::pair<std::string,std::string>> tested;unsigned accepted=0;
    for(const auto& source:references) {
        if(!source.valid()||source.owner_id!=feature.feature.sides[0].targets.front().reference.owner_id||
            !source.surface||source.surface->kind!=kernel::SurfaceGeometry::Kind::Cylinder||!tested.emplace(source.owner_id,source.semantic_key).second)continue;
        auto pending=feature;pending.feature.sides[0].up_to.length_correction=0;pending.placement.rotation_offset_y=15;
        document::ExtrusionParameters::EndTarget target;target.reference=source;
        target=workspace::resolve_profile_end_target(state->session.document(),state->session.calculated_boundaries(),body->scope.id,target);
        pending.feature.sides[0].targets.push_back(target);document::prune_feature_up_to_patch_choices(pending.feature.sides[0]);
        std::cout<<"Tangent source "<<source.semantic_key<<std::endl;
        try {
            workspace::commit_profile(live,engine,part.document_id,pending,workspace::ProfileEditMode::Replace);
            auto result=state->session.calculated_boundaries().back();engine.ensure_body_properties(result);
            check(!result.calculation_errors.contains(feature.id),"Accepted tangent Feature retains its calculation error");
            const auto output=file.parent_path()/("tangent-004-"+std::to_string(++accepted)+".prtz");
            state->session.document().save(output,state->session.calculated_boundaries());
            std::cout<<"Accepted tangent Feature, volume="<<result.volume<<" copy="<<output.generic_string()<<std::endl;
            check(state->session.undo()&&state->session.document().serialized()==unchanged,"Tangent probe Undo changed the input definition");
        }catch(const kernel::OrderedUpToError& error){std::cout<<"Ordered failure="<<static_cast<int>(error.failure)<<" rows="<<error.row<<","<<error.other_row<<std::endl;}
        catch(const std::exception& error){std::cout<<"Calculation failure="<<error.what()<<std::endl;}
        check(state->session.document().serialized()==unchanged,"Failed tangent probe changed the native model");
    }
    check(accepted>0,"No reported tangent source produced a valid saved Feature");
}
template<class Doc> unsigned correction_relations() {
    unsigned cases=0;
    for(bool angular:{false,true})for(bool reversed:{false,true})for(std::size_t side:{0u,1u}) {
        auto doc=Doc::create_default();auto sketch=sketcher::Sketch::create_default();
        auto feature=document::PartDocument::create_feature_container(sketch.id);sketch.owner_container_id=feature.id;
        feature.feature.reversed_sides=reversed;
        for(auto& ending:feature.feature.sides) {
            ending.operation=angular?document::FeatureSideOperation::Revolution:document::FeatureSideOperation::Extrusion;
            ending.extrusion_extent=document::EndCondition::UpTo;ending.rotation_extent=document::FeatureRotationExtent::UpTo;
            document::ExtrusionParameters::EndTarget target;target.reference={"relation-source","plane",{}};ending.targets={target};
            ending.up_to.angle_correction_degrees=9;ending.up_to.length_correction=11;
        }
        if constexpr(requires {doc.history;})doc.history={feature};
        else doc.cuts.push_back({feature,{}});
        doc.sketches={sketch};doc.document_units["Length"]="cm";doc.document_units["Angle"]="rad";
        doc.synchronize_dimension_identifiers();
        const auto key="side"+std::to_string(side)+(angular?"_up_to_angle_correction":"_up_to_length_correction");
        const auto symbol=doc.dimension_identifiers.identifier(feature.id,"parameter:"+key);
        check(!symbol.empty(),"Correction has no stable relation dimension identifier");
        const auto access=[&]() -> document::HistoryContainer& {
            if constexpr(requires {doc.history;})return doc.history.front();else return doc.cuts.front().definition;
        };
        const double scale=angular?180./std::numbers::pi:10.;
        doc.relations=symbol+" = amount\n";
        for(double value:{2.,-1.5,0.,.75}) {
            doc.user_parameters["amount"]=std::to_string(value);
            workspace::apply_relation_dimensions(doc,{});
            const auto& current=access().feature;
            near(angular?current.sides[side].up_to.angle_correction_degrees:current.sides[side].up_to.length_correction,value*scale);
            near(angular?current.sides[side].up_to.length_correction:current.sides[side].up_to.angle_correction_degrees,angular?11.:9.);
            check(current.reversed_sides==reversed,"Signed correction changed the Feature direction");
            const auto input=workspace::relation_dimensions(doc).at(symbol);
            check(input.input.value.units==(angular?std::array{0,1,0}:std::array{1,0,0})&&input.input.writable,
                "Correction relation has the wrong quantity or is not writable");
        }
        access().value_locks.insert(key);
        check(!workspace::relation_dimensions(doc).at(symbol).input.writable,"Correction lock was ignored by Relations");
        const auto before=access().feature;bool rejected=false;
        try{static_cast<void>(workspace::assign_driving_dimension(doc,{"dimension",feature.id,"parameter:"+key},-2));}
        catch(const std::invalid_argument&){rejected=true;}
        check(rejected&&access().feature==before,"Locked correction edit changed the native definition");++cases;
    }
    return cases;
}
double volume(const kernel::OcctKernel& kernel,const workspace::PartState& state) {
    auto result=state.session.calculated_boundaries().back();kernel.ensure_body_properties(result);
    for(const auto& [owner,message]:result.calculation_errors)std::cerr<<owner<<": "<<message<<'\n';
    if(!result.calculation_errors.empty())try{static_cast<void>(kernel.evaluate_history(state.session.document().kernel_operations()));}
        catch(const kernel::detail::OrderedLimitError& error){std::cerr<<"Ordered reason="<<static_cast<int>(error.failure)<<" rows="<<error.row<<","<<error.other_row<<'\n';throw;}
    check(result.calculation_errors.empty(),"Native ordered Feature has calculation errors");return result.volume;
}
document::HistoryContainer source(double a,double b,double first,double last,unsigned row) {
    auto feature=document::create_general_surface();feature.name="Limit target "+std::to_string(row);
    const std::array<kernel::Vec3,4> corners{{{first,-2,a*first+b},{last,-2,a*last+b},{last,5,a*last+b},{first,5,a*first+b}}};
    for(unsigned i=0;i<4;++i) {
        feature.general_surface.boundaries[i]=document::create_general_surface_curve(feature);
        auto& curve=*feature.general_surface.boundaries[i].curve;curve.curve_type=document::Curve3DType::Polyline;curve.curve_points.clear();
        for(const auto point:{corners[i],corners[(i+1)%4]}) {auto owned=document::create_owned_point(curve.id);owned.origin=point;curve.curve_points.push_back(owned);}
    }
    return feature;
}
unsigned independent_limits(const std::filesystem::path& output) {
    kernel::OcctKernel engine;workspace::Workspace live;auto part=document::PartDocument::create_default();
    document::BodyHistoryGraph graph;static_cast<void>(graph.create_body("Independent sides"));part.set_body_history(graph);
    const auto id=part.document_id;live.add_part(part);live.activate(id);
    const std::array<double,3> a{{1,0,-.5}},b{{10,12,15}},first{{-2,2.3,6.3}},last{{1.7,5.7,10}};
    std::array<std::vector<document::HistoryContainer>,2> sources;
    for(std::size_t side=0;side<2;++side)for(unsigned row=0;row<3;++row) {
        const double sign=side?-1.:1.;auto target=source(sign*a[row],sign*b[row],first[row],last[row],row);
        check(workspace::commit_general_surface(live,engine,id,target),"Independent source did not commit");sources[side].push_back(target);
    }
    auto* state=live.open_part(id);auto sketch=sketcher::Sketch::create_default();static_cast<void>(sketch.add_rectangle(-2,0,10,3));
    auto feature=document::PartDocument::create_feature_container(sketch.id);sketch.owner_container_id=feature.id;
    for(std::size_t side=0;side<2;++side) {
        auto& end=feature.feature.sides[side];end.operation=document::FeatureSideOperation::Extrusion;end.extrusion_extent=document::EndCondition::UpTo;
        for(const auto& target:sources[side]) {
            document::ExtrusionParameters::EndTarget requested;requested.reference={target.id,"surface:from:"+target.feature_id,{}};
            end.targets.push_back(workspace::resolve_profile_end_target(state->session.document(),state->session.calculated_boundaries(),graph.active_body_id(),requested));
        }
    }
    workspace::commit_profile(live,engine,id,feature,workspace::ProfileEditMode::Create,sketch);near(volume(engine,*state),792.);
    auto pending=*state->session.document().find_container(feature.id);
    check(pending.feature.sides[0].up_to.primary_cap_source!=pending.feature.sides[1].up_to.primary_cap_source&&
        pending.feature.sides[0].up_to.retained_patches.size()==4&&pending.feature.sides[1].up_to.retained_patches.size()==4,
        "Independent zero-correction sides merged their native choices");
    pending.feature.sides[0].up_to.length_correction=1.25;pending.feature.sides[1].up_to.length_correction=-.75;
    workspace::commit_profile(live,engine,id,pending,workspace::ProfileEditMode::Replace);near(volume(engine,*state),810.);
    auto before=state->session.calculated_boundaries().back();engine.ensure_body_properties(before);
    const auto unchanged=state->session.document().serialized();const auto revision=state->session.revision();
    pending=*state->session.document().find_container(feature.id);
    pending.feature.sides[1].targets=pending.feature.sides[0].targets;
    document::prune_feature_up_to_patch_choices(pending.feature.sides[1]);
    // The planner can classify parallel planes. The tilted infinite planes
    // in the full chain cross both half-spaces; their direction is checked
    // later by native calculation, which reports a structured Up To error.
    auto invalid_document=state->session.document();
    auto parallel=pending;
    for(auto& side:parallel.feature.sides) {
        side.targets={pending.feature.sides[0].targets[1]};
        document::prune_feature_up_to_patch_choices(side);
    }
    *invalid_document.find_container(feature.id)=parallel;
    bool invalid_plan=false;
    try{static_cast<void>(invalid_document.kernel_operations());}catch(const std::exception& error) {
        invalid_plan=std::string_view(error.what()).find("opačných stranách")!=std::string_view::npos;
    }
    check(invalid_plan,"Same-side Up To targets passed the document half-space guard");
    bool rejected=false;
    try{workspace::commit_profile(live,engine,id,pending,workspace::ProfileEditMode::Replace);}
    catch(const kernel::OrderedUpToError& error){
        rejected=error.failure==kernel::OrderedUpToFailure::EmptyPatch&&error.row==0&&error.other_row==2;
    }
    catch(const std::exception& error){
        rejected=std::string_view(error.what()).find("opačných stranách")!=std::string_view::npos;
    }
    check(rejected&&state->session.revision()==revision&&state->session.document().serialized()==unchanged,
        "Two Up-to branches accepted targets in the same profile half-space");
    pending=*state->session.document().find_container(feature.id);pending.feature.reversed_sides=true;rejected=false;
    try{workspace::commit_profile(live,engine,id,pending,workspace::ProfileEditMode::Replace);}catch(const std::exception&){rejected=true;}
    check(rejected&&state->session.revision()==revision&&state->session.document().serialized()==unchanged,
        "Reversing toward fixed targets on the wrong side changed the native document");
    std::swap(pending.feature.sides[0].targets,pending.feature.sides[1].targets);
    // Retained patches are authored choices attached to the source pair.
    // Move those choices with the swapped targets; keep each logical side's
    // correction and established cap identity in its own panel.
    std::swap(pending.feature.sides[0].up_to.retained_patches,pending.feature.sides[1].up_to.retained_patches);
    for(auto& side:pending.feature.sides)document::prune_feature_up_to_patch_choices(side);
    workspace::commit_profile(live,engine,id,pending,workspace::ProfileEditMode::Replace);near(volume(engine,*state),810.);
    auto after=state->session.calculated_boundaries().back();engine.ensure_body_properties(after);
    check(before.volume_integrals&&after.volume_integrals,"Independent side analysis has no exact centroid");
    near(after.volume_integrals->centroid.z,-before.volume_integrals->centroid.z);
    check(state->session.document().find_container(feature.id)->feature.sides[0].up_to.length_correction==1.25&&
        state->session.document().find_container(feature.id)->feature.sides[1].up_to.length_correction==-.75,
        "Reversal exchanged the two logical panels' corrections");
    const auto file=output/"independent-sides.prtz";state->session.document().save(file,state->session.calculated_boundaries());
    std::vector<kernel::BodyResult> cached;auto reopened=document::PartDocument::load(file,&cached);
    workspace::Workspace cold_live;kernel::OcctKernel cold;cold_live.add_part(reopened,cached,file);
    static_cast<void>(workspace::regenerate_part(cold_live,cold,id));near(volume(cold,*cold_live.open_part(id)),810.);
    std::cout<<"PASS independent side correction/reversal/reopen\n";
    return 6;
}
unsigned surface_relief_contract(const std::filesystem::path& output) {
    unsigned cases=0;
    for(bool reversed:{false,true})for(bool symmetric:{false,true})for(bool text_like:{false,true}) {
        kernel::OcctKernel engine;workspace::Workspace live;auto part=document::PartDocument::create_default();
        document::BodyHistoryGraph graph;static_cast<void>(graph.create_body("Surface relief"));part.set_body_history(graph);
        const auto id=part.document_id;live.add_part(part);live.activate(id);
        auto support=source(0,reversed?-10.:10.,-3,15,0);
        check(workspace::commit_general_surface(live,engine,id,support),"Relief target did not commit");
        auto* state=live.open_part(id);auto sketch=sketcher::Sketch::create_default();
        static_cast<void>(sketch.add_rectangle(-2,0,10,3));
        if(text_like) {static_cast<void>(sketch.add_circle(0,1.5,.5));static_cast<void>(sketch.add_rectangle(12,0,14,2));}
        auto feature=document::PartDocument::create_feature_container(sketch.id);sketch.owner_container_id=feature.id;
        feature.feature.symmetric=symmetric;feature.feature.reversed_sides=reversed;
        auto& side=feature.feature.sides[0];side.extrusion_extent=document::EndCondition::UpTo;
        side.up_to.from_target_surface=true;side.up_to.length_correction=2;
        document::ExtrusionParameters::EndTarget target;target.reference={support.id,"surface:from:"+support.feature_id,{}};
        side.targets={workspace::resolve_profile_end_target(state->session.document(),state->session.calculated_boundaries(),graph.active_body_id(),target)};
        workspace::commit_profile(live,engine,id,feature,workspace::ProfileEditMode::Create,sketch);
        const double area=(text_like?40-std::numbers::pi*.25:36)*(symmetric?2:1);
        near(volume(engine,*state),area*2);
        for(double correction:{-1.5,.75,2.}) {
            const auto before=state->session.document().serialized();
            auto pending=*state->session.document().find_container(feature.id);pending.feature.sides[0].up_to.length_correction=correction;
            const auto calculations=kernel::body_calculation_count.load();
            const auto wire=exact_draft(*state,pending);
            check(kernel::body_calculation_count.load()==calculations+1,"Exact relief preview repeated its native operation");
            workspace::commit_profile(live,engine,id,pending,workspace::ProfileEditMode::Replace);
            check(kernel::body_calculation_count.load()==calculations+2,"Relief changed OK did not calculate exactly one Body");
            near(volume(engine,*state),area*std::abs(correction));compare_accepted_wire(*state,feature.id,wire);
            const auto accepted=state->session.document().serialized();const auto revision=state->session.revision();
            workspace::commit_profile(live,engine,id,*state->session.document().find_container(feature.id),workspace::ProfileEditMode::Replace);
            check(state->session.revision()==revision,"Unchanged relief OK created a transaction");
            check(state->session.undo()&&state->session.document().serialized()==before,"Relief Undo changed prior intent");
            check(state->session.redo()&&state->session.document().serialized()==accepted,"Relief Redo lost its mode or correction");
            check(kernel::body_calculation_count.load()==calculations+2,"Unchanged relief OK or Undo/Redo recalculated geometry");
            ++cases;
        }
        const auto before=state->session.document().serialized();const auto revision=state->session.revision();
        auto zero=*state->session.document().find_container(feature.id);zero.feature.sides[0].up_to.length_correction=0;
        bool rejected=false;try{workspace::commit_profile(live,engine,id,zero,workspace::ProfileEditMode::Replace);}catch(const std::exception&){rejected=true;}
        check(rejected&&state->session.document().serialized()==before&&state->session.revision()==revision,"Zero relief was not rejected atomically");
        const auto file=output/("surface-relief-"+std::to_string(cases)+".prtz");
        state->session.document().save(file,state->session.calculated_boundaries());
        std::vector<kernel::BodyResult> cached;auto reopened=document::PartDocument::load(file,&cached);
        check(reopened.find_container(feature.id)->feature.sides[0].up_to.from_target_surface,"Native reopen lost relief mode");
        workspace::Workspace cold_live;kernel::OcctKernel cold;cold_live.add_part(reopened,cached,file);
        static_cast<void>(workspace::regenerate_part(cold_live,cold,id));near(volume(cold,*cold_live.open_part(id)),area*2);
        if(!reversed&&!symmetric&&text_like) {
            const auto valid=*state->session.document().find_container(feature.id);
            const auto frame=[](const auto& p){return std::array{p.x,p.y,p.z,p.rotation_x,p.rotation_y,p.rotation_z};};
            const auto sketch_frame=[&](const document::PartDocument& doc) {
                const auto& s=*std::ranges::find(doc.sketches,sketch.id,&sketcher::Sketch::id);
                return std::array{s.world_point(0,0),s.world_point(1,0),s.world_point(0,1)};
            };
            const auto saved_frame=sketch_frame(state->session.document());
            workspace::delete_part_history(live,id,engine,support.id);
            const auto* failed=state->session.document().find_container(feature.id);
            check(failed->feature.sides[0].up_to.from_target_surface&&frame(failed->placement)==frame(valid.placement)&&
                sketch_frame(state->session.document())==saved_frame&&
                state->session.calculated_boundaries().back().calculation_errors.contains(feature.id),
                "Missing relief target lost its mode/frame or advertised valid material");
            const auto failed_file=output/"surface-relief-missing.prtz";
            state->session.document().save(failed_file,state->session.calculated_boundaries());
            std::vector<kernel::BodyResult> failed_cache;const auto failed_reopened=document::PartDocument::load(failed_file,&failed_cache);
            check(failed_reopened.find_container(feature.id)->feature==failed->feature&&
                frame(failed_reopened.find_container(feature.id)->placement)==frame(valid.placement)&&
                sketch_frame(failed_reopened)==saved_frame&&
                failed_cache.back().calculation_errors.contains(feature.id),"Unresolved relief did not reopen with its definition/frame/error");
            check(state->session.undo(),"Relief source deletion Undo failed");near(volume(engine,*state),area*2);
            check(state->session.redo()&&state->session.calculated_boundaries().back().calculation_errors.contains(feature.id),"Relief source deletion Redo lost the broken reference");
            check(state->session.undo(),"Relief source restoration failed");near(volume(engine,*state),area*2);

            document::FamilyTable family;family.columns={"Depth"};
            family.bindings["Depth"]={"dimension",feature.id,"parameter:side0_up_to_length_correction"};
            family.instances={{"Raised",{{"Depth","-1.5"}}},{"Recessed",{{"Depth","0.75"}}}};
            static_cast<void>(workspace::set_family_table(cold_live,id,family));
            for(const auto& row:family.instances) {
                const auto member=workspace::open_family_instance(cold_live,cold,id,row.name);
                const auto* variant=cold_live.open_part(member);
                check(variant->session.document().find_container(feature.id)->feature.sides[0].up_to.from_target_surface,
                    "Family member lost relief mode");
                near(volume(cold,*variant),area*std::abs(std::stod(row.values.at("Depth"))));
            }
            near(volume(cold,*cold_live.open_part(id)),area*2);
            const auto family_file=output/"surface-relief-family.prtz";
            const auto* generic=cold_live.open_part(id);generic->session.document().save(family_file,generic->session.calculated_boundaries());
            std::vector<kernel::BodyResult> family_cache;auto family_reopened=document::PartDocument::load(family_file,&family_cache);
            workspace::Workspace family_live;family_live.add_part(family_reopened,family_cache,family_file);
            const auto member=workspace::open_family_instance(family_live,cold,id,"Raised");
            near(volume(cold,*family_live.open_part(member)),area*1.5);
            std::cout<<"PASS relief source deletion persistence/Undo/Redo and signed Family variants after native reopen\n";
        }
    }
    std::cout<<"PASS "<<cases<<" native relief edits: reversed/symmetric sides, holes and islands, both signs, exact wire, unchanged OK, zero rejection, Undo/Redo and cold reopen\n";
    return cases;
}
unsigned assembly_limit_sources(const std::filesystem::path& source_file,const std::string& source_feature,
        const std::vector<kernel::FaceReference>& target_parents) {
    kernel::OcctKernel engine;workspace::Workspace live;
    std::vector<kernel::BodyResult> cached;auto limits=document::PartDocument::load(source_file,&cached);
    const auto native_source=cached.back();live.add_part(limits,cached,source_file);
    auto stock=document::PartDocument::create_default();auto profile=sketcher::Sketch::create_default();
    static_cast<void>(profile.add_rectangle(-2,0,10,3));auto box=document::PartDocument::create_feature_container(profile.id);
    profile.owner_container_id=box.id;box.feature.sides[0].length=30;stock.sketches={profile};stock.history={box};
    document::BodyHistoryGraph graph;static_cast<void>(graph.create_body("Stock"));
    graph.insert({document::PartHistoryKind::Feature,box.id});stock.set_body_history(graph);stock.resolve_constructions();
    auto stock_geometry=engine.evaluate_history(stock.kernel_operations());engine.ensure_body_properties(stock_geometry.back());
    const auto stock_file=source_file.parent_path()/"assembly-stock.prtz";stock.save(stock_file,stock_geometry);
    live.add_part(stock,stock_geometry,stock_file);
    auto assembly=assembly::AssemblyDocument::create_default();
    auto input=assembly::AssemblyDocument::create_part_occurrence("Limits",limits.document_id,source_file,native_source);
    auto block=assembly::AssemblyDocument::create_part_occurrence("Stock",stock.document_id,stock_file,stock_geometry.back());
    const auto input_id=input.occurrence_id,block_id=block.occurrence_id;
    assembly.components={input,block};assembly.synchronize_history();const auto id=assembly.document_id;
    live.add_assembly(assembly);live.activate(id);
    auto sketch=sketcher::Sketch::create_default();static_cast<void>(sketch.add_rectangle(-2,0,10,3));
    auto cut=document::PartDocument::create_feature_container(sketch.id);sketch.owner_container_id=cut.id;
    cut.combine_mode=document::CombineMode::Subtract;cut.feature.sides[0].extrusion_extent=document::EndCondition::UpTo;
    // Source rows are defined by their original cap ancestry, not by face order
    // or a geometric nearest-face lookup in the test.
    for(std::size_t row=0;row<target_parents.size();++row) {
        std::string suffix=":limit";
        for(const std::string_view text:std::array<std::string_view,3>{target_parents[row].owner_id,
                target_parents[row].semantic_key,target_parents[row].instance_path})
            suffix+=":"+std::to_string(text.size())+":"+std::string(text);
        std::optional<kernel::FaceReference> selected;
        for(const auto& ref:native_source.mesh.original_references.triangle_references)
            if(ref.owner_id==source_feature&&ref.semantic_key.starts_with("end:from:")&&
                    (row==0?ref.semantic_key.find(":limit:")==std::string::npos:ref.semantic_key.ends_with(suffix))) {
                const auto separator=ref.semantic_key.find(':',9);
                const auto count=std::stoul(ref.semantic_key.substr(9,separator-9));
                const auto parent=kernel::feature_side_parent(ref.semantic_key.substr(separator+1,count));
                if(!parent||parent->side!=kernel::FeatureSide::End)continue;
                kernel::FaceReference candidate{ref.owner_id,ref.semantic_key,assembly::InstancePath{}.child(input_id).encoded()};
                if(selected&&*selected!=candidate)throw std::runtime_error("Source cap ancestry is ambiguous: "+
                    selected->semantic_key+" <> "+candidate.semantic_key);
                selected=candidate;
            }
        check(selected.has_value(),"Source cap ancestry is missing");
        document::ExtrusionParameters::EndTarget target;target.reference=*selected;cut.feature.sides[0].targets.push_back(target);
    }
    auto* state=live.open_assembly(id);
    const auto initial=state->session.document().serialized();
    const auto initial_revision=state->session.revision(),initial_calls=kernel::body_calculation_count.load();
    bool creation_rejected=false;
    try {workspace::commit_assembly_profile(live,engine,id,cut,{block_id},workspace::ProfileEditMode::Create,sketch);}
    catch(const workspace::ProfileOperationError& error) {creation_rejected=std::string_view(error.code)=="unsupported_document";}
    check(creation_rejected&&state->session.document().serialized()==initial&&
        state->session.revision()==initial_revision&&kernel::body_calculation_count.load()==initial_calls,
        "Assembly allowed new material authoring or changed state on rejection");
    // Existing authored Assembly cuts retain editing/regeneration support.
    // Seed that native history rather than bypassing the authoring restriction.
    auto authored=state->session.document();
    authored.sketches.push_back(sketch);authored.cuts.push_back({cut,{block_id}});
    authored.synchronize_history();authored.validate_sketch_containers();
    workspace::calculate_resolved_assembly_cuts(engine,authored,false,&live);
    state->session.commit(std::move(authored));
    near(state->session.document().find_occurrence(block_id)->calculated_source->volume,657.);
    check(state->session.document().find_occurrence(input_id)->calculated_source->source_fingerprint==native_source.source_fingerprint,
        "Assembly cutter changed the source Part snapshot");
    const auto accepted=state->session.document().serialized();
    check(state->session.document().find_cut(cut.id)->definition.feature.sides[0].up_to.retained_patches.size()==4,
        "Assembly did not persist accepted native retained choices");
    check(state->session.undo()&&state->session.document().cuts.empty(),"Assembly creation Undo retained the cut");
    check(state->session.redo()&&state->session.document().serialized()==accepted,"Assembly creation Redo lost native limit intent");
    auto changed=state->session.document().find_cut(cut.id)->definition;changed.feature.sides[0].up_to.length_correction=-1.5;
    workspace::commit_assembly_profile(live,engine,id,changed,{block_id},workspace::ProfileEditMode::Replace);
    near(state->session.document().find_occurrence(block_id)->calculated_source->volume,711.);
    const auto revision=state->session.revision();
    workspace::commit_assembly_profile(live,engine,id,state->session.document().find_cut(cut.id)->definition,{block_id},workspace::ProfileEditMode::Replace);
    check(state->session.revision()==revision,"Unchanged Assembly ordered limit created a transaction");
    const auto file=source_file.parent_path()/"assembly-ordered-limits.asmz";state->session.document().save(file);
    auto reopened=assembly::AssemblyDocument::load(file);
    check(reopened.find_cut(cut.id)->definition.feature==state->session.document().find_cut(cut.id)->definition.feature,
        "Assembly save/reopen changed ordered limit intent");
    workspace::Workspace cold_live;kernel::OcctKernel cold;cold_live.add_assembly(std::move(reopened),file);cold_live.activate(id);
    workspace::regenerate_assembly(cold_live,cold,id);
    near(cold_live.open_assembly(id)->session.document().find_occurrence(block_id)->calculated_source->volume,711.);
    auto moved=cold_live.open_assembly(id)->session.document();moved.find_occurrence(input_id)->placement.z=.5;
    cold_live.open_assembly(id)->session.commit(std::move(moved));workspace::regenerate_assembly(cold_live,cold,id);
    near(cold_live.open_assembly(id)->session.document().find_occurrence(block_id)->calculated_source->volume,693.);
    check(cold_live.open_assembly(id)->session.document().find_occurrence(input_id)->calculated_source->source_fingerprint==native_source.source_fingerprint,
        "Moving the source occurrence rewrote its source Part geometry");
    auto relief=cold_live.open_assembly(id)->session.document().find_cut(cut.id)->definition;
    relief.feature.sides[0].up_to.from_target_surface=true;
    workspace::commit_assembly_profile(cold_live,cold,id,relief,{block_id},workspace::ProfileEditMode::Replace);
    near(cold_live.open_assembly(id)->session.document().find_occurrence(block_id)->calculated_source->volume,1026.);
    const auto relief_file=source_file.parent_path()/"assembly-surface-relief.asmz";
    cold_live.open_assembly(id)->session.document().save(relief_file);
    const auto relief_reopened=assembly::AssemblyDocument::load(relief_file);
    check(relief_reopened.find_cut(cut.id)->definition.feature.sides[0].up_to.from_target_surface&&
        relief_reopened.find_cut(cut.id)->definition.combine_mode==document::CombineMode::Subtract,
        "Assembly native relief lost its subtract-only mode");
    workspace::Workspace relief_live;kernel::OcctKernel relief_engine;relief_live.add_assembly(relief_reopened,relief_file);
    workspace::regenerate_assembly(relief_live,relief_engine,id);
    near(relief_live.open_assembly(id)->session.document().find_occurrence(block_id)->calculated_source->volume,1026.);
    auto relief_input=relief_reopened;
    for(auto& component:relief_input.components)
        component.calculated_source=relief_reopened.find_cut(cut.id)->input_component_bodies.at(component.occurrence_id);
    const auto& relief_definition=relief_reopened.find_cut(cut.id)->definition;
    kernel::OcctKernel relief_preview;
    const auto relief_wire=relief_preview.calculate_feature_preview(
        workspace::feature_preview_operation(relief_input.feature_document(),relief_definition),{}, {},
        workspace::feature_preview_assembly_input(relief_input,{block_id}),
        workspace::feature_preview_external_sources(relief_input,relief_definition));
    bool original_limit=false,corrected_limit=false;
    for(const auto& edge:relief_wire)for(const auto point:edge.points) {
        const double height=(point.x<2?point.x+10:point.x<6?12:15-.5*point.x)+1.25;
        check(point.z<=height+1e-5&&point.z>=height-1.5-1e-5,
            "Assembly relief preview left the layer between its moved native targets");
        original_limit|=std::abs(point.z-height)<1e-5;
        corrected_limit|=std::abs(point.z-height+1.5)<1e-5;
    }
    check(original_limit&&corrected_limit,"Assembly relief preview lost an original or corrected cap");
    check(cold_live.open_assembly(id)->session.undo(),"Assembly relief Undo failed");
    near(cold_live.open_assembly(id)->session.document().find_occurrence(block_id)->calculated_source->volume,693.);
    std::cout<<"PASS Assembly relief: selected occurrence cut, source placement, native reopen, cold regeneration and Undo\n";
    auto mixed=cold_live.open_assembly(id)->session.document().find_cut(cut.id)->definition;
    mixed.feature.sides[1].operation=document::FeatureSideOperation::Extrusion;
    mixed.feature.sides[1].extrusion_extent=document::EndCondition::ThroughAll;
    workspace::commit_assembly_profile(cold_live,cold,id,mixed,{block_id},workspace::ProfileEditMode::Replace);
    const auto& mixed_document=cold_live.open_assembly(id)->session.document();
    near(mixed_document.find_occurrence(block_id)->calculated_source->volume,693.);
    auto before=mixed_document;
    for(auto& component:before.components)component.calculated_source=mixed_document.find_cut(cut.id)->input_component_bodies.at(component.occurrence_id);
    const auto operation=workspace::feature_preview_operation(before.feature_document(),mixed_document.find_cut(cut.id)->definition);
    kernel::OcctKernel preview_kernel;
    const auto draft=preview_kernel.calculate_feature_preview(operation,{}, {},workspace::feature_preview_assembly_input(before,{block_id}),
        workspace::feature_preview_external_sources(before,mixed_document.find_cut(cut.id)->definition));
    double minimum=1e100;for(const auto& edge:draft)for(const auto p:edge.points)minimum=std::min(minimum,p.z);
    near(minimum,-1.);
    double accepted_minimum=1e100;
    for(const auto& edge:mixed_document.find_cut(cut.id)->preview_wire)
        if(edge.reference.owner_id==cut.id)for(const auto p:edge.points)accepted_minimum=std::min(accepted_minimum,p.z);
    near(accepted_minimum,minimum);
    const auto wire_packet=[](const assembly::AssemblyDocument& value,const std::string& owner) {
        kernel::ViewerReferenceGeometry wire;wire.edges=value.find_cut(owner)->preview_wire;
        check(!wire.edges.empty(),"Assembly cut did not retain its own wire");
        for(const auto& edge:wire.edges)
            check(edge.reference.owner_id==owner&&edge.reference.instance_path.empty()&&!edge.parameter_seam,
                "Assembly preview contains component geometry or parameter seams");
        return document::serialize_viewer_reference_geometry(wire);
    };
    const auto mixed_wire=wire_packet(mixed_document,cut.id);
    const auto mixed_file=source_file.parent_path()/"assembly-mixed-limits.asmz";mixed_document.save(mixed_file);
    auto without_wire=mixed_document;without_wire.find_cut(cut.id)->preview_wire.clear();
    const auto baseline_file=source_file.parent_path()/"assembly-mixed-no-wire-measurement.asmz";
    without_wire.save(baseline_file);
    std::cout<<"Assembly stored wire overhead: "<<std::filesystem::file_size(mixed_file)-std::filesystem::file_size(baseline_file)
        <<" bytes for "<<mixed_document.find_cut(cut.id)->preview_wire.size()<<" edges\n";
    const auto mixed_cold=assembly::AssemblyDocument::load(mixed_file);
    check(mixed_cold.find_cut(cut.id)->definition==mixed_document.find_cut(cut.id)->definition,
        "Mixed Assembly limit save/reopen changed the authored definition");
    check(wire_packet(mixed_cold,cut.id)==mixed_wire,"Cold reopening changed the stored Assembly cutter wire");
    auto invalid=mixed_cold.serialized();invalid["cuts"][0].erase("preview_wire");
    bool rejected=false;
    try {static_cast<void>(assembly::AssemblyDocument::from_serialized(invalid));}
    catch(const std::exception&) {rejected=true;}
    check(rejected,"Assembly accepted a missing required preview packet");
    invalid=mixed_cold.serialized();invalid["cuts"][0]["preview_wire"]["references"][0]["owner"]="foreign-component";
    rejected=false;
    try {static_cast<void>(assembly::AssemblyDocument::from_serialized(invalid));}
    catch(const std::exception&) {rejected=true;}
    check(rejected,"Assembly accepted another owner's preview wire");
    check(cold_live.open_assembly(id)->session.undo()&&cold_live.open_assembly(id)->session.redo(),"Mixed Assembly limit Undo/Redo failed");
    check(wire_packet(cold_live.open_assembly(id)->session.document(),cut.id)==mixed_wire,
        "Assembly Undo/Redo changed the cutter wire");
    return 15;
}
}
int main(int argc,char** argv){QCoreApplication app(argc,argv);try {
    if(const auto* file=std::getenv("ZIMA_VERIFY_REVOLVED_TARGET_SOURCE")) {
        kernel::OcctKernel engine;std::vector<kernel::BodyResult> saved;
        auto doc=document::PartDocument::load(file,&saved);
        workspace::Workspace live;live.add_part(doc,saved,file);live.activate(doc.document_id);
        const auto feature=std::ranges::find_if(doc.history,[](const auto& item){return
            item.feature_kind==document::FeatureKind::Feature&&item.feature.type==document::FeatureType::Modeling&&
            !item.feature.sides[0].targets.empty();});
        check(feature!=doc.history.end(),"Source fixture has no Up-to Feature");
        auto* state=live.open_part(doc.document_id);
        for(int pass=0;pass<2;++pass) {
            if(pass)static_cast<void>(workspace::materialize_part_history_input_boundary(live,engine,doc.document_id,feature->id));
            const auto wire=exact_draft(*state,*feature);std::cout<<"Draft pass "<<pass<<" edges="<<wire.size()<<'\n';
        }
        for(double correction:{.25,-.2,0.}) {
            auto pending=*state->session.document().find_container(feature->id);
            pending.feature.sides[0].up_to.length_correction=correction;
            workspace::commit_profile(live,engine,doc.document_id,pending,workspace::ProfileEditMode::Replace);
            check(!state->session.calculated_boundaries().back().calculation_errors.contains(feature->id),"Up-to edit failed");
            check(state->session.undo()&&state->session.redo(),"Revolved source edit Undo/Redo failed");
            check(state->session.document().find_container(feature->id)->feature.sides[0].targets.front().reference==
                feature->feature.sides[0].targets.front().reference,"Up-to edit changed selected source identity");
        }
        const auto output=std::filesystem::temp_directory_path()/"zima-revolved-up-to-edited.prtz";
        state->session.document().save(output,state->session.calculated_boundaries());
        std::vector<kernel::BodyResult> reopened_cache;const auto reopened=document::PartDocument::load(output,&reopened_cache);
        check(!reopened_cache.back().calculation_errors.contains(feature->id)&&reopened.find_container(feature->id),"Up-to reopen failed");
        std::cout<<"Revolved source preview, repeated edits, Undo/Redo and native reopen passed\n";return 0;
    }
    if(const auto* file=std::getenv("ZIMA_VERIFY_TANGENT_SOURCE")){kernel::OcctKernel engine;verify_saved_tangent_case(engine,file);return 0;}
    document::ExtrusionParameters::EndTarget half_space_target;
    half_space_target.kind=document::EndTargetKind::Plane;
    half_space_target.fallback_origin={0,0,10};
    half_space_target.fallback_normal={0,0,1};
    check(document::profile_target_half_space({0,0,0},{0,0,2},half_space_target)==1,
        "A parallel Up-to Plane lost its profile half-space");
    half_space_target.fallback_normal={1,0,0};
    check(!document::profile_target_half_space({0,0,0},{0,0,2},half_space_target),
        "An intersecting Up-to Plane was assigned to one profile half-space");
    half_space_target.kind=document::EndTargetKind::Point;
    check(document::profile_target_half_space({0,0,0},{0,0,2},half_space_target)==1,
        "An Up-to Point lost its profile half-space");
    unsigned cases=correction_relations<document::PartDocument>()+correction_relations<assembly::AssemblyDocument>()+assembly_through_all_input();
    const auto output=std::filesystem::temp_directory_path()/
        ("zima-ordered-feature-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    check(std::filesystem::create_directory(output),"Native evidence directory already exists");
    cases+=surface_relief_contract(output);
    cases+=independent_limits(output);
    for(bool concave:{false,true})for(bool symmetric:{false,true}) {
        kernel::OcctKernel kernel;workspace::Workspace live;auto part=document::PartDocument::create_default();
        document::BodyHistoryGraph graph;static_cast<void>(graph.create_body("Ordered limits"));part.set_body_history(graph);
        const auto id=part.document_id;live.add_part(part);live.activate(id);
        const std::array<std::array<double,2>,3> planes=concave?
            std::array<std::array<double,2>,3>{{{{-1,12}},{{0,10}},{{1,4}}}}:
            std::array<std::array<double,2>,3>{{{{1,10}},{{0,12}},{{-.5,15}}}};
        const std::array<double,3> first{{-2,2.3,6.3}},last{{1.7,5.7,10}};
        std::vector<document::HistoryContainer> sources;
        for(unsigned row=0;row<3;++row) {
            auto target=source(planes[row][0],planes[row][1],first[row],last[row],row);
            check(workspace::commit_general_surface(live,kernel,id,target),"Native source creation did not commit");sources.push_back(target);
        }
        auto* state=live.open_part(id);const auto source_history=state->session.document().history;
        auto sketch=sketcher::Sketch::create_default();static_cast<void>(sketch.add_rectangle(-2,0,10,3));
        auto feature=document::PartDocument::create_feature_container(sketch.id);sketch.owner_container_id=feature.id;
        feature.feature.symmetric=symmetric;feature.feature.sides[0].extrusion_extent=document::EndCondition::UpTo;
        for(const auto& target:sources) {
            document::ExtrusionParameters::EndTarget requested;requested.reference={target.id,"surface:from:"+target.feature_id,{}};
            feature.feature.sides[0].targets.push_back(workspace::resolve_profile_end_target(state->session.document(),
                state->session.calculated_boundaries(),graph.active_body_id(),requested));
        }
        try{workspace::commit_profile(live,kernel,id,feature,workspace::ProfileEditMode::Create,sketch);}
        catch(const std::exception&) {
            for(const auto& target:sources) {
                const auto body=kernel.evaluate_history({{target.id,document::general_surface_request(state->session.document(),target)}}).back();
                BRep_Builder builder;TopoDS_Shape shape;std::istringstream input(body.kernel_shape);BRepTools::Read(shape,input,builder);
                for(TopExp_Explorer face(shape,TopAbs_FACE);face.More();face.Next()) {
                    const auto basis=BRep_Tool::Surface(TopoDS::Face(face.Current()));
                    GeomLib_IsPlanarSurface planar(basis,1e-7);double deviation=0;
                    if(planar.IsPlanar())if(auto spline=occ::down_cast<Geom_BSplineSurface>(basis))
                        for(int u=1;u<=spline->NbUPoles();++u)for(int v=1;v<=spline->NbVPoles();++v)
                            deviation=std::max(deviation,planar.Plan().Distance(spline->Pole(u,v)));
                    std::cerr<<target.name<<" plane="<<planar.IsPlanar()<<" pole_deviation="<<deviation<<'\n';
                }
            }
            auto candidate=state->session.document();candidate.sketches.push_back(sketch);
            candidate.insert_history_entry(document::PartHistoryKind::Feature,feature.id);candidate.history.push_back(feature);candidate.resolve_constructions();
            try{static_cast<void>(kernel.evaluate_history(candidate.kernel_operations()));}
            catch(const kernel::detail::OrderedLimitError& error){std::cerr<<"Create reason="<<static_cast<int>(error.failure)<<" rows="<<error.row<<","<<error.other_row<<'\n';}
            throw;
        }
        state=live.open_part(id);
        const double base=concave?408.:396.,factor=symmetric?2.:1.;near(volume(kernel,*state),factor*base);
        const auto& stored=state->session.document().find_container(feature.id)->feature;
        check(stored.sides[0].up_to.retained_patches.size()==4,"Accepted retained sides were not stored in the native owner");
        check(stored.sides[0].up_to.primary_cap_source==feature.feature.sides[0].targets.front().reference,
            "The original cap was not anchored to its authored target");
        for(const auto& old:source_history)check(*state->session.document().find_container(old.id)==old,"Feature creation modified a reference source");++cases;
        const auto revision=state->session.revision();const auto* calculated=state->session.calculated_boundaries().data();
        workspace::commit_profile(live,kernel,id,*state->session.document().find_container(feature.id),workspace::ProfileEditMode::Replace);
        check(state->session.revision()==revision&&state->session.calculated_boundaries().data()==calculated,
            "Unchanged ordered Feature OK recalculated or created an Undo step");++cases;
        check(state->session.undo()&&!state->session.document().find_container(feature.id),"Ordered Feature creation Undo failed");
        check(state->session.redo()&&state->session.document().find_container(feature.id),"Ordered Feature creation Redo failed");near(volume(kernel,*state),factor*base);++cases;
        for(double correction:{1.5,-1.5,0.,.75}) {
            const auto before=state->session.document().serialized();auto changed=*state->session.document().find_container(feature.id);
            const auto choices=changed.feature.sides[0].up_to.retained_patches;
            changed.feature.sides[0].up_to.length_correction=correction;
            const auto wire=exact_draft(*state,changed);
            bool reaches_limit=false;
            for(const auto& edge:wire)for(const auto p:edge.points) {
                const double height=(concave?(p.x<2?12-p.x:p.x<6?10:p.x+4):(p.x<2?p.x+10:p.x<6?12:15-.5*p.x))+correction;
                check(std::abs(p.z)<=height+1e-5,"Exact draft exceeded the independent joined-plane limit");
                reaches_limit|=std::abs(std::abs(p.z)-height)<1e-5;
            }
            check(reaches_limit,"Exact draft substituted its nominal length for the actual targets");
            workspace::commit_profile(live,kernel,id,changed,workspace::ProfileEditMode::Replace);near(volume(kernel,*state),factor*(base+36*correction));
            compare_accepted_wire(*state,feature.id,wire);
            check(state->session.document().find_container(feature.id)->feature.sides[0].up_to.retained_patches==choices,
                "A correction edit reselected a retained source side");
            const auto after=state->session.document().serialized();check(state->session.undo()&&state->session.document().serialized()==before,"Correction Undo changed the prior document");
            check(state->session.redo()&&state->session.document().serialized()==after,"Correction Redo did not restore the accepted definition");++cases;
        }
        auto reordered=*state->session.document().find_container(feature.id);
        std::ranges::reverse(reordered.feature.sides[0].targets);document::prune_feature_up_to_patch_choices(reordered.feature.sides[0]);
        workspace::commit_profile(live,kernel,id,reordered,workspace::ProfileEditMode::Replace);near(volume(kernel,*state),factor*(base+27));++cases;
        check(state->session.document().find_container(feature.id)->feature.sides[0].up_to.primary_cap_source==
            feature.feature.sides[0].targets.front().reference,"Row reordering transferred the original cap to another plane");
        const auto& packet=state->session.calculated_boundaries().back().mesh.original_references;
        std::size_t original_cap_triangles=0;
        for(std::size_t i=0;i<packet.triangle_references.size();++i) {
            const auto& ref=packet.triangle_references[i];
            if(ref.owner_id!=feature.id||ref.semantic_key.find(":limit:")!=std::string::npos||
                (!ref.semantic_key.starts_with("end:from:")&&!ref.semantic_key.starts_with("start:from:")))continue;
            for(unsigned j=0;j<3;++j) {
                const auto point=packet.vertices[packet.triangles[3*i+j]];
                if(std::abs(point.z)<1e-7)continue;
                near(std::abs(point.z),planes[0][0]*point.x+planes[0][1]+.75);++original_cap_triangles;
            }
        }
        check(original_cap_triangles>0,"Native reordered Feature lost its original cap reference");
        const auto before_bad=state->session.document().serialized();const auto bad_revision=state->session.revision();
        auto invalid=*state->session.document().find_container(feature.id);std::swap(invalid.feature.sides[0].targets[0],invalid.feature.sides[0].targets[1]);
        document::prune_feature_up_to_patch_choices(invalid.feature.sides[0]);bool rejected=false;
        try{workspace::commit_profile(live,kernel,id,invalid,workspace::ProfileEditMode::Replace);}
        catch(const kernel::OrderedUpToError& error){rejected=error.row<3&&error.other_row<3;}
        check(rejected&&state->session.document().serialized()==before_bad&&state->session.revision()==bad_revision,
            "An invalid target order changed the native session");++cases;
        workspace::commit_profile(live,kernel,id,invalid,workspace::ProfileEditMode::Replace,{},workspace::ProfileFailurePolicy::KeepDefinition);
        check(state->session.document().find_container(feature.id)->feature==invalid.feature&&
            state->session.calculated_boundaries().back().calculation_errors.contains(feature.id),
            "Keeping a failed Feature lost its definition or advertised valid geometry");
        const auto failed_file=output/(std::string(concave?"concave":"convex")+(symmetric?"-symmetric":"-end")+"-failed.prtz");
        state->session.document().save(failed_file,state->session.calculated_boundaries());
        std::vector<kernel::BodyResult> failed_geometry;auto failed_document=document::PartDocument::load(failed_file,&failed_geometry);
        check(failed_document.find_container(feature.id)->feature==invalid.feature&&failed_geometry.back().calculation_errors.contains(feature.id),
            "Native reopening discarded the failed definition or its error");
        check(state->session.undo()&&state->session.document().serialized()==before_bad,"Undo did not restore the valid Feature before its failed edit");
        check(state->session.redo()&&state->session.calculated_boundaries().back().calculation_errors.contains(feature.id),"Redo did not restore the failed Feature");
        auto repaired=*state->session.document().find_container(feature.id);repaired.feature=reordered.feature;
        workspace::commit_profile(live,kernel,id,repaired,workspace::ProfileEditMode::Replace);near(volume(kernel,*state),factor*(base+27));
        check(state->session.document().serialized()==before_bad,"Repair changed the original target identities or source history");++cases;
        const auto missing_revision=state->session.revision();
        auto missing=*state->session.document().find_container(feature.id);
        missing.feature.sides[0].targets[1].reference.owner_id="missing-ordered-source";
        document::prune_feature_up_to_patch_choices(missing.feature.sides[0]);rejected=false;
        try{workspace::commit_profile(live,kernel,id,missing,workspace::ProfileEditMode::Replace);}
        catch(const kernel::OrderedUpToError& error){rejected=error.failure==kernel::OrderedUpToFailure::InvalidInput&&error.row==1&&error.other_row==1;}
        check(rejected&&state->session.document().serialized()==before_bad&&state->session.revision()==missing_revision,
            "Missing source rejection lost its row or changed the native session");++cases;
        const auto file=output/(std::string(concave?"concave":"convex")+(symmetric?"-symmetric":"-end")+".prtz");
        state->session.document().save(file,state->session.calculated_boundaries());
        std::vector<kernel::BodyResult> cache;auto reopened=document::PartDocument::load(file,&cache);
        check(reopened.find_container(feature.id)->feature==state->session.document().find_container(feature.id)->feature,
            "Native save/reopen changed the ordered limit definition");
        for(const auto& boundary:cache)check(boundary.resolved_up_to_limits.empty(),"Ephemeral resolution receipts were persisted instead of native intent");
        kernel::OcctKernel cold;workspace::Workspace loaded;loaded.add_part(reopened,cache,file);loaded.activate(id);
        static_cast<void>(workspace::regenerate_part(loaded,cold,id));near(volume(cold,*loaded.open_part(id)),factor*(base+27));++cases;
        if(!concave&&!symmetric) {
            std::vector<kernel::FaceReference> parents;
            for(const auto& target:feature.feature.sides[0].targets)parents.push_back(target.reference);
            if(!std::getenv("ZIMA_VERIFY_PART_LIMITS_ONLY"))cases+=assembly_limit_sources(file,feature.id,parents);
        }
    }
    std::cout<<"PASS "<<cases<<" native ordered Feature checks: original finite faces, automatic choice persistence, symmetry, repeated corrections, unchanged OK, row identity/rejection, Undo/Redo, native save/reopen and explicit cold regeneration. Evidence: "<<output.generic_string()<<'\n';
}catch(const kernel::OrderedUpToError& error){std::cerr<<error.what()<<" code="<<static_cast<int>(error.failure)<<" rows="<<error.row<<","<<error.other_row<<'\n';return 1;}
catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
