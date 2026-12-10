void symmetric_dimension_presentation() {
    unsigned cases{}, rejected{};
    for(double angle:{0.,90.,37.})for(bool reverse:{false,true})
    for(bool driving:{false,true})for(bool locked:{false,true})for(bool anchored:{false,true}) {
        auto s=Sketch::create_default();const double a=angle*std::numbers::pi/180.;
        const std::array t{std::cos(a),std::sin(a)},n{-t[1],t[0]};
        std::string axis=angle==0.?"sketch_axis:x":"sketch_axis:y";
        if(angle==37.)axis=s.add_segment(-50*t[0],-50*t[1],50*t[0],50*t[1],1e-6,true);
        const auto cross=s.add_segment(-50*n[0],-50*n[1],50*n[0],50*n[1],1e-6,true);
        for(auto& p:s.points)p.fixed=true;
        const double sign=reverse?-1.:1.;
        const auto first=s.add_point(12*t[0]+sign*10*n[0],12*t[1]+sign*10*n[1]);
        const auto second=s.add_point(12*t[0]-sign*10*n[0],12*t[1]-sign*10*n[1]);
        s.segments.push_back(Sketch::create_segment(first,second,true));
        static_cast<void>(s.add_symmetric_constraint(first,second,axis));
        if(anchored) {
            auto location=s.create_point_line_dimension(first,cross);location.locked=true;s.apply_dimension(location);
        }
        auto width=s.create_symmetric_dimension(first,{},axis);width.driving=driving;width.locked=locked;
        if(!driving && locked) {
            const auto before=s.serialized();bool refused{};
            try{s.apply_dimension(width);}catch(const std::runtime_error&){refused=true;}
            check(refused && s.serialized()==before,"Reference width lock was not rejected atomically");
            ++rejected;continue;
        }
        s.apply_dimension(width);
        const auto verify=[&](const Sketch& value) {
            const auto* p=value.find_point(first);const auto* q=value.find_point(second);
            near((p->x+q->x)*n[0]+(p->y+q->y)*n[1],0.);
            near((p->x-q->x)*t[0]+(p->y-q->y)*t[1],0.);
            if(anchored)near(p->x*t[0]+p->y*t[1],12.);
            const auto mesh=value.viewer_mesh();const auto rendered=std::ranges::find_if(mesh.dimensions,[&](const auto& d){return d.reference.semantic_key=="dimension:"+width.id;});
            check(rendered!=mesh.dimensions.end(),"Symmetric dimension is not rendered");
            const auto dim=std::ranges::find(value.dimensions,width.id,&SketchDimension::id);
            check(rendered->label_prefix==dim->prefix,"Symmetric width acquired an automatic diameter prefix");
            near(rendered->value,2.*std::abs(p->x*n[0]+p->y*n[1]));
        };
        verify(s);
        for(double value:{24.,18.,22.}) {
            const auto points=s.points;check(s.set_dimension_value(width.id,value),"Symmetric dimension value edit failed");verify(s);
            if(!driving)check(s.points==points,"Reference symmetric value edit moved geometry");
        }
        for(double step:{2.,-1.,3.}) {
            const auto p=*s.find_point(second);const auto before=s.serialized();
            static_cast<void>(s.move_point(second,p.x+step*n[0],p.y+step*n[1]));verify(s);
            if(driving&&locked&&anchored)check(s.serialized()==before,"Fully constrained symmetric endpoints escaped on drag");
            else if(!driving||!locked)check(s.serialized()!=before,"Editable symmetric endpoint did not move");
        }
        for(const std::string prefix:{"","⌀","2×"}) {
            std::ranges::find(s.dimensions,width.id,&SketchDimension::id)->prefix=prefix;
            s=Sketch::from_serialized(s.serialized());verify(s);
        }
        ++cases;
    }
    std::cout<<cases<<" symmetric width presentation, axis, endpoint order, dimension state and repeated edit/drag cases, "<<rejected<<" atomic reference-lock rejections passed\n";
}
