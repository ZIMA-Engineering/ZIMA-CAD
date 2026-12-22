#pragma once
#include <zima/kernel/curve_evaluation.hpp>
#include <zima/sketcher/curve_geometry.hpp>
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
            auto fixed=s;
            for(auto& p:fixed.points)p.fixed=true;
            const auto original=fixed.serialized();
            (void)fixed.move_point(fixed.bsplines.front().control_point_ids.front(),2,2);
            check(fixed.serialized()==original,"Dragged fixed endpoint");
            s.remove_constraint(last);equations(radius);
            ++count;
        }catch(const std::exception& e){std::cerr<<"Spline-circle variant "<<external<<reverse<<reflected<<mode<<dim<<" failed: ";throw;}
    }
    std::cout<<count<<" spline and circle variants passed\n";
}
