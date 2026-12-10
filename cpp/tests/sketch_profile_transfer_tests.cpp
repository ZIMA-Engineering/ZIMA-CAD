#include "sketch_mechanism_study.hpp"
#include <zima/sketcher/profile_transfer.hpp>
#include "profile_transfer_arc_study.hpp"
#include "profile_transfer_primitive_study.hpp"

using namespace zima;
using namespace zima::sketcher;
namespace {
unsigned cases{},edits{},drags{},roundtrips{};
void check(bool value,const char* message) {if(!value)throw std::runtime_error(message);}
void near(kernel::Vec3 a,kernel::Vec3 b) {
    check(std::hypot(a.x-b.x,a.y-b.y,a.z-b.z)<1e-8,"Profile transfer changed an exact point or target frame");
}
Sketch destination(unsigned plane) {
    auto result=Sketch::create_default();result.name="Independent profile";
    result.owner_container_id="target-feature";
    result.plane=static_cast<SketchPlane>(plane);result.plane_auto=false;
    result.plane_reference_owner_id="target-plane";
    result.resolved_origin={11,-13,17};
    result.resolved_x_axis=plane==2?kernel::Vec3{0,1,0}:kernel::Vec3{1,0,0};
    result.resolved_y_axis=plane==0?kernel::Vec3{0,1,0}:kernel::Vec3{0,0,1};
    result.resolved_normal=plane==0?kernel::Vec3{0,0,1}:plane==1?kernel::Vec3{0,-1,0}:kernel::Vec3{1,0,0};
    return result;
}
void frames(const Sketch& source,const Sketch& copy,const Sketch& target) {
    check(copy.id==target.id&&copy.owner_container_id==target.owner_container_id&&copy.name==target.name,
        "Profile copy adopted the source's document identity");
    for(const auto& point:source.points) {
        const auto* copied=copy.find_point(point.id);
        check(copied&&copied->x==point.x&&copied->y==point.y,"Profile transfer projected or resampled local geometry");
        const auto& o=target.resolved_origin;const auto& x=target.resolved_x_axis;const auto& y=target.resolved_y_axis;
        near(copy.world_point(copied->x,copied->y),{o.x+point.x*x.x+point.y*y.x,o.y+point.x*x.y+point.y*y.y,o.z+point.x*x.z+point.y*y.z});
    }
    near(copy.normal(),target.resolved_normal);
    check(copy.external_references.empty(),"Detached profile retained a source dependency");
}
void exact_geometry() {
    for(unsigned source_plane=0;source_plane<3;++source_plane)for(unsigned target_plane=0;target_plane<3;++target_plane) {
        auto source=Sketch::create_default();source.plane=static_cast<SketchPlane>(source_plane);source.plane_offset=19;source.refresh_default_frame();
        static_cast<void>(source.add_circle(9,-7,4));
        static_cast<void>(source.add_arc(-7,8,-2,8,-7,13));
        static_cast<void>(source.add_ellipse(20,30,27,30,20,33));
        const auto spline=source.add_bspline({{-20,-20},{-15,-9},{-8,-23},{-2,-18}},3);
        static_cast<void>(source.add_segment(50,60,65,68,true));
        const auto before=source.serialized();const auto target=destination(target_plane);
        const auto copy=detached_profile_copy(source,target);frames(source,copy,target);
        check(copy.segments==source.segments&&copy.circles==source.circles&&copy.arcs==source.arcs&&copy.ellipses==source.ellipses&&copy.bsplines==source.bsplines,
            "Native profile primitives or identities changed during transfer");
        const auto a=source.supporting_curve(spline),b=copy.supporting_curve(spline);
        for(unsigned i=0;i<=64;++i)near(kernel::bspline_value(a,i/64.),kernel::bspline_value(b,i/64.));
        check(source.serialized()==before,"Profile transfer modified its source");
        check(Sketch::from_serialized(copy.serialized()).serialized()==copy.serialized(),"Transferred geometry changed on native roundtrip");
        ++cases;
    }
}
void editability() {
    namespace m=test::mechanism;
    for(const auto kind:{m::Kind::SliderCrank,m::Kind::FourBar,m::Kind::MidpointBranch,m::Kind::Watt,m::Kind::ScottRussell})
    for(int branch:{-1,1})for(bool reverse:{false,true})for(unsigned plane=0;plane<3;++plane)for(int state=0;state<3;++state) {
        if(kind==m::Kind::ScottRussell&&branch<0)continue;
        auto f=m::make(kind,branch,27,reverse,false);
        auto angle=f.sketch.create_segment_dimension(f.crank,DimensionKind::Angle);
        angle.driving=state!=0;angle.locked=state==2;f.sketch.apply_dimension(angle);
        const auto source=f.sketch;const auto before=source.serialized();const auto target=destination(plane);
        f.sketch=detached_profile_copy(source,target);frames(source,f.sketch,target);m::check(f,35);
        auto& copy=f.sketch;
        if(state)for(double degrees:{40.,50.,35.}) {
            check(copy.set_dimension_value(angle.id,f.angle_value(degrees)),"Transferred driving dimension is not editable");
            m::check(f,degrees);++edits;
        }
        for(double degrees:{40.,45.,30.,35.}) {
            if(state==2&&degrees==35)continue;
            const auto pose=f.pose(degrees).front().second;const auto previous=copy.serialized();
            const bool moved=copy.move_point(f.a,pose[0],pose[1]);
            if(state==2)check(!moved&&copy.serialized()==previous,"Transferred locked profile escaped its constraints");
            else {check(moved,"Transferred free profile cannot be dragged");m::check(f,degrees);++drags;}
        }
        auto original=m::part(copy);document::DocumentSession session(original);auto next=original;
        auto driver=*std::ranges::find(next.sketches.front().dimensions,angle.id,&SketchDimension::id);
        driver.driving=true;driver.value=f.angle_value(42);next.sketches.front().apply_dimension(driver);
        auto evaluated=f;evaluated.sketch=next.sketches.front();m::check(evaluated,42);
        session.commit_metadata(next);
        check(session.undo()&&session.document().sketches.front().serialized()==original.sketches.front().serialized(),"Transferred Sketch Undo lost identity");
        check(session.redo()&&session.document().sketches.front().serialized()==next.sketches.front().serialized(),"Transferred Sketch Redo lost identity");
        const auto path=std::filesystem::temp_directory_path()/("zima-profile-transfer-"+next.document_id+".prtz");
        next.save(path);const auto reopened=document::PartDocument::load(path);std::filesystem::remove(path);
        check(reopened.sketches.front().serialized()==next.sketches.front().serialized(),"Transferred Sketch native save changed its definition");
        check(source.serialized()==before,"Editing a transferred profile changed its source");++cases;++roundtrips;
    }
}
void external_contacts() {
    for(unsigned plane=0;plane<3;++plane) {
        auto fixture=test::mechanism::make(test::mechanism::Kind::FourBar,1,27,false,true);
        const auto source=fixture.sketch;const auto before=source.serialized();const auto target=destination(plane);
        auto copy=detached_profile_copy(source,target);frames(source,copy,target);
        check(copy.points==source.points&&copy.segments==source.segments,"External-contact retirement altered authored geometry");
        check(source.serialized()==before,"Detachment altered read-only source references");
        copy.validate();++cases;
    }
}
void projected_profiles() {
    for(unsigned plane=0;plane<3;++plane)for(bool circle:{false,true})for(int side:{-1,1}) {
        auto seed=Sketch::create_default();
        const auto curve=circle?seed.add_circle(9,side*7.,4):seed.add_arc(9,side*7.,13,side*7.,9,side*7.+4);
        auto source=Sketch::create_default();auto reference=Sketch::create_external_reference(ExternalReferenceKind::Edge);
        reference.source_document_id="read-only-projection";reference.source_owner_id=seed.id;
        reference.source_semantic_key=(circle?"circle:":"arc:")+curve;
        reference.exact_spline=sketch_curve_geometry(seed,curve);
        for(unsigned i=0;i<=4;++i) {
            const auto p=kernel::bspline_value(*reference.exact_spline,i/4.);
            reference.cached_points.push_back({p.x,p.y});
        }
        source.add_external_reference(reference);const auto projected=source.add_external_profile_geometry(reference.id);
        const auto untouched=source.serialized();const auto seed_before=seed.serialized();const auto target=destination(plane);
        auto copy=detached_profile_copy(source,target);frames(source,copy,target);
        check(copy.import_blocks.empty()&&copy.external_references.empty(),"Detached projection retained its read-only block");
        check(copy.circles==source.circles&&copy.arcs==source.arcs,"Projected native curve identity changed during transfer");
        auto d=circle?copy.create_circle_radius_dimension(projected):copy.create_arc_radius_dimension(projected);
        d.locked=true;copy.apply_dimension(d);
        for(double radius:{4.5,3.8,4.2}) {
            check(copy.set_dimension_value(d.id,radius),"Detached projected radius is not editable");
            const auto exact=sketch_curve_geometry(copy,projected);
            const auto* center=copy.find_point(circle?copy.circles.front().center_point_id:copy.arcs.front().center_point_id);
            for(unsigned i=0;i<=32;++i) {
                const auto p=kernel::bspline_value(exact,i/32.);
                check(std::abs(std::hypot(p.x-center->x,p.y-center->y)-radius)<1e-8,"Detached projection lost its exact circle");
            }
            ++edits;
        }
        for(double delta:{.3,-.4,.2}) {
            const auto id=circle?copy.circles.front().center_point_id:copy.arcs.front().center_point_id;
            const auto p=*copy.find_point(id);
            check(copy.move_point(id,p.x+delta,p.y-delta),"Detached projected center cannot be dragged");++drags;
        }
        const auto part=test::mechanism::part(copy);
        const auto path=std::filesystem::temp_directory_path()/("zima-projected-transfer-"+part.document_id+".prtz");
        part.save(path);const auto reopened=document::PartDocument::load(path);std::filesystem::remove(path);
        check(reopened.sketches.front().serialized()==part.sketches.front().serialized(),"Detached projected profile changed on native reopening");
        check(source.serialized()==untouched&&seed.serialized()==seed_before,"Detached projected edits changed their sources");
        ++cases;++roundtrips;
    }
}
}
int main() {
    try {exact_geometry();editability();external_contacts();projected_profiles();profile_transfer_arc_study::run(destination);profile_transfer_primitive_study::run(destination);
        std::cout<<"Profile transfer: "<<cases<<" cases, "<<edits<<" dimension edits, "<<drags<<" moving drags, "<<roundtrips<<" native reopen and Undo/Redo cases\n";return 0;
    }catch(const std::exception& error){std::cerr<<"Profile transfer: "<<error.what()<<'\n';return 1;}
}
