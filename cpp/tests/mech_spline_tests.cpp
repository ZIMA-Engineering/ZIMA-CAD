#include <zima/document/mech_spline.hpp>
#include <zima/document/spline_catalog.hpp>
#include <zima/sketcher/curve_geometry.hpp>
#include <zima/document/part_document.hpp>
#include <zima/workspace/model_calculation.hpp>
#include <zima/workspace/mech_spline_operations.hpp>
#include <zima/workspace/modeling_confirmation.hpp>
#include <zima/workspace/history_deletion.hpp>
#include <zima/workspace/history_operations.hpp>
#include <zima/workspace/body_operations.hpp>
#include <zima/workspace/operation_input.hpp>
#include <zima/workspace/profile_operations.hpp>
#include <zima/document/placement_orientation.hpp>
#include <zima/kernel/calculated_body_shape.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include "../app/part_reference_index.hpp"
#include <BRepCheck_Analyzer.hxx>
#include <BRepClass3d_SolidClassifier.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <Precision.hxx>
#include <TopExp_Explorer.hxx>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <iomanip>
#include <numbers>
#include <stdexcept>

using namespace zima;
namespace {
void check(bool okay,const char* message){if(!okay)throw std::runtime_error(message);}
void near(double a,double b,double tolerance=1.e-8){check(std::abs(a-b)<tolerance,"Spline equation mismatch");}

void check_tooth_profile(const document::MechSplineParameters& p,const document::SplineCatalogRow& row,
        const sketcher::Sketch& sketch) {
    constexpr double pi=std::numbers::pi;
    const auto point=[&](const char* name){return *sketch.find_point(sketch.id+name);};
    const auto tip=point(":right-tip"),wall=point(":right-wall");
    near(std::hypot(tip.x,tip.y),row.support(p.internal)/2);
    const auto root=point(sketch.arcs.size()==1?":root-center":":right-fillet-center");
    near(std::hypot(root.x-wall.x,root.y-wall.y),p.root_radius);
    const double sign=p.internal?-1.:1.;
    near(std::hypot(root.x,root.y)-sign*p.root_radius,(p.internal?p.major_diameter:p.minor_diameter)/2);
    if(p.catalogue=="fine"||(p.catalogue=="fine-involute"&&p.internal)) {
        const double a=row.beta_degrees*pi/360-(p.internal?pi/p.teeth:0.);
        check(sketch.bsplines.empty(),"Expected straight fine spline flank");
        near(std::atan2(tip.x-wall.x,sign*(tip.y-wall.y)),a);
        const double distance=tip.x*std::cos(a)-sign*tip.y*std::sin(a);
        if(p.catalogue=="fine") {
            near(distance,p.tooth_width*p.teeth/pi*std::sin(pi/(2*p.teeth)-sign*a));
        } else {
            const double rb=.75*p.teeth*std::cos(27.5*pi/180);
            const double contact=2*std::hypot(rb,distance);
            // The tabulated contact diameters are rounded to 0.001 mm.
            if(p.row=="65x41")near(contact,62.537,.001);
            if(p.row=="70x45")near(contact,67.500,.001);
        }
        return;
    }
    check(sketch.bsplines.size()==2,"Involute lost its native spline flanks");
    const double alpha=(p.catalogue=="fine-involute"?27.5:30.)*pi/180;
    const double pitch=row.module*p.teeth,base=pitch*std::cos(alpha)/2;
    const auto curve=sketcher::sketch_curve_geometry(sketch,sketch.id+":right-flank");
    const auto roll=[&](const auto& pt){return std::sqrt((pt.x*pt.x+pt.y*pt.y)/(base*base)-1);};
    for(double fraction:{0.,.127,.37,.5,.877,1.}) {
        const auto actual=kernel::bspline_value(curve,fraction);
        const double t=std::lerp(roll(wall),roll(tip),fraction);
        const double r=base*std::hypot(1.,t);
        const double half=p.tooth_width/pitch+std::tan(alpha)-alpha-(t-std::atan(t));
        const double angle=p.internal?half:pi/p.teeth-half;
        near(actual.x,r*std::sin(angle),1.1e-8);
        near(actual.y,r*std::cos(angle),1.1e-8);
    }
    const auto tangent=kernel::bspline_derivative(curve,0.);
    near(tangent.x*(root.x-wall.x)+tangent.y*(root.y-wall.y),0.,1.e-7);
}

void section_matrix() {
    const auto count=kernel::body_calculation_count.load();
    for(bool internal:{false,true})for(unsigned teeth:{6u,8u,10u})for(double radius:{0.,.1,.2}) {
        document::MechSplineParameters p;p.internal=internal;p.teeth=teeth;p.root_radius=radius;
        const auto sketch=document::spline_tool_section("test-spline",p);
        if(!internal)for(double offset:{0.,3.,1.,0.}) {
            auto changed=p;changed.tool_offset=offset;
            const auto outline=document::spline_tool_section("test-spline",changed);
            near(outline.find_point(outline.id+":right-mouth")->y-p.major_diameter/2,offset);
            check(outline.find_point(outline.id+":right-mouth")->id==sketch.find_point(sketch.id+":right-mouth")->id,
                "Tool outline edit changed point identity");
            near(document::load_mech_spline(document::serialize_mech_spline(changed)).tool_offset,offset);
        }
        check(sketch.serialized()==document::spline_tool_section("test-spline",p).serialized(),
            "Spline section identities are not deterministic");
        near(sketch.find_point(sketch.id+":runout-axis-first")->y,
            (internal?p.major_diameter/2:p.minor_diameter/2)+(internal?-p.cutter_radius:p.cutter_radius));
        for(const auto& arc:sketch.arcs) {
            const auto c=sketch.find_point(arc.center_point_id);
            for(const auto& endpoint:{arc.start_point_id,arc.end_point_id}) {
                const auto e=sketch.find_point(endpoint);near(std::hypot(e->x-c->x,e->y-c->y),arc.radius);
            }
            if(arc.id.ends_with(":floor"))continue;
            const bool left=arc.id.find(":left-")!=std::string::npos;
            const auto stem=sketch.id+(left?":left":":right");
            const auto f=sketch.find_point(stem+"-floor"),w=sketch.find_point(stem+"-wall");
            // Circle/circle contact normals are collinear. Wall-contact normal
            // is perpendicular to the authored straight tooth flank.
            near(f->x*c->y-f->y*c->x,0.);
            const double alpha=std::numbers::pi/p.teeth;
            const double dx=internal?0:(left?-1.:1.)*std::sin(alpha),dy=internal?1:std::cos(alpha);
            near((w->x-c->x)*dx+(w->y-c->y)*dy,0.);
            if(internal)near(std::abs(w->x),p.tooth_width/2);
            else near(-std::cos(alpha)*std::abs(w->x)+std::sin(alpha)*w->y,p.tooth_width/2);
        }
        auto restored=sketcher::Sketch::from_serialized(sketch.serialized());
        check(restored.serialized()==sketch.serialized(),"Spline section roundtrip changed geometry");
    }
    check(kernel::body_calculation_count.load()==count,"Spline section invoked the solid kernel");
    unsigned rows{},fine{},involute{};
    for(const auto& catalogue:document::spline_catalogues())for(const auto& row:catalogue.rows) {
        const auto family=document::spline_family(catalogue.id);
        if(family==document::SplineFamily::Straight)++rows;
        else if(family==document::SplineFamily::Fine)++fine;
        else ++involute;
        for(bool internal:{false,true}) {
            document::MechSplineParameters p;p.internal=internal;
            p.catalogue=catalogue.id;p.row=row.id;p.root_radius=row.root_radius_max;
            document::select_spline_size(p);
            const auto section=document::spline_tool_section("catalogue-spline",p);
            if(family==document::SplineFamily::Straight)
                check(section.arcs.size()==3,"Catalogue section lost its native root fillets");
            else {
                check_tooth_profile(p,row,section);
                const auto loaded=document::load_mech_spline(document::serialize_mech_spline(p));
                check(loaded==p,"Spline parameters changed on load");
                check(document::spline_tool_section("catalogue-spline",loaded).serialized()==section.serialized(),
                    "Spline geometry or semantic identities changed on load");
                auto custom=p;
                custom.catalogue="custom-"+p.catalogue;
                document::select_spline_size(custom);
                check(document::spline_tool_section("catalogue-spline",custom).serialized()==section.serialized(),
                    "Changing a nominal profile to custom changed its geometry");
            }
            near(p.minor_diameter,internal?row.hub_minor:row.minor_diameter);
            near(p.major_diameter,internal?row.hub_major:row.major_diameter);
            near(p.tooth_width,row.tooth_width);check(p.teeth==row.teeth,"Catalogue tooth count changed");
        }
    }
    for(const auto* prefix:{"8x62x72x","10x72x82x","10x82x92x"})for(bool internal:{false,true}) {
        document::MechSplineParameters p;p.internal=internal;p.catalogue="medium";
        p.row=std::string(prefix)+"2";
        document::select_spline_size(p);near(p.tooth_width,2.);
        const auto original=document::spline_tool_section("old",p).serialized();
        auto saved=document::load_mech_spline(document::serialize_mech_spline(p));
        document::select_spline_size(saved);
        check(saved==p&&document::spline_tool_section("old",saved).serialized()==original,
            "Existing medium spline changed width on regeneration");
        p.row=std::string(prefix)+"12";
        document::select_spline_size(p);near(p.tooth_width,12.);
    }
    for(bool internal:{false,true}) {
        for(const auto* key:{"10x32x42x4","10x36x45x4","10x42x52x4"}) {
            document::MechSplineParameters p;p.internal=internal;p.catalogue="heavy";p.row=key;
            document::select_spline_size(p);near(p.tooth_width,4.);
            const auto saved=document::load_mech_spline(document::serialize_mech_spline(p));
            check(saved==p,"Retired heavy spline lost the authored row");
            if(p.minor_diameter==32.)near(p.major_diameter,42.);
            static_cast<void>(document::spline_tool_section("old-heavy",saved));
        }
    }
    near(document::spline_size("heavy","10x32x40x5").relief_diameter_min,28.);
    near(document::spline_size("heavy","10x36x45x5").tooth_width,5.);
    near(document::spline_size("heavy","10x42x52x6").tooth_width,6.);
    check(rows==53&&fine==26&&involute==2*529,"Spline catalogue matrix is incomplete");
    check(kernel::body_calculation_count.load()==count,"Spline catalogues calculated material");
    std::cout<<"Spline catalogue matrix passed for "<<2*(rows+fine+involute)<<" sections"<<std::endl;
}

void modeling_case(bool internal,bool rotary,double root_radius,bool shoulder=false) {
    document::MechSplineParameters p;p.internal=internal;p.root_radius=root_radius;
    if(shoulder)p.tool_offset=3;
    auto part=document::PartDocument::create_default();
    const auto body=part.body_history.create_body("Spline specimen");
    auto stock_sketch=sketcher::Sketch::create_default();
    static_cast<void>(stock_sketch.add_circle(0,0,internal?20:p.major_diameter/2));
    if(internal)static_cast<void>(stock_sketch.add_circle(0,0,p.minor_diameter/2));
    auto stock=document::PartDocument::create_feature_container(stock_sketch.id);
    stock.feature.sides[0].length=120;stock_sketch.owner_container_id=stock.id;
    part.history.push_back(stock);part.sketches.push_back(stock_sketch);
    part.insert_history_entry(document::PartHistoryKind::Feature,stock.id);
    if(shoulder) {
        auto shoulder_sketch=sketcher::Sketch::create_default();shoulder_sketch.plane_auto=false;
        static_cast<void>(shoulder_sketch.add_circle(0,0,18));
        auto raised=document::PartDocument::create_feature_container(shoulder_sketch.id);raised.placement.z=60;raised.feature.sides[0].length=20;
        shoulder_sketch.owner_container_id=raised.id;part.history.push_back(raised);part.sketches.push_back(shoulder_sketch);
        part.insert_history_entry(document::PartHistoryKind::Feature,raised.id);
    }
    auto cut=document::PartDocument::create_feature_container("pending-spline-tool");
    auto section=document::spline_tool_section(cut.id,p);
    cut.feature.sketch_id=section.id;cut.feature.axis_segment_id=section.id+":runout-axis";
    cut.combine_mode=document::CombineMode::Subtract;cut.placement.z=60;
    cut.feature.sides[0].length=30;
    cut.feature.sides[1].operation=rotary?document::FeatureSideOperation::Revolution:document::FeatureSideOperation::Extrusion;
    cut.feature.sides[1].length=25;cut.feature.sides[1].angle_degrees=90;
    part.history.push_back(cut);part.sketches.push_back(section);
    part.insert_history_entry(document::PartHistoryKind::Feature,cut.id);
    auto pattern=document::PartDocument::create_sketch_container();
    pattern.feature_kind=document::FeatureKind::DerivedCopy;pattern.combine_mode=document::CombineMode::Subtract;
    pattern.derived_copy.source_ids={cut.id};pattern.derived_copy.pattern=kernel::PatternRequest{};
    auto& request=*pattern.derived_copy.pattern;
    request.circular=true;request.count=p.teeth;request.full_circle=true;request.axis={0,0,1};
    pattern.derived_copy.reference.owner_id=pattern.id+":origin";
    pattern.derived_copy.reference.semantic_key="origin:axis:z";
    part.history.push_back(pattern);part.insert_history_entry(document::PartHistoryKind::Feature,pattern.id);
    kernel::OcctKernel engine;
    workspace::PartCalculationPolicy policy;policy.publish_complete_history=true;
    auto results=workspace::calculate_part_with_resolved_references(engine,part,nullptr,policy);
    check(!results.empty()&&results.back().calculation_errors.empty(),"Spline ordinary Feature/Pattern calculation failed");
    const auto& result=results.back().body_boundaries.at(body).back();
    const auto shape=kernel::read_calculated_body_shape(result);
    check(BRepCheck_Analyzer(shape).IsValid(),"Spline tool created an invalid solid");
    if(shoulder)for(unsigned tooth=0;tooth<p.teeth;++tooth)for(bool slot:{false,true}) {
        const double angle=std::numbers::pi/2+2*std::numbers::pi*(tooth+(slot?0.:.5))/p.teeth;
        BRepClass3d_SolidClassifier probe(shape,gp_Pnt(17*std::cos(angle),17*std::sin(angle),70),1.e-7);
        check(probe.State()==(slot?TopAbs_OUT:TopAbs_IN),"Spline offset failed to cross the shaft shoulder");
    }
    for(unsigned tooth=0;tooth<p.teeth;++tooth)for(bool slot:{false,true})for(double station:{58.,70.,100.}) {
        const double angle=std::numbers::pi/2+2*std::numbers::pi*(tooth+(slot?0.:.5))/p.teeth;
        const double r=(p.minor_diameter+p.major_diameter)/4;
        BRepClass3d_SolidClassifier probe(shape,gp_Pnt(r*std::cos(angle),r*std::sin(angle),station),1.e-7);
        check(probe.State()==(slot&&station<90?TopAbs_OUT:TopAbs_IN),"Spline cut has wrong tooth or axial position");
    }
    // Rotary runout must leave material beyond its curved exit, while a
    // straight reverse side intentionally continues cutting there.
    BRepClass3d_SolidClassifier exit_probe(shape,gp_Pnt(0,14,40),1.e-7);
    check(exit_probe.State()==(rotary?TopAbs_IN:TopAbs_OUT),"Spline rotary side points into the straight side");
    const auto path=std::filesystem::path("build/shaft-tool-20261129/spline")/
        (std::string(internal?"hub":"shaft")+(shoulder?"-shoulder":"")+(rotary?"-rotary":"-straight")+std::to_string(root_radius)+".prtz");
    std::filesystem::create_directories(path.parent_path());part.save(path,results);
    std::vector<kernel::BodyResult> cache;
    auto reopened=document::PartDocument::load(path,&cache);
    auto fresh=workspace::calculate_part_with_resolved_references(engine,reopened,nullptr,policy);
    check(!fresh.empty()&&fresh.back().calculation_errors.empty(),"Spline cold regeneration failed");
    auto first=result,last=fresh.back().body_boundaries.at(body).back();
    engine.ensure_body_properties(first);engine.ensure_body_properties(last);near(first.volume,last.volume,1.e-6);
    std::cout<<(internal?"hub":"shaft")<<" rotary="<<rotary<<" root="<<root_radius<<" volume="<<first.volume<<std::endl;
    if(!internal&&rotary&&root_radius==.2&&!shoulder) {
        workspace::Workspace live;const auto id=part.document_id;live.add_part(part,results);
        auto& state=*live.open_part(id);const auto calls=kernel::body_calculation_count.load();
        for(bool visible:{false,true,false}) {
            auto edited=*state.session.document().find_container(cut.id);edited.feature.rotation_axis_visible=visible;
            const auto revision=state.session.revision();
            workspace::commit_profile(live,engine,id,edited,workspace::ProfileEditMode::Replace);
            check(state.session.revision()==revision+1&&kernel::body_calculation_count.load()==calls,
                "Ordinary rotation-axis visibility recalculated geometry or omitted its transaction");
            check(state.session.undo()&&state.session.redo(),"Ordinary rotation-axis Undo/Redo failed");
            check(state.session.document().find_container(cut.id)->feature.rotation_axis_visible==visible,
                "Ordinary rotation-axis Redo lost presentation");
        }
        const auto display_file=std::filesystem::path("build/bend-delete-20261129/ordinary-hidden-rotation.prtz");
        state.session.document().save(display_file,state.session.calculated_boundaries());
        check(!document::PartDocument::load(display_file).find_container(cut.id)->feature.rotation_axis_visible,
            "Ordinary rotation-axis visibility did not persist");
    }
}
void compound_case(bool internal,bool rotary,std::string catalogue={},std::string row={}) {
    document::MechSplineParameters parameters;
    parameters.internal=internal;parameters.catalogue=catalogue;parameters.row=row;
    document::select_spline_size(parameters);
    auto part=document::PartDocument::create_default();
    const auto body=part.body_history.create_body("Spline compound specimen");
    auto stock_sketch=sketcher::Sketch::create_default();
    static_cast<void>(stock_sketch.add_circle(0,0,parameters.major_diameter/2+(internal?5:0)));
    if(internal)static_cast<void>(stock_sketch.add_circle(0,0,parameters.minor_diameter/2));
    auto stock=document::PartDocument::create_feature_container(stock_sketch.id);
    stock.feature.sides[0].length=120;stock_sketch.owner_container_id=stock.id;
    part.history.push_back(stock);part.sketches.push_back(stock_sketch);
    part.insert_history_entry(document::PartHistoryKind::Feature,stock.id);
    kernel::OcctKernel engine;
    auto cache=workspace::calculate_part_with_resolved_references(engine,part);
    const auto& refs=cache.back().body_boundaries.at(body).back().mesh.original_references;
    const auto cylinder=std::ranges::find_if(refs.triangle_references,[&](const auto& face){return face.surface&&
        face.surface->kind==kernel::SurfaceGeometry::Kind::Cylinder&&face.surface->reversed==internal;});
    check(cylinder!=refs.triangle_references.end(),"Spline specimen cylinder missing");
    const auto plane=std::ranges::find_if(refs.triangle_references,[](const auto& face){return face.surface&&
        face.surface->kind==kernel::SurfaceGeometry::Kind::Plane;});
    check(plane!=refs.triangle_references.end(),"Spline specimen plane missing");
    auto spline=workspace::create_mech_spline();spline.placement.z=60;
    if(!catalogue.empty())spline.mech_spline=parameters;
    check(spline.feature.sides[0].angle_degrees==45.&&spline.feature.sides[1].angle_degrees==45.,"New spline rotary defaults are not 45 degrees");
    spline.feature.sides[0].length=30;
    spline.feature.sides[1].operation=rotary?document::FeatureSideOperation::Revolution:document::FeatureSideOperation::Extrusion;
    spline.feature.sides[1].length=25;spline.feature.sides[1].angle_degrees=90;
    document::ConstructionReference axis,face;
    axis.owner_id=cylinder->owner_id;axis.semantic_key=cylinder->semantic_key;axis.use_axis=true;
    axis.orientation_role=document::placement_position_only_role;
    face.owner_id=plane->owner_id;face.semantic_key=plane->semantic_key;face.supports_offset=true;
    face.orientation_role=document::placement_position_only_role;
    const auto distance=document::measure_placement_reference_value(face,{axis,face},refs,{0,0,60});
    check(distance.has_value(),"Spline axial distance unavailable");face.offset=*distance;
    spline.placement.references={axis,face};
    const auto count=kernel::body_calculation_count.load();
    const auto draft=workspace::resolve_mech_spline_draft(spline,refs);
    check(!workspace::mech_spline_preview_edges(draft).empty(),"Spline compound preview empty");
    check(kernel::body_calculation_count.load()==count,"Spline preview calculated material");
    workspace::Workspace live;const auto id=part.document_id;live.add_part(part,cache);
    check(workspace::commit_mech_spline(live,engine,id,spline),"Spline creation did not commit");
    auto& state=*live.open_part(id);
    const auto check_current=[&] {
        const auto& doc=state.session.document();doc.validate_mech_splines();
        check(doc.find_container(spline.id)->mech_spline.internal==internal,"Spline lost shaft/hub side");
        check(doc.reference_errors.empty(),"Spline reference errors after commit");
        check(state.session.calculated_boundaries().back().calculation_errors.empty(),"Spline compound calculation failed");
        const auto shape=kernel::read_calculated_body_shape(state.session.calculated_boundaries().back().body_boundaries.at(body).back());
        check(BRepCheck_Analyzer(shape).IsValid(),"Spline compound invalid BRep");
    };
    check_current();
    // Datum identities remain authored references even when their owning
    // feature is material. They are not faces of its calculated boundary.
    {
        auto referenced=state.session.document();
        auto* parent=referenced.find_container(spline.id);
        auto& datum=parent->placement.references[1];
        datum.owner_id=stock.container_origin.id;datum.semantic_key="origin:plane:xy";
        const auto calls=kernel::body_calculation_count.load();
        const auto statuses=workspace::cached_history_placement_reference_status(referenced,state.session.calculated_boundaries());
        const auto& status=statuses.at(spline.id);
        const auto index=app::part_reference_index(referenced);
        check(status.missing(datum,index).empty(),"Authored material-feature Origin falsely failed boundary diagnostics");
        check(!status.requested.contains(datum.owner_id,datum.semantic_key),"Origin was requested from solid topology");
        datum.semantic_key="origin:plane:missing";
        check(!status.missing(datum,index).empty(),"Unknown Origin plane passed diagnostics");
        check(kernel::body_calculation_count.load()==calls,"Tree reference diagnosis calculated material");
    }
    std::vector<std::string> children;
    for(const auto& c:state.session.document().history)if(c.mech_spline_binding.parent_id==spline.id)children.push_back(c.id);
    check(children.size()==2,"Spline children missing");
    for(double width:{5.9,6.1,6.}) {
        if(!catalogue.empty()&&width==6.)break;
        auto value=*state.session.document().find_container(spline.id);
        if(catalogue.empty())value.mech_spline.tooth_width=width;
        else value.feature.sides[0].length=24+width;
        const auto before=state.session.document().serialized();
        check(workspace::commit_mech_spline(live,engine,id,value),"Spline edit did not commit");check_current();
        for(const auto& child:children)check(state.session.document().find_container(child)!=nullptr,"Spline edit replaced child identity");
        const auto after=state.session.document().serialized();
        check(state.session.undo()&&state.session.document().serialized()==before,"Spline Undo failed");
        check(state.session.redo()&&state.session.document().serialized()==after,"Spline Redo failed");
    }
    const auto no_op=kernel::body_calculation_count.load();
    check(!workspace::commit_mech_spline(live,engine,id,*state.session.document().find_container(spline.id)),"Unchanged spline committed");
    check(kernel::body_calculation_count.load()==no_op,"Unchanged spline calculated material");
    const auto path=std::filesystem::path("build/shaft-tool-20261129/spline")/
        (std::string("compound-")+(catalogue.empty()?"":catalogue+row+"-")+(internal?"hub":"shaft")+(rotary?"-rotary":"-straight")+".prtz");
    std::filesystem::create_directories(path.parent_path());
    state.session.document().save(path,state.session.calculated_boundaries());
    std::vector<kernel::BodyResult> restored;
    auto reopened=document::PartDocument::load(path,&restored);
    check(reopened.find_container(spline.id)->mech_spline==state.session.document().find_container(spline.id)->mech_spline,"Spline native roundtrip lost parameters");
    auto fresh=workspace::calculate_part_with_resolved_references(engine,reopened);
    check(!fresh.empty()&&fresh.back().calculation_errors.empty()&&reopened.reference_errors.empty(),"Spline cold regeneration failed");
    auto first=restored.back().body_boundaries.at(body).back(),last=fresh.back().body_boundaries.at(body).back();
    engine.ensure_body_properties(first);engine.ensure_body_properties(last);near(first.volume,last.volume,1.e-6);
    std::cout<<"compound "<<catalogue<<" "<<row<<" "<<(internal?"hub":"shaft")<<" rotary="<<rotary<<" volume="<<last.volume<<std::endl;
}
void compound_limits_and_branches() {
    kernel::OcctKernel engine;
    for(bool internal:{false,true}) {
        std::vector<kernel::BodyResult> cache;
        const auto file=std::filesystem::path("build/shaft-tool-20261129/spline")/
            (internal?"compound-hub-rotary.prtz":"compound-shaft-rotary.prtz");
        auto part=document::PartDocument::load(file,&cache);
        const auto original=*std::ranges::find(part.history,document::FeatureKind::MechSpline,&document::HistoryContainer::feature_kind);
        const auto body=part.body_owner_for_object(original.id)->scope.id;
        workspace::Workspace live;const auto id=part.document_id;live.add_part(part,cache);
        auto& state=*live.open_part(id);
        const auto section=*std::ranges::find(part.sketches,original.feature.sketch_id,&sketcher::Sketch::id);
        const auto normal=section.normal();const auto start=section.world_point(0,14);
        const auto shape=[&]{return kernel::read_calculated_body_shape(state.session.calculated_boundaries().back().body_boundaries.at(body).back());};
        const auto probe=[&](double z,bool material){const double travel=z-60;
            BRepClass3d_SolidClassifier point(shape(),gp_Pnt(start.x+normal.x*travel,start.y+normal.y*travel,start.z+normal.z*travel),1.e-7);
            if(point.State()!=(material?TopAbs_IN:TopAbs_OUT))std::cerr<<"branch probe internal="<<internal<<" z="<<z<<" expected_material="<<material<<" state="<<point.State()<<std::endl;
            check(point.State()==(material?TopAbs_IN:TopAbs_OUT),"Spline end/branch equation failed");};
        auto reversed=original;std::swap(reversed.feature.sides[0],reversed.feature.sides[1]);
        check(workspace::commit_mech_spline(live,engine,id,reversed),"Spline branch exchange did not commit");
        check(BRepCheck_Analyzer(shape()).IsValid(),"Reversed spline invalid");probe(40,false);probe(80,true);
        reversed=*state.session.document().find_container(original.id);reversed.feature.reversed_sides=true;
        check(workspace::commit_mech_spline(live,engine,id,reversed),"Spline direction reversal did not commit");
        probe(40,true);probe(80,false);
        check(state.session.undo()&&state.session.undo(),"Spline branch Undo failed");
        const auto input=state.session.rollback_boundary(original.id);
        check(input&&input->input_body,"Spline Up To input missing");
        const auto& references=input->input_body->mesh.original_references;
        const auto cap=std::ranges::find_if(references.triangle_references,[&](const auto& f){return f.surface&&
            f.surface->kind==kernel::SurfaceGeometry::Kind::Plane&&std::abs(f.surface->origin.z-(normal.z>0?120:0))<1.e-7;});
        check(cap!=references.triangle_references.end(),"Spline upper end face missing");
        auto limit=original;limit.feature.sides[0].extrusion_extent=document::EndCondition::UpTo;
        document::ExtrusionParameters::EndTarget target;target.reference=*cap;limit.feature.sides[0].targets={target};
        check(workspace::commit_mech_spline(live,engine,id,limit),"Spline Up To did not commit");
        {
            auto unchanged=state.session.document();const auto history=unchanged.history;
            auto equivalent=state.session.calculated_boundaries();
            auto& geometry=equivalent.back().mesh.original_references;
            // Triangle indexing must not redefine an exact analytic plane.
            for(std::size_t i=0;i+2<geometry.triangles.size();i+=3)
                std::rotate(geometry.triangles.begin()+i,geometry.triangles.begin()+i+1,geometry.triangles.begin()+i+3);
            const auto* cutter=unchanged.find_container(original.id+":cut");
            const auto& requested=cutter->feature.sides[0].targets.front();
            check(workspace::resolve_profile_end_target(unchanged,equivalent,cutter->id,requested)==requested,
                "Display triangle indexing changed the exact planar target");
            // Give the final face an equivalent analytic parameterization:
            // move its origin within the same plane. This genuinely changes
            // the candidate frame without changing the support or identity.
            // The compound must still retain its authoritative input target.
            std::size_t changed_faces=0;
            for(auto& face:geometry.triangle_references) {
                if(face.owner_id!=requested.reference.owner_id ||
                    face.semantic_key!=requested.reference.semantic_key ||
                    face.instance_path!=requested.reference.instance_path)continue;
                check(face.surface&&face.surface->kind==kernel::SurfaceGeometry::Kind::Plane,
                    "Compound target fixture lost its analytic plane");
                auto plane=std::make_shared<kernel::SurfaceGeometry>(*face.surface);
                const auto a=plane->axis,r=plane->radial;
                near(a.x*r.x+a.y*r.y+a.z*r.z,0.);
                near(std::hypot(r.x,r.y,r.z),1.);
                plane->origin.x+=7*r.x;plane->origin.y+=7*r.y;plane->origin.z+=7*r.z;
                face.surface=std::move(plane);++changed_faces;
            }
            check(changed_faces>0,"Compound target fixture did not find the final face");
            const auto altered=workspace::resolve_profile_end_target(unchanged,equivalent,cutter->id,requested);
            check(altered!=requested,"Compound target regression did not vary the final-face fallback frame");
            const auto p=altered.fallback_origin,q=requested.fallback_origin,n=requested.fallback_normal;
            near((p.x-q.x)*n.x+(p.y-q.y)*n.y+(p.z-q.z)*n.z,0.);
            near(std::hypot(p.x-q.x,p.y-q.y,p.z-q.z),7.);
            check(altered.reference==requested.reference&&altered.fallback_normal==requested.fallback_normal,
                "Equivalent target parameterization changed face identity or normal");
            check(!workspace::refresh_profile_end_targets(unchanged,equivalent)&&unchanged.history==history,
                "Final-body target refresh overwrote a compound-owned input target");
        }
        check(BRepCheck_Analyzer(shape()).IsValid(),"Spline Up To invalid");probe(110,false);probe(119,false);
        for(double correction:{-10.,-20.,0.}) {
            limit=*state.session.document().find_container(original.id);limit.feature.sides[0].up_to.length_correction=correction;
            static_cast<void>(workspace::commit_mech_spline(live,engine,id,limit));
            check(BRepCheck_Analyzer(shape()).IsValid(),"Spline corrected limit invalid");
            probe(119,correction<0);probe(99,false);
        }
        const auto output=file.parent_path()/(internal?"hub-up-to.prtz":"shaft-up-to.prtz");
        state.session.document().save(output,state.session.calculated_boundaries());
        auto reopened=document::PartDocument::load(output);auto fresh=workspace::calculate_part_with_resolved_references(engine,reopened);
        check(fresh.back().calculation_errors.empty()&&reopened.reference_errors.empty(),"Spline Up To cold regeneration failed");
    }
    std::cout<<"Spline branch exchange, direction reversal and face Up To with successive corrections passed\n";
}
void compound_lifecycle() {
    kernel::OcctKernel engine;std::vector<kernel::BodyResult> cache;
    auto part=document::PartDocument::load("build/shaft-tool-20261129/spline/compound-shaft-rotary.prtz",&cache);
    const auto parent=*std::ranges::find(part.history,document::FeatureKind::MechSpline,&document::HistoryContainer::feature_kind);
    const auto body=part.body_owner_for_object(parent.id)->scope.id;
    workspace::Workspace live;const auto id=part.document_id;live.add_part(part,cache);auto& state=*live.open_part(id);
    const auto& boundaries=state.session.calculated_boundaries().back().body_boundaries.at(body).get();
    check(workspace::calculated_operation_input(state.session,{})==&boundaries.back(),"A feature after the spline has no correct input boundary");
    check(workspace::calculated_operation_output(state.session,parent.id+":pattern")==&boundaries.back(),"Spline Pattern output boundary was miscounted");
    const auto display=state.session.body_context_mesh();
    check(!display.triangles.empty()&&display.triangles.size()==boundaries.back().mesh.triangles.size(),"Active spline Body omitted its final material from the View");
    const auto rollback=state.session.rollback_boundary(parent.id);check(rollback&&rollback->input_body,"Spline lifecycle input missing");
    auto refs=rollback->input_body->mesh.original_references;
    auto broken=part;
    const auto removed=std::ranges::remove_if(refs.triangle_references,[&](const auto& face){return face.owner_id==parent.placement.references[0].owner_id&&face.semantic_key==parent.placement.references[0].semantic_key;});
    refs.triangle_references.erase(removed.begin(),removed.end());
    check(workspace::refresh_mech_splines(broken,refs,{}),"Spline lost axis did not become unresolved");
    check(broken.reference_errors.contains(parent.id),"Spline missing source not reported");
    for(const auto& item:part.history)if(item.id==parent.id||item.mech_spline_binding.parent_id==parent.id)
        check(broken.find_container(item.id)->placement==item.placement,"Spline source loss moved the retained frame");
    const auto persisted=document::PartDocument::from_serialized(broken.serialized());
    check(persisted.reference_errors.contains(parent.id),"Spline unresolved persistence lost error");
    check(workspace::refresh_mech_splines(broken,rollback->input_body->mesh.original_references,{}),"Spline reference replacement did not repair");
    check(broken.reference_errors.empty(),"Spline repair retained error");
    auto detached=part;
    workspace::HistoryDeletionPlan lost_plane;
    lost_plane.removed.insert(parent.placement.references[1].owner_id);
    lost_plane.affected.insert(parent.id);
    lost_plane.unavailable=lost_plane.removed;
    workspace::detach_deleted_history_references(detached,lost_plane);
    check(detached.removed_reference_states.contains(parent.id),"Spline deleted-plane state missing");
    const auto retained=detached;
    static_cast<void>(workspace::refresh_mech_splines(detached,rollback->input_body->mesh.original_references,{}));
    for(const auto& item:retained.history)if(item.id==parent.id||item.mech_spline_binding.parent_id==parent.id)
        check(detached.find_container(item.id)->placement==item.placement,"Pruned spline reference re-solved a retained frame");
    check(detached.reference_errors.contains(parent.id),"Pruned spline reference was silently repaired");
    detached.find_container(parent.id)->placement.references=parent.placement.references;
    check(workspace::refresh_removed_reference_states(detached),"Spline replacement did not acknowledge reference repair");
    static_cast<void>(workspace::refresh_mech_splines(detached,rollback->input_body->mesh.original_references,{}));
    check(detached.reference_errors.empty(),"Spline replaced plane remained unresolved");
    const auto deletion=workspace::plan_history_deletion(part,parent.id);
    check(deletion.removed.contains(parent.id)&&deletion.removed.contains(parent.id+":cut")&&deletion.removed.contains(parent.id+":pattern"),"Spline deletion is not atomic");
    for(bool edit:{false,true}) {
        workspace::Workspace tested_live;
        tested_live.add_part(part,cache);
        if(!edit) {
            workspace::delete_part_history(tested_live,id,engine,parent.id);
            const auto& after=tested_live.open_part(id)->session.document();
            check(!after.find_container(parent.id)&&!after.find_container(parent.id+":cut")&&!after.find_container(parent.id+":pattern"),"Spline group deletion retained children");
        }
        auto& tested=*tested_live.open_part(id);auto pending=parent;
        pending.mech_spline.catalogue="missing-test-catalogue";pending.mech_spline.row="missing";
        const auto before=tested.session.document().serialized();const auto revision=tested.session.revision();
        workspace::ModelingConfirmation confirmation;
        const auto submit=[&](bool failure){workspace::ModelingConfirmationAttempt attempt(confirmation,tested_live,id);bool rejected=false;std::string message;
            try{static_cast<void>(workspace::commit_mech_spline(tested_live,engine,id,pending));}catch(const std::exception& error){rejected=true;message=error.what();}
            if(rejected!=failure||attempt.failed()!=failure)std::cerr<<"confirmation edit="<<edit<<" expected_failure="<<failure<<" rejected="<<rejected<<" attempt_failed="<<attempt.failed()<<" error="<<message<<'\n';
            check(rejected==failure&&attempt.failed()==failure,"Spline failed confirmation contract changed");};
        submit(true);check(tested.session.document().serialized()==before&&tested.session.revision()==revision,"First failed spline OK changed document");
        pending.mech_spline.tool_offset=3;submit(true);confirmation.clear();submit(true);
        const auto calls=kernel::body_calculation_count.load();submit(false);
        check(kernel::body_calculation_count.load()==calls&&tested.session.revision()==revision+1,"Second spline OK recalculated or made extra transaction");
        check(tested.session.document().reference_errors.contains(parent.id),"Spline unresolved definition was not saved");
        const auto restored=document::PartDocument::from_serialized(tested.session.document().serialized());
        check(restored.reference_errors.contains(parent.id),"Spline failed definition roundtrip lost state");
        check(tested.session.undo()&&tested.session.redo(),"Spline unresolved Undo/Redo failed");
    }
    std::cout<<"Spline source loss/replacement, retained frames, atomic deletion and failed-confirmation lifecycle passed\n";
}
void compound_datum_preview() {
    std::vector<kernel::BodyResult> cache;
    auto part=document::PartDocument::load("build/shaft-tool-20261129/spline/compound-shaft-rotary.prtz",&cache);
    auto parent=*std::ranges::find(part.history,document::FeatureKind::MechSpline,&document::HistoryContainer::feature_kind);
    const auto* body=part.body_owner_for_object(parent.id);
    document::DocumentSession session(part,cache);
    const auto input=session.rollback_boundary(parent.id);
    check(input&&input->input_body,"Spline datum preview input missing");
    auto refs=input->input_body->mesh.original_references;
    refs=part.construction_reference_geometry_for(parent.id,std::move(refs));
    document::ExtrusionParameters::EndTarget target;
    target.reference={body->origin().id,"origin:plane:xy",{}};
    parent.feature.sides[0].extrusion_extent=document::EndCondition::UpTo;
    parent.feature.sides[0].targets={target};
    const auto section=std::ranges::find(part.sketches,parent.feature.sketch_id,&sketcher::Sketch::id);
    parent.feature.reversed_sides=section->normal().z>0;
    const auto count=kernel::body_calculation_count.load();
    auto carrier=workspace::prepare_mech_spline(part,parent,refs);
    const auto cut=*carrier.find_container(parent.id+":cut");
    const auto pattern=*carrier.find_container(parent.id+":pattern");
    const auto draft_section=*std::ranges::find(carrier.sketches,cut.feature.sketch_id,&sketcher::Sketch::id);
    const auto wire=workspace::mech_spline_preview_edges({*carrier.find_container(parent.id),cut,pattern,draft_section},&carrier);
    check(!wire.empty(),"Spline Body-Origin analytical wire missing");
    double low=1.e100;
    for(const auto& edge:wire)for(const auto& p:edge.points)low=std::min(low,p.z);
    near(low,0.,1.e-7);
    const auto operation=workspace::feature_preview_operation(std::move(carrier),cut);
    check(operation.input_error.empty(),"Spline datum preview request failed");
    check(kernel::body_calculation_count.load()==count,"Spline datum preparation calculated material");
    workspace::Workspace live;const auto id=part.document_id;live.add_part(part,cache);
    kernel::OcctKernel engine;
    check(workspace::commit_mech_spline(live,engine,id,parent),"Spline Body-Origin Up To did not commit");
    const auto& saved=*live.open_part(id);
    check(saved.session.document().reference_errors.empty()&&saved.session.calculated_boundaries().back().calculation_errors.empty(),"Spline datum Up To failed");
    auto ordered=saved.session.document();
    auto limit=document::PartDocument::create_construction(document::ConstructionKind::Plane);
    limit.rotation=limit.absolute_rotation={0,15,0};
    limit.origin.x=section->resolved_origin.x+14.*section->resolved_y_axis.x;
    ordered.constructions.push_back(limit);
    auto graph=ordered.body_history;auto history=*ordered.body_owner_for_object(parent.id);
    history.entries.insert(history.entries.begin(),{document::PartHistoryKind::Construction,limit.id});
    ++history.cursor;graph.update_body(history);ordered.set_body_history(std::move(graph));
    ordered.resolve_constructions(refs);
    auto datums=ordered.construction_viewer_mesh().original_references;
    document::history_reference_detail::append(refs,ordered.construction_reference_geometry_for(parent.id,std::move(datums)));
    document::ExtrusionParameters::EndTarget second;second.reference={limit.entity_id,"plane",{}};
    parent.feature.sides[0].targets.push_back(second);
    auto& side=parent.feature.sides[0];side.up_to.set_retained_side(side.targets[0].reference,second.reference,false);
    side.up_to.set_retained_side(second.reference,side.targets[0].reference,false);
    auto ordered_carrier=workspace::prepare_mech_spline(ordered,parent,refs);
    check(ordered_carrier.find_container(parent.id+":cut")->feature.sides[0].targets.size()==2,
        "Spline construction-entity end limit lost its history owner");
    const auto ordered_cut=*ordered_carrier.find_container(parent.id+":cut");
    const auto ordered_operation=workspace::feature_preview_operation(std::move(ordered_carrier),ordered_cut);
    const auto sources=workspace::feature_preview_part_sources(session,parent.id);
    check(!engine.calculate_feature_preview(ordered_operation,sources.get(),{},*input->input_body).empty(),
        "Spline ordered datum exact preview missing");
    auto invalid=ordered;invalid.find_construction(limit.id)->suppressed=true;
    bool rejected=false;try{static_cast<void>(workspace::prepare_mech_spline(invalid,parent,refs));}catch(const std::invalid_argument&){rejected=true;}
    check(rejected,"Spline accepted a suppressed construction end limit");
    graph=ordered.body_history;history=*ordered.body_owner_for_object(parent.id);
    const auto entry=history.entries.front();history.entries.erase(history.entries.begin());history.entries.push_back(entry);
    graph.update_body(history);ordered.set_body_history(std::move(graph));rejected=false;
    try{static_cast<void>(workspace::prepare_mech_spline(ordered,parent,refs));}catch(const std::invalid_argument&){rejected=true;}
    check(rejected,"Spline accepted a forward construction end limit");
    std::cout<<"Spline Body-Origin Up To preview request passed\n";
}
}

