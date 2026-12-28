#include "profile_command_fixture.hpp"
#include "body_measurement_fixture.hpp"
#include <zima/command_host/host.hpp>
#include <zima/workspace/relation_operations.hpp>
#include <zima/workspace/profile_operations.hpp>
#include <zima/document/feature_direction.hpp>
#include <zima/sketcher/curve_geometry.hpp>
#include <zima/sketcher/equation_curve.hpp>
#include <zima/sketcher/text_geometry.hpp>
#include <zima/document/feature_rotation_span.hpp>
#include <iostream>
#include <cmath>
#include <limits>

using namespace zima;using commands::Json;namespace fs=std::filesystem;
namespace {
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
void dependent_profile(bool side,const fs::path& directory,bool projected=false,bool curves=false) {
    using namespace zima;
    kernel::OcctKernel kernel;
    auto doc=document::PartDocument::create_default();
    const auto id=doc.document_id;
    document::BodyHistoryGraph graph;
    (void)graph.create_body("Stock");
    doc.set_body_history(graph);
    workspace::Workspace live;
    live.add_part(std::move(doc));
    const auto session=[&]()->document::DocumentSession&{return live.open_part(id)->session;};
    auto base=sketcher::Sketch::create_default();
    (void)base.add_rectangle(-10,-8,10,8);
    auto parent=document::PartDocument::create_feature_container(base.id);
    parent.feature.sides[0].length=12;
    workspace::commit_profile(live,kernel,id,parent,workspace::ProfileEditMode::Create,base);
    auto sketch=sketcher::Sketch::create_default();
    const auto lines=sketch.add_rectangle(0,0,3,2);
    sketch.dimensions.push_back(sketch.create_segment_dimension(lines[0],sketcher::DimensionKind::DistanceX));
    sketch.dimensions.push_back(sketch.create_segment_dimension(lines[1],sketcher::DimensionKind::DistanceY));
    auto child=document::PartDocument::create_feature_container(sketch.id);
    child.feature.sides[0].length=4;
    std::string cap,x,y;
    for(const auto& face:session().calculated_boundaries().back().mesh.original_references.triangle_references) {
        if(face.owner_id!=parent.id||!face.surface)continue;
        const auto& p=*face.surface;
        if(std::abs(p.axis.z)>.999&&std::abs(p.origin.z-12)<1e-8)cap=face.semantic_key;
        if(std::abs(p.axis.x)>.999&&std::abs(p.origin.x-10)<1e-8)x=face.semantic_key;
        if(std::abs(p.axis.y)>.999&&std::abs(p.origin.y-8)<1e-8)y=face.semantic_key;
    }
    check(!cap.empty()&&!x.empty()&&!y.empty(),"Missing authored parent planes");
    auto& refs=child.placement.references;
    refs.push_back({{},parent.id,side?x:cap,0,true,"top",true});
    if(side) {
        refs.push_back({{},parent.id,y,0,true,"front",true});
        refs.push_back({{},parent.id,cap,0,true,"position_only"});
    }
    if(projected) {
        // A cap placement also uses a projected side face in its owned Sketch.
        refs.push_back({{},parent.id,cap,0,true,"top",true,true});
        for(auto& p:sketch.points)p.y+=8;
        auto line=sketcher::Sketch::create_external_reference(sketcher::ExternalReferenceKind::Face);
        line.source_document_id=id;
        line.source_owner_id=parent.id;
        line.source_semantic_key=y;
        line.infinite=true;
        line.cached_points={{-10,8},{10,8}};
        sketch.add_external_reference(line);
        (void)sketch.add_point_on_line_constraint(sketch.points.front().id,line.id);
        (void)sketch.add_point_on_line_constraint(sketch.points.front().id,"sketch_axis:y");
    }
    if(curves) {
        // Three different closed cut-outs plus a construction arc and an
        // interpolating cubic with an explicitly authored tangent handle.
        const double y=projected?9.:1.;
        const auto arc=sketch.add_arc(.5,y,.8,y,.2,y);
        (void)sketch.add_segment(.2,y,.8,y);
        const auto oval=sketch.add_ellipse(1.5,y,1.82,y+.24,1.38,y+.16);
        (void)sketch.add_bspline({{2.1,y},{2.2,y+.45},{2.65,y+.3},{2.85,y}},3);
        (void)sketch.add_segment(2.85,y,2.1,y);
        (void)sketch.add_elliptical_arc(7,y,9,y,7,y-1,9,y,7,y+1,true,true);
        (void)sketch.add_bspline({{-6,y},{-4,y+.6},{-3,y-.4},{-2,y}},3,false,true,1.e-6,true);
        auto& spline=sketch.bsplines.back();
        spline.handles[spline.control_point_ids.at(1)]={.12,.4};
        auto radius=sketch.create_arc_radius_dimension(arc);
        radius.locked=true;
        sketch.dimensions.push_back(radius);
        sketch.dimensions.push_back(sketch.create_ellipse_radius_dimension(oval,true));
        auto minor=sketch.create_ellipse_radius_dimension(oval,false);
        minor.driving=false;
        sketch.dimensions.push_back(minor);
        sketch.dimensions.push_back(sketch.create_ellipse_rotation_dimension(oval));
        const auto axis=sketch.add_segment(-8,y+4,-5,y+5,1.e-6,true);
        const auto offset=sketch.add_offset(axis,.5,side);
        (void)sketch.retain_curve_intervals(offset,{{.2,.7}});
        sketch.set_geometry_role({offset},sketcher::GeometryRole::Construction);
        sketch.dimensions.push_back(sketch.create_segment_dimension(axis,sketcher::DimensionKind::Angle));
        const auto circle=sketch.add_circle(6,y+5,.75,true);
        sketch.dimensions.push_back(sketch.create_circle_diameter_dimension(circle));
        const auto tangent=sketch.add_segment(4,y+5.75,8,y+5.75,1.e-6,true);
        (void)sketch.add_tangent_constraint(tangent,circle);
        const auto point=sketch.circles.front().center_point_id;
        sketch.dimensions.push_back(sketch.create_point_line_dimension(point,axis));
        const auto equation=sketcher::set_equation(sketch,{},{"12+2*t","3+t*t","0","1",""});
        sketch.set_geometry_role({equation},sketcher::GeometryRole::Construction);
        auto label=sketcher::Sketch::create_text();
        label.value="F";label.angle_degrees=26.;label.anchor_x=2.;label.anchor_y=-7.;
        label.modeling_geometry=false;
        sketcher::rebuild_text_contours(label);
        sketch.add_text(label);
        (void)sketch.add_corner_fillet(lines[1],lines[2],.14);
    }
    workspace::commit_profile(live,kernel,id,child,workspace::ProfileEditMode::Create,sketch);
    const auto snapshot=session().document();
    const auto sample=[&](const document::PartDocument& d) {
        const auto& s=*std::ranges::find(d.sketches,sketch.id,&sketcher::Sketch::id);
        const auto& c=*d.find_container(child.id);
        check(c.placement.reference_valid&&c.placement.references==snapshot.find_container(child.id)->placement.references,
            "Attachment changed identity or side");
        if(projected) {
            const auto& original=std::ranges::find(snapshot.sketches,sketch.id,&sketcher::Sketch::id)->external_references.at(0);
            const auto& ref=s.external_references.at(0);
            check(!ref.broken&&ref.id==original.id&&ref.source_owner_id==parent.id&&ref.source_semantic_key==y&&
                ref.source_document_id==id&&std::abs(s.world_point(s.points[0].x,s.points[0].y).y-8)<1.e-8,
                "Lost projected side face or point contact on reversal");
        }
        std::vector<kernel::Vec3> points;
        for(const auto& p:s.points) {
            points.push_back(s.world_point(p.x,p.y));
            auto end=points.back();
            const auto v=c.feature.side_direction_sign(0)*c.feature.sides[0].length;
            end.x+=s.resolved_normal.x*v;end.y+=s.resolved_normal.y*v;end.z+=s.resolved_normal.z*v;
            points.push_back(end);
        }
        if(curves) {
            const auto& original=*std::ranges::find(snapshot.sketches,sketch.id,&sketcher::Sketch::id);
            check(s.arcs.size()==1&&s.ellipses.size()==1&&s.elliptical_arcs.size()==1&&
                s.bsplines.size()==4&&s.dimensions[2].locked&&!s.dimensions[4].driving,"Lost curve definition");
            const auto sample_curve=[&](const std::string& id,bool swapped=false) {
                const auto curve=sketcher::sketch_curve_geometry(s,id);
                for(const double t:{0.,.17,.5,.81,1.}) {
                    const auto p=kernel::bspline_value(curve,swapped?1.-t:t);
                    points.push_back(s.world_point(p.x,p.y));
                }
            };
            for(const auto& a:original.arcs)sample_curve(a.id,a.start_point_id!=s.arcs.front().start_point_id);
            for(const auto& e:original.ellipses)sample_curve(e.id);
            for(const auto& e:original.elliptical_arcs)sample_curve(e.id);
            for(const auto& sp:original.bsplines)sample_curve(sp.id);
            check(s.corner_radii.size()==1&&s.corner_radii.front().id==original.corner_radii.front().id,
                "Lost rounded junction");
            const auto eq=std::ranges::find_if(s.bsplines,[](const auto& sp){return sp.equation.has_value();});
            check(eq!=s.bsplines.end()&&sketcher::matches_equation(s,*eq),"Equation no longer drives its own poles");
            for(const auto& contour:s.texts.at(0).contours)
                for(const auto& p:contour)points.push_back(s.world_point(p[0],p[1]));
            auto checked=s;
            checked.refresh_curve_dependencies();
            const auto offset=checked.offsets.at(0);
            check(!offset.broken&&offset.source_id==original.offsets.at(0).source_id,"Offset reference lost");
            for(const auto t:{0.,.5,1.}) {
                const auto p=kernel::bspline_value(sketcher::sketch_curve_geometry(checked,offset.id),t);
                points.push_back(s.world_point(p.x,p.y));
            }
        }
        return points;
    };
    const auto initial=sample(snapshot);
    const auto verify=[&](const document::PartDocument& d,bool reversed) {
        const auto actual=sample(d);
        const auto height=d.find_container(parent.id)->feature.sides[0].length;
        const auto& s=*std::ranges::find(d.sketches,sketch.id,&sketcher::Sketch::id);
        check(std::abs(s.dimensions[0].value-(s.points[1].x-s.points[0].x))<1e-8 &&
              std::abs(s.dimensions[1].value-(s.points[2].y-s.points[1].y))<1e-8,"Signed dimension drifted");
        check(actual.size()>=8&&actual.size()==initial.size(),"Dependent point count changed");
        for(std::size_t i=0;i<actual.size();++i) {
            const auto a=actual[i],b=initial[i];
            check(std::hypot(a.x-b.x,a.y-b.y,a.z-(reversed?-1:1)*(b.z+height-12))<1e-7,
                side?"Side attachment did not reflect":"Cap attachment did not reflect");
        }
    };
    for(bool reverse:{true,false,true}) {
        auto edited=*session().document().find_container(parent.id);
        edited.feature.reversed_sides=reverse;
        edited.feature.sides[0].length=reverse?17:12;
        workspace::commit_profile(live,kernel,id,edited,workspace::ProfileEditMode::Replace);
        verify(session().document(),reverse);
        check(session().calculated_boundaries().back().calculation_errors.empty(),"Dependent extrusion failed");
        check(session().undo(),"Missing reversal Undo");verify(session().document(),!reverse);
        check(session().redo(),"Missing reversal Redo");verify(session().document(),reverse);
    }
    auto path=directory/(side?"side.prtz":projected?"projected.prtz":"cap.prtz");
    session().document().save(path,session().calculated_boundaries());
    auto reopened=document::PartDocument::load(path);
    auto calculated=workspace::calculate_part_with_resolved_references(kernel,reopened);
    check(!calculated.empty()&&calculated.back().calculation_errors.empty(),"Reopened reversal failed");
    verify(reopened,true);
}

void verify(const kernel::OcctKernel& kernel,fs::path directory) {
    dependent_profile(true,directory);dependent_profile(false,directory);dependent_profile(false,directory,true);
    dependent_profile(true,directory,false,true);dependent_profile(false,directory,false,true);
    dependent_profile(false,directory,true,true);
    workspace::Workspace live;command_host::Options options;
    options.settings=[] {command_host::Settings s;s.templates={fs::absolute("config/templates"),"START_PART_mm.prtz","START_ASSEMBLY_mm.asmz","Body"};return s;};
    command_host::Host host(live,kernel,directory,options);
    const auto run=[&](const char* command,Json args=Json::object()) {
        auto result=host.execute({{"command",command},{"arguments",std::move(args)}});
        if(!result.ok)throw std::runtime_error(std::string(command)+": "+result.message);return result.data;
    };
    run("new",{{"type","part"},{"name","direction"}});
    const auto sketch=run("sketch.create",{{"name","Profile"},{"plane","XY"}}).at("sketch");
    run("sketch.rectangle.create",{{"sketch",sketch},{"first",{-3,-2}},{"second",{3,2}}});
    document::FeatureParameters parameters;parameters.sides[0].length=12;
    parameters.sides[1].operation=document::FeatureSideOperation::Extrusion;parameters.sides[1].length=5;
    auto definition=document::serialize_feature_parameters(parameters);definition.erase("sketch_id");
    for(auto& side:definition.at("sides"))if(side.at("operation")=="extrusion")side["operation"]="extrude";
    const auto id=run("feature.create",{{"sketch",sketch},{"parameters",definition}}).at("container").get<std::string>();
    auto* state=live.open_part(live.active_document_id());
    const auto value=[&]()->const document::HistoryContainer&{return *state->session.document().find_container(id);};
    const auto original=value();const auto& doc=state->session.document();
    const auto profile=[&]()->const sketcher::Sketch& {
        const auto found=std::ranges::find(state->session.document().sketches,value().feature.sketch_id,&sketcher::Sketch::id);
        if(found==state->session.document().sketches.end())throw std::runtime_error("Feature profile Sketch is missing");
        return *found;
    };
    const auto original_profile=profile().serialized();
    const auto direction=doc.dimension_identifiers.identifier(id,"parameter:direction");check(!direction.empty(),"Direction has no stable dimension identifier");
    const auto dimensions=workspace::relation_dimensions(doc);const auto& input=dimensions.at(direction);
    check(input.native_scale==1&&input.input.value.units==std::array<int,3>{}&&input.input.writable,"Direction is not a writable scalar");
    for(const auto& unit:{"in","mm"}) {
        auto converted=doc;auto units=converted.document_units;units["Length"]=unit;units["Angle"]="rad";
        workspace::convert_relation_units(converted,units);
        const auto field=workspace::relation_dimensions(converted).at(direction);
        check(field.native_scale==1&&std::get<double>(field.input.value.data)==1,"Unit conversion scaled direction");
    }
    const auto equations=[&](bool reverse) {
        const auto& result=state->session.calculated_boundaries().back();check(result.calculation_errors.empty(),"Direction calculation failed");
        check(std::abs(test::measured_volume(kernel,result)-24*17)<1e-6,"Direction changed the profile volume");
        double low=1e100,high=-1e100;for(auto p:result.mesh.vertices){low=std::min(low,p.z);high=std::max(high,p.z);}
        check(std::abs(low-(reverse?-12:-5))<1e-6&&std::abs(high-(reverse?5:12))<1e-6,"Direction did not reverse physical sides");
        check(value().feature.sides==original.feature.sides&&value().feature.sketch_id==original.feature.sketch_id,"Direction exchanged panels or source identity");
        check(profile().serialized()==original_profile,"Direction mirrored or otherwise changed the profile Sketch");
    };
    for(double sign:{-1.,1.,-1.}) {
        const auto previous=value().feature;
        run("document.relations.set",{{"relations",direction+" = "+(sign<0?"-1":"1")+"\n"}});
        check(value().feature==previous,"Storing Relations calculated or changed the Feature");
        for(int repeat=0;repeat<3;++repeat){run("regenerate");equations(sign<0);}
    }
    for(const auto* expression:{"0","2","0.5"}) {
        run("document.relations.set",{{"relations",direction+" = "+expression+"\n"}});
        const auto before=state->session.document();const auto revision=state->session.revision();
        const auto rejected=host.execute({{"command","regenerate"},{"arguments",Json::object()}});
        check(!rejected.ok&&state->session.revision()==revision&&state->session.document().serialized()==before.serialized(),"Invalid scalar direction changed the document");
        run("document.relations.set",{{"relations",direction+" = -1\n"}});
    }
    run("document.relations.set",{{"relations",""}});
    run("value_lock.set",{{"object",id},{"key","direction"},{"locked",true}});
    check(!workspace::relation_dimensions(state->session.document()).at(direction).input.writable,"Locked direction remained writable");
    const auto revision=state->session.revision();
    check(!host.execute({{"command","document.relations.set"},{"arguments",{{"relations",direction+" = 1\n"}}}}).ok&&state->session.revision()==revision,"Relation changed a locked direction");
    run("value_lock.set",{{"object",id},{"key","direction"},{"locked",false}});
    run("document.relations.set",{{"relations",direction+" = 1\n"}});run("regenerate");equations(false);
    run("undo");equations(true);run("redo");equations(false);run("save");
    std::vector<kernel::BodyResult> cache;const auto reopened=document::PartDocument::load(directory/"direction.prtz",&cache);
    check(reopened.dimension_identifiers.identifier(id,"parameter:direction")==direction&&reopened.find_container(id)->feature==value().feature,"Native reopen changed direction identity or panels");
    const auto cold=kernel.evaluate_history(reopened.kernel_operations());check(std::abs(test::measured_volume(kernel,cold.back())-test::measured_volume(kernel,cache.back()))<1e-6,"Cold direction regeneration differs");
    for(std::size_t side:{0u,1u})for(bool reversed:{false,true}) {
        auto p=original.feature;p.reversed_sides=reversed;const auto untouched=p.sides[1-side];
        check(document::set_feature_signed_length(p,side,-7)&&p.reversed_sides!=reversed&&p.sides[side].length==7&&p.sides[1-side]==untouched,"Negative extent lost side ownership");
        const auto valid=p;for(double invalid:{0.,std::numeric_limits<double>::infinity(),std::numeric_limits<double>::quiet_NaN()})check(!document::set_feature_signed_length(p,side,invalid)&&p==valid,"Rejected signed extent changed parameters");
        p=original.feature;p.reversed_sides=reversed;
        p.sides[side].operation=p.sides[1-side].operation=document::FeatureSideOperation::Revolution;
        p.sides[1-side].angle_degrees=125;
        const auto other=p.sides[1-side];
        check(document::set_feature_signed_angle(p,side,-65)&&p.reversed_sides!=reversed&&p.sides[side].angle_degrees==65&&p.sides[1-side]==other,"Negative angle lost side ownership");
        check(document::feature_rotation_drag_limit(p,side)==235,"Double Revolution drag can pass the opposite end");
        const auto angle_valid=p;for(double invalid:{0.,361.,-361.,std::numeric_limits<double>::infinity(),std::numeric_limits<double>::quiet_NaN()})
            check(!document::set_feature_signed_angle(p,side,invalid)&&p==angle_valid,"Rejected signed angle changed parameters");
        p.symmetric=true;check(document::feature_rotation_drag_limit(p,side)==180,"Symmetric Revolution drag can overlap itself");
        p.symmetric=false;p.sides[1-side].operation=document::FeatureSideOperation::Extrusion;
        check(document::feature_rotation_drag_limit(p,side)==360,"Mixed Revolution/Extrusion was restricted by an inactive angle");
        p.sides[1-side].operation=document::FeatureSideOperation::Revolution;p.sides[1-side].rotation_extent=document::FeatureRotationExtent::Full;
        check(document::feature_rotation_drag_limit(p,side)==0,"Angle drag can replace an opposite Full Revolution");
    }
}
}
int main(){try {const auto root=fs::canonical(fs::temp_directory_path()),path=root/("zima-feature-direction-"+document::PartDocument::create_default().document_id);
    check(fs::create_directory(path),"Cannot create direction test directory");verify(kernel::OcctKernel{},path);check(path.parent_path()==root,"Unsafe cleanup");fs::remove_all(path);
    std::cout<<"Feature direction: scalar units, repeated Relations, panels, locks, rejection, Undo/Redo, signed extents and native regeneration passed\n";return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
