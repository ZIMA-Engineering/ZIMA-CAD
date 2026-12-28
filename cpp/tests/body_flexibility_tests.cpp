#include <zima/document/body_flexibility.hpp>
#include <zima/assembly/flexibility_motion_input.hpp>
#include <zima/kernel/occt_kernel.hpp>
#include <zima/kernel/boolean_face_ancestry.hpp>
#include "profile_solid_fixture.hpp"
#include "sweep_test_support.hpp"
#include "spline_loop_sweep_fixture.hpp"
#include <zima/mechanisms/hose.hpp>
#include <chrono>
#include <iostream>
#include <numbers>
#include <set>
#include <cstdlib>

using namespace zima;
namespace {
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
void near(kernel::Vec3 a,kernel::Vec3 b,const char* message) {
    if(std::hypot(a.x-b.x,a.y-b.y,a.z-b.z)>1e-8)throw std::runtime_error(message);
}
void add(document::PartDocument& part,document::HistoryContainer feature) {
    const auto id=feature.id;part.history.push_back(std::move(feature));
    part.insert_history_entry(document::PartHistoryKind::Feature,id);
}
void pointer_matrix(document::PreparedBodyFlexibility& motion) {
    using S=assembly::MotionInputStatus;
    const auto& d=motion.definition();const bool leaf=d.kind==mechanisms::FlexibilityKind::LeafSpring;
    const auto stroke=[&](double value) {
        const double a=value*std::numbers::pi/180.;
        return leaf&&a!=0?d.length*(1-std::cos(a))/a:value;
    };
    for(double tilt:{0.,.7,1.4})for(double ray_scale:{.1,10.}) {
        const double c=std::cos(tilt),s=std::sin(tilt);
        const kernel::RigidTransform parent{{c,0,s,0,1,0,-s,0,c},{23,-15,47}};
        const auto frame=parent*d.frame;assembly::FlexibilityMotionInput input(motion,parent);
        check(motion.move_to(0).valid,"Pointer fixture reset failed");
        const auto ray=[&](double value) {
            return frame.point(leaf?kernel::Vec3{d.length,value,200}:kernel::Vec3{d.length+value,0,200});
        };
        const auto axis=frame.direction(leaf?kernel::Vec3{0,1,0}:kernel::Vec3{1,0,0});
        const auto measured=[&] {
            const auto p=frame.inverse_point(parent.point(motion.moving_attachment().translation));
            return leaf?p.y:p.x-d.length;
        };
        const auto direction=frame.direction({0,0,-ray_scale});
        check(input.begin(ray(0),direction,100,1e-5),"Tilted flexibility gesture did not begin");
        double expected=0,previous=0;
        for(double sample:{2.,5.,20.,80.,90.,89.,60.,20.,0.,-20.,-80.,-90.,-89.,-40.,0.}) {
            const double requested=expected+sample-previous;previous=sample;
            expected=std::clamp(requested,stroke(*d.lower),stroke(*d.upper));
            const auto result=input.move(ray(sample),direction);
            check(result==S::Moved||result==S::AtLimit||result==S::Unchanged,"Valid flexibility gesture rejected");
            check(std::abs(measured()-expected)<1e-9,"Flexibility gesture bypassed a stop or reversed incorrectly");
            const auto h=input.handle(100);check(h&&!h->angular&&std::abs(h->value-expected)<1e-9,"Linear grip lost its displacement");
            near(h->direction,axis,"Linear grip changed direction");
            near(h->position,parent.point(motion.moving_attachment().translation),"Linear grip detached from moving attachment");
        }
        const auto accepted=motion.coordinate();
        check(input.move(ray(0),axis)==S::InvalidRay&&motion.coordinate()==accepted,"Parallel flexibility ray changed pose");
        check(input.move(ray(20),direction)==S::Unchanged&&motion.coordinate()==accepted,"Ray recovery jumped from its last valid sample");
        check(input.finish(true)&&motion.coordinate()==0,"Cancelled flexibility gesture did not restore its checkpoint");
        check(input.begin(ray(0),direction,100,1e-5)&&input.move(ray(1),direction)==S::Moved&&input.finish(false),"Flexibility release failed");
        check(std::abs(measured()-1)<1e-9,"Flexibility release lost the accepted coordinate");
        const auto step_start=motion.coordinate();
        input.set_increments(1.,.25);check(input.begin(ray(1),direction,100,1e-5),"Stepped flexibility gesture failed");
        for(double delta:{.1,.2,.4,.6,.8,1.2,1.4,1.6,-.4,-.6}) {
            const auto result=input.move(ray(1+delta),direction);check(result==S::Moved||result==S::Unchanged,"Stepped flexibility input rejected");
            check(std::abs(measured()-1-std::round(delta))<1e-9,"Flexibility lost sub-step accumulation or sign");
        }
        check(input.finish(true)&&motion.coordinate()==step_start,"Stepped flexibility Cancel changed the press value");
    }
    check(motion.move_to(0).valid,"Pointer matrix left a non-nominal pose");
}
kernel::VertexReference point(document::PartDocument& part,kernel::Vec3 at) {
    auto p=document::PartDocument::create_construction(document::ConstructionKind::Point);p.origin=at;
    const auto id=p.id;part.constructions.push_back(p);part.insert_history_entry(document::PartHistoryKind::Construction,id);
    part.resolve_constructions();const auto refs=part.construction_viewer_mesh().original_references;
    for(const auto& v:refs.points)if(v.reference.owner_id==p.container_origin.id){near(v.position,at,"Authored control point moved");return v.reference;}
    throw std::runtime_error("Authored point reference missing");
}
void fixture(const kernel::OcctKernel& engine,bool coil,int cuts,bool face_selection=false) {
    auto part=document::PartDocument::create_default();const auto body=part.body_history.create_body("Flexible body");
    auto feature=coil?test_support::sweep_fixture(document::FeatureKind::HelicalSweep):test::rectangular_feature(part,{100,2,4});
    const auto flexible=feature.id;add(part,feature);
    for(int cut=0;cut<cuts;++cut) {
        auto cutter=test::rectangular_feature(part,coil?kernel::Vec3{30,30,4}:kernel::Vec3{20,10,10});
        cutter.combine_mode=document::CombineMode::Subtract;
        if(coil)cutter.placement.z=cut?-.5:10.5;else cutter.placement.x=cut?-55:55;
        add(part,cutter);
    }
    document::BodyFlexibilityDefinition def;def.name="Native flexibility";def.body_id=body;
    def.kind=coil?mechanisms::FlexibilityKind::HelicalSpring:mechanisms::FlexibilityKind::LeafSpring;
    def.fixed_point=point(part,coil?kernel::Vec3{0,0,0}:kernel::Vec3{-50,0,0});
    def.moving_point=point(part,coil?kernel::Vec3{0,0,10}:kernel::Vec3{50,0,0});
    def.nominal_length=coil?10:100;def.lower=coil?-4:-60;def.upper=coil?7:60;
    def.regions={{flexible,{},mechanisms::FlexibilityRole::Deforming}};
    if(!coil) {
        const auto origin=part.origin_viewer_mesh().original_references;
        for(const auto& face:origin.triangle_references)if(face.semantic_key=="origin:plane:xy"){def.bend_plane=face;break;}
        check(def.bend_plane.has_value(),"Leaf native bend plane missing");
    }
    // A second Body must retain its own immutable packet throughout motion.
    const auto other=part.body_history.create_body("Rigid context");
    auto context=test::rectangular_feature(part,{3,4,5});context.placement.x=200;add(part,context);
    part.resolve_constructions();part.flexibility={def};
    auto calculated=engine.evaluate_history(part.kernel_operations());
    check(!calculated.empty()&&calculated.back().calculation_errors.empty(),"Native flexible fixture calculation failed");
    if(face_selection) {
        def.regions.clear();std::set<std::pair<std::string,std::string>> seen;
        for(const auto& ref:calculated.back().body_outputs.at(body)->mesh.triangle_references) {
            auto owner=ref.owner_id,semantic=ref.semantic_key;
            while(const auto parent=kernel::boolean_face_parent(semantic)){owner=parent->first;semantic=parent->second;}
            if(owner!=flexible||!semantic.starts_with("generated:")||!seen.emplace(ref.owner_id,ref.semantic_key).second)continue;
            std::cout<<"Selected coil face "<<semantic<<std::endl;
            def.regions.push_back({ref.owner_id,ref,mechanisms::FlexibilityRole::Deforming});
        }
        check(!def.regions.empty(),"Native spring side-face fixture is empty");part.flexibility={def};
    }
    document::DocumentSession session(part,std::move(calculated));
    const auto before=session.document().serialized();const auto revision=session.revision();
    const auto nominal=session.calculated_boundaries().back().body_outputs.at(body);
    const auto rigid=session.calculated_boundaries().back().body_outputs.at(other);
    const auto start=std::chrono::steady_clock::now();
    document::PreparedBodyFlexibility prepared(session,def),independent(session,def);
    const auto source_preview=prepared.mesh();
    check(source_preview.vertices.size()>=nominal->mesh.vertices.size()&&std::equal(nominal->mesh.vertices.begin(),nominal->mesh.vertices.end(),source_preview.vertices.begin()),"Preview refinement replaced nominal vertices");
    if(!coil)check(source_preview.vertices.size()>nominal->mesh.vertices.size(),"Planar leaf was not refined for bending");
    const auto frame=prepared.definition().frame;
    const auto expected=[&](kernel::Vec3 p,double value) {
        p=frame.inverse_point(p);
        if(coil)p.x*=1+value/10;
        else if(value!=0) {
            const double k=value*std::numbers::pi/180/100,a=p.x*k,c=std::cos(a),s=std::sin(a);
            p={s/k-s*p.y,(1-c)/k+c*p.y,p.z};
        }
        return frame.point(p);
    };
    for(double value:{*def.lower,*def.upper,-.1,.1,0.,*def.lower}) {
        check(prepared.move_to(value).valid,"Valid final Body deformation rejected");
        const auto& mesh=prepared.mesh();
        for(std::size_t i=0;i<mesh.vertices.size();++i)near(mesh.vertices[i],expected(source_preview.vertices[i],value),"Final trimmed face did not follow its region");
        for(std::size_t i=0;i<mesh.edges.size();++i)for(std::size_t j=0;j<mesh.edges[i].points.size();++j)
            near(mesh.edges[i].points[j],expected(source_preview.edges[i].points[j],value),"Final trimmed edge detached from its face");
        for(std::size_t i=0;i<mesh.points.size();++i) {
            try {near(mesh.points[i].position,expected(nominal->mesh.points[i].position,value),"Final native vertex detached from its edges");}
            catch(...) {
                std::cerr<<"Point "<<mesh.points[i].reference.owner_id<<" / "<<mesh.points[i].reference.semantic_key<<'\n';
                for(const auto& edge:nominal->mesh.edges)for(const auto& endpoint:edge.edge_treatment_endpoint_references)
                    std::cerr<<"Endpoint "<<endpoint.owner_id<<" / "<<endpoint.semantic_key<<'\n';
                throw;
            }
        }
        check(independent.coordinate()==0&&independent.mesh().vertices==source_preview.vertices,"Repeated occurrence was changed by another motion");
        if(!coil&&std::abs(value)>1)for(std::size_t i=0;i<mesh.triangles.size();i+=3) {
            const auto a=mesh.triangles[i],b=mesh.triangles[i+1],c=mesh.triangles[i+2];
            const auto pa=source_preview.vertices[a],pb=source_preview.vertices[b],pc=source_preview.vertices[c];
            const auto exact=expected({(pa.x+pb.x+pc.x)/3,(pa.y+pb.y+pc.y)/3,(pa.z+pb.z+pc.z)/3},value);
            const auto qa=mesh.vertices[a],qb=mesh.vertices[b],qc=mesh.vertices[c];
            check(std::hypot((qa.x+qb.x+qc.x)/3-exact.x,(qa.y+qb.y+qc.y)/3-exact.y,(qa.z+qb.z+qc.z)/3-exact.z)<=.02,"Leaf display exceeded its geometric tolerance");
        }
    }
    check(prepared.move_to(1e6).at_limit&&prepared.coordinate()==*def.upper,"Final Body bypassed its upper stop");
    check(prepared.move_to(-1e6).at_limit&&prepared.coordinate()==*def.lower,"Final Body bypassed its lower stop");
    check(prepared.move_to(0).valid&&prepared.mesh().vertices==source_preview.vertices,"Reset did not recover exact nominal Body");
    check(session.document().serialized()==before&&session.revision()==revision&&!session.can_undo(),"Transient flexibility changed native document");
    check(session.calculated_boundaries().back().body_outputs.at(other).shares_with(rigid),"Motion replaced unrelated Body");
    pointer_matrix(prepared);
    if(!coil) {
        auto unbounded=def;unbounded.lower.reset();unbounded.upper.reset();
        document::PreparedBodyFlexibility growing(session,unbounded);const auto initial_count=growing.mesh().vertices.size();
        for(double angle:{180.,360.}) {
            check(growing.move_to(angle).valid,"Unbounded leaf rejected valid growth");
            check(growing.move_to(0).valid,"Expanded leaf preview failed to reset");const auto expanded=growing.mesh().vertices;
            check(growing.move_to(angle).valid,"Prepared expanded leaf could not repeat its motion");
            for(std::size_t i=0;i<expanded.size();++i)near(growing.mesh().vertices[i],expected(expanded[i],angle),"Expanded preview violated the circular map");
            const auto& preview=growing.mesh();
            for(std::size_t i=0;i<preview.triangles.size();i+=3) {
                const auto a=preview.triangles[i],b=preview.triangles[i+1],c=preview.triangles[i+2];
                const auto pa=expanded[a],pb=expanded[b],pc=expanded[c];
                const auto exact=expected({(pa.x+pb.x+pc.x)/3,(pa.y+pb.y+pc.y)/3,(pa.z+pb.z+pc.z)/3},angle);
                const auto qa=preview.vertices[a],qb=preview.vertices[b],qc=preview.vertices[c];
                check(std::hypot((qa.x+qb.x+qc.x)/3-exact.x,(qa.y+qb.y+qc.y)/3-exact.y,(qa.z+qb.z+qc.z)/3-exact.z)<=.02,"Expanded leaf preview exceeded its display tolerance");
            }
            const auto accepted=preview.vertices;check(!growing.move_to(1e9).valid&&growing.coordinate()==angle&&growing.mesh().vertices==accepted,"Rejected large leaf input altered its accepted preview");
            check(growing.move_to(-angle).valid&&growing.mesh().vertices.size()==expanded.size(),"Reverse motion did not reuse the prepared preview");
        }
        check(growing.mesh().vertices.size()>initial_count,"Expanded leaf never refined beyond its initial budget");
    }
    auto missing=def;missing.fixed_point.owner_id="missing";bool rejected=false;
    try {document::PreparedBodyFlexibility unavailable(session,missing);}catch(const document::FlexibilityPreparationError& e){rejected=e.issue==document::FlexibilityPreparationIssue::MissingReference;}
    check(rejected&&session.document().serialized()==before,"Reference loss was accepted or modified source");
    for(bool suppressed:{false,true}) {
        auto unavailable=part;
        unavailable.constructions.front().suppressed=suppressed;
        unavailable.constructions.front().reference_valid=suppressed;
        document::DocumentSession lost(unavailable,session.calculated_boundaries());
        rejected=false;try {document::PreparedBodyFlexibility stale(lost,def);}catch(const document::FlexibilityPreparationError& e){rejected=e.issue==document::FlexibilityPreparationIssue::MissingReference;}
        check(rejected&&lost.document().flexibility==part.flexibility,"Suppressed or unresolved attachment reused a retained frame");
    }
    auto edited=part;edited.flexibility.front().name="Changed";session.commit_metadata(edited);
    check(!prepared.source_current()&&!prepared.move_to(1).valid,"Stale prepared flexibility accepted motion");
    check(session.undo()&&session.document().serialized()==before,"Flexibility metadata Undo lost source definition");
    document::PreparedBodyFlexibility restored(session,def);check(restored.move_to(.1).valid,"Undo did not allow re-preparation");
    const auto folder=std::filesystem::current_path()/"build/verification/body-flexibility-1208";
    std::filesystem::create_directories(folder);const auto path=folder/((coil?std::string("coil-"):std::string("leaf-"))+(face_selection?"faces-":"")+std::to_string(cuts)+".prtz");
    session.document().save(path,session.calculated_boundaries());
    std::vector<kernel::BodyResult> loaded;auto reopened=document::PartDocument::load(path,&loaded);
    check(reopened.flexibility==part.flexibility,"Reopen lost native flexibility bindings");
    document::DocumentSession recovered(std::move(reopened),std::move(loaded));
    document::PreparedBodyFlexibility after_reopen(recovered,def);check(after_reopen.move_to(.1).valid,"Reopened final Body could not deform");
    std::cout<<(coil?"Coil":"Leaf")<<" cuts="<<cuts<<" vertices="<<nominal->mesh.vertices.size()<<" checks_ms="
        <<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()<<'\n';
}
void composite(const kernel::OcctKernel& engine,bool axial) {
    auto part=document::PartDocument::create_default();const auto body=part.body_history.create_body("Composite spring");
    auto flex=test::rectangular_feature(part,{100,2,4});const auto flexible=flex.id;add(part,flex);
    auto fixed=test::rectangular_feature(part,{20,6,8});fixed.placement.x=-60;const auto first=fixed.id;add(part,fixed);
    auto moving=test::rectangular_feature(part,{20,6,8});moving.placement.x=60;const auto second=moving.id;add(part,moving);
    document::BodyFlexibilityDefinition def;def.name="Rigid ends";def.body_id=body;
    def.kind=axial?mechanisms::FlexibilityKind::HelicalSpring:mechanisms::FlexibilityKind::LeafSpring;
    def.fixed_point=point(part,{-50,0,0});def.moving_point=point(part,{50,0,0});def.nominal_length=100;def.lower=-40;def.upper=40;
    def.regions={{flexible,{},mechanisms::FlexibilityRole::Deforming},{first,{},mechanisms::FlexibilityRole::Fixed},{second,{},mechanisms::FlexibilityRole::Moving}};
    if(!axial)for(const auto& plane:part.origin_viewer_mesh().original_references.triangle_references)
        if(plane.semantic_key=="origin:plane:xy"){def.bend_plane=plane;break;}
    part.resolve_constructions();part.flexibility={def};auto boundaries=engine.evaluate_history(part.kernel_operations());
    check(!boundaries.empty()&&boundaries.back().calculation_errors.empty(),"Composite spring fixture failed");
    document::DocumentSession session(part,std::move(boundaries));const auto nominal=session.calculated_boundaries().back().body_outputs.at(body);
    document::PreparedBodyFlexibility motion(session,def);
    const auto source_preview=motion.mesh();
    // Independent analytic regions are known from this fixture's authored box
    // extents. Product preparation must reach the same roles using native ancestry.
    for(double value:{-40.,40.,-10.,10.,0.}) {
        check(motion.move_to(value).valid,"Composite flexible motion rejected");
        const auto expected=[&](kernel::Vec3 p) {
            if(p.x<=-50)return p;
            if(axial){p.x+=value*std::min(1.,(p.x+50)/100);return p;}
            if(value==0)return p;
            const double k=value*std::numbers::pi/180/100,station=std::min(100.,p.x+50),a=station*k,c=std::cos(a),s=std::sin(a);
            const double end=std::max(0.,p.x-50);
            return kernel::Vec3{-50+s/k+c*end-s*p.y,(1-c)/k+s*end+c*p.y,p.z};
        };
        const auto& mesh=motion.mesh();
        for(std::size_t i=0;i<mesh.vertices.size();++i)near(mesh.vertices[i],expected(source_preview.vertices[i]),"Composite surface violated its independent region equation");
        for(std::size_t i=0;i<mesh.edges.size();++i)for(std::size_t j=0;j<mesh.edges[i].points.size();++j)
            near(mesh.edges[i].points[j],expected(source_preview.edges[i].points[j]),"Composite interface edge cracked");
        for(std::size_t i=0;i<mesh.points.size();++i)near(mesh.points[i].position,expected(nominal->mesh.points[i].position),"Composite interface vertex cracked");
    }
    auto wrong=def;wrong.regions.back().role=mechanisms::FlexibilityRole::Fixed;bool rejected=false;
    try {document::PreparedBodyFlexibility invalid(session,wrong);}catch(const document::FlexibilityPreparationError& e){rejected=e.issue==document::FlexibilityPreparationIssue::IncompatibleInterface;}
    check(rejected,"An incompatible fixed end was allowed to tear away");
    // Face overrides are secondary selections and must not silently lose their
    // precedence to the larger feature region after rebuilding preparation.
    auto override=def;override.regions.front().role=mechanisms::FlexibilityRole::Fixed;
    std::set<std::pair<std::string,std::string>> visited;
    for(const auto& ref:nominal->mesh.triangle_references)if(ref.owner_id==flexible&&visited.emplace(ref.owner_id,ref.semantic_key).second)
        override.regions.push_back({flexible,ref,mechanisms::FlexibilityRole::Deforming});
    document::PreparedBodyFlexibility overridden(session,override);
    check(overridden.move_to(20).valid&&motion.move_to(20).valid&&overridden.mesh().vertices==motion.mesh().vertices,"Native face overrides changed selected deformation");
    std::cout<<(axial?"Axial":"Leaf")<<" composite fixed/deforming/moving regions, exact interfaces and face overrides passed\n";
}
}
void helical_axis_matrix(const kernel::OcctKernel& engine) {
    for(bool rotated:{false,true})for(bool reverse:{false,true}) {
        auto part=document::PartDocument::create_default();const auto body=part.body_history.create_body("Coil axis");
        auto feature=test_support::sweep_fixture(document::FeatureKind::HelicalSweep);
        // 1.25 turns: the wire endpoints deliberately have different radial
        // coordinates. Their connecting line is not the coil axis.
        feature.helical.pitch=8;feature.placement.rotation_y=rotated?90:0;
        feature.placement.absolute_rotation_y=feature.placement.rotation_y;
        feature.placement.rotation_offset_y=feature.placement.rotation_y;
        feature.placement.x=19;feature.placement.y=-7;feature.placement.z=31;
        const auto id=feature.id;add(part,feature);part.resolve_constructions();
        auto boundaries=engine.evaluate_history(part.kernel_operations());
        check(boundaries.back().calculation_errors.empty(),"Offset coil fixture failed");
        const auto& refs=boundaries.back().body_outputs.at(body)->mesh.original_references;
        std::optional<kernel::ViewerPoint> start,end;
        for(const auto& p:refs.points)if(p.reference.owner_id==id) {
            if(p.reference.semantic_key.starts_with("sweep:path-point:start:"))start=p;
            if(p.reference.semantic_key.starts_with("sweep:path-point:end:"))end=p;
        }
        check(start&&end,"Exact coil endpoints missing");
        if(reverse)std::swap(start,end);
        const double sign=reverse?-1:1;const kernel::Vec3 axis=rotated?kernel::Vec3{sign,0,0}:kernel::Vec3{0,0,sign};
        const auto dot=[](kernel::Vec3 a,kernel::Vec3 b){return a.x*b.x+a.y*b.y+a.z*b.z;};
        const auto sub=[](kernel::Vec3 a,kernel::Vec3 b){return kernel::Vec3{a.x-b.x,a.y-b.y,a.z-b.z};};
        const double span=dot(sub(end->position,start->position),axis);
        if(std::abs(span-10)>=1e-8)std::cerr<<"Coil rotated="<<rotated<<" reverse="<<reverse<<" start="<<start->position.x<<','<<start->position.y<<','<<start->position.z<<" end="<<end->position.x<<','<<end->position.y<<','<<end->position.z<<" span="<<span<<'\n';
        check(std::abs(span-10)<1e-8,"Coil fixture axial span changed");
        document::BodyFlexibilityDefinition def;def.name="Axial coil";def.body_id=body;
        def.fixed_point=start->reference;def.moving_point=end->reference;def.nominal_length=span;
        def.lower=-4;def.upper=7;def.regions={{id,{},mechanisms::FlexibilityRole::Deforming}};part.flexibility={def};
        document::DocumentSession session(part,std::move(boundaries));
        document::PreparedBodyFlexibility motion(session,def);const auto nominal=motion.mesh().vertices;
        near(motion.definition().frame.direction({1,0,0}),axis,"Coil uses endpoint diagonal instead of first Sketch normal");
        check(std::abs(motion.definition().length-span)<1e-8,"Coil length is not the axial projection");
        for(double value:{-4.,7.,-1.,2.,0.}) {
            check(motion.move_to(value).valid,"Axial coil motion failed");
            for(std::size_t i=0;i<nominal.size();++i) {
                const auto displacement=sub(motion.mesh().vertices[i],nominal[i]);
                const double change=dot(displacement,axis);
                near(displacement,{axis.x*change,axis.y*change,axis.z*change},
                    "Coil changed coordinates in its base-circle plane");
                if(reverse)check(std::abs(change-dot(sub(nominal[i],start->position),axis)*value/span)<1e-8,
                    "Unsupported reversed section frame lost its affine fallback");
                else check(change>=std::min(0.,value)-1e-8&&change<=std::max(0.,value)+1e-8,
                    "Preserved coil section moved beyond its fixed/moving ends");
            }
            near(motion.moving_attachment().translation,{end->position.x+axis.x*value,end->position.y+axis.y*value,end->position.z+axis.z*value},
                "Axial coil grip left its actual wire endpoint");
        }
        check(motion.mesh().vertices==nominal,"Axial coil reset is not exact");
        check(document::flexibility_definitions_from_json(document::flexibility_definitions_json(part.flexibility))==part.flexibility,
            "Automatic coil axis changed the stored definition");
    }
    std::cout<<"Coil axis: fractional turns, radial endpoint offset, translated/rotated placement, reversed supports, repeated compression/extension, exact reset and endpoint grip passed\n";
}
void hose_matrix(const kernel::OcctKernel& engine) {
    for(bool locked:{true,false}) {
        auto part=document::PartDocument::create_default();
        const auto body=part.body_history.create_body("Hose");
        auto sweep=test_support::spline_loop_sweep_fixture(false,80,30,2);
        if(!locked) {
            for(auto& p:sweep.sweep3d.path.curve_points) {
                p.curve_tangent_enabled=false;
                p.curve_tangent=document::Curve3DTangentMode::Automatic;
            }
            check(document::PartDocument::reframe_sweep3d_profile(sweep,0),"Spline section frame");
        }
        add(part,sweep);part.resolve_constructions();
        auto calculated=engine.evaluate_history(part.kernel_operations());
        check(!calculated.empty()&&calculated.back().calculation_errors.empty(),"Spline hose fixture");
        document::BodyFlexibilityDefinition def;def.body_id=body;def.name="Cable";
        document::bind_hose_sweep(part,def,sweep.id);
        document::DocumentSession session(part,std::move(calculated));
        const auto frame=document::resolve_body_flexibility_frame(session,def);
        check(frame.hose->spans.size()==3&&frame.hose->lock_start==locked&&frame.hose->lock_end==locked,
              "Spline hose lost grip or tangent");
        check(frame.upper.value_or(0)>1,"Missing spline slack");
        def.nominal_length=frame.length;def.last_frame=frame.frame;
        def.minimum_bend_radius=2;
        part.flexibility={def};session.commit_metadata(part);
        document::PreparedBodyFlexibility motion(session,def);
        for(double q:{-2.,1.,-1.,0.}) {
            check(motion.move_to(q).valid,"Spline hose rejected reachable end");
            const auto pose=motion.moving_attachment();
            near(pose.translation,frame.frame.point({frame.length+q,0,0}),"Spline grip moved off axis");
            if(locked)near(pose.direction({1,0,0}),frame.frame.direction({1,0,0}),"Locked tangent rotated");
        }
        if(locked)check(!motion.move_to(*frame.upper).valid&&motion.coordinate()==0,"Tautness broke a tangent");
        const auto folder=std::filesystem::current_path()/"build/verification/body-flexibility-1208";
        std::filesystem::create_directories(folder);
        const auto file=folder/(locked?"Clamped.prtz":"Hinged.prtz");
        part.save(file,session.calculated_boundaries());
        std::vector<kernel::BodyResult> boundaries;auto read=document::PartDocument::load(file,&boundaries);
        document::DocumentSession restored(std::move(read),std::move(boundaries));
        document::PreparedBodyFlexibility replay(restored,restored.document().flexibility.front());
        check(replay.move_to(1).valid,"Lost spline path after reload");
        check(replay.move_ends({},{}).valid,"Spline initial pose failed");
        const auto original=replay.mesh().vertices;
        const kernel::RigidTransform a{kernel::inertia_frame({1,-1,2}),{.5,0,.2}};
        const kernel::RigidTransform b{kernel::inertia_frame({-1,1,-1}),{-.5,0,-.2}};
        check(replay.move_ends(a,b).valid&&replay.mesh().vertices!=original,"Spline fitting motion failed");
        near(replay.moving_attachment().translation,b.point(frame.frame.point({frame.length,0,0})),"Spline fitting detached");
        check(replay.move_ends({},{}).valid&&replay.mesh().vertices==original,"Spline fitting reset failed");
    }
    for(bool planar:{true,false}) {
        auto part=document::PartDocument::create_default();
        const auto body=part.body_history.create_body("Hose");
        auto feature=test_support::sweep_fixture(planar?document::FeatureKind::Sweep2D:document::FeatureKind::Sweep3D);
        part.document_precision["linear_tolerance"]="0.002";
        add(part,feature);part.resolve_constructions();
        auto calculated=engine.evaluate_history(part.kernel_operations());
        check(!calculated.empty()&&calculated.back().calculation_errors.empty(),"Hose fixture");
        document::BodyFlexibilityDefinition def;def.body_id=body;def.name="Cable";
        document::bind_hose_sweep(part,def,feature.id);def.bow_bias=.6;def.minimum_bend_radius=3;
        document::DocumentSession session(part,std::move(calculated));
        const auto frame=document::resolve_body_flexibility_frame(session,def);
        def.nominal_length=frame.length;def.last_frame=frame.frame;
        check(std::abs(frame.length-20)<1e-8,"Wrong hose chord");
        check(frame.linear_tolerance==.002,"Wrong hose precision");
        check(frame.upper==0.,"Taut hose must have no slack");
        part.flexibility={def};session.commit_metadata(part);
        check(session.undo()&&session.document().flexibility.empty()&&session.redo(),"Hose Undo/Redo");
        const auto now=std::chrono::steady_clock::now();
        document::PreparedBodyFlexibility motion(session,def);
        const auto start=std::chrono::steady_clock::now();
        const auto nominal=motion.mesh().vertices;
        for(auto delta:{-1.,-2.,-3.,-1.}) {
            check(motion.move_to(delta).valid,"Permitted hose bend rejected");
            near(motion.moving_attachment().translation,frame.frame.point({20+delta,0,0}),"Hose grip detached");
            check(motion.mesh().vertices!=nominal,"Hose display did not move");
        }
        check(motion.move_to(2).at_limit&&motion.mesh().vertices==nominal,"Taut hose did not stop");
        const auto stop=std::chrono::steady_clock::now();
        std::cout<<"Hose "<<(planar?"2D":"3D")<<" prepared in "<<std::chrono::duration<double,std::milli>(start-now).count()
                 <<" ms, five moves "<<std::chrono::duration<double,std::milli>(stop-start).count()<<" ms, vertices "<<nominal.size()<<std::endl;
        const auto folder=std::filesystem::current_path()/"build/verification/body-flexibility-1208";
        std::filesystem::create_directories(folder);
        const auto file=folder/(planar?"Cable2D.prtz":"Hose3D.prtz");
        part.save(file,session.calculated_boundaries());
        std::vector<kernel::BodyResult> boundaries;auto read=document::PartDocument::load(file,&boundaries);
        check(read.flexibility==part.flexibility,"Lost hose settings");
        document::DocumentSession restored(std::move(read),std::move(boundaries));
        document::PreparedBodyFlexibility replay(restored,def);
        check(replay.move_to(-1).valid,"Cannot bend reloaded hose");
        def.minimum_bend_radius=100;
        document::PreparedBodyFlexibility stiff(restored,def);
        check(!stiff.move_to(-3).valid&&stiff.coordinate()==0&&stiff.mesh().vertices==nominal,"Bend radius bypassed");
    }
}
int main(int argc,char** argv){try {kernel::OcctKernel engine;
    if(argc==2) {
        std::vector<kernel::BodyResult> boundaries;auto part=document::PartDocument::load(std::filesystem::u8path(argv[1]),&boundaries);
        document::DocumentSession session(part,std::move(boundaries));
        check(!part.flexibility.empty(),"Saved Part has no flexibility definition");
        for(const auto& def:part.flexibility) {
            std::cout<<"Definition "<<def.name<<" regions="<<def.regions.size()<<" nominal="<<def.nominal_length<<std::endl;
            for(const auto& r:def.regions)std::cout<<"region="<<r.feature_id<<" face="<<bool(r.face)<<" role="<<int(r.role)<<std::endl;
            document::PreparedBodyFlexibility motion(session,def);
            check(std::ranges::none_of(motion.mesh().edges,[](const auto& e){return e.overlay||e.annotation;}),"Nominal reference annotations entered the deformation packet");
            for(double value:{0.,def.upper.value_or(1.),def.lower.value_or(-1.),0.})check(motion.move_to(value).valid,"Saved spring move failed");
        }
        std::cout<<"Saved spring preparation, bounds and reset passed\n";return 0;
    }
    hose_matrix(engine);
    helical_axis_matrix(engine);
    // Keep the original affine equation oracle for the supported fallback,
    // separately from the section-preserving core and native spring examples.
#ifdef _WIN32
    _putenv_s("ZIMA_DISABLE_COIL_SECTION_PRESERVATION","1");
#else
    setenv("ZIMA_DISABLE_COIL_SECTION_PRESERVATION","1",1);
#endif
    for(bool coil:{false,true})for(int cuts=0;cuts<3;++cuts)fixture(engine,coil,cuts);
    for(int cuts=0;cuts<3;++cuts)fixture(engine,true,cuts,true);
    for(bool axial:{false,true})composite(engine,axial);
    std::cout<<"Native final Body affine fallback: both kinds, 0/1/2 end cuts, independent occurrences, unrelated Body, limits, exact reset, source loss, Undo and reopen passed\n";return 0;
}catch(const document::FlexibilityPreparationError& e){std::cerr<<e.what()<<" issue="<<int(e.issue)<<" identity="<<e.identity<<'\n';return 1;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
