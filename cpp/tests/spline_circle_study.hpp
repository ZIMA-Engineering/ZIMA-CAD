#pragma once
#include <zima/kernel/curve_evaluation.hpp>
#include <zima/sketcher/curve_geometry.hpp>
#include <zima/sketcher/equation_curve.hpp>
#include <zima/sketcher/sketch_trim.hpp>
#include <algorithm>
#include <cmath>
#include <iostream>
#include <numbers>
#include <stdexcept>

inline void run_spline_circle_study() {
    using namespace zima::sketcher;
    const auto check=[](bool ok,const char* why){if(!ok)throw std::runtime_error(why);};
    int count{};
    for(bool external:{false,true})for(bool reverse:{false,true})for(bool reflected:{false,true})
    for(int mode:{0,1,2})for(int dim=0;dim<(external?1:6);++dim) {
        try {
            auto s=Sketch::create_default();
            std::string circle;
            if(external) {
                auto r=Sketch::create_external_reference(ExternalReferenceKind::Edge);
                r.source_document_id="source";r.source_owner_id="ring";r.source_semantic_key="exact-rim";
                r.exact_spline=circular_curve_geometry({0,0,0},5,.17,.17+2*std::numbers::pi);
                for(int i=0;i<=12;++i) {
                    const auto p=zima::kernel::bspline_value(*r.exact_spline,i/12.);
                    r.cached_points.push_back({p.x,p.y});
                }
                circle=r.id;s.add_external_reference(r);
            } else {
                circle=s.add_circle(0,0,5);
                s.find_point(s.circles.front().center_point_id)->fixed=true;
            }
            const auto refs=s.external_references;
            const double sign=reflected?-1.:1.;
            const auto equations=[&](double expected) {
                check(refs==s.external_references,"Changed external circle");
                for(std::size_t i=0;i<s.bsplines.size();++i) {
                    const auto& b=s.bsplines[i];
                    const auto& pid=b.control_point_ids[i?3:0];
                    const auto* p=s.find_point(pid);
                    const auto d=zima::kernel::bspline_derivative(sketch_curve_geometry(s,b.id),i?1.:0.);
                    const auto radius=external?5.:s.circles.front().radius;
                    check(std::abs(radius-expected)<1.e-6&&std::abs(std::hypot(p->x,p->y)-radius)<1.e-6,"Invalid radius or incidence");
                    check(p->y*(i?-1.:1.)>0,"Contact changed sides");
                    check(std::abs(p->x*d.x+p->y*d.y)<1.e-6*radius*std::hypot(d.x,d.y),"Incorrect spline derivative");
                    check(s.spline_tangent_contact(b.id,circle)==pid,"Endpoint ID changed");
                }
            };
            std::string last;
            for(int i=0;i<2;++i) {
                const double y=i?-1.:1.;
                std::vector<std::array<double,2>> poles={{0,5*y},{14*sign,8*y},{26*sign,7*y},{42*sign,2*y}};
                if(i)std::ranges::reverse(poles);
                const auto curve=s.add_bspline(poles,3,false,false,1.e-6,mode!=0);
                const auto endpoint=s.bsplines.back().control_point_ids[i?3:0];
                if(mode==2)s.bsplines.back().handles[endpoint]={sign,.13*y};
                check(!s.spline_tangent_contact(curve,circle),"Guessed incidence");
                (void)s.add_point_on_circle_constraint(endpoint,circle);
                const auto points=s.points.size(),constraints=s.constraints.size();
                last=reverse?s.add_tangent_constraint(curve,circle):s.add_tangent_constraint(circle,curve);
                check(s.points.size()==points&&s.constraints.size()==constraints+1,"Duplicate contact");
                equations(5.);
                const auto original=s.serialized();
                bool rejected=false;
                try{(void)s.add_tangent_constraint(circle,curve);}catch(const std::exception&){rejected=true;}
                check(rejected&&s.serialized()==original,"Duplicate T changed sketch");
            }
            double radius=5.;
            if(!external) {
                const bool diameter=dim>=3,driving=dim%3!=2;
                auto d=diameter?s.create_circle_diameter_dimension(circle):s.create_circle_radius_dimension(circle);
                d.driving=driving;d.locked=dim%3==1;s.apply_dimension(d);
                for(double r:{5.2,4.7,5.1}) {
                    const auto before=s.serialized();
                    const auto ok=s.set_dimension_value(d.id,r*(diameter?2.:1.));
                    if(driving){check(ok,"Rejected size edit");radius=r;}
                    else check(s.serialized()==before,"Reference dimension moved the circle");
                    equations(radius);
                    s=Sketch::from_serialized(s.serialized());equations(radius);
                }
            }
            for(double delta:{.3,-.4,.15})for(int i:{0,1}) {
                const auto id=s.bsplines[i].control_point_ids[i?2:1];const auto p=*s.find_point(id);
                check(s.move_point(id,p.x,p.y+delta)&&std::abs(s.find_point(id)->y-p.y)>1.e-5,"Free spline point failed to move");
                equations(radius);
            }
            if(dim==0) {
                for(const char* axis:{"sketch_axis:x","sketch_axis:y"}) {
                    const auto id=s.bsplines.front().control_point_ids[1];
                    auto edit=s;
                    auto d=edit.create_axis_dimension(id,axis);
                    d.driving=true;d.locked=reverse;edit.apply_dimension(d);
                    for(double scale:{1.02,.98}) {
                        check(edit.set_dimension_value(d.id,d.value*scale),"Could not edit arm coordinate");
                        std::swap(s,edit);equations(radius);std::swap(s,edit);
                    }
                }
            }
            if(!external&&dim==0&&mode==1) {
                auto trimmed=s;
                const auto pieces=sketch_trim_topology(trimmed,false);
                const auto cut=nearest_sketch_trim_piece(pieces,{sign*radius,0},.02);
                check(cut&&cut->geometry_id==circle,"Cannot split the circle at both contacts");
                (void)apply_sketch_trim(trimmed,{*cut});
                check(trimmed.arcs.size()==1&&std::ranges::count(trimmed.constraints,ConstraintKind::Tangent,&SketchConstraint::kind)==2,"Trim lost tangency");
            }
            // Use off-radius mouse positions. The endpoint must follow the
            // original support even with an unlocked R or a free centre.
            auto baseline=s;
            if(!external && !dim)s.find_point(s.circles.front().center_point_id)->fixed=false;
            for(int i:{0,1}) {
                const auto curve=s.bsplines[i].id;
                const auto id=s.bsplines[i].control_point_ids[i?3:0];
                const auto arm=s.bsplines[i].control_point_ids[i?2:1];
                check(has_circular_spline_tangent(s,curve,id)&&!has_circular_spline_tangent(s,curve,arm),"Wrong tangent marker");
                const auto original=s.serialized();
                if(mode) {
                    bool blocked=false;
                    try{set_spline_handle(s,curve,id,std::array{1.,2.});}catch(const std::invalid_argument&){blocked=true;}
                    check(blocked&&s.serialized()==original,"Edited the constrained direction");
                }
                check(!s.move_point(id,0,0)&&s.serialized()==original,"Centre drag changed contact");
                const auto old=*s.find_point(arm);
                for(double angle:{.25,-.35,.15}) {
                    const double px=sign*std::sin(angle),py=(i?-1.:1.)*std::cos(angle);
                    const auto d0=zima::kernel::bspline_derivative(sketch_curve_geometry(s,curve),i?1.:0.);
                    const double drag_radius=radius+(angle>0?1.:-1.);
                    check(s.move_point(id,px*drag_radius,py*drag_radius),"Failed to slide endpoint");
                    const auto* p=s.find_point(id);
                    check(std::hypot(p->x-radius*px,p->y-radius*py)<1.e-6,"Wrong slide projection");
                    const auto d1=zima::kernel::bspline_derivative(sketch_curve_geometry(s,curve),i?1.:0.);
                    check(d0.x*d1.x+d0.y*d1.y>0.&&std::abs(std::hypot(d0.x,d0.y)-std::hypot(d1.x,d1.y))<1.e-6,"Tangent flipped or changed length");
                    if(mode)check(*s.find_point(arm)==old,"Moved another fit point");
                    equations(radius);
                    s=Sketch::from_serialized(s.serialized());equations(radius);
                }
                auto locked=s;
                if(!external)locked.find_point(locked.circles.front().center_point_id)->fixed=true;
                auto d=locked.create_axis_dimension(id,"sketch_axis:y");
                d.driving=d.locked=true;locked.apply_dimension(d);
                const auto before=locked.serialized();
                check(!locked.move_point(id,1.,2.)&&locked.serialized()==before,"Locked point escaped its coordinate");
                {
                    for(double scale:{.95,1.05,.98}) {
                        check(locked.set_dimension_value(d.id,d.value*scale),"Could not edit tangent endpoint coordinate");
                        std::swap(locked,s);equations(external||dim%3==1?radius:s.circles.front().radius);std::swap(locked,s);
                        check(std::abs(std::abs(locked.find_point(id)->x)-std::abs(d.value*scale))<1.e-6,"Wrong tangent contact coordinate");
                    }
                }
            }
            s.remove_constraint(last);
            const auto freed=s.bsplines.back().control_point_ids.back();
            check(!has_circular_spline_tangent(s,s.bsplines.back().id,freed)&&s.spline_tangent_contact(s.bsplines.back().id,circle)==freed,"T removal changed C");
            if(mode)set_spline_handle(s,s.bsplines.back().id,freed,std::array{1.,.2});
            s=std::move(baseline);
            auto fixed=s;
            for(auto& p:fixed.points)p.fixed=true;
            const auto original=fixed.serialized();
            (void)fixed.move_point(fixed.bsplines.front().control_point_ids.front(),2,2);
            check(fixed.serialized()==original,"Dragged fixed endpoint");
            s.remove_constraint(last);equations(radius);
            ++count;
        }catch(const std::exception& e){std::cerr<<"Spline-circle variant "<<external<<reverse<<reflected<<mode<<dim<<" failed: ";throw;}
    }
    for(bool fit:{false,true})for(bool reverse:{false,true})for(bool shared:{false,true}) {
        auto s=Sketch::create_default();
        const auto arc=s.add_arc(0,0,shared?0.:5.,shared?5.:0.,-5,0);
        const auto spline=s.add_bspline({{0,5},{8,5},{13,2},{16,1}},3,false,false,1.e-6,fit);
        const auto id=s.bsplines.front().control_point_ids.front();
        if(shared)check(id==s.arcs.front().start_point_id,"Arc endpoint was not shared");
        else (void)s.add_point_on_circle_constraint(id,arc);
        const auto t=reverse?s.add_tangent_constraint(arc,spline):s.add_tangent_constraint(spline,arc);
        check(has_circular_spline_tangent(s,spline,id),"Missing arc tangent lock");
        for(double x:{-2.,1.,-1.}) {
            check(s.move_point(id,x,6.),"Arc contact did not slide");
            const auto* p=s.find_point(id);
            const auto d=zima::kernel::bspline_derivative(sketch_curve_geometry(s,spline),0.);
            const double scale=5./std::hypot(x,6.);
            check(std::hypot(p->x-x*scale,p->y-6.*scale)<1.e-6&&std::abs(s.arcs.front().radius-5.)<1.e-6&&
                  std::abs(d.x*p->x+d.y*p->y)<1.e-6*std::hypot(d.x,d.y)&&d.x>0.,"Arc slide broke G1");
            s=Sketch::from_serialized(s.serialized());
        }
        if(!shared) {
            check(s.move_point(id,6.,-2.),"Arc contact did not reach trim limit");
            const auto* p=s.find_point(id);
            check(std::hypot(p->x-5.,p->y)<1.e-6,"Slide went beyond the arc");
        }
        s.remove_constraint(t);
        check(!has_circular_spline_tangent(s,spline,id)&&s.spline_tangent_contact(spline,arc)==id,"Lost arc incidence");
    }
    std::cout<<count<<" spline and circle variants passed\n";
}
