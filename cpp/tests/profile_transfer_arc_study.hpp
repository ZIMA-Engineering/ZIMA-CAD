#pragma once
#include <zima/sketcher/three_point_arc.hpp>

namespace profile_transfer_arc_study {
using namespace zima;
using namespace zima::sketcher;
inline void require(bool condition,const char* message) {
    if(!condition)throw std::runtime_error(message);
}
inline void near(double a,double b) {
    require(std::abs(a-b)<2e-6,"Transferred arc violates its independent geometric equation");
}
inline void equations(const Sketch& sketch,const ThreePointArcResult& ids) {
    sketch.validate();
    const auto arc=std::ranges::find(sketch.arcs,ids.arc_id,&SketchArc::id);
    require(arc!=sketch.arcs.end(),"Transferred arc identity was lost");
    const auto* center=sketch.find_point(arc->center_point_id);
    for(const auto& id:{ids.start_point_id,ids.end_point_id,ids.through_point_id}) {
        const auto* point=sketch.find_point(id);require(point,"Transferred arc point identity was lost");
        near(std::hypot(point->x-center->x,point->y-center->y),arc->radius);
    }
    const auto* through=sketch.find_point(ids.through_point_id);
    double angle=std::atan2(through->y-center->y,through->x-center->x);
    while(angle<arc->start_angle-1e-8)angle+=2*std::numbers::pi;
    require(angle<=arc->end_angle+1e-8,"Transferred arc changed the selected interval");
    for(const auto& d:sketch.dimensions) {
        const auto* a=sketch.find_point(d.first_point_id);const auto* b=sketch.find_point(d.second_point_id);
        double measured{};
        if(d.kind==DimensionKind::Radius||d.kind==DimensionKind::Diameter)
            measured=arc->radius*(d.kind==DimensionKind::Diameter?2:1);
        else if(d.kind==DimensionKind::Distance)measured=std::hypot(b->x-a->x,b->y-a->y);
        else if(d.kind==DimensionKind::DistanceX)measured=std::abs(b?b->x-a->x:a->x);
        else if(d.kind==DimensionKind::DistanceY)measured=std::abs(b?b->y-a->y:a->y);
        else if(d.kind==DimensionKind::DistancePointLine)measured=std::abs(d.geometry_id=="sketch_axis:x"?a->y:a->x);
        else if(d.kind==DimensionKind::AngleThreePoint) {
            const auto* c=sketch.find_point(d.geometry_id);
            measured=std::acos(std::clamp(((a->x-b->x)*(c->x-b->x)+(a->y-b->y)*(c->y-b->y))/
                (std::hypot(a->x-b->x,a->y-b->y)*std::hypot(c->x-b->x,c->y-b->y)),-1.,1.))*180/std::numbers::pi;
        } else throw std::runtime_error("Unhandled transferred arc dimension equation");
        near(measured,std::abs(d.value));
    }
}
template<class Destination> void run(Destination destination) {
    unsigned cases{},edits{},drags{};
    for(unsigned plane=0;plane<3;++plane)for(int side:{-1,1})for(int kind=0;kind<9;++kind)
    for(bool reverse:{false,true})for(bool driving:{false,true})for(bool locked:{false,true}) {
        auto source=Sketch::create_default();
        const auto ids=add_three_point_arc(source,{-10,0},{10,0},{2,side*8.});
        const auto arc=source.arcs.front();
        const auto first=reverse?ids.through_point_id:ids.start_point_id;
        const auto second=reverse?ids.start_point_id:ids.through_point_id;
        auto dimension=kind==0?source.create_arc_radius_dimension(ids.arc_id):
            kind==1?source.create_arc_diameter_dimension(ids.arc_id):
            kind<5?source.create_point_dimension(first,second,kind==2?DimensionKind::Distance:kind==3?DimensionKind::DistanceX:DimensionKind::DistanceY):
            kind==5?source.create_three_point_angle_dimension(first,arc.center_point_id,second):
            kind==6?source.create_axis_dimension(ids.through_point_id,"sketch_axis:x"):
            kind==7?source.create_axis_dimension(ids.through_point_id,"sketch_axis:y"):
            source.create_point_dimension(reverse?ids.end_point_id:ids.start_point_id,reverse?ids.start_point_id:ids.end_point_id);
        dimension.driving=driving;dimension.locked=locked;
        if(driving||!locked)source.apply_dimension(dimension);
        const auto untouched=source.serialized();auto copy=detached_profile_copy(source,destination(plane));
        if(!driving&&locked) {
            const auto before=copy.serialized();bool rejected=false;
            try{copy.apply_dimension(dimension);}catch(const std::exception&){rejected=true;}
            require(rejected&&copy.serialized()==before,"Detached profile accepted a locked reference dimension");
            ++cases;continue;
        }
        equations(copy,ids);
        const auto initial=dimension_display_value(copy.dimensions.front(),copy.plane);
        if(driving)for(double factor:{1.08,.94,1.03}) {
            require(copy.set_dimension_value(dimension.id,initial*factor),"Detached arc driving dimension cannot be edited");
            equations(copy,ids);near(dimension_display_value(copy.dimensions.front(),copy.plane),initial*factor);++edits;
        }
        for(const auto& id:{arc.center_point_id,ids.start_point_id,ids.end_point_id,ids.through_point_id})
        for(double delta:{.2,-.3,.1}) {
            const auto before=copy.serialized();const auto point=*copy.find_point(id);
            if(copy.move_point(id,point.x+delta,point.y+delta*.37)) {
                const auto* moved=copy.find_point(id);
                require(std::hypot(moved->x-point.x,moved->y-point.y)>1e-8,"Accepted detached arc drag did not move");++drags;
            } else require(copy.serialized()==before,"Rejected detached arc drag changed the profile");
            equations(copy,ids);
        }
        const auto native=Sketch::from_serialized(copy.serialized());equations(native,ids);
        require(native.serialized()==copy.serialized(),"Detached arc native roundtrip changed identity");
        auto original=test::mechanism::part(copy);document::DocumentSession session(original);
        auto fixed=original;for(auto& point:fixed.sketches.front().points)point.fixed=true;
        session.commit_metadata(fixed);
        auto constrained=session.document().sketches.front();const auto before=constrained.serialized();
        const auto point=constrained.points.front();
        require(!constrained.move_point(point.id,point.x+3,point.y+2)&&constrained.serialized()==before,
            "Fully constrained detached arc escaped its fixed points");
        require(session.undo()&&session.document().sketches.front().serialized()==original.sketches.front().serialized(),"Detached arc Undo changed identity");
        require(session.redo()&&session.document().sketches.front().serialized()==fixed.sketches.front().serialized(),"Detached arc Redo changed identity");
        require(source.serialized()==untouched,"Detached arc edits modified their source");++cases;
    }
    std::cout<<"Transferred arc matrix: "<<cases<<" cases, "<<edits<<" dimension edits, "<<drags<<" moving drags\n";
}
}
