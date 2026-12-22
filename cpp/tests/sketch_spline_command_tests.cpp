#include <zima/command_host/host.hpp>
#include "profile_command_fixture.hpp"
#include "equation_curve_checks.inc"
#include <zima/workspace/sketch_operations.hpp>
#include <zima/sketcher/curve_geometry.hpp>
#include <cmath>
#include <numbers>
#include <zima/sketcher/equation_curve.hpp>
#include <iostream>
#include <stdexcept>
using namespace zima;using commands::Json;namespace fs=std::filesystem;
namespace {
void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
commands::Result run(command_host::Host& host,const char* name,Json args=Json::object()) {
    auto result=host.execute({{"command",name},{"arguments",std::move(args)}});
    if(!result.ok)throw std::runtime_error(std::string(name)+": "+result.code+": "+result.message);return result;
}
double distance(kernel::Vec3 a,kernel::Vec3 b){return std::hypot(a.x-b.x,a.y-b.y,a.z-b.z);}
void dimension_matrix(const sketcher::Sketch& seed) {
    using namespace sketcher;
    const auto& c=seed.bsplines.front();
    const auto anchor=c.control_point_ids.front(),fit=c.control_point_ids.at(1);
    for(const auto kind:{DimensionKind::Distance,DimensionKind::DistanceX,DimensionKind::DistanceY})
    for(bool reverse:{false,true})for(bool locked:{false,true})for(bool driving:{true,false}) {
        auto s=seed;
        s.set_point_fixed(anchor,true);
        auto d=s.create_point_dimension(reverse?fit:anchor,reverse?anchor:fit,kind);
        d.locked=locked;
        d.driving=driving;
        if(!driving&&locked) {
            const auto prior=s.serialized();
            bool rejected=false;
            try{s.apply_dimension(d);}catch(const std::exception&){rejected=true;}
            require(rejected&&s.serialized()==prior,"Locked reference accepted or partial dimension left");
            continue;
        }
        s.apply_dimension(d);
        const auto check=[&] {
            auto* p=s.find_point(fit);
            auto* a=s.find_point(anchor);
            double dx=p->x-a->x,dy=p->y-a->y;
            const auto v=kind==DimensionKind::Distance?std::hypot(dx,dy):
                (reverse?-1.:1.)*(kind==DimensionKind::DistanceX?dx:dy);
            require(std::abs(s.dimensions.front().value-v)<1.e-6&&a->x==0&&a->y==0,
                    "Spline dimension disagrees with the fit point");
            const auto g=sketch_curve_geometry(s,c.id);
            require(distance(g.poles.at(3),{p->x,p->y,0})<1.e-7&&
                distance(g.poles.at(4),{p->x+1,p->y+3,0})<1.e-7,"Dimension changed the authored handle");
        };
        check();
        if(driving)for(auto f:{1.2,.95,1.05}) {
            require(s.set_dimension_value(d.id,std::abs(d.value)*f),"Numeric edit did not move fit point");
            check();
            require(std::abs(s.dimensions.front().value-d.value*f)<1.e-6,"Numeric edit did not reach requested value");
        }
        for(double delta:{1.,-2.,3.}) {
            const auto prev=*s.find_point(fit);
            static_cast<void>(s.move_point(fit,prev.x+delta,prev.y-delta));
            check();
            if(!driving)require(std::hypot(prev.x-s.find_point(fit)->x,prev.y-s.find_point(fit)->y)>1.e-6,
                                  "Reference dimension blocked drag");
        }
        require(Sketch::from_serialized(s.serialized()).serialized()==s.serialized(),"Dimension round trip");
    }
    auto fixed=seed;
    for(const auto& key:c.control_point_ids)fixed.set_point_fixed(key,true);
    const auto state=fixed.serialized();
    for(double dx:{3.,-4.}) {
        try{static_cast<void>(fixed.move_point(fit,dx,5.));}catch(const std::invalid_argument&){}
        require(fixed.serialized()==state,"Fully fixed fit point escaped");
    }
}
void verify(const kernel::OcctKernel& kernel,fs::path dir) {
    workspace::Workspace live;command_host::Options options;
    options.settings=[] {return command_host::Settings{{fs::absolute("config/templates"),"START_PART_mm.prtz","START_ASSEMBLY_mm.asmz","Body"},{}};};
    command_host::Host host(live,kernel,dir,options);run(host,"new",{{"type","part"},{"name","spline-properties"}});
    const auto document=live.active_document_id();auto* part=live.open_part(document);std::string sketch;
    const auto create=[&](const char* name){sketch=run(host,"sketch.create",{{"name",name}}).data.at("sketch").get<std::string>();};
    const auto command=[&](const char* name,Json args=Json::object()){args["sketch"]=sketch;return run(host,name,std::move(args)).data;};
    const auto current=[&]{return workspace::document_sketch(live,document,sketch);};
    const auto edit=[&](const auto& mutation){static_cast<void>(workspace::mutate_document_sketch(live,document,sketch,mutation));};
    const auto reject=[&](const std::string& id,Json patch) {
        const auto before=current().serialized();const auto revision=part->session.revision();const auto* cache=part->session.calculated_boundaries().data();
        patch["sketch"]=sketch;patch["geometry"]=id;
        require(!host.execute({{"command","sketch.bspline.set"},{"arguments",patch}}).ok,"Invalid spline edit accepted");
        require(current().serialized()==before && part->session.revision()==revision && part->session.calculated_boundaries().data()==cache,"Rejected spline edit changed document/cache");
    };
    create("Housing");
    Json eq={{"parameters","radius = 105\necc = 15"},{"start","0"},{"end","2*pi"},
             {"x","radius*cos(t)+ecc*cos(3*t)"},{"y","radius*sin(t)+ecc*sin(3*t)"}};
    equation_checks::test();
    const auto housing=command("sketch.equation",eq).at("geometry").get<std::string>();
    const auto before=current();
    const auto verify_housing=[&](double radius) {
        const auto s=current();const auto& spline=s.bsplines.front();
        require(spline.closed && spline.equation && spline.id==housing &&
            spline.control_point_ids.front()==before.bsplines.front().control_point_ids.front() &&
            spline.control_point_ids.front()==spline.control_point_ids.back(),"Equation lost identity or closure");
        const auto c=sketcher::sketch_curve_geometry(s,housing);
        for(int i=0;i<=2003;++i) {
            const double u=i/2003.,t=2*std::numbers::pi*u;
            const auto v=kernel::bspline_value(c,u);
            require(distance(v,{radius*cos(t)+15*cos(3*t),radius*sin(t)+15*sin(3*t),0})<1.e-8,
                "Equation differs from the analytic housing");
        }
    };
    verify_housing(105);
    const auto reject_sketch=[](const Json& data) {
        try{static_cast<void>(sketcher::Sketch::from_serialized_json(data));}
        catch(const std::exception&){return;}
        throw std::runtime_error("Mismatched spline definition accepted");
    };
    auto damaged=before.serialized_json();
    require(damaged.at("version")==37,"Equation did not request extended sketch record");
    damaged["version"]=36;
    reject_sketch(damaged);
    damaged["version"]=37;
    damaged["bsplines"][0]["equation"]["x"]="2*t";
    reject_sketch(damaged);
    eq["geometry"]=housing;
    const auto rev=part->session.revision();
    command("sketch.equation",eq);
    require(part->session.revision()==rev,"Unchanged equation created history");
    for(const auto& input:{"0","pi","1/0","no_such_parameter"}) {
        auto wrong=eq;wrong["sketch"]=sketch;wrong["end"]=input;
        require(!host.execute({{"command","sketch.equation"},{"arguments",wrong}}).ok &&
            before.serialized()==current().serialized() && rev==part->session.revision(),"Invalid equation changed document");
    }
    eq["parameters"]="radius = 110\necc = 15";
    command("sketch.equation",eq);verify_housing(110);
    run(host,"undo");verify_housing(105);run(host,"redo");verify_housing(110);
    auto parameters=test::feature_profile_parameters(80.);
    run(host,"feature.create",{{"sketch",sketch},{"parameters",parameters}});
    const auto volume=[&]{return kernel.evaluate_history(part->session.document().kernel_operations()).back().volume;};
    const auto expected=80.*std::numbers::pi*(110.*110.+3.*15.*15.);
    require(std::abs(volume()-expected)<expected*1.e-6,"Extrusion volume differs from analytic integral");
    const auto verify_limit=[&](double full) {
        auto ops=part->session.document().kernel_operations();
        auto& group=std::get<kernel::FeatureGroupRequest>(ops.front().primitive);
        auto& request=std::get<kernel::ExtrusionRequest>(group.children.front());
        request.extent=kernel::ExtrusionRequest::Extent::UpToPlane;
        request.target_face={"limit-datum","plane",{}};
        request.target_is_datum=true;
        for(double depth:{42.,25.,60.}) {
            request.target_plane_origin={0,0,depth};
            request.target_plane_normal={-.05,0,1};
            const auto body=kernel.evaluate_history(ops).back();
            require(body.calculation_errors.empty()&&std::abs(body.volume-full*depth/80.)<full*2.e-6,
                "Equation profile Up To changed the symmetric section volume");
        }
    };
    verify_limit(volume());
    run(host,"undo");
    parameters["result_type"]="thin";
    parameters["thin_thickness"]=2.;
    run(host,"feature.create",{{"sketch",sketch},{"parameters",parameters}});
    require(volume()>0&&volume()<expected*.1,"Thin housing has incorrect volume");
    verify_limit(volume());
    run(host,"undo");
    for(bool closed:{false,true}) {
        create(closed?"Loop":"Arc");
        const auto fit=command("sketch.bspline.create",{{"interpolating",true},{"closed",closed},
            {"points",{{0,0},{4,7},{10,4},{14,0}}}}).at("geometry").get<std::string>();
        const auto auto_curve=current();
        const auto controls=auto_curve.bsplines.front().control_point_ids;
        require(auto_curve.serialized_json().at("version")==36&&
            sketcher::Sketch::from_serialized(auto_curve.serialized()).serialized()==auto_curve.serialized(),
            "Version 36 automatic interpolation changed");
        for(int i:{0,1,3}) {
            Json arg={{"geometry",fit},{"point_id",controls[i]}};
            for(double dy:{-2.,1.5}) {
                arg["handle"]={1.,dy};
                command("sketch.bspline.tangent",arg);
                const auto edited=current();
                const auto c=sketcher::sketch_curve_geometry(edited,fit);
                const auto at=c.poles.at(3*i);
                if(i!=3||closed)require(distance(c.poles[3*i+1],{at.x+1,at.y+dy,0})<1e-12,"Outgoing handle incorrect");
                if(i||closed)require(distance(c.poles[i?3*i-1:c.poles.size()-2],{at.x-1,at.y-dy,0})<1e-12,"Incoming handle incorrect");
                require(edited.bsplines.front().control_point_ids==controls,"Fit point IDs changed");
                run(host,"undo");run(host,"redo");require(current().serialized()==edited.serialized(),"Tangent Redo changed geometry");
            }
            arg.erase("handle");
            command("sketch.bspline.tangent",arg);
            require(current().serialized()==auto_curve.serialized(),"Automatic tangent did not restore original");
        }
        command("sketch.bspline.tangent",{{"geometry",fit},{"point_id",controls[1]},{"handle",{1.,3.}}});
        dimension_matrix(current());
        auto bad_handle=current().serialized_json();
        bad_handle["bsplines"][0]["handles"]["foreign-id"]={2.,3.};
        reject_sketch(bad_handle);
        for(double y:{8.,5.,9.}) {
            command("sketch.point.move",{{"point",controls[1]},{"position",{4.,y}}});
            const auto draft=current();
            const auto c=sketcher::sketch_curve_geometry(draft,fit);
            require(distance(c.poles[3],{4,y,0})<1.e-7 && distance(c.poles[4],{5,y+3.,0})<1.e-7,
                "Fit point motion lost the authored handle");
        }
    }
    create("Bezier");const auto id=command("sketch.bspline.create",{{"points",{{0,0},{3,8},{7,-3},{10,0}}},{"degree",3}}).at("geometry").get<std::string>();
    const auto original=current();const auto ids=original.bsplines.front().control_point_ids;
    const auto follower=command("sketch.offset.create",{{"source",id},{"distance_mm",.1}}).at("geometry").get<std::string>();
    command("sketch.bspline.set",{{"geometry",id},{"points",{{0,0},{3,10},{7,2},{10,0}}}});
    auto changed=current();require(changed.bsplines.front().control_point_ids==ids,"Spline edit replaced stable pole IDs");
    // Independent cubic Bernstein evaluation at t=1/2: 1/8 P0 + 3/8 P1 + 3/8 P2 + 1/8 P3.
    require(distance(kernel::bspline_value(sketcher::sketch_curve_geometry(changed,id),.5),{5,4.5,0})<1e-10,"Spline edit changed the intended cubic geometry");
    const auto curve=changed.supporting_curve(id);const auto offset=sketcher::sketch_curve_geometry(changed,follower);
    for(int i=0;i<=128;++i)require(distance(kernel::bspline_value(offset,i/128.),sketcher::curve_offset_point(curve,i/128.,.1))<1e-5,"Source edit did not refresh its offset");
    require(command("sketch.bspline.get",{{"geometry",id}}).at("point_ids")==Json(ids),"Spline query changed pole order");
    require(command("sketch.bspline.get",{{"geometry",id},{"limit",1}}).at("geometry_omitted_by_limit")==true,"Spline query ignored output limit");
    const auto revision=part->session.revision();const auto* cache=part->session.calculated_boundaries().data();
    require(command("sketch.bspline.set",{{"geometry",id}}).at("changed")==false && part->session.revision()==revision && part->session.calculated_boundaries().data()==cache,"Spline no-op calculated or committed");
    run(host,"undo");require(current().find_point(ids[1])->y==8,"Spline Undo lost original coordinates");run(host,"redo");require(current().serialized()==changed.serialized(),"Spline Redo changed dependent geometry");
    reject(id,{{"degree",0}});reject(id,{{"degree",4}});reject(id,{{"degree",2.5}});reject(id,{{"points",{{0,0},{3,4}}}});reject(id,{{"points",{{0,0},{0,0},{7,2},{10,0}}}});reject(id,{{"points",{{0,0},{3,"x"},{7,2},{10,0}}}});
    command("sketch.point.fixed",{{"point",ids[0]},{"fixed",true}});reject(id,{{"points",{{1,0},{3,10},{7,2},{10,0}}}});
    command("sketch.bspline.set",{{"geometry",id},{"degree",2},{"closed",true}});require(current().bsplines.front().degree==2 && current().bsplines.front().closed,"Native spline shape properties not applied");
    require(current().find_point(ids[0])->fixed && !current().find_point(ids[1])->fixed,"Transient solver anchors leaked into persistent fixed state");
    reject(follower,{{"degree",1}});
    create("exact");const auto exact=command("sketch.bspline.create",{{"points",{{1,0},{1,1},{0,1}}},{"degree",2}}).at("geometry").get<std::string>();
    edit([&](auto& s){auto& spline=s.bsplines.front();spline.knots={0,0,0,1,1,1};spline.weights={1,std::sqrt(.5),1};});
    const auto exact_before=current().bsplines.front();
    command("sketch.bspline.set",{{"geometry",exact},{"points",{{2,0},{2,2},{0,2}}}});
    changed=current();require(changed.bsplines.front()==exact_before,"Exact spline edit replaced identity, knots or weights");
    const auto circle=sketcher::sketch_curve_geometry(changed,exact);
    for(int i=0;i<=128;++i){const auto p=kernel::bspline_value(circle,i/128.);require(std::abs(p.x*p.x+p.y*p.y-4)<1e-12,"Exact rational circle was approximated during editing");}
    reject(exact,{{"degree",1}});reject(exact,{{"closed",true}});
    command("sketch.curve.retain",{{"geometry",exact},{"intervals",{{.1,.9}}}});
    reject(exact,{{"degree",1}});

    create("Linked spline");
    auto reference=sketcher::Sketch::create_external_reference(sketcher::ExternalReferenceKind::Edge);
    reference.source_document_id="source";
    reference.source_owner_id="profile";
    reference.source_semantic_key="ellipse-arc";
    reference.exact_spline=circle;
    // A noncircular rational curve follows the spline projection path.
    for(auto& pole:reference.exact_spline->poles)pole.y*=1.5;
    reference.cached_points={{2,0},{0,3}};
    std::string linked;
    edit([&](auto& s) {
        s.add_external_reference(reference);
        linked=s.add_external_profile_geometry(reference.id);
    });
    const auto linked_sketch=sketch;
    const auto linked_before=current();
    require(linked_before.import_blocks.size()==1 &&
        linked_before.import_blocks.front().source_path=="external-reference:"+reference.id &&
        linked_before.import_blocks.front().external_profile.has_value() &&
        sketcher::sketch_curve_geometry(linked_before,linked)==*reference.exact_spline,
        "Projection did not create an exact linked spline");
    require(command("sketch.bspline.get",{{"geometry",linked}}).at("read_only")==true,
        "Linked spline query is editable");
    reject(linked,{{"points",{{3,0},{3,3},{0,3}}}});
    require(command("sketch.bspline.set",{{"geometry",linked}}).at("changed")==false,
        "Unchanged linked properties failed");
    create("constrained");const auto constrained=command("sketch.bspline.create",{{"points",{{0,0},{3,0},{7,3},{10,0}}},{"degree",3}}).at("geometry").get<std::string>();
    const auto constrained_ids=current().bsplines.front().control_point_ids;
    edit([&](auto& s){static_cast<void>(s.add_point_pair_constraint(constrained_ids[0],constrained_ids[1],sketcher::ConstraintKind::Horizontal));});
    reject(constrained,{{"points",{{0,0},{3,1},{7,3},{10,0}}}});
    command("sketch.bspline.set",{{"geometry",constrained},{"points",{{0,2},{3,2},{7,3},{10,0}}}});
    require(current().constraints.size()==1 && current().find_point(constrained_ids[0])->y==2 && current().find_point(constrained_ids[1])->y==2,"Simultaneous constrained edit failed");
    run(host,"save");const auto restored=document::PartDocument::load(dir/"spline-properties.prtz");
    const auto reopened_link=std::ranges::find(restored.sketches,linked_sketch,&sketcher::Sketch::id);
    require(reopened_link!=restored.sketches.end() &&
        reopened_link->import_blocks==linked_before.import_blocks &&
        reopened_link->external_references==linked_before.external_references &&
        sketcher::sketch_curve_geometry(*reopened_link,linked)==*reference.exact_spline,
        "Save/reopen changed the linked spline or its source reference");
    for(std::size_t i=0;i<restored.sketches.size();++i)require(restored.sketches[i].serialized()==part->session.document().sketches[i].serialized(),"Spline persistence changed geometry or constraints");
    run(host,"new",{{"type","assembly"},{"name","spline-reference"}});
    const auto assembly_id=live.active_document_id();
    create("Reference");
    eq.erase("geometry");
    command("sketch.equation",eq);
    const auto fit=command("sketch.bspline.create",{{"interpolating",true},
        {"points",{{0,0},{4,7},{10,4},{14,0}}}}).at("geometry");
    const auto assembly_sketch=[&]{return workspace::document_sketch(live,assembly_id,sketch);};
    const auto automatic=assembly_sketch();
    command("sketch.bspline.tangent",{{"geometry",fit},
        {"point_id",automatic.bsplines.back().control_point_ids[1]},{"handle",{2.,-3.}}});
    const auto manual=assembly_sketch();
    run(host,"undo");require(assembly_sketch().serialized()==automatic.serialized(),"Assembly tangent undo");
    run(host,"redo");require(assembly_sketch().serialized()==manual.serialized(),"Assembly tangent redo");
    run(host,"save");
    const auto reopened=assembly::AssemblyDocument::load(dir/"spline-reference.asmz");
    require(reopened.sketches.back().serialized()==manual.serialized(),"Assembly equation and tangent round trip");
}
}
int main(){try{kernel::OcctKernel kernel;const auto parent=fs::canonical(fs::temp_directory_path());const auto dir=parent/("zima-spline-properties-"+document::PartDocument::create_default().document_id);fs::create_directory(dir);verify(kernel,dir);require(dir.parent_path()==parent,"Unsafe cleanup");fs::remove_all(dir);std::cout<<"Spline properties, rational geometry, dependencies, fixed points, constraints, atomicity and persistence passed\n";return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