#include "mech_spline_runout_contract.inc"
#include "mech_spline_history_contract.inc"

int main()try {
    std::filesystem::create_directories("build/bend-delete-20261129");
    if(const auto* file=std::getenv("ZIMA_VERIFY_SPLINE_REFERENCE_FILE")) {
        std::vector<kernel::BodyResult> cache;
        auto part=document::PartDocument::load(std::filesystem::u8path(file),&cache);
        const auto parent=std::ranges::find(part.history,document::FeatureKind::MechSpline,&document::HistoryContainer::feature_kind);
        check(parent!=part.history.end()&&!cache.empty(),"Reference fixture has no calculated spline");
        const auto calls=kernel::body_calculation_count.load();
        const auto before=part.serialized();
        auto statuses=workspace::cached_history_placement_reference_status(part,cache);
        const auto index=app::part_reference_index(part,cache.back().mesh.original_references);
        check(statuses.contains(parent->id),"Spline boundary diagnostics missing");
        const auto& status=statuses.at(parent->id);
        bool tested_origin=false,tested_surface=false;
        for(const auto& ref:parent->placement.references) {
            check(status.missing(ref,index).empty(),"Valid spline reference falsely reported missing");
            if(ref.semantic_key.starts_with("origin:")) {
                tested_origin=true;
                check(!status.requested.contains(ref.owner_id,ref.semantic_key,ref.instance_path),"Origin treated as material topology");
                auto absent=index;
                absent.keys.erase({ref.instance_path,ref.owner_id,ref.semantic_key});
                check(!status.missing(ref,absent).empty(),"Missing Origin was accepted");
                auto suppressed=part;
                const auto source=std::ranges::find(suppressed.history,ref.owner_id,[](const auto& feature){return feature.container_origin.id;});
                check(source!=suppressed.history.end(),"History Origin source missing in fixture");
                source->suppressed=true;
                check(!status.missing(ref,app::part_reference_index(suppressed,cache.back().mesh.original_references)).empty(),"Suppressed Origin was accepted");
            } else {
                tested_surface=true;
                check(status.requested.contains(ref.owner_id,ref.semantic_key,ref.instance_path),"Material reference bypassed boundary status");
                auto missing=status;
                missing.available.keys.erase({ref.instance_path,ref.owner_id,ref.semantic_key});
                check(!missing.missing(ref,index).empty(),"Missing boundary surface fell back to final geometry");
            }
        }
        check(tested_origin&&tested_surface,"Reference fixture lacks Origin and material references");
        check(part.serialized()==before&&kernel::body_calculation_count.load()==calls,"Reference diagnosis modified or calculated the Part");
        std::cout<<"Spline native Origin and material boundary diagnostics passed\n";
        return 0;
    }
    if(const auto* fixture=std::getenv("ZIMA_VERIFY_SPLINE_HISTORY_FILE")){spline_history_cursor(fixture);return 0;}
    if(std::getenv("ZIMA_VERIFY_SPLINE_RUNOUT_ONLY")){rotary_boundary_contract();return 0;}
    if(std::getenv("ZIMA_VERIFY_SPLINE_PREVIEW_ONLY")){compound_datum_preview();return 0;}
    if(std::getenv("ZIMA_VERIFY_SPLINE_LIFECYCLE_ONLY")){compound_lifecycle();return 0;}
    section_matrix();
    compound_case(true,false,"fine","10x28");
    compound_case(false,false,"involute","7x0.6x10");
    compound_case(true,false,"involute","32x3x9");
    for(bool internal:{false,true}) {
        compound_case(internal,false,"fine","30x35");
        compound_case(internal,false,"fine-involute","65x41");
        compound_case(internal,true,"involute","30x2x13");
        compound_case(internal,false,"involute-major","30x2x13");
    }
    for(bool internal:{false,true})for(bool rotary:{false,true})for(double radius:{0.,.2})
        modeling_case(internal,rotary,radius);
    for(bool internal:{false,true})for(bool rotary:{false,true})compound_case(internal,rotary);
    for(const auto* name:{"compound-shaft-straight.prtz","compound-shaft-rotary.prtz",
            "compound-hub-straight.prtz","compound-hub-rotary.prtz"})
        spline_history_cursor(std::filesystem::path("build/shaft-tool-20261129/spline")/name);
    spline_unresolved_history_cursor("build/shaft-tool-20261129/spline/compound-shaft-rotary.prtz");
    compound_limits_and_branches();
    modeling_case(false,true,.2,true);compound_lifecycle();compound_datum_preview();
    rotary_boundary_contract();
    std::cout<<"Spline section equations and ordinary Feature/Pattern paths passed\n";
    return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
