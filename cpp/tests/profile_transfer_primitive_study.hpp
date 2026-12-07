#pragma once
#include <zima/sketcher/curve_geometry.hpp>

namespace profile_transfer_primitive_study {
using namespace zima;
using namespace zima::sketcher;
inline void require(bool value,const char* message) {
    if(!value)throw std::runtime_error(message);
}
inline void near(double a,double b) {
    require(std::abs(a-b)<2e-6,"Transferred primitive violates its independent equation");
}
inline void equations(const Sketch& sketch) {
    sketch.validate();
    for(const auto& ellipse:sketch.ellipses) {
        const auto* c=sketch.find_point(ellipse.center_point_id);
        const auto* a=sketch.find_point(ellipse.major_point_id);
        const auto* b=sketch.find_point(ellipse.minor_point_id);
        near(a->x-c->x,ellipse.major_radius*std::cos(ellipse.rotation));
        near(a->y-c->y,ellipse.major_radius*std::sin(ellipse.rotation));
        near(b->x-c->x,-ellipse.minor_radius*std::sin(ellipse.rotation));
        near(b->y-c->y,ellipse.minor_radius*std::cos(ellipse.rotation));
    }
    for(const auto& spline:sketch.bsplines) {
        require(spline.degree==3&&spline.control_point_ids.size()==4,"Transferred cubic lost its definition");
        const auto curve=sketch_curve_geometry(sketch,spline.id);
        for(double t:{0.,.17,.5,.83,1.}) {
            const std::array weights{std::pow(1-t,3),3*t*std::pow(1-t,2),3*t*t*(1-t),t*t*t};
            double x{},y{};
            for(unsigned i=0;i<4;++i) {
                const auto* p=sketch.find_point(spline.control_point_ids[i]);
                x+=weights[i]*p->x;y+=weights[i]*p->y;
            }
            const auto p=kernel::bspline_value(curve,t);near(p.x,x);near(p.y,y);
        }
    }
    for(const auto& d:sketch.dimensions) {
        const auto* a=sketch.find_point(d.first_point_id);const auto* b=sketch.find_point(d.second_point_id);
        double value{};
        switch(d.kind) {
        case DimensionKind::Radius:value=sketch.circles.front().radius;break;
        case DimensionKind::Diameter:value=2*sketch.circles.front().radius;break;
        case DimensionKind::EllipseMajorRadius:value=sketch.ellipses.front().major_radius;break;
        case DimensionKind::EllipseMinorRadius:value=sketch.ellipses.front().minor_radius;break;
        case DimensionKind::EllipseRotation:value=sketch.ellipses.front().rotation*180/std::numbers::pi;break;
        case DimensionKind::Distance:value=std::hypot(b->x-a->x,b->y-a->y);break;
        case DimensionKind::DistanceX:value=std::abs(b?b->x-a->x:a->x);break;
        case DimensionKind::DistanceY:value=std::abs(b?b->y-a->y:a->y);break;
        case DimensionKind::DistancePointLine:value=std::abs(d.geometry_id=="sketch_axis:x"?a->y:a->x);break;
        default:throw std::runtime_error("Unhandled transferred primitive dimension");
        }
        near(std::abs(value),std::abs(d.value));
    }
}
template<class Destination> void run(Destination destination) {
    unsigned cases{},edits{},drags{},roundtrips{};
    for(unsigned plane=0;plane<3;++plane)for(int primitive=0;primitive<3;++primitive)
    for(int kind=0;kind<(primitive==0?4:5);++kind)for(int side:{-1,1})
    for(bool reverse:{false,true})for(bool driving:{false,true})for(bool locked:{false,true}) {
        try {
            auto source=Sketch::create_default();std::string geometry,point;
            if(primitive==0) {
                geometry=source.add_circle(9,side*7.,4);point=source.circles.front().center_point_id;
            } else if(primitive==1) {
                const double angle=side*.37;
                geometry=source.add_ellipse(9,side*7.,9+7*std::cos(angle),side*7.+7*std::sin(angle),
                    9-3*std::sin(angle),side*7.+3*std::cos(angle));
                point=source.ellipses.front().center_point_id;
            } else {
                geometry=source.add_bspline({{9,side*7.},{13,side*14.},{20,side*4.},{25,side*11.}},3);
                point=source.bsplines.front().control_point_ids[1];
            }
            SketchDimension d;
            if(primitive==0&&kind<2)d=kind?source.create_circle_diameter_dimension(geometry):source.create_circle_radius_dimension(geometry);
            else if(primitive==1&&kind<3)d=kind==2?source.create_ellipse_rotation_dimension(geometry):source.create_ellipse_radius_dimension(geometry,kind==0);
            else if(primitive==2&&kind<3) {
                const auto& ids=source.bsplines.front().control_point_ids;
                d=source.create_point_dimension(ids[reverse?1:0],ids[reverse?0:1],kind==0?DimensionKind::Distance:kind==1?DimensionKind::DistanceX:DimensionKind::DistanceY);
            } else d=source.create_axis_dimension(point,(kind==(primitive==0?2:3))?"sketch_axis:x":"sketch_axis:y");
            d.driving=driving;d.locked=locked;
            if(driving||!locked)source.apply_dimension(d);
            const auto untouched=source.serialized();auto copy=detached_profile_copy(source,destination(plane));
            if(!driving&&locked) {
                const auto before=copy.serialized();bool rejected=false;
                try{copy.apply_dimension(d);}catch(const std::exception&){rejected=true;}
                require(rejected&&copy.serialized()==before,"Transferred primitive accepted a locked reference dimension");
                ++cases;continue;
            }
            equations(copy);const double initial=dimension_display_value(copy.dimensions.front(),copy.plane);
            if(driving)for(double factor:{1.08,.94,1.03}) {
                if(!copy.set_dimension_value(d.id,initial*factor)) {
                    auto diagnostic=copy;auto input=diagnostic.dimensions.front();
                    set_dimension_input_value(input,initial*factor,diagnostic.plane);
                    diagnostic.apply_dimension(input);
                    throw std::runtime_error("Transferred primitive dimension cannot be edited");
                }
                equations(copy);near(dimension_display_value(copy.dimensions.front(),copy.plane),initial*factor);++edits;
            }
            std::vector<std::string> points;for(const auto& p:copy.points)points.push_back(p.id);
            for(const auto& id:points)for(double delta:{.2,-.3,.1}) {
                const auto before=copy.serialized();const auto p=*copy.find_point(id);
                if(copy.move_point(id,p.x+delta,p.y+delta*.37)) {
                    const auto* moved=copy.find_point(id);
                    require(std::hypot(moved->x-p.x,moved->y-p.y)>1e-8,"Accepted primitive drag did not move");++drags;
                } else require(copy.serialized()==before,"Rejected primitive drag changed its definition");
                equations(copy);
            }
            auto original=test::mechanism::part(copy);document::DocumentSession session(original);
            auto fixed=original;for(auto& p:fixed.sketches.front().points)p.fixed=true;
            session.commit_metadata(fixed);auto constrained=session.document().sketches.front();const auto before=constrained.serialized();
            const auto p=constrained.points.front();
            require(!constrained.move_point(p.id,p.x+3,p.y+2)&&constrained.serialized()==before,"Fixed transferred points escaped");
            require(session.undo()&&session.document().sketches.front().serialized()==original.sketches.front().serialized(),"Primitive transfer Undo changed identity");
            require(session.redo()&&session.document().sketches.front().serialized()==fixed.sketches.front().serialized(),"Primitive transfer Redo changed identity");
            const auto path=std::filesystem::temp_directory_path()/("zima-primitive-transfer-"+fixed.document_id+".prtz");
            fixed.save(path);const auto reopened=document::PartDocument::load(path);std::filesystem::remove(path);
            require(reopened.sketches.front().serialized()==fixed.sketches.front().serialized(),"Primitive native reopening changed identity");
            equations(reopened.sketches.front());++roundtrips;
            require(source.serialized()==untouched,"Transferred primitive editing changed the source");++cases;
        } catch(const std::exception& error) {
            throw std::runtime_error("Primitive transfer plane="+std::to_string(plane)+" primitive="+std::to_string(primitive)+
                " kind="+std::to_string(kind)+" side="+std::to_string(side)+" reverse="+std::to_string(reverse)+
                " driving="+std::to_string(driving)+" locked="+std::to_string(locked)+": "+error.what());
        }
    }
    std::cout<<"Transferred primitive matrix: "<<cases<<" cases, "<<edits<<" edits, "<<drags<<" moving drags, "<<roundtrips<<" native roundtrips\n";
}
}
