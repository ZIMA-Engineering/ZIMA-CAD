void verify_coil_section_field() {
    using zima::mechanisms::CoilSectionField;
    using zima::mechanisms::CoilSectionWeight;
    for(double pitch:{5.,-5.,2.05}) {
        CoilSectionField field{0,40,10,pitch,.37,4,-3,40};
        const double omega=2*std::numbers::pi/pitch;
        std::vector<Vec3> points;
        std::vector<CoilSectionWeight> weights;
        for(double q:{0.,12.,20.,28.,40.}) {
            const double a=field.phase+omega*q,c=std::cos(a),s=std::sin(a),t=std::hypot(1.,10*omega);
            const Vec3 center{q,4+10*c,-3+10*s},radial{0,c,s},binormal{10*omega/t,s/t,-c/t};
            double weight=-1;
            for(unsigned section=0;section<32;++section) {
                const double phi=section*2*std::numbers::pi/32;
                const Vec3 p{center.x+.8*(radial.x*std::cos(phi)+binormal.x*std::sin(phi)),
                    center.y+.8*(radial.y*std::cos(phi)+binormal.y*std::sin(phi)),
                    center.z+.8*(radial.z*std::cos(phi)+binormal.z*std::sin(phi))};
                const auto bound=field.bind(p);check(bound.has_value(),"Authored coil section projection failed");
                if(weight<0)weight=bound->weight;
                check(std::abs(bound->weight-weight)<1e-11,"Coil profile stretches instead of translating as a section");
                if(q==0||q==40)check(bound->weight==q/40,"Coil end section changed shape or orientation");
                // Differentiate the independent spatial field to verify its
                // analytic gradient and the inverse-transpose input.
                if(q>0&&q<40)for(int axis=0;axis<3;++axis) {
                    auto plus=p,minus=p;const double h=1e-5;
                    if(axis==0){plus.x+=h;minus.x-=h;}
                    else if(axis==1){plus.y+=h;minus.y-=h;}
                    else {plus.z+=h;minus.z-=h;}
                    const auto b0=field.bind(minus),b1=field.bind(plus);check(b0&&b1,"Coil derivative lost its source branch");
                    const double component=axis==0?bound->gradient.x:axis==1?bound->gradient.y:bound->gradient.z;
                    check(std::abs((b1->weight-b0->weight)/(2*h)-component)<1e-7,"Coil field derivative differs from independent differences");
                }
                points.push_back(p);weights.push_back(*bound);
            }
        }
        for(bool tilted:{false,true}) {
            FlexibilityDefinition d;d.length=40;d.lower=-15;d.upper=20;
            if(tilted)d.frame={zima::kernel::inertia_frame({23,-38,61}),{134,-82,57}};
            std::vector<FlexibilitySample> samples;
            for(const auto p:points)samples.push_back({d.frame.point(p),d.frame.direction({.6,.8,0}),FlexibilityRole::Deforming});
            PreparedFlexibility enhanced(d,samples,weights);
            check(enhanced.preserves_coil_sections(),"Prepared evaluator discarded valid coil sections");
            for(double delta:{-15.,20.,7.,-4.,1e-9,0.}) {
                const auto count=allocations.load();check(enhanced.move_to(delta).valid,"Coil section motion failed");
                check(allocations.load()==count,"Coil section motion allocated during dragging");
                for(std::size_t i=0;i<samples.size();++i) {
                    auto expected=points[i];expected.x+=delta*weights[i].weight;
                    near(enhanced.samples()[i].point,d.frame.point(expected),1e-10,"Coil section did not retain its axial-only rigid translation");
                    if(i>=32&&i<128&&delta!=0) {
                        // Independent finite differences of two tangent vectors
                        // test the transformed normal, including a tilted frame.
                        const auto mapped=[&](Vec3 p) {
                            const auto w=field.bind(p);check(w.has_value(),"Normal witness lost its authored section");
                            p.x+=delta*w->weight;return p;
                        };
                        const auto p=points[i];constexpr double h=1e-5;
                        const auto a=mapped({p.x-.8*h,p.y+.6*h,p.z});
                        const auto b=mapped({p.x+.8*h,p.y-.6*h,p.z});
                        const auto c=mapped({p.x,p.y,p.z+h}),e=mapped({p.x,p.y,p.z-h});
                        const Vec3 u{a.x-b.x,a.y-b.y,a.z-b.z},v{c.x-e.x,c.y-e.y,c.z-e.z};
                        Vec3 normal{u.y*v.z-u.z*v.y,u.z*v.x-u.x*v.z,u.x*v.y-u.y*v.x};
                        const double magnitude=std::hypot(normal.x,normal.y,normal.z);
                        normal={normal.x/magnitude,normal.y/magnitude,normal.z/magnitude};
                        near(enhanced.samples()[i].normal,d.frame.direction(normal),2e-6,"Section normal differs from independently deformed tangents");
                    }
                }
                near(enhanced.moving_attachment().translation,d.frame.point({40+delta,0,0}),1e-10,"Coil end grip left the authored axis");
            }
        }
        field.start=-1;field.height=42;
        for(double x:{0.,40.})for(double angle:{0.,.4,1.}) {
            const double phase=field.phase+omega*(x-field.start);
            const Vec3 p{x,4+10*std::cos(phase)+.1*std::cos(angle),-3+10*std::sin(phase)+.1*std::sin(angle)};
            const auto v=field.bind(p);check(v&&v->weight==x/40,"Flat trimmed end changed its shape");
        }
        const auto start=std::chrono::steady_clock::now();double checksum=0;
        for(int frame=0;frame<10000;++frame)for(std::size_t i=0;i<points.size();++i)
            checksum+=points[i].x+std::sin(frame*.001)*15*weights[i].weight;
        check(std::isfinite(checksum),"Coil field benchmark is nonfinite");
        std::cout<<"Coil section field pitch="<<pitch<<" samples="<<points.size()<<" frames=10000 ms="
            <<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()<<" checksum="<<checksum<<'\n';
    }
    CoilSectionField field{0,40,10,5,0,0,0,40};
    std::vector<FlexibilitySample> samples;
    std::vector<CoilSectionWeight> weights;
    const auto preparation=std::chrono::steady_clock::now();
    for(unsigned i=0;i<100000;++i) {
        const double q=40.*(i%1001)/1000,a=2*std::numbers::pi*q/5;
        const Vec3 point{q,10*std::cos(a),10*std::sin(a)};
        const auto w=field.bind(point);check(w.has_value(),"Dense authored helix projection failed");
        samples.push_back({point,{.6,.8,0},FlexibilityRole::Deforming});weights.push_back(*w);
    }
    FlexibilityDefinition d;d.length=40;d.lower=-15;d.upper=20;
    PreparedFlexibility affine(d,samples),enhanced(d,samples,weights);
    check(enhanced.preserves_coil_sections(),"Dense coil section preparation fell back");
    const double preparation_ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-preparation).count();
    for(auto* motion:{&affine,&enhanced}) {
        const auto start=std::chrono::steady_clock::now();const auto count=allocations.load();
        for(int frame=0;frame<120;++frame)check(motion->move_to(14*std::sin(frame*.1)).valid,"Paired coil benchmark rejected a frame");
        check(allocations.load()==count,"Paired coil benchmark allocated inside dragging");
        std::cout<<"100000-sample "<<(motion->preserves_coil_sections()?"section-preserving":"affine")<<" actual evaluator, 120 frames mean_ms="
            <<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()/120<<" preparation_ms="<<preparation_ms<<'\n';
    }
}
