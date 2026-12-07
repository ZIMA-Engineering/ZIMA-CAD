#include <zima/workspace/native_documents.hpp>
#include <zima/workspace/bend_operations.hpp>
#include <zima/workspace/operation_input.hpp>
#include <zima/document/bend.hpp>
#include <zima/document/viewer_packet_json.hpp>
#include <zima/kernel/sheet_material.hpp>
#include <zima/kernel/sheet_attachment_reference.hpp>
#include <zima/command_host/host.hpp>
#include <zima/workspace/modeling_confirmation.hpp>
#include <zima/workspace/sheet_profile_operations.hpp>
#include <zima/workspace/profile_operations.hpp>
#include <zima/workspace/sketch_operations.hpp>
#include <fstream>
#include <iostream>
#include <cmath>
#include <numbers>

using namespace zima;
namespace {
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
double distance(kernel::Vec3 a,kernel::Vec3 b){return std::hypot(a.x-b.x,a.y-b.y,a.z-b.z);}
auto authored(nlohmann::json value) {
    // Undo retains dimension-number allocations; existing numbers must not be recycled.
    value.erase("dimension_identifiers");value.erase("calculation_definition_fingerprint");return value;
}
std::pair<document::HistoryContainer,sketcher::Sketch> draft(const kernel::ViewerEdge& edge,const kernel::VertexReference& anchor) {
    auto feature=document::PartDocument::create_sketch_container();feature.feature_kind=document::FeatureKind::Bend;
    auto sketch=sketcher::Sketch::create_default();sketch.owner_container_id=feature.id;
    document::initialize_bend_start_profile(sketch,5);
    feature.bend.sketch_id=sketch.id;feature.bend.sheet_attachment=true;feature.bend.angle_degrees=90;
    feature.bend.radius=1;feature.bend.radius_follows_thickness=true;
    feature.placement.references=document::bend_sheet_references(edge,anchor);
    if(anchor==kernel::sheet_edge_midpoint_reference(edge.reference))document::center_sheet_attachment_profile(sketch,false);
    return {feature,sketch};
}
std::string generated_fixture(workspace::Workspace& live,kernel::OcctKernel& kernel,const std::filesystem::path& output) {
    auto part=document::PartDocument::create_default();document::BodyHistoryGraph bodies;
    static_cast<void>(bodies.create_body("Bend attachment"));part.set_body_history(bodies);
    live.add_part(part);live.activate(part.document_id);
    auto directory=output;
    command_host::Host host(live,kernel,directory);
    const auto run=[&](const char* command,commands::Json args) {
        const auto result=host.execute({{"command",command},{"arguments",args}});
        if(!result.ok)throw std::runtime_error(result.message);return result.data;
    };
    const auto base=run("flat.create",{{"width_mm",166.303955078125},{"height_mm",105.4449462890625},{"thickness_mm",1.}}).at("container").get<std::string>();
    auto geometry=document::sheet_attachment_reference_geometry(workspace::calculated_operation_input(live.open_part(part.document_id)->session,{})->mesh);
    const auto edge=std::ranges::find_if(geometry.edges,[&](const auto& e){return e.reference.owner_id==base&&
        kernel::sheet_edge_role(e)==kernel::SheetEdgeRole::Boundary&&std::abs(e.points.front().x-166.303955078125)<1e-8&&
        std::abs(e.points.back().x-166.303955078125)<1e-8&&std::abs(e.points.front().z)<1e-8;});
    check(edge!=geometry.edges.end(),"Missing generated base attachment");
    const auto bend=run("bend.create",{{"edge_owner",base},{"edge_key",edge->reference.semantic_key},{"radius_mm",1.},{"angle_degrees",90.}}).at("container").get<std::string>();
    geometry=document::sheet_attachment_reference_geometry(workspace::calculated_operation_input(live.open_part(part.document_id)->session,{})->mesh);
    const auto end=std::ranges::find_if(geometry.edges,[&](const auto& e){return e.reference.owner_id==bend&&
        kernel::sheet_edge_role(e)==kernel::SheetEdgeRole::Boundary&&std::abs(e.points.front().x-168.303955078125)<1e-7&&
        std::abs(e.points.back().x-168.303955078125)<1e-7&&std::abs(e.points.front().z-2)<1e-7&&std::abs(e.points.back().z-2)<1e-7;});
    check(end!=geometry.edges.end(),"Missing generated Bend end");
    run("flat.create",{{"edge_owner",bend},{"edge_key",end->reference.semantic_key},{"height_mm",50.}});
    return part.document_id;
}
void confirmation(const document::PartDocument& source,const std::vector<kernel::BodyResult>& cache,
        const kernel::ViewerEdge& edge,const std::filesystem::path& output,bool edit,bool preparation) {
    workspace::Workspace live;kernel::OcctKernel kernel;live.add_part(source,cache);const auto id=source.document_id;
    auto [feature,sketch]=draft(edge,edge.edge_treatment_endpoint_references.back());
    if(edit) {
        workspace::commit_bend(live,kernel,id,feature,sketch);
        feature=*live.open_part(id)->session.document().find_container(feature.id);
        sketch=*std::ranges::find(live.open_part(id)->session.document().sketches,feature.bend.sketch_id,&sketcher::Sketch::id);
    }
    auto* state=live.open_part(id);const auto before=state->session.document().serialized();const auto revision=state->session.revision();
    document::prepare_bend_sketches(feature,sketch,document::sheet_metal_defaults(source));
    if(preparation)feature.placement.references[1].flip=true;
    else feature.placement.references.front().flip=true;
    workspace::ModelingConfirmation pending;unsigned calculations{};
    workspace::CalculationExecutionScope counted([&](auto action){++calculations;action();});
    unsigned submission{};
    const auto submit=[&](bool failure) {
        workspace::ModelingConfirmationAttempt attempt(pending,live,id);bool rejected=false;
        try {static_cast<void>(workspace::commit_bend(live,kernel,id,feature,sketch));}
        catch(const std::exception& error){rejected=true;std::cout<<"Confirmation "<<edit<<'/'<<preparation<<'/'<<++submission<<": "<<error.what()<<" acknowledged="<<attempt.failed()<<'\n';}
        check(rejected==failure&&attempt.failed()==failure,"Wrong failed Bend first/second OK contract");
    };
    submit(true);check(state->session.revision()==revision&&state->session.document().serialized()==before,"First failed OK changed the native definition");
    pending.clear();submit(true); // Cancel discards the acknowledgement and keeps the document private.
    const auto initial_count=calculations;feature.bend.angle_degrees=75;submit(true);
    check(calculations>initial_count,"Changed Bend input reused an earlier failure");
    state->session.update_calculated_boundaries(state->session.calculated_boundaries());
    const auto changed_count=calculations;submit(true);check(calculations>changed_count,"Changed source reused an earlier failure");
    const auto confirmed_count=calculations;submit(false);
    check(calculations==confirmed_count&&state->session.revision()==revision+1,"Second OK recalculated or added more than one Undo record");
    check(state->session.calculated_boundaries().back().calculation_errors.contains(feature.id),"Failed Bend was committed as valid material");
    const auto saved=state->session.document().serialized();
    const auto file=output/(std::string(preparation?"preparation-":"placement-")+(edit?"failed-edit.prtz":"failed-create.prtz"));state->session.document().save(file,state->session.calculated_boundaries());
    auto reopened=document::PartDocument::load(file);kernel::OcctKernel fresh;
    const auto regenerated=workspace::calculate_part_with_resolved_references(fresh,reopened);
    check(regenerated.back().calculation_errors.contains(feature.id),"Cold regeneration fabricated valid failed Bend material");
    check(state->session.undo(),"Failed Bend Undo record missing");
    const auto restored=state->session.document().serialized();
    check(authored(restored)==authored(before),"Failed Bend Undo changed prior history");
    for(const auto& allocation:before.at("dimension_identifiers").at("entries"))
        check(std::ranges::find(restored.at("dimension_identifiers").at("entries"),allocation)!=
            restored.at("dimension_identifiers").at("entries").end(),"Bend Undo renumbered an existing dimension");
    check(state->session.redo()&&state->session.document().serialized()==saved,"Failed Bend Redo lost its private definition");
    feature.placement.references.front().flip=false;feature.placement.references.front().orientation_drives_rotation=true;
    feature.placement.references[1].flip=false;
    static_cast<void>(workspace::commit_bend(live,kernel,id,feature,sketch));
    check(state->session.calculated_boundaries().back().calculation_errors.empty(),"Repairing the Bend retained an obsolete failure");
}
void revolution_source_changes(const std::filesystem::path& directory) {
    for(unsigned anchor:{0u,1u,2u}) {
        workspace::Workspace live;kernel::OcctKernel kernel;
        auto part=document::PartDocument::create_default();document::BodyHistoryGraph bodies;
        static_cast<void>(bodies.create_body("Revolution source changes"));part.set_body_history(bodies);
        const auto id=part.document_id;live.add_part(part);live.activate(id);
        auto working_directory=directory;command_host::Host host(live,kernel,working_directory);
        const auto run=[&](const char* command,commands::Json args=commands::Json::object()) {
            const auto result=host.execute({{"command",command},{"arguments",args}});
            if(!result.ok)throw std::runtime_error(result.message);return result.data;
        };
        const auto source=run("flat.create",{{"width_mm",30.},{"height_mm",12.},{"thickness_mm",1.}});
        auto* state=live.open_part(id);const auto flat=source.at("container").get<std::string>();
        const auto source_sketch=source.at("sketch").get<std::string>();
        auto geometry=document::sheet_attachment_reference_geometry(workspace::calculated_operation_input(state->session,{})->mesh);
        const auto found=std::ranges::find_if(geometry.edges,[&](const auto& e){return e.reference.owner_id==flat&&
            kernel::sheet_edge_role(e)==kernel::SheetEdgeRole::Boundary&&e.points.size()==2&&
            std::abs(e.points.front().x-30)<1e-7&&std::abs(e.points.back().x-30)<1e-7&&
            std::abs(e.points.front().z)<1e-7&&std::abs(e.points.back().z)<1e-7;});
        check(found!=geometry.edges.end(),"Revolution source fixture lacks its boundary");const auto edge=*found;
        auto sketch=sketcher::Sketch::create_default();auto feature=document::PartDocument::create_revolution_container(sketch.id);
        document::initialize_sheet_revolution(feature,sketch,{});feature.revolution.sheet_attachment=true;
        feature.placement.references=document::bend_sheet_references(edge,edge.edge_treatment_endpoint_references.front());
        auto draft=state->session.document();draft.insert_history_entry(document::PartHistoryKind::Feature,feature.id);
        draft.history.push_back(feature);draft.sketches.push_back(sketch);
        workspace::resolve_sheet_feature_drafts(draft,{feature.id},geometry);
        draft.find_container(feature.id)->placement.references=document::bend_sheet_references(edge,anchor==2?
            kernel::sheet_edge_midpoint_reference(edge.reference):edge.edge_treatment_endpoint_references[anchor]);
        workspace::resolve_sheet_feature_drafts(draft,{feature.id},geometry);
        feature=*draft.find_container(feature.id);sketch=*std::ranges::find(draft.sketches,sketch.id,&sketcher::Sketch::id);
        workspace::commit_profile(live,kernel,id,feature,workspace::ProfileEditMode::Create,sketch);
        const auto current=[&]{return workspace::document_sketch(live,id,sketch.id);};
        const auto initial=current();const auto refs=state->session.document().find_container(feature.id)->placement.references;
        const auto axis=std::ranges::find(initial.segments,feature.revolution.axis_segment_id,&sketcher::SketchSegment::id);
        const std::array axis_ids{axis->first_point_id,axis->second_point_id};
        const auto expected_origin=[&](const auto& e){return anchor==2?kernel::Vec3{
            (e.points.front().x+e.points.back().x)*.5,(e.points.front().y+e.points.back().y)*.5,
            (e.points.front().z+e.points.back().z)*.5}:e.points[anchor?e.points.size()-1:0];};
        const auto old_origin=expected_origin(edge);
        double width=30.,height=12.;
        for(const auto size:{std::array{37.,12.},std::array{37.,19.},std::array{26.,9.},std::array{30.,12.}}) {
            check(workspace::mutate_document_sketch(live,id,source_sketch,[&](auto& s){
                for(auto& p:s.points){p.x*=size[0]/width;p.y*=size[1]/height;}
            }),"Source profile change was ignored");
            width=size[0];height=size[1];run("regenerate");
            check(state->session.calculated_boundaries().back().calculation_errors.empty(),"Changed source invalidated attached Revolution");
            geometry=document::sheet_attachment_reference_geometry(workspace::calculated_operation_input(state->session,feature.id)->mesh);
            const auto changed=std::ranges::find_if(geometry.edges,[&](const auto& e){return e.reference==edge.reference;});
            check(changed!=geometry.edges.end(),"Source dimension edit replaced its boundary identity");
            const auto origin=expected_origin(*changed);const auto result=current();
            check(distance(result.resolved_origin,origin)<1e-7,"Revolution did not follow its changed exact source anchor");
            for(const auto& point_id:axis_ids) {
                const auto* a=initial.find_point(point_id);const auto* b=result.find_point(point_id);
                const auto old=initial.world_point(a->x,a->y),now=result.world_point(b->x,b->y);
                check(distance(now,{old.x+origin.x-old_origin.x,old.y+origin.y-old_origin.y,old.z+origin.z-old_origin.z})<1e-7,
                    "Source movement was mistaken for a stationary-edge anchor switch");
            }
            check(state->session.document().find_container(feature.id)->placement.references==refs,"Source edit changed attachment identities");
            const auto file=directory/("revolution-source-"+std::to_string(anchor)+".prtz");
            state->session.document().save(file,state->session.calculated_boundaries());
            auto reopened=document::PartDocument::load(file);kernel::OcctKernel cold;
            const auto calculated=workspace::calculate_part_with_resolved_references(cold,reopened);
            check(calculated.back().calculation_errors.empty(),"Cold Revolution regeneration failed after a source edit");
            const auto restored=std::ranges::find(reopened.sketches,sketch.id,&sketcher::Sketch::id);
            check(restored!=reopened.sketches.end()&&distance(restored->resolved_origin,origin)<1e-7,"Reopen moved the changed attachment");
            const auto committed=state->session.document().serialized();
            check(state->session.undo()&&state->session.redo()&&state->session.document().serialized()==committed,"Source edit Undo/Redo changed Revolution identity");
        }
    }
    std::cout<<"Sheet Revolution: 12 real source size edits, exact anchor/axis movement, cold regeneration and Undo/Redo passed\n";
}
void revolution_anchors(const document::PartDocument& source,const kernel::ViewerReferenceGeometry& geometry) {
    unsigned checked=0;
    for(const auto& edge:geometry.edges) {
        const auto* owner=source.find_container(edge.reference.owner_id);
        if(!owner||owner->feature_kind!=document::FeatureKind::Flat||
                kernel::sheet_edge_role(edge)!=kernel::SheetEdgeRole::Boundary)continue;
        for(unsigned initial_anchor:{0u,1u,2u})
        for(bool conical:{false,true})for(unsigned dimensioned:{0u,1u,2u,3u,4u})
            for(bool corrected:{false,true})for(bool reverse_axis:{false,true}) {
            auto carrier=document::PartDocument::create_default();
            document::BodyHistoryGraph bodies;static_cast<void>(bodies.create_body("Sheet Revolution"));carrier.set_body_history(bodies);
            auto sketch=sketcher::Sketch::create_default();
            auto feature=document::PartDocument::create_revolution_container(sketch.id);
            document::initialize_sheet_revolution(feature,sketch,{});
            feature.revolution.sheet_attachment=true;
            feature.placement.references=document::bend_sheet_references(edge,initial_anchor==2?
                kernel::sheet_edge_midpoint_reference(edge.reference):edge.edge_treatment_endpoint_references[initial_anchor]);
            {
                const auto axis=std::ranges::find(sketch.segments,feature.revolution.axis_segment_id,&sketcher::SketchSegment::id);
                sketch.find_point(axis->first_point_id)->y=80;
                sketch.find_point(axis->second_point_id)->y=conical?87:80;
                if(reverse_axis)std::swap(axis->first_point_id,axis->second_point_id);
            }
            if(initial_anchor==2)document::center_sheet_attachment_profile(sketch,false);
            carrier.insert_history_entry(document::PartHistoryKind::Feature,feature.id);
            carrier.history={feature};carrier.sketches={sketch};carrier.resolve_constructions(geometry);
            check(carrier.history.front().placement.reference_valid,"Sheet Revolution rejected a valid boundary");
            auto& profile=carrier.sketches.front();
            const auto axis=std::ranges::find(profile.segments,feature.revolution.axis_segment_id,&sketcher::SketchSegment::id);
            const auto axis_ids=std::array{axis->first_point_id,axis->second_point_id};
            const auto profile_segment=std::ranges::find_if(profile.segments,[](const auto& value){return !value.construction;});
            const auto profile_ids=std::array{profile_segment->first_point_id,profile_segment->second_point_id};
            if(corrected)for(bool last:{false,true}) {
                const auto id=profile.id+(last?":position:last":":position:first");
                const auto dimension=std::ranges::find(profile.dimensions,id,&sketcher::SketchDimension::id);
                const double value=(initial_anchor==2?dimension->value:0.)+(last?-4.:3.);
                check(profile.set_dimension_value(id,value),"Cannot edit Sheet Revolution endpoint correction");
            }
            std::string axis_dimension;
            if(dimensioned)for(const auto& point:axis_ids)
                for(auto kind:{sketcher::DimensionKind::DistanceX,sketcher::DimensionKind::DistanceY}) {
                    const std::string support=dimensioned==2?profile_ids[0]:"sketch_origin";
                    auto dimension=profile.create_point_dimension(reverse_axis?point:support,reverse_axis?support:point,kind);
                    dimension.locked=dimensioned==3;dimension.driving=dimensioned!=4;
                    if(axis_dimension.empty())axis_dimension=dimension.id;
                    profile.dimensions.push_back(std::move(dimension));
                }
            const auto world=[&](const std::string& id) {
                check(!carrier.sketches.empty(),"Sheet Revolution lost its owned Sketch");
                const auto* point=carrier.sketches.front().find_point(id);
                check(point!=nullptr,"Sheet Revolution lost an authored point identity");
                return carrier.sketches.front().world_point(point->x,point->y);
            };
            auto original_axis=std::array{world(axis_ids[0]),world(axis_ids[1])};
            const auto original_profile=std::array{world(profile_ids[0]),world(profile_ids[1])};
            const auto equations=[&] {
                const auto& s=carrier.sketches.front();
                const auto point=[&](const std::string& id) {
                    if(id=="sketch_origin")return std::array{0.,0.};
                    if(const auto* p=s.find_point(id))return std::array{p->x,p->y};
                    const auto ref=std::ranges::find(s.external_references,id,&sketcher::SketchExternalReference::id);
                    check(ref!=s.external_references.end()&&ref->cached_points.size()==1&&!ref->broken,"Dimension lost its exact point support");
                    return ref->cached_points.front();
                };
                for(const auto& d:s.dimensions) {
                    check(d.kind==sketcher::DimensionKind::DistanceX||d.kind==sketcher::DimensionKind::DistanceY,"Unexpected dimension in anchor fixture");
                    const auto a=point(d.first_point_id),b=point(d.second_point_id);
                    const unsigned component=d.kind==sketcher::DimensionKind::DistanceX?0:1;
                    check(std::abs(b[component]-a[component]-d.value)<1e-7,"Revolution coordinate equation failed");
                }
            };
            equations();
            for(unsigned anchor:{2u,1u,2u,0u,1u,0u}) {
                const auto target=anchor==2?kernel::sheet_edge_midpoint_reference(edge.reference):edge.edge_treatment_endpoint_references[anchor];
                carrier.history.front().placement.references=document::bend_sheet_references(edge,target);
                try {carrier.resolve_constructions(geometry);}
                catch(const std::exception& error) {
                    for(const auto& ref:carrier.sketches.front().external_references)
                        std::cerr<<"Reference "<<ref.id<<" doc="<<ref.source_document_id<<" owner="<<ref.source_owner_id<<" key="<<ref.source_semantic_key<<'\n';
                    throw std::runtime_error(std::string(error.what())+" anchor="+std::to_string(anchor)+
                        " cone="+std::to_string(conical)+" dimensions="+std::to_string(dimensioned)+
                        " corrected="+std::to_string(corrected)+" initial="+std::to_string(initial_anchor));
                }
                const auto status=carrier.sketches.front().solve().status;
                check(status!=sketcher::SolveStatus::Invalid&&status!=sketcher::SolveStatus::Conflicting,
                    "Sheet Revolution anchor switch broke editable dimensions");
                for(std::size_t i=0;i<2;++i)if(distance(world(axis_ids[i]),original_axis[i])>1e-7)
                    throw std::runtime_error("Sheet Revolution axis moved at anchor="+std::to_string(anchor)+
                        " cone="+std::to_string(conical)+" dimensions="+std::to_string(dimensioned));
                const auto current=std::ranges::find_if(carrier.sketches.front().segments,[](const auto& value){return !value.construction;});
                check(distance(world(current->first_point_id),original_profile[0])<1e-7&&
                    distance(world(current->second_point_id),original_profile[1])<1e-7,
                    "Sheet Revolution profile moved at an anchor switch");
                auto& editable=carrier.sketches.front();
                const auto point=*editable.find_point(axis_ids[0]);
                const auto before_drag=editable.serialized();
                const auto supports=editable.external_references;
                const bool moved=editable.move_point(point.id,point.x+3,point.y+2);
                if(dimensioned!=3)
                    check(moved&&distance(world(point.id),original_axis[0])>1.,"Free Sheet Revolution axis did not move");
                else check(!moved&&editable.serialized()==before_drag,"Locked Sheet Revolution axis escaped during dragging");
                check(editable.external_references==supports,"Axis dragging changed an external support");
                equations();
                if(dimensioned) {
                    const auto dimension=std::ranges::find(editable.dimensions,axis_dimension,&sketcher::SketchDimension::id);
                    const auto before=world(point.id);
                    const auto definition=editable.serialized();
                    const bool changed=editable.set_dimension_value(axis_dimension,sketcher::dimension_display_value(*dimension,editable.plane)+.5);
                    if(dimensioned==4)
                        check(editable.serialized()==definition,"Reference axis dimension changed geometry");
                    else check(changed&&distance(world(point.id),before)>.1,"Axis dimension edit did not move geometry");
                    check(editable.external_references==supports,"Axis dimension edit changed an external support");
                    equations();
                }
                original_axis={world(axis_ids[0]),world(axis_ids[1])};
                carrier=document::PartDocument::from_serialized(carrier.serialized());
                carrier.resolve_constructions(geometry);
                equations();
                for(std::size_t i=0;i<2;++i)
                    check(distance(world(axis_ids[i]),original_axis[i])<1e-7,"Native reopen changed the Sheet Revolution axis");
                ++checked;
            }
        }
    }
    check(checked>0,"No Sheet Revolution attachment anchor exercised");
    std::cout<<"Sheet Revolution anchor checks="<<checked<<'\n';
}
}
#include "bend_frame_anchor_contract.inc"
int main(int argc,char** argv) {
    try {
        bend_frame_anchor_contract();
        if(argc==2&&std::string_view(argv[1])=="--frame-anchor")return 0;
        const auto output=std::filesystem::absolute(argc==3?argv[2]:"build/verification/bend-side-attachment");std::filesystem::create_directories(output);
        workspace::Workspace live;kernel::OcctKernel kernel;
        const auto id=argc==3?workspace::insert_native_document(live,workspace::read_native_document(std::filesystem::absolute(argv[1]))):generated_fixture(live,kernel,output);
        const auto* state=live.open_part(id);const auto saved=state->session.document();const auto cache=state->session.calculated_boundaries();
        saved.save(output/"input.prtz",cache);
        std::cout<<"history="<<saved.history.size()<<" boundaries="<<state->session.calculated_boundaries().size()<<'\n';
        const auto* input=workspace::calculated_operation_input(state->session,{});
        if(!input)throw std::runtime_error("Missing input geometry");
        const auto geometry=document::sheet_attachment_reference_geometry(input->mesh);
        if(argc==2&&std::string_view(argv[1])=="--revolution-anchors") {
            revolution_anchors(saved,geometry);revolution_source_changes(output);return 0;
        }
        std::ofstream(output/"references.json")<<document::serialize_viewer_reference_geometry(geometry).dump();
        unsigned accepted=0,rejected=0;std::optional<kernel::ViewerEdge> side_edge;
        for(const auto& edge:geometry.edges) {
            if(kernel::sheet_edge_role(edge)!=kernel::SheetEdgeRole::Boundary)continue;
            const auto* owner=saved.find_container(edge.reference.owner_id);
            if(!owner||owner->feature_kind!=document::FeatureKind::Flat)continue;
            const bool side=std::abs(edge.points.back().z-edge.points.front().z)>40;
            if(side)side_edge=edge;
            auto anchors=edge.edge_treatment_endpoint_references;anchors.push_back(kernel::sheet_edge_midpoint_reference(edge.reference));
            for(const auto& anchor:anchors) {
                auto [feature,sketch]=draft(edge,anchor);
                const auto direction=document::bend_attachment_profile_direction(feature.placement.references,geometry);
                std::cout<<owner->name<<" "<<edge.reference.semantic_key<<" anchor="<<anchor.semantic_key
                    <<" direction="<<(direction?std::to_string(*direction):"FAILED")<<'\n';
                try {
                    workspace::Workspace test;test.add_part(saved,cache);auto* current=test.open_part(id);
                    workspace::commit_bend(test,kernel,id,feature,sketch);
                    check(current->session.calculated_boundaries().back().calculation_errors.empty(),"Bend creation left unresolved geometry");
                    const auto committed=*current->session.document().find_container(feature.id);
                    check(committed.placement.references[1].owner_id==feature.placement.references[1].owner_id&&
                        committed.placement.references[1].semantic_key==feature.placement.references[1].semantic_key,"Joining face lost its oldest authored identity");
                    const auto verify_sector=[&] {
                        const auto& document=current->session.document();const auto* bend=document.find_container(feature.id);
                        const auto profile=std::ranges::find(document.sketches,bend->bend.sketch_id,&sketcher::Sketch::id);
                        kernel::HistoryOperation operand;operand.owner_id=bend->id;
                        operand.primitive=document::bend_request(*bend,*profile,document::sheet_metal_defaults(document));
                        auto material=kernel.evaluate_history({operand}).back();kernel.ensure_body_properties(material);
                        const auto p=document::resolved_bend_parameters(*bend,document::sheet_metal_defaults(document));
                        const double width=anchor==kernel::sheet_edge_midpoint_reference(edge.reference)?5.:
                            distance(edge.points.front(),edge.points.back());
                        const double expected=width*p.thickness*(p.radius+p.thickness/2)*p.angle_degrees*std::numbers::pi/180.;
                        check(std::abs(material.volume-expected)<1e-6,"Bend material differs from its analytic annular sector");
                    };
                    verify_sector();
                    if(side) {
                        for(double angle:{65.,115.}) {
                            auto edited=*current->session.document().find_container(feature.id);edited.bend.angle_degrees=angle;
                            const auto profile=*std::ranges::find(current->session.document().sketches,edited.bend.sketch_id,&sketcher::Sketch::id);
                            workspace::commit_bend(test,kernel,id,edited,profile);
                            check(current->session.calculated_boundaries().back().calculation_errors.empty(),"Repeated Bend angle edit failed");
                            verify_sector();
                        }
                        const auto file=output/("side-"+std::to_string(accepted)+".prtz");
                        current->session.document().save(file,current->session.calculated_boundaries());
                        auto reopened=document::PartDocument::load(file);kernel::OcctKernel cold;
                        const auto recalculated=workspace::calculate_part_with_resolved_references(cold,reopened);
                        check(recalculated.back().calculation_errors.empty(),"Cold side Bend regeneration failed");
                        auto warm=current->session.calculated_boundaries().back(),fresh=recalculated.back();
                        kernel.ensure_body_properties(warm);cold.ensure_body_properties(fresh);
                        check(std::abs(warm.volume-fresh.volume)<1e-6,"Cold Bend changed material volume");
                        const auto* restored=reopened.find_container(feature.id);
                        check(restored->placement.references==current->session.document().find_container(feature.id)->placement.references,"Cold Bend changed reference identity");
                    }
                    const auto final=current->session.document().serialized();
                    check(current->session.undo()&&current->session.redo()&&current->session.document().serialized()==final,"Bend Undo/Redo changed its definition");
                    ++accepted;
                } catch(const std::exception& e) {++rejected;std::cout<<"COMMIT FAILED: "<<e.what()<<'\n';}
            }
        }
        std::cout<<"accepted="<<accepted<<" rejected="<<rejected<<'\n';
        check(side_edge.has_value(),"No vertical side attachment exercised");
        for(bool edit:{false,true})for(bool preparation:{false,true})confirmation(saved,cache,*side_edge,output,edit,preparation);
        return rejected?1:0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
