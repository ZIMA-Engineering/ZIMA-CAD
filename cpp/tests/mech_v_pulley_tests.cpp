#include <zima/document/mech_v_pulley.hpp>
#include <zima/document/part_format_conversion.hpp>
#include <zima/workspace/mech_v_pulley_operations.hpp>
#include <zima/workspace/profile_operations.hpp>
#include <zima/workspace/model_calculation.hpp>
#include <zima/workspace/modeling_confirmation.hpp>
#include <zima/workspace/family_operations.hpp>
#include <zima/workspace/engineering_metadata_operations.hpp>
#include <zima/workspace/drawing_projection.hpp>
#include <zima/drawing/view_orientation.hpp>
#include <zima/document/v_pulley_parameters.hpp>
#include <zima/kernel/calculated_body_shape.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <zima/kernel/curve_evaluation.hpp>
#include <BRepGProp.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepClass3d_SolidClassifier.hxx>
#include <GProp_GProps.hxx>
#include <QTemporaryDir>
#include <nlohmann/json.hpp>
#include <fstream>
#include <iostream>
#include <chrono>

namespace {
using namespace zima;
void check(bool value,const char* why){if(!value)throw std::runtime_error(why);}
void near(double a,double b,const char* why){check(std::abs(a-b)<=1e-7*std::max(1.,std::abs(b)),why);}
void verify_exploded_profile_editing(const sketcher::Sketch& original) {
    using Kind=sketcher::DimensionKind;
    for(std::size_t edge:{0u,2u,3u})for(auto kind:{Kind::Distance,Kind::DistanceX,Kind::DistanceY,Kind::Angle})
        for(bool reverse:{false,true})for(bool driving:{false,true})for(bool locked:{false,true}) {
            auto profile=original;auto& segment=profile.segments.at(edge);
            if(reverse)std::swap(segment.first_point_id,segment.second_point_id);
            auto dimension=profile.create_segment_dimension(segment.id,kind);
            if(std::abs(dimension.value)<1e-6&&kind!=Kind::Angle)continue;
            dimension.driving=driving;dimension.locked=locked;
            if(!driving&&locked) {
                const auto before=profile.serialized();bool rejected=false;
                try{profile.apply_dimension(dimension);}catch(const std::runtime_error& error){
                    rejected=std::string_view(error.what())=="A reference Sketch dimension cannot lock its measured value";
                }
                check(rejected&&profile.serialized()==before,"A reference dimension accepted a value lock or modified its profile");
                continue;
            }
            profile.apply_dimension(dimension);
            const auto equation=[&] {
                const auto& d=profile.dimensions.front();
                const auto* a=profile.find_point(d.first_point_id);const auto* b=profile.find_point(d.second_point_id);
                const auto dx=b->x-a->x,dy=b->y-a->y;
                const auto measured=kind==Kind::Distance?std::hypot(dx,dy):kind==Kind::DistanceX?dx:
                    kind==Kind::DistanceY?dy:std::atan2(dy,dx)*180/std::numbers::pi;
                near(kind==Kind::Angle?std::remainder(measured-d.value,360):measured-d.value,0,"Exploded profile dimension equation failed");
            };
            equation();
            if(driving)for(double delta:{.12,-.07,.04}) {
                const double base=sketcher::dimension_display_value(dimension,profile.plane);
                const double value=kind==Kind::Angle?std::remainder(base+delta,360.):base*(1+delta);
                if(!profile.set_dimension_value(dimension.id,value))throw std::runtime_error(
                    "Exploded profile dimension edit failed: edge="+std::to_string(edge)+" kind="+std::to_string(static_cast<int>(kind))+
                    " reverse="+std::to_string(reverse)+" locked="+std::to_string(locked)+" value="+std::to_string(value));
                equation();
            }
            for(double delta:{.1,-.15,.06}) {
                const auto* before=profile.find_point(dimension.second_point_id);const double x=before->x,y=before->y;
                const auto moved=profile.move_point(dimension.second_point_id,x+delta,y+delta);
                if(!locked)check(moved&&std::hypot(profile.find_point(dimension.second_point_id)->x-x,
                    profile.find_point(dimension.second_point_id)->y-y)>1e-6,"Unlocked exploded profile cannot be dragged");
                equation();
            }
            const auto serialized=profile.serialized();profile=sketcher::Sketch::from_serialized(serialized);
            check(profile.serialized()==serialized,"Edited exploded profile lost persisted dimension state");equation();
            for(auto& point:profile.points)point.fixed=true;
            const auto fixed=profile.serialized();const auto* point=profile.find_point(dimension.second_point_id);
            check(!profile.move_point(point->id,point->x+1,point->y+1)&&profile.serialized()==fixed,
                "Fully constrained exploded profile escaped on drag");
        }
}
void verify(const document::PartDocument& part,const std::vector<kernel::BodyResult>& cache,
        const document::HistoryContainer& feature) {
    check(!cache.empty()&&cache.back().calculation_errors.empty(),"Pulley calculation failed");
    const auto body=part.body_owner_for_object(feature.id)->scope.id;
    const auto shape=kernel::read_calculated_body_shape(cache.back().body_boundaries.at(body).back());
    check(BRepCheck_Analyzer(shape).IsValid(),"Pulley BRep is invalid");
    GProp_GProps mass;BRepGProp::VolumeProperties(shape,mass,1e-12);
    const auto& p=feature.mech_v_pulley;
    near(mass.Mass(),document::v_pulley_geometry::nominal_volume(p),"Pulley exact volume is wrong");
    const auto d=document::v_pulley_geometry::dimensions(p);
    const auto& row=document::v_pulley_geometry::catalogue_row(p.profile);
    const auto& placement=feature.placement;
    const auto frame=kernel::annotation_frame({placement.x,placement.y,placement.z},
        {placement.rotation_x,placement.rotation_y,placement.rotation_z});
    for(unsigned i=0;i<p.grooves;++i)for(double a:{0.,1.3,3.8})for(bool groove:{false,true}) {
        const double r=d.outer_radius-row.depth/2;
        const double first=document::v_pulley_first_groove_axial(p);
        const double z=groove?first+i*row.spacing:first-row.edge_distance+.1;
        const auto v=frame.world({r*std::cos(a),r*std::sin(a),z});
        BRepClass3d_SolidClassifier test(shape,gp_Pnt(v.x,v.y,v.z),1e-7);
        check(test.State()==(groove?TopAbs_OUT:TopAbs_IN),"Pulley groove material probe failed");
    }
    const auto lines=document::v_pulley_pitch_centerlines(feature);
    check(lines.edges.size()==p.grooves&&lines.axes.size()==1,"Pulley pitch references are missing");
    for(std::size_t index=0;index<lines.edges.size();++index) {
        const auto& edge=lines.edges[index];
        check(edge.exact_spline.has_value(),"Pitch reference is only tessellation");
        near(edge.measured_length.value(),std::numbers::pi*p.datum_diameter,"Pitch circumference is wrong");
        check(edge.reference.semantic_key=="centerline:from:v-pulley:groove:"+std::to_string(index),"Pitch circle identity changed");
        const auto centre=frame.world({0,0,document::v_pulley_first_groove_axial(p)+index*row.spacing});
        for(double t:{0.,.07,.23,.5,.68,.91,1.}) {
            const auto point=kernel::bspline_value(*edge.exact_spline,t);
            const kernel::Vec3 radial{point.x-centre.x,point.y-centre.y,point.z-centre.z};
            const auto tangent=kernel::bspline_derivative(*edge.exact_spline,t);
            near(kernel::dimension_dot(radial,radial),p.datum_diameter*p.datum_diameter/4,"Exact pitch reference has the wrong radius");
            near(kernel::dimension_dot(radial,frame.axes[2]),0,"Exact pitch reference left its groove plane");
            near(kernel::dimension_dot(radial,tangent),0,"Pitch curve tangent is not perpendicular to its radius");
        }
    }
}
void native_case(unsigned profile,bool wide,unsigned count,double bore) {
    kernel::OcctKernel engine;workspace::Workspace live;
    auto part=document::PartDocument::create_default();
    static_cast<void>(part.body_history.create_body("Pulley specimen"));const auto id=part.document_id;
    live.add_part(part,{});auto& state=*live.open_part(id);
    auto pulley=document::create_mech_v_pulley();auto& p=pulley.mech_v_pulley;
    p.profile=static_cast<document::v_pulley_geometry::Profile>(profile);
    p.datum_diameter=document::v_pulley_geometry::catalogue_row(p.profile).angle_transition_diameter+(wide?20:0);
    p.grooves=count;p.bore_diameter=bore;
    auto& place=pulley.placement;place.x=13;place.y=-7;place.z=31;
    place.rotation_x=place.absolute_rotation_x=place.rotation_offset_x=23;
    place.rotation_y=place.absolute_rotation_y=place.rotation_offset_y=-17;
    auto empty=state.session.document();
    const auto calls=kernel::body_calculation_count.load();
    const auto resolved=document::resolve_mech_v_pulley_draft(pulley,{});
    check(!document::mech_v_pulley_preview_edges(resolved).empty(),"Pulley preview is empty");
    check(kernel::body_calculation_count==calls,"Pulley preparation calculates material");
    check(workspace::commit_mech_v_pulley(live,engine,id,pulley),"Pulley creation was ignored");
    auto current=*state.session.document().find_container(pulley.id);
    verify(state.session.document(),state.session.calculated_boundaries(),current);
    const auto after=state.session.document().serialized();
    const auto unchanged_calls=kernel::body_calculation_count.load();
    check(!workspace::commit_mech_v_pulley(live,engine,id,current),"Unchanged pulley OK created a transaction");
    check(kernel::body_calculation_count==unchanged_calls,"Unchanged pulley OK calculates material");
    check(state.session.undo(),"Pulley Undo is unavailable");
    // The shared session deliberately reserves dimension identities across Undo.
    empty.dimension_identifiers=state.session.document().dimension_identifiers;
    check(state.session.document().serialized()==empty.serialized(),"Pulley Undo failed");
    check(state.session.redo()&&state.session.document().serialized()==after,"Pulley Redo failed");
    const auto original_section=sketcher::Sketch::from_serialized(current.mech_v_pulley.section);
    for(double increment:{11.,-3.}) {
        current.mech_v_pulley.datum_diameter+=increment;
        check(workspace::commit_mech_v_pulley(live,engine,id,current),"Pulley edit was ignored");
        current=*state.session.document().find_container(pulley.id);
        const auto section=sketcher::Sketch::from_serialized(current.mech_v_pulley.section);
        check(section.points.size()==original_section.points.size(),"Diameter edit changed profile topology");
        for(std::size_t i=0;i<section.points.size();++i)
            check(section.points[i].id==original_section.points[i].id,"Diameter edit renamed a profile point");
        verify(state.session.document(),state.session.calculated_boundaries(),current);
    }
    for(unsigned grooves:{count+1,count}) {
        current.mech_v_pulley.grooves=grooves;
        check(workspace::commit_mech_v_pulley(live,engine,id,current),"Pulley groove-count edit was ignored");
        current=*state.session.document().find_container(pulley.id);
        const auto section=sketcher::Sketch::from_serialized(current.mech_v_pulley.section);
        for(const auto& point:original_section.points)
            check(std::ranges::any_of(section.points,[&](const auto& value){return value.id==point.id;}),"Groove-count edit renamed a surviving section point");
        verify(state.session.document(),state.session.calculated_boundaries(),current);
    }
    QTemporaryDir directory;const auto file=std::filesystem::path(directory.path().toStdString())/"pulley.prtz";
    state.session.document().save(file,state.session.calculated_boundaries());
    std::vector<kernel::BodyResult> loaded_cache;
    auto loaded=document::PartDocument::load(file,&loaded_cache);
    check(loaded.serialized()==state.session.document().serialized(),"Pulley native round trip changed its definition");
    verify(loaded,loaded_cache,*loaded.find_container(pulley.id));
    const auto replay=workspace::calculate_part_with_resolved_references(engine,loaded);
    verify(loaded,replay,*loaded.find_container(pulley.id));
    if(bore>0&&count==3) {
        auto original_document=state.session.document();
        const auto definition=state.session.document().serialized();
        const auto operations=state.session.document().kernel_operations();
        const auto fingerprint=kernel::history_fingerprint(operations,operations.size());
        const auto explode_calls=kernel::body_calculation_count.load();
        check(workspace::explode_mech_v_pulley(live,engine,id,pulley.id),"Pulley explosion was ignored");
        const auto exploded=state.session.document();
        const auto* feature=exploded.find_container(pulley.id);
        check(feature&&feature->feature_kind==document::FeatureKind::Revolution,"Explosion did not retain an ordinary Revolution with the same identity");
        check(feature->placement==current.placement&&exploded.body_owner_for_object(feature->id)->scope.id==part.body_history.active_body_id(),"Explosion changed placement or Body ownership");
        const auto native_section=std::ranges::find(exploded.sketches,feature->revolution.sketch_id,&sketcher::Sketch::id);
        check(native_section!=exploded.sketches.end(),"Explosion lost the authored profile");
        auto expected_section=sketcher::Sketch::from_serialized(current.mech_v_pulley.section);
        for(const auto& point:expected_section.points) {
            const auto* actual=native_section->find_point(point.id);
            check(actual,"Explosion changed a native point identity");
            const auto before=expected_section.world_point(point.x,point.y),after=native_section->world_point(actual->x,actual->y);
            near(std::hypot(before.x-after.x,before.y-after.y,before.z-after.z),0,"Explosion moved an authored point");
        }
        expected_section.plane=sketcher::SketchPlane::XZ;
        expected_section.resolved_y_axis=kernel::dimension_scale(expected_section.resolved_y_axis,-1);
        expected_section.resolved_normal=kernel::dimension_scale(expected_section.resolved_normal,-1);
        for(auto& point:expected_section.points)point.y=-point.y;
        auto expected_json=expected_section.serialized_json(),actual_json=native_section->serialized_json();
        // The ordinary owner-frame resolver and catalogue annotation frame
        // compose the same rotation with different floating-point ordering.
        for(const auto* field:{"resolved_origin","resolved_x_axis","resolved_y_axis","resolved_normal"}) {
            for(int axis=0;axis<3;++axis)
                check(std::abs(expected_json[field][axis].get<double>()-actual_json[field][axis].get<double>())<1e-12,
                    "Explosion changed the resolved profile frame");
            actual_json[field]=expected_json[field];
        }
        check(actual_json==expected_json,"Explosion changed the canonical authored profile");
        verify_exploded_profile_editing(*native_section);
        const auto exploded_ops=exploded.kernel_operations();
        std::cout<<"Pulley explosion calculations="<<kernel::body_calculation_count-explode_calls
            <<" identical_kernel_request="<<(kernel::history_fingerprint(exploded_ops,exploded_ops.size())==fingerprint)<<'\n';
        verify(exploded,state.session.calculated_boundaries(),current);
        exploded.save(file,state.session.calculated_boundaries());
        auto reopened=document::PartDocument::load(file,&loaded_cache);
        check(reopened.serialized()==exploded.serialized(),"Exploded pulley did not round trip");
        const auto regenerated=workspace::calculate_part_with_resolved_references(engine,reopened);
        verify(reopened,regenerated,current);
        check(state.session.undo(),"Explosion Undo is unavailable");
        const auto undone=state.session.document().serialized();
        for(const auto& entry:definition.at("dimension_identifiers").at("entries"))
            check(std::ranges::find(undone.at("dimension_identifiers").at("entries"),entry)!=
                undone.at("dimension_identifiers").at("entries").end(),"Explosion Undo renamed an existing dimension");
        // The shared session reserves newly exposed parameter numbers through
        // Undo. Every authored definition and old number must remain exact.
        original_document.dimension_identifiers=state.session.document().dimension_identifiers;
        check(original_document.serialized()==undone,"Explosion Undo changed the original pulley");
        check(state.session.redo()&&state.session.document().serialized()==exploded.serialized(),"Explosion Redo changed the native profile");
    }
}
void legacy_groove_origins() {
    for(unsigned profile=0;profile<4;++profile) {
        kernel::OcctKernel engine;workspace::Workspace live;
        auto part=document::PartDocument::create_default();static_cast<void>(part.body_history.create_body("Legacy pulley"));
        auto pulley=document::create_mech_v_pulley();pulley.mech_v_pulley.profile=static_cast<document::v_pulley_geometry::Profile>(profile);
        pulley.mech_v_pulley.datum_diameter=500;pulley.mech_v_pulley.grooves=3;
        pulley=document::resolve_mech_v_pulley_draft(pulley,{});
        near(document::v_pulley_first_groove_axial(pulley.mech_v_pulley),0,"New pulley first groove is not in its reference plane");
        auto section=sketcher::Sketch::from_serialized(pulley.mech_v_pulley.section);
        const auto edge=document::v_pulley_geometry::catalogue_row(pulley.mech_v_pulley.profile).edge_distance;
        for(auto& point:section.points)point.y+=edge;
        pulley.mech_v_pulley.section=section.serialized();
        near(document::v_pulley_first_groove_axial(pulley.mech_v_pulley),edge,"Legacy pulley origin was not recognized");
        live.add_part(part,{});check(workspace::commit_mech_v_pulley(live,engine,part.document_id,pulley),"Legacy pulley could not regenerate");
        auto& state=*live.open_part(part.document_id);
        for(double diameter:{520.,490.}) {
            auto edited=*state.session.document().find_container(pulley.id);edited.mech_v_pulley.datum_diameter=diameter;
            check(workspace::commit_mech_v_pulley(live,engine,part.document_id,edited),"Legacy pulley edit failed");
            const auto& current=*state.session.document().find_container(pulley.id);
            near(document::v_pulley_first_groove_axial(current.mech_v_pulley),edge,"Legacy pulley moved on edit");
            verify(state.session.document(),state.session.calculated_boundaries(),current);
        }
        QTemporaryDir directory;const auto path=std::filesystem::path(directory.path().toStdString())/"legacy.prtz";
        state.session.document().save(path,state.session.calculated_boundaries());
        auto reopened=document::PartDocument::load(path);
        const auto cache=workspace::calculate_part_with_resolved_references(engine,reopened);
        near(document::v_pulley_first_groove_axial(reopened.find_container(pulley.id)->mech_v_pulley),edge,"Legacy origin changed after native reopening");
        verify(reopened,cache,*reopened.find_container(pulley.id));
    }
    std::cout<<"Four legacy pulley origin conventions retained through repeated edits, save/reopen and regeneration\n";
}
void compatibility() {
    const std::filesystem::path root="cpp/tests/fixtures/native-v9";
    std::ifstream manifest_file(root/"manifest.json");const auto manifest=nlohmann::json::parse(manifest_file);
    QTemporaryDir directory;
    for(const auto& fixture:manifest.at("fixtures")) {
        if(std::filesystem::path(fixture.at("file").get<std::string>()).extension()!=".prtz")continue;
        std::vector<kernel::BodyResult> cache;const auto calls=kernel::body_calculation_count.load();
        const auto part=document::PartDocument::load(root/fixture.at("file").get<std::string>(),&cache);
        check(kernel::body_calculation_count==calls,"Old file opening recalculated material");
        check(part.serialized().at("format_version")==100,"Old file was not converted in memory");
        const auto dest=std::filesystem::path(directory.path().toStdString())/fixture.at("file").get<std::string>();
        part.save(dest,cache);std::vector<kernel::BodyResult> reopened_cache;
        const auto reopened=document::PartDocument::load(dest,&reopened_cache);
        check(reopened.serialized()==part.serialized(),"Converted file lost authored definitions");
        check(cache.size()==reopened_cache.size(),"Converted file lost calculated history");
        check(kernel::body_calculation_count==calls,"Native conversion recalculated geometry");
    }
    auto future=document::PartDocument::create_default().serialized();
    future["format_version"]=future.at("format_version").get<int>()+1;
    bool rejected=false;try{static_cast<void>(document::PartDocument::from_serialized(future));}catch(const std::exception&){rejected=true;}
    check(rejected,"Unknown future Part format was accepted");
}
void references_and_parameters() {
    kernel::OcctKernel engine;workspace::Workspace live;
    auto part=document::PartDocument::create_default();const auto body=part.body_history.create_body("Reference specimen");
    const auto id=part.document_id;live.add_part(part,{});
    auto pending=document::create_mech_v_pulley();
    for(const char* plane:{"xy","xz","yz"}) {
        document::ConstructionReference ref;ref.owner_id=body+":origin";
        ref.semantic_key=std::string("origin:plane:")+plane;ref.supports_offset=true;
        pending.placement.references.push_back(ref);
    }
    check(workspace::commit_mech_v_pulley(live,engine,id,pending),"Pulley whole-Origin commit failed");
    auto& state=*live.open_part(id);auto current=*state.session.document().find_container(pending.id);
    const auto references=workspace::family_references(live,id);
    for(const char* key:{"pulley_datum_diameter","pulley_bore_diameter","pulley_grooves"})
        check(std::ranges::any_of(references,[&](const auto& reference){return reference.binding==document::FamilyColumn{"dimension",pending.id,std::string("parameter:")+key};}),
            "Pulley Family Table parameter is unavailable");
    auto varied=state.session.document();const auto native=varied.serialized();
    check(workspace::assign_driving_dimension(varied,{"dimension",pending.id,"parameter:pulley_datum_diameter"},130),"Family diameter was not assigned");
    check(workspace::assign_driving_dimension(varied,{"dimension",pending.id,"parameter:pulley_grooves"},4),"Family groove count was not assigned");
    const auto variant_cache=workspace::calculate_part_with_resolved_references(engine,varied);
    verify(varied,variant_cache,*varied.find_container(pending.id));
    check(state.session.document().serialized()==native,"Family draft modified its native source");
    auto locked=current;locked.value_locks.insert("pulley_datum_diameter");
    bool rejected=false;try{document::assign_v_pulley_parameter(locked,"pulley_datum_diameter",140);}catch(const std::exception&){rejected=true;}
    check(rejected&&locked.mech_v_pulley==current.mech_v_pulley,"Pulley numeric lock was bypassed");
    rejected=false;try{document::assign_v_pulley_parameter(locked,"pulley_grooves",2.5);}catch(const std::exception&){rejected=true;}
    check(rejected&&locked.mech_v_pulley==current.mech_v_pulley,"Fractional groove count changed the definition");
    // Missing references retain their last valid placement and exact section.
    auto lost=state.session.document();const auto before=current;
    lost.find_container(pending.id)->placement.references.front().semantic_key="missing:pulley-plane";
    auto lost_cache=workspace::calculate_part_with_resolved_references(engine,lost);
    check(lost.reference_errors.contains(pending.id),"Missing pulley reference was accepted");
    const auto& retained=*lost.find_container(pending.id);
    check(retained.mech_v_pulley.section==before.mech_v_pulley.section,"Missing reference discarded the pulley section");
    check(retained.placement.x==before.placement.x&&retained.placement.y==before.placement.y&&retained.placement.z==before.placement.z&&
        retained.placement.rotation_x==before.placement.rotation_x&&retained.placement.rotation_y==before.placement.rotation_y&&retained.placement.rotation_z==before.placement.rotation_z,
        "Missing reference moved the pulley");
    lost=document::PartDocument::from_serialized(lost.serialized(lost_cache));
    lost.find_container(pending.id)->placement.references=before.placement.references;
    lost_cache=workspace::calculate_part_with_resolved_references(engine,lost,&lost_cache);
    verify(lost,lost_cache,*lost.find_container(pending.id));
    // The failed definition keeps its native parameters and last valid frame.
    const auto revision=state.session.revision();current.mech_v_pulley.bore_diameter=1000;
    workspace::ModelingConfirmation confirmation;
    for(bool failure:{true,false}) {
        workspace::ModelingConfirmationAttempt attempt(confirmation,live,id);bool failed=false;
        const auto calls=kernel::body_calculation_count.load();
        try{static_cast<void>(workspace::commit_mech_v_pulley(live,engine,id,current));}catch(const std::exception&){failed=true;}
        check(failed==failure&&attempt.failed()==failure,"Pulley failure acknowledgement is wrong");
        if(failure)check(state.session.revision()==revision,"First failed pulley OK changed the document");
        else check(kernel::body_calculation_count==calls,"Second failed pulley OK repeated calculation");
    }
    check(state.session.revision()==revision+1&&state.session.document().reference_errors.contains(pending.id),"Failed pulley definition was not saved once");
    check(state.session.document().find_container(pending.id)->mech_v_pulley.section==before.mech_v_pulley.section,"Failed edit discarded the last valid section");
    check(state.session.undo()&&state.session.redo(),"Failed pulley Undo/Redo failed");
    current=*state.session.document().find_container(pending.id);current.mech_v_pulley.bore_diameter=20;
    check(workspace::commit_mech_v_pulley(live,engine,id,current),"Failed pulley repair was ignored");
    verify(state.session.document(),state.session.calculated_boundaries(),*state.session.document().find_container(pending.id));
    std::cout<<"Pulley placement, lost-reference repair, Family parameters, locks and failed confirmation passed\n";
}
void downstream_cut() {
    kernel::OcctKernel engine;workspace::Workspace live;
    auto part=document::PartDocument::create_default();
    const auto body=part.body_history.create_body("Pulley with drilled hole");const auto id=part.document_id;
    live.add_part(part,{});auto& session=live.open_part(id)->session;
    auto pulley=document::create_mech_v_pulley();
    check(workspace::commit_mech_v_pulley(live,engine,id,pulley),"Dependent pulley creation failed");
    const auto width=document::v_pulley_geometry::dimensions(pulley.mech_v_pulley).width;
    const auto first_face=-document::v_pulley_geometry::catalogue_row(pulley.mech_v_pulley.profile).edge_distance;
    auto sketch=sketcher::Sketch::create_default();sketch.plane_auto=false;
    static_cast<void>(sketch.add_circle(30,0,3));
    auto cut=document::PartDocument::create_feature_container(sketch.id);
    cut.combine_mode=document::CombineMode::Subtract;cut.feature.sides[0].length=width+2;cut.placement.z=first_face-1;
    workspace::commit_profile(live,engine,id,cut,workspace::ProfileEditMode::Create,sketch);
    const auto saved_cut=*session.document().find_container(cut.id);
    auto expected_pulley=session.document().find_container(pulley.id)->mech_v_pulley;
    const auto verify_cut=[&](const auto& document,const auto& cache) {
        check(document.reference_errors.empty()&&!cache.empty()&&cache.back().calculation_errors.empty(),"Pulley update broke a downstream cut");
        check(*document.find_container(cut.id)==saved_cut,"Pulley edit changed the downstream definition");
        const auto shape=kernel::read_calculated_body_shape(cache.back().body_boundaries.at(body).back());
        check(BRepCheck_Analyzer(shape).IsValid(),"Pulley downstream Boolean produced an invalid body");
        GProp_GProps mass;BRepGProp::VolumeProperties(shape,mass,1e-12);
        near(mass.Mass(),document::v_pulley_geometry::nominal_volume(expected_pulley)-
            std::numbers::pi*9*width,"Pulley edit lost or duplicated the downstream cut volume");
        for(const auto [x,state]:{std::pair{30.,TopAbs_OUT},std::pair{20.,TopAbs_IN}}) {
            BRepClass3d_SolidClassifier probe(shape,gp_Pnt(x,0,first_face+width/2),1e-7);
            check(probe.State()==state,"Pulley downstream cut material probe failed");
        }
    };
    verify_cut(session.document(),session.calculated_boundaries());
    for(double diameter:{110.,130.}) {
        auto value=*session.document().find_container(pulley.id);value.mech_v_pulley.datum_diameter=diameter;
        check(workspace::commit_mech_v_pulley(live,engine,id,value),"Pulley edit with downstream cut was ignored");
        const auto previous_pulley=expected_pulley;expected_pulley=value.mech_v_pulley;
        verify_cut(session.document(),session.calculated_boundaries());
        check(session.undo(),"Pulley dependent edit Undo unavailable");expected_pulley=previous_pulley;verify_cut(session.document(),session.calculated_boundaries());
        check(session.redo(),"Pulley dependent edit Redo unavailable");expected_pulley=value.mech_v_pulley;verify_cut(session.document(),session.calculated_boundaries());
    }
    check(workspace::explode_mech_v_pulley(live,engine,id,pulley.id),"Pulley with a downstream cut cannot be exploded");
    verify_cut(session.document(),session.calculated_boundaries());
    check(session.undo(),"Dependent explosion Undo unavailable");verify_cut(session.document(),session.calculated_boundaries());
    check(session.redo(),"Dependent explosion Redo unavailable");verify_cut(session.document(),session.calculated_boundaries());
    QTemporaryDir directory;const auto file=std::filesystem::path(directory.path().toStdString())/"pulley-cut.prtz";
    session.document().save(file,session.calculated_boundaries());std::vector<kernel::BodyResult> cache;
    auto reopened=document::PartDocument::load(file,&cache);verify_cut(reopened,cache);
    verify_cut(reopened,workspace::calculate_part_with_resolved_references(engine,reopened));
    std::cout<<"Pulley downstream cut: independent volume/material, repeated source edits, explosion, Undo/Redo and native readback passed\n";
}
void family_and_drawing() {
    kernel::OcctKernel engine;workspace::Workspace live;QTemporaryDir directory;
    const auto path=std::filesystem::path(directory.path().toStdString())/"pulley-family.prtz";
    auto part=document::PartDocument::create_default();static_cast<void>(part.body_history.create_body("Family specimen"));
    const auto id=part.document_id;live.add_part(part,{},path);
    auto pulley=document::create_mech_v_pulley();
    check(workspace::commit_mech_v_pulley(live,engine,id,pulley),"Family source creation failed");
    document::FamilyTable table;table.columns={"Diameter","Bore","Grooves"};
    for(const auto& [name,key]:std::array{std::pair{"Diameter","pulley_datum_diameter"},
            std::pair{"Bore","pulley_bore_diameter"},std::pair{"Grooves","pulley_grooves"}})
        table.bindings[name]={"dimension",pulley.id,std::string("parameter:")+key};
    table.instances={{"Single",{{"Diameter","90"},{"Bore","0"},{"Grooves","1"}}},
        {"Triple",{{"Diameter","140"},{"Bore","20"},{"Grooves","3"}}},
        {"Wide",{{"Diameter","180"},{"Bore","25"},{"Grooves","5"}}}};
    check(workspace::set_family_table(live,id,table),"Pulley Family table did not commit");
    const auto authored=live.open_part(id)->session.document().history;
    std::vector<std::string> members;
    for(const auto* name:{"Single","Triple","Wide"}) {
        const auto member=workspace::open_family_instance(live,engine,id,name,false);members.push_back(member);
        const auto& state=*live.open_part(member);
        verify(state.session.document(),state.session.calculated_boundaries(),*state.session.document().find_container(pulley.id));
        check(live.open_part(id)->session.document().history==authored,"Opening a pulley Family row changed generic history");
    }
    auto& generic=*live.open_part(id);generic.session.document().save(path,generic.session.calculated_boundaries());
    const auto source_snapshot=generic.session.document().serialized();
    const auto revision=generic.session.revision(),calls=kernel::body_calculation_count.load();
    auto drawing=drawing::DrawingDocument::create_default();drawing.source_document_id=id;drawing.source_path=path;
    const auto drawing_path=path.parent_path()/"pulley-family.drwz";
    for(std::size_t row=0;row<members.size();++row) {
        std::vector<kernel::BodyResult> cache;const auto cold=document::PartDocument::load(path,&cache);
        const auto reopened=workspace::family_part_source(cold,cache,members[row]);
        const auto& feature=*reopened.find_container(pulley.id);
        verify(reopened,cache,feature);
        const double diameter=std::array{90.,140.,180.}[row];
        near(feature.mech_v_pulley.datum_diameter,diameter,"Persisted Family diameter changed");
        check(feature.mech_v_pulley.grooves==std::array{1u,3u,5u}[row],"Persisted Family groove count changed");
        workspace::select_family_drawing_source(drawing,live,drawing.sheets.front().id,members[row]);
        for(const auto orientation:{drawing::ViewOrientation::Top,drawing::ViewOrientation::Front}) {
            drawing::DrawingView view;view.id="pulley-"+std::to_string(row)+"-"+std::to_string(int(orientation));
            view.source_document_id=members[row];view.source_path=path;view.camera=drawing::standard_camera(orientation);
            // Exercise the cold native source, including the persisted Family
            // packet. Projection must not evaluate the pulley or alter its file.
            workspace::DrawingProjection projection(nullptr,drawing_path);projection.project(view,{.interactive=true});
            check(!view.projected_triangles.empty(),"Pulley Family Drawing has no material");
            const auto key=orientation==drawing::ViewOrientation::Top?"parameter:pulley_datum_diameter":"parameter:pulley_width";
            const auto dimension=std::ranges::find_if(view.model_annotations,[&](const auto& value){
                return value.source.owner_id==pulley.id&&value.source.semantic_id==key;
            });
            check(dimension!=view.model_annotations.end()&&!dimension->unresolved,"Pulley Drawing omitted its model dimension");
            near(dimension->value,orientation==drawing::ViewOrientation::Top?diameter:
                document::v_pulley_geometry::dimensions(feature.mech_v_pulley).width,"Pulley Drawing dimension has the wrong value");
            dimension->visible=true;dimension->paper_handles["text"]={12,18};
            drawing.sheets.front().views.push_back(std::move(view));
        }
    }
    drawing.save(drawing_path);const auto loaded=drawing::DrawingDocument::load(drawing_path);
    for(const auto& view:drawing.sheets.front().views)
        check(loaded.find_view(view.id)->model_annotations==view.model_annotations,"Pulley Drawing annotation identity/layout changed on reopen");
    check(kernel::body_calculation_count==calls&&generic.session.revision()==revision&&
        generic.session.document().serialized()==source_snapshot,"Family readback or Drawing projection changed or recalculated its source");
    std::cout<<"Three persisted pulley Family variants and six Drawing projections/annotations passed without material calculation\n";
}
}
int main() {
    try {
        compatibility();references_and_parameters();downstream_cut();family_and_drawing();legacy_groove_origins();const auto begin=std::chrono::steady_clock::now();unsigned cases=0;
        for(unsigned profile=0;profile<4;++profile)for(bool wide:{false,true})
            for(unsigned count:{1u,3u})for(double bore:{0.,20.}){native_case(profile,wide,count,bore);++cases;}
        std::cout<<cases<<" pulley cases: exact material, preview, repeated edits, stable identities, Undo/Redo, save/reopen, regeneration; v9 conversion passed in "
            <<std::chrono::duration<double>(std::chrono::steady_clock::now()-begin).count()<<" s\n";
        return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
