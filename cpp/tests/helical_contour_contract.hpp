#pragma once
#include <zima/document/document_session.hpp>
#include <zima/sketcher/curve_geometry.hpp>
#include <zima/kernel/curve_evaluation.hpp>
#include <iomanip>

static document::HistoryContainer contour_fixture(bool rectangle,double height=6.25,double radial_change=0) {
    auto c=fixture();c.helical.circle_id.clear();c.sweep_precision.custom_tolerance=.001;
    auto base=sketcher::Sketch::create_default();base.owner_container_id=c.id;
    if(rectangle) {
        const auto sides=base.add_rectangle(-10,-6,10,6);
        for(std::size_t i=0;i<4;++i)static_cast<void>(base.add_corner_fillet(sides[i],sides[(i+1)%4],2));
        c.helical.start_point_id=base.add_point(10,0);
    }else {
        static_cast<void>(base.add_ellipse(0,0,14,0,0,8));
        c.helical.start_point_id=base.ellipses.front().major_point_id;
    }
    c.helical.sketches[0]=base.serialized();
    auto guide=sketcher::Sketch::from_serialized(c.helical.sketches[1]);
    for(auto& p:guide.points)if(p.id!=c.helical.guide_start_point_id){p.x=radial_change;p.y=height;}
    c.helical.sketches[1]=guide.serialized();
    auto section=sketcher::Sketch::from_serialized(c.helical.sketches[2]);section.circles.front().radius=.2;
    c.helical.sketches[2]=section.serialized();return c;
}
static double contour_error(bool rectangle,double x,double y) {
    if(!rectangle)return std::abs(x*x/(14*14)+y*y/64-1)*8;
    // Independent signed distance to the rounded 20 x 12 rectangle, r=2.
    const double a=std::abs(x)-8,b=std::abs(y)-4;
    return std::abs(std::hypot(std::max(a,0.),std::max(b,0.))+std::min(std::max(a,b),0.)-2);
}
static void verify_contour_edit_matrix() {
    using namespace document::helical_geometry;unsigned states=0,edits=0,drags=0;
    for(int kind=0;kind<3;++kind)for(bool driving:{false,true})for(bool locked:{false,true})
    for(double angle:{0.,.37,1.5707963267948966})for(bool minor_start:{false,true}) {
        auto c=contour_fixture(false);auto s=sketcher::Sketch::from_serialized(c.helical.sketches[0]);
        const auto ellipse=s.ellipses.front().id,center=s.ellipses.front().center_point_id;
        require(s.move_point(s.ellipses.front().major_point_id,14*std::cos(angle),14*std::sin(angle))||angle==0,"Ellipse orientation fixture failed");
        c.helical.start_point_id=minor_start?s.ellipses.front().minor_point_id:s.ellipses.front().major_point_id;
        auto d=kind==2?s.create_ellipse_rotation_dimension(ellipse):s.create_ellipse_radius_dimension(ellipse,kind==0);
        d.driving=driving;d.locked=locked;
        if(!driving&&locked){const auto before=s.serialized();bool rejected=false;try{s.apply_dimension(d);}catch(const std::exception&){rejected=true;}
            require(rejected&&s.serialized()==before,"Locked reference ellipse dimension was not rejected atomically");d.locked=false;}
        s.apply_dimension(d);
        const auto verify_edit=[&] {
            const auto snapshot=s.serialized();c.helical.sketches[0]=snapshot;
            document::PartDocument::reframe_helical_sketches(c);const auto p=path(c);
            const auto framed=sketcher::Sketch::from_serialized(c.helical.sketches[0]);const auto& e=s.ellipses.front();
            const auto* cp=s.find_point(e.center_point_id);const double co=std::cos(e.rotation),si=std::sin(e.rotation);
            for(double u:{0.,.031,.27,.54,.91,1.}) {
                const auto local=framed.local_point(p.at(0,u));const double x=(local[0]-cp->x)*co+(local[1]-cp->y)*si,y=-(local[0]-cp->x)*si+(local[1]-cp->y)*co;
                require(std::abs(x*x/(e.major_radius*e.major_radius)+y*y/(e.minor_radius*e.minor_radius)-1)<1e-8,"Dimension/drag moved winding away from native ellipse");
            }
            const auto& dim=s.dimensions.front();const double expected=kind==0?e.major_radius:kind==1?e.minor_radius:e.rotation*180/std::numbers::pi;
            require(std::abs(sketcher::dimension_display_value(dim,s.plane)-expected)<1e-7,"Ellipse dimension equation changed during winding update");
            require(s.serialized()==snapshot&&s.ellipses.front().id==ellipse,"Winding evaluation mutated its base Sketch");
            s=sketcher::Sketch::from_serialized(snapshot);
        };
        verify_edit();
        for(double delta:{.3,-.17,.23}) {
            const auto before=s.serialized();const double value=sketcher::dimension_display_value(s.dimensions.front(),s.plane);
            require(s.set_dimension_value(d.id,value+delta),"Ellipse dimension edit rejected");
            if(!driving)require(s.serialized()==before,"Reference ellipse dimension changed geometry");
            else require(s.serialized()!=before,"Driving ellipse dimension did not move geometry");
            verify_edit();++edits;
        }
        for(int drag=0;drag<3;++drag){const auto point=*s.find_point(center);require(s.move_point(center,point.x+.4,point.y-.3),"Unconstrained ellipse center did not move");verify_edit();++drags;}
        ++states;
    }
    for(bool diameter:{false,true})for(bool driving:{false,true})for(bool locked:{false,true}) {
        auto c=contour_fixture(true);auto s=sketcher::Sketch::from_serialized(c.helical.sketches[0]);
        const auto corner=s.corner_radii.front().id;auto d=diameter?s.create_arc_diameter_dimension(corner):s.create_arc_radius_dimension(corner);
        d.driving=driving;d.locked=locked;
        if(!driving&&locked){const auto before=s.serialized();bool rejected=false;try{s.apply_dimension(d);}catch(const std::exception&){rejected=true;}
            require(rejected&&s.serialized()==before,"Locked reference corner dimension was not atomic");d.locked=false;}
        s.apply_dimension(d);
        for(double delta:{.2,-.1,.3}) {
            const auto before=s.serialized();const double value=sketcher::dimension_display_value(s.dimensions.front(),s.plane);
            require(s.set_dimension_value(d.id,value+delta),"Rounded base corner dimension edit failed");
            if(!driving)require(s.serialized()==before,"Reference corner dimension changed the base");
            c.helical.sketches[0]=s.serialized();document::PartDocument::reframe_helical_sketches(c);const auto p=path(c);
            require(p.contour.has_value()&&std::isfinite(p.at(0,.3).x),"Edited native corner lost its winding");
            require(s.corner_radii.front().id==corner,"Corner dimension changed authored identity");++edits;
        }++states;
    }
    // Fully constrained ellipse: attempts to drag a defining point cannot
    // escape its fixed center, locked axes and locked rotation.
    auto c=contour_fixture(false);auto s=sketcher::Sketch::from_serialized(c.helical.sketches[0]);const auto e=s.ellipses.front();
    s.set_point_fixed(e.center_point_id,true);
    for(int kind=0;kind<3;++kind){auto d=kind==2?s.create_ellipse_rotation_dimension(e.id):s.create_ellipse_radius_dimension(e.id,kind==0);d.locked=true;s.apply_dimension(d);}
    for(int j=0;j<3;++j){const auto before=s.serialized();static_cast<void>(s.move_point(e.major_point_id,15+j,2+j));require(s.serialized()==before,"Fully constrained base ellipse escaped by dragging");}
    std::cout<<"Helical base editing: "<<states<<" dimension states, "<<edits<<" value edits, "<<drags<<" center drags; fixed ellipse retained\n";
}
static void verify_closed_spline_contours() {
    using namespace document::helical_geometry;
    for(bool interpolating:{false,true})for(bool left:{false,true}) {
        std::cout<<"Spline case interpolating="<<interpolating<<" left="<<left<<std::endl;
        auto c=contour_fixture(false);c.helical.left_handed=left;
        auto s=sketcher::Sketch::create_default();s.owner_container_id=c.id;
        const auto spline=s.add_bspline({{14,0},{9,7},{0,9},{-11,6},{-13,0},{-8,-7},{0,-8},{10,-6}},3,true,false,1e-6,interpolating);
        const auto initial=kernel::bspline_value(sketcher::sketch_curve_geometry(s,spline),0);
        c.helical.start_point_id=s.add_point(initial.x,initial.y);
        for(int edit=0;edit<4;++edit) {
            std::cout<<"Spline edit="<<edit<<std::endl;
            if(edit){const auto point=*s.find_point(s.bsplines.front().control_point_ids[4]);
                require(s.move_point(point.id,point.x+.2,point.y-.1),"Closed spline control point did not move");}
            const auto snapshot=s.serialized();c.helical.sketches[0]=snapshot;
            document::PartDocument::reframe_helical_sketches(c);const auto p=path(c);
            const auto frame=sketcher::Sketch::from_serialized(c.helical.sketches[0]);
            const auto exact=sketcher::sketch_curve_geometry(s,spline);
            for(int j=0;j<=32;++j) {
                const double u=j/32.;const auto point=frame.local_point(p.at(0,u));
                const auto projected=kernel::project_bspline(exact,{point[0],point[1],0});
                require(projected.squared_distance<1e-12,"Closed spline winding left authored curve");
                require(std::abs(dot(sub(p.at(0,u),p.origin),p.axis)-6.25*u)<1e-8,"Spline winding changed axial law");
            }
            require(norm(sub(sub(p.at(0,.8),p.at(0,0)),mul(p.axis,5)))<1e-8,"Spline winding did not return after one pitch");
            require(s.serialized()==snapshot&&s.bsplines.front().id==spline,"Spline winding changed its source identity");
            c.helical.curve_only=true;require(!document::PartDocument::helical_curve_geometry(c).edges.empty(),"Closed spline H-Curve is empty");c.helical.curve_only=false;
        }
        kernel::OcctKernel kernel;auto doc=document::PartDocument::create_default();doc.history={c};
        std::cout<<"Spline material"<<std::endl;
        const auto body=kernel.evaluate_history(doc.kernel_operations()).back();const auto p=path(c);
        const double expected=1.25*std::hypot(p.contour->length(),c.helical.pitch)*std::numbers::pi*.04;
        require(body.has_solid()&&std::abs(body.volume-expected)<expected*.005,"Closed spline H-Sweep volume differs from section times arc length");
        std::vector<kernel::BodyResult> restored;const auto reopened=document::PartDocument::from_serialized(doc.serialized({body}),&restored);
        require(reopened.history==doc.history&&restored.back().kernel_shape==body.kernel_shape,"Closed spline native reopen changed definition or body");
        document::DocumentSession session(doc,{body});auto changed=doc;changed.history.front().helical.left_handed=!left;
        session.commit(changed);session.undo();require(session.document().history==doc.history,"Closed spline Undo lost source definition");
        session.redo();require(session.document().history==changed.history,"Closed spline Redo lost direction");
    }
    std::cout<<"Closed spline contours: periodic/interpolating, both hands, 12 control-point edits, 528 exact samples and 4 solids passed"<<std::endl;
}
static void verify_generalized_contours(bool material) {
    using namespace document::helical_geometry;
    kernel::BSplineGeometry shifted_domain;shifted_domain.degree=1;
    shifted_domain.poles={{0,0,0},{2,3,4}};shifted_domain.weights={1,1};shifted_domain.knots={1,1,2,2};
    for(double fraction:{0.,std::nextafter(0.,1.),.5,std::nextafter(1.,0.),1.}) {
        require(norm(sub(kernel::bspline_value(shifted_domain,fraction),mul({2,3,4},fraction)))<1e-12,
            "Native spline value escaped the last span after parameter rounding");
        require(norm(sub(kernel::bspline_derivative(shifted_domain,fraction),{2,3,4}))<1e-12,
            "Native spline derivative escaped the last span after parameter rounding");
    }
    for(bool rectangle:{false,true}) {
        auto c=contour_fixture(rectangle);document::PartDocument::reframe_helical_sketches(c);
        const auto valid=c;const auto expected=path(c).at(0,.37);
        auto base=sketcher::Sketch::from_serialized(c.helical.sketches[0]);
        static_cast<void>(base.add_circle(100,100,20));base.circles.back().construction=true;
        c.helical.sketches[0]=base.serialized();
        require(norm(sub(path(c).at(0,.37),expected))<1e-8,"Construction geometry changed the base orbit");
        if(rectangle)std::erase_if(base.points,[&](const auto& p){return p.id==c.helical.start_point_id;});
        else {base.remove_geometry(base.ellipses.front().id);static_cast<void>(base.add_ellipse(0,0,14,0,0,8));}
        c.helical.sketches[0]=base.serialized();
        bool rejected=false;try{document::PartDocument::reframe_helical_sketches(c);}catch(const std::exception&){rejected=true;}
        require(rejected&&c.helical.sketches[2]==valid.helical.sketches[2],"Missing initial point silently rebound or reset the section");
        c.helical.sketches[0]=valid.helical.sketches[0];document::PartDocument::reframe_helical_sketches(c);
        require(c.helical.sketches[2]==valid.helical.sketches[2],"Base repair lost the last valid section frame");
    }
    for(int invalid=0;invalid<4;++invalid) {
        auto s=sketcher::Sketch::create_default();
        if(invalid==0)static_cast<void>(s.add_segment(0,0,10,0));
        if(invalid==1){static_cast<void>(s.add_ellipse(0,0,14,0,0,8));static_cast<void>(s.add_circle(40,0,2));}
        if(invalid==2)static_cast<void>(s.add_rectangle(-10,-6,10,6));
        if(invalid==3){static_cast<void>(s.add_rectangle(-10,-6,10,6));static_cast<void>(s.add_segment(10,6,20,6));}
        bool rejected=false;try{const BaseContour contour(s);}catch(const std::exception&){rejected=true;}
        require(rejected,"An open, disconnected, sharp or branching base was accepted as a smooth closed orbit");
    }
    const auto started=std::chrono::steady_clock::now();unsigned cases=0,samples=0;
    for(bool rectangle:{false,true})for(auto plane:{sketcher::SketchPlane::XY,sketcher::SketchPlane::XZ,sketcher::SketchPlane::YZ})
    for(bool left:{false,true})for(double height:{6.25,-6.25})for(double growth:{0.,2.,-2.}) {
        auto c=contour_fixture(rectangle,height,growth);c.helical.left_handed=left;
        c.placement.x=23;c.placement.y=-17;c.placement.rotation_y=31;c.placement.absolute_rotation_y=31;
        auto base=sketcher::Sketch::from_serialized(c.helical.sketches[0]);base.plane=plane;base.plane_offset=-3;c.helical.sketches[0]=base.serialized();
        document::PartDocument::reframe_helical_sketches(c);
        base=sketcher::Sketch::from_serialized(c.helical.sketches[0]);const auto p=path(c);
        require(p.contour.has_value(),"Generalized orbit did not use native contour");
        require(norm(sub(p.origin,base.world_point(0,0)))<1e-8,"Contour centroid/placement differs from analytic center");
        if(rectangle)require(std::abs(p.contour->length()-(48+4*std::numbers::pi))<1e-8,"Rounded rectangle exact perimeter is wrong");
        for(int j=0;j<=96;++j) {
            const double u=j/96.,scale=1+growth*u/(rectangle?10.:14.);
            const auto v=sub(p.at(0,u),p.origin);
            require(std::abs(dot(v,p.axis)-height*u)<1e-8,"Generalized winding changed signed axial height");
            require(contour_error(rectangle,dot(v,base.resolved_x_axis)/scale,dot(v,base.resolved_y_axis)/scale)<2e-8,
                "Helical sample is off its exact authored contour");
            if(j>0&&j<96) {
                const double h=1e-6;const auto numerical=mul(sub(p.at(0,u+h),p.at(0,u-h)),1/(2*h));
                require(norm(sub(p.derivative(0,u),numerical))<2e-3,"Generalized path tangent disagrees with independent derivative");
            }
            ++samples;
        }
        const auto initial=p.at(0,0),one_turn=p.at(0,c.helical.pitch/std::abs(height));
        require(norm(sub(sub(one_turn,p.origin),add(mul(sub(initial,p.origin),1+growth*c.helical.pitch/std::abs(height)/p.radius),mul(p.axis,height>0?c.helical.pitch:-c.helical.pitch))))<1e-8,
            "Generalized orbit did not return after one signed pitch");
        const auto tangent=p.derivative(0,0);
        require((dot(tangent,base.resolved_y_axis)>0)==(!left==(height>0)),"Generalized winding handedness is reversed");
        const auto section=sketcher::Sketch::from_serialized(c.helical.sketches[2]);
        require(norm(sub(section.resolved_origin,initial))<1e-8&&dot(section.resolved_normal,unit(tangent))>1-1e-9,"Generalized section frame is not tangent-normal");
        const auto request=document::PartDocument::helical_sweep_request(c);
        for(const auto& segment:request.path_segments)for(double u:{.125,.375,.625,.875}) {
            const auto& b=segment.bezier_control_points;const double v=1-u;
            const auto q=sub(add(add(mul(b[0],v*v*v),mul(b[1],3*v*v*u)),add(mul(b[2],3*v*u*u),mul(b[3],u*u*u))),p.origin);
            const double scale=1+growth*(dot(q,p.axis)/height)/p.radius;
            require(contour_error(rectangle,dot(q,base.resolved_x_axis)/scale,dot(q,base.resolved_y_axis)/scale)<.001,
                "Material path approximation exceeds contour tolerance");
        }
        ++cases;
    }
    std::cout<<"Generalized orbit equations: "<<cases<<" cases, "<<samples<<" exact samples, prepare_ms="
        <<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count()<<std::endl;
    if(!material)return;
    verify_closed_spline_contours();
    kernel::OcctKernel kernel;
    for(bool rectangle:{false,true})for(bool left:{false,true}) {
        auto c=contour_fixture(rectangle);c.helical.left_handed=left;
        document::PartDocument::reframe_helical_sketches(c);
        auto doc=document::PartDocument::create_default();doc.history={c};
        const auto start=std::chrono::steady_clock::now();const auto bodies=kernel.evaluate_history(doc.kernel_operations());
        require(!bodies.empty()&&bodies.back().has_solid(),"Generalized H-Sweep has no solid");
        const auto p=path(c);const double expected=1.25*std::hypot(p.contour->length(),c.helical.pitch)*std::numbers::pi*.04;
        std::cout<<"Contour solid rectangle="<<rectangle<<" left="<<left<<" volume="<<bodies.back().volume<<" expected="<<expected<<std::endl;
        require(std::abs(bodies.back().volume-expected)<expected*.005,"Generalized H-Sweep volume differs from analytic section times length");
        if(!left) {
            // Integrate an exact rigidly translated copy separately. Unlike a
            // regenerated sweep below, this has precisely the same BRep.
            auto rigid=bodies.back();rigid.kernel_placements.push_back({{123,-87,32},{}});
            rigid.physical_properties_current=false;kernel.ensure_body_properties(rigid);
            const auto& original=*bodies.back().volume_integrals;
            require(std::abs(rigid.volume-bodies.back().volume)<expected*1e-8,"Rigid spline tube changed its volume");
            require(norm(sub(rigid.volume_integrals->centroid,add(original.centroid,{123,-87,32})))<1e-7,"Rigid spline centroid changed");
            for(int j=0;j<9;++j)require(std::abs(rigid.volume_integrals->inertia[j]-original.inertia[j])<1e-5,"Rigid spline central inertia changed");
            auto moved=doc;moved.history.front().placement.x=123;moved.history.front().placement.y=-87;moved.history.front().placement.z=32;
            const auto body=kernel.evaluate_history(moved.kernel_operations()).back();
            std::cout<<std::setprecision(16)<<"Translated contour volume "<<body.volume<<" original "<<bodies.back().volume<<std::endl;
            // These are independently approximated sweeps (0.001 mm), not a
            // rigid transform of one BRep. Bound the observed integral drift
            // well below the material approximation tolerance.
            require(std::abs(body.volume-bodies.back().volume)<expected*1e-6,"Translated spline tube changed its volume");
            require(body.volume_integrals&&bodies.back().volume_integrals,"Generalized tube has no physical tensor");
            const auto& translated=*body.volume_integrals;
            require(norm(sub(translated.centroid,add(original.centroid,{123,-87,32})))<1e-5,"Spline span centroid ignored placement");
            const double inertia_scale=std::max({original.inertia[0],original.inertia[4],original.inertia[8]});
            for(int j=0;j<9;++j)require(std::abs(translated.inertia[j]-original.inertia[j])<inertia_scale*1e-6,"Regenerated spline central inertia drift exceeds one ppm");
        }
        document::DocumentSession session(doc,bodies);auto edited=doc;edited.history.front().helical.pitch=6;
        session.commit(edited);session.undo();require(session.document().history==doc.history,"Generalized H Undo changed authored inputs");
        session.redo();require(session.document().history==edited.history,"Generalized H Redo lost pitch edit");
        const auto file=std::filesystem::temp_directory_path()/("zima-contour-helix-"+doc.document_id+".prtz");
        doc.save(file,bodies);std::vector<kernel::BodyResult> restored;const auto loaded=document::PartDocument::load(file,&restored);std::filesystem::remove(file);
        require(loaded.history==doc.history,"Generalized H native reopen lost history, frames or inputs");
        require(restored.back().kernel_shape==bodies.back().kernel_shape,"Generalized H native reopen changed calculated body");
        c.helical.curve_only=true;const auto curve=document::PartDocument::helical_curve_geometry(c);
        require(!curve.edges.empty()&&curve.edges.front().exact_spline.has_value(),"Generalized H-Curve lost its reference curve");
        const auto axis=document::PartDocument::helical_axis_geometry(c);
        require(axis.axes.front().reference.semantic_key=="helical:rotation-axis:from:"+sketcher::Sketch::from_serialized(c.helical.sketches[0]).id,
            "Generalized orbit axis lost its native Sketch identity");
        std::cout<<"Generalized solid rectangle="<<rectangle<<" left="<<left<<" volume="<<bodies.back().volume<<" lifecycle_ms="
            <<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()<<std::endl;
    }
    unsigned modes=0;
    for(bool rectangle:{false,true})for(bool open:{false,true})for(auto mode:{document::ProfileResultType::Surface,document::ProfileResultType::Thin})
    for(auto side:{document::ThinMode::Symmetric,document::ThinMode::OneSide,document::ThinMode::OtherSide}) {
        if(mode==document::ProfileResultType::Surface&&side!=document::ThinMode::Symmetric)continue;
        auto c=contour_fixture(rectangle);c.helical.result_type=mode;c.helical.thin_mode=side;c.helical.thickness=.05;
        if(open){auto section=sketcher::Sketch::from_serialized(c.helical.sketches[2]);section.circles.clear();section.points.clear();
            static_cast<void>(section.add_segment(-.2,0,.2,0));c.helical.sketches[2]=section.serialized();}
        auto doc=document::PartDocument::create_default();doc.history={c};const auto body=kernel.evaluate_history(doc.kernel_operations()).back();
        require(!body.mesh.triangles.empty()&&body.calculation_errors.empty(),"Generalized Surface/Thin has no valid geometry");
        const auto p=path(doc.history.front());const double length=1.25*std::hypot(p.contour->length(),c.helical.pitch);
        if(mode==document::ProfileResultType::Surface) {
            require(!body.has_solid()&&body.volume==0&&body.surface_area>0,"Generalized Surface became a solid");
            const double area=length*(open?.4:2*std::numbers::pi*.2);
            require(std::abs(body.surface_area-area)<area*.005,"Generalized Surface area differs from contour length times path length");
        }
        else {const double outer=side==document::ThinMode::OneSide?.2:side==document::ThinMode::OtherSide?.25:.225;
            const double area=open?.4*.05:std::numbers::pi*(outer*outer-(outer-.05)*(outer-.05));
            require(std::abs(body.volume-length*area)<length*area*.005,"Generalized Thin volume differs from its section and path");}
        ++modes;
    }
    std::cout<<"Generalized Surface/Thin: "<<modes<<" open/closed section and side cases passed\n";
}
