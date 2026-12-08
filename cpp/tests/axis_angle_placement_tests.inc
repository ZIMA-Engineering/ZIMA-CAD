// Independent vector equations, including composed local corrections.
void axis_angle_model() {
    using V=kernel::Vec3;
    const auto add=[](V a,V b,double k=1.){return V{a.x+k*b.x,a.y+k*b.y,a.z+k*b.z};};
    const auto scale=[](V a,double k){return V{a.x*k,a.y*k,a.z*k};};
    const auto dot=[](V a,V b){return a.x*b.x+a.y*b.y+a.z*b.z;};
    const auto cross=[](V a,V b){return V{a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};};
    const auto rotate=[&](V v,V axis,double degrees) {
        const double t=degrees*std::acos(-1.)/180.;
        return add(add(scale(v,std::cos(t)),cross(axis,v),std::sin(t)),axis,dot(axis,v)*(1-std::cos(t)));
    };
    const auto euler=[&](V v,V angles) {
        return rotate(rotate(rotate(v,{1,0,0},angles.x),{0,1,0},angles.y),{0,0,1},angles.z);
    };
    const auto close=[&](V a,V b,const char* message){near(a.x,b.x,message);near(a.y,b.y,message);near(a.z,b.z,message);};
    int cases{};
    for(int source:{0,1,2})for(bool top:{false,true})for(bool side:{false,true})
    for(bool flipped:{false,true})for(bool corrected:{false,true})for(bool reverse_order:{false,true}) {
        const V axis{.6,0,.8},normal{.8,0,-.6},center{11,-7,19};
        auto surface=std::make_shared<kernel::SurfaceGeometry>();
        surface->kind=source==1?kernel::SurfaceGeometry::Kind::Cone:kernel::SurfaceGeometry::Kind::Cylinder;
        surface->axis=axis;surface->origin=center;surface->radial=normal;surface->radius=10.;surface->semi_angle=.12;
        auto zero=std::make_shared<kernel::SurfaceGeometry>();
        zero->kind=kernel::SurfaceGeometry::Kind::Plane;zero->origin={400,500,600};zero->axis=normal;zero->radial=axis;
        auto stop=std::make_shared<kernel::SurfaceGeometry>(*zero);stop->origin=center;stop->axis=axis;stop->radial=normal;
        kernel::ViewerReferenceGeometry geometry;
        geometry.triangle_references={{"source","face",{},surface},{"zero","plane",{},zero},{"stop","plane",{},stop}};
        auto c=plane("source");c.semantic_key="face";c.use_axis=true;c.supports_offset=false;
        if(source==2) {
            geometry.triangle_references.erase(geometry.triangle_references.begin());
            c.use_axis=false;c.semantic_key="axis";
            geometry.axes.push_back({center,axis,100.,{"source","axis",{}}});
        }
        c.orientation_drives_rotation=true;c.orientation_role=top?"top":"front";c.flip=side;
        auto a=plane("zero");a.use_angle=true;a.flip=flipped;a.orientation_role="position_only";
        auto s=plane("stop");s.offset=13.;s.orientation_role="position_only";
        document::Placement p;p.references={c,s,a};
        if(reverse_order)std::reverse(p.references.begin(),p.references.end());
        const auto angle_index=reverse_order?0:2;
        p.rotation_offset_x=corrected?13.:0.;p.rotation_offset_y=corrected?-17.:0.;p.rotation_offset_z=corrected?23.:0.;
        p.orientation_back=corrected;p.orientation_quarter_turns=corrected?3:0;
        const V z=top?scale(axis,side?-1.:1.):scale(normal,flipped?-1.:1.);
        const V y=top?scale(normal,flipped?-1.:1.):scale(axis,side?-1.:1.);
        const V x=cross(y,z),position=add(center,axis,13.);
        for(double degrees:{0.,30.,90.,-45.,180.,450.,-720.,17.}) {
            p.references[angle_index].offset=degrees+90.;
            require(document::resolve_placement(p,geometry),"Axis angle failed to resolve");
            close({p.x,p.y,p.z},position,"Axis angle moved the origin");
            for(V unit:{V{1,0,0},V{0,1,0},V{0,0,1}}) {
                auto local=euler(unit,{p.rotation_offset_x,p.rotation_offset_y,p.rotation_offset_z});
                local=rotate(local,{0,0,1},p.orientation_quarter_turns*90.);
                if(p.orientation_back)local=rotate(local,{1,0,0},180.);
                const auto expected=rotate(add(add(scale(x,local.x),y,local.y),z,local.z),axis,degrees);
                close(euler(unit,{p.rotation_x,p.rotation_y,p.rotation_z}),expected,"Axis frame/correction equation failed");
            }
            require(document::point_constraint_remaining_dof(p.references,geometry,position)==0,"Axis angle position DOF wrong");
            require(document::orientation_constraint_remaining_dof(p.references,geometry,true,position)==0,"Axis angle orientation DOF wrong");
            const auto measured=document::measure_placement_frame_angle(p.references[angle_index],p.references,geometry,p);
            require(measured.has_value(),"Axis angle measurement missing");
            near(std::remainder(*measured-p.references[angle_index].offset,360.),0.,"Frame angle measurement lost corrections/side");
            auto reopened=nlohmann::json(p).get<document::Placement>();
            require(reopened==p&&document::resolve_placement(reopened,geometry),"Axis angle persistence failed");
            close({reopened.rotation_x,reopened.rotation_y,reopened.rotation_z},{p.rotation_x,p.rotation_y,p.rotation_z},"Axis angle reopen changed frame");
            const auto dimensions=document::container_placement_dimensions("target",p,geometry);
            const auto dimension=std::ranges::find_if(dimensions,[&](const auto& d){return d.reference.semantic_key=="parameter:placement:reference_offset:"+std::to_string(angle_index);});
            require(dimension!=dimensions.end()&&dimension->kind==kernel::ViewerDimensionKind::Angular,"Axis angle dimension missing");
            near(dimension->value,degrees,"Axis angle dimension changed value");
            for(auto kind:{document::ConstructionKind::Point,document::ConstructionKind::Axis,document::ConstructionKind::Plane}) {
                auto object=document::PartDocument::create_construction(kind);
                object.definition=document::ConstructionDefinition::PointReference;object.references=p.references;
                object.rotation_offset_x=p.rotation_offset_x;object.rotation_offset_y=p.rotation_offset_y;object.rotation_offset_z=p.rotation_offset_z;
                object.orientation_back=p.orientation_back;object.orientation_quarter_turns=p.orientation_quarter_turns;
                require(document::resolve_construction(object,geometry),"Construction axis angle failed");
                close(object.origin,position,"Construction axis angle moved origin");
                for(V unit:{V{1,0,0},V{0,1,0},V{0,0,1}})
                    close(euler(unit,object.rotation),euler(unit,{p.rotation_x,p.rotation_y,p.rotation_z}),"Construction and container frames differ");
            }
            ++cases;
        }
        const auto valid=p;
        auto free=p;free.references.erase(std::ranges::find_if(free.references,[](const auto& ref){return ref.owner_id=="stop";}));
        free.x+=axis.x*7.;free.y+=axis.y*7.;free.z+=axis.z*7.;
        require(document::resolve_placement(free,geometry),"Axis angle blocked free axial travel");
        close({free.x,free.y,free.z},add(position,axis,7.),"Axis angle discarded axial travel");
        require(document::point_constraint_remaining_dof(free.references,geometry,{free.x,free.y,free.z})==1,"Axis angle consumed axial DOF");
        for(int failure:{0,1,2}) {
            auto bad=geometry;
            if(failure==0)bad.triangle_references.erase(std::ranges::find_if(bad.triangle_references,[](const auto& ref){return ref.owner_id=="zero";}));
            if(failure==1) {auto parallel=std::make_shared<kernel::SurfaceGeometry>(*zero);parallel->axis=axis;
                std::ranges::find_if(bad.triangle_references,[](const auto& ref){return ref.owner_id=="zero";})->surface=parallel;}
            if(failure==2){bad.axes.clear();
                const auto removed=std::ranges::remove_if(bad.triangle_references,[](const auto& ref){return ref.owner_id=="source";});
                bad.triangle_references.erase(removed.begin(),removed.end());}
            auto broken=valid;require(!document::resolve_placement(broken,bad),"Broken axis angle was accepted");
            close({broken.x,broken.y,broken.z},position,"Lost axis angle moved origin");
            close({broken.rotation_x,broken.rotation_y,broken.rotation_z},{valid.rotation_x,valid.rotation_y,valid.rotation_z},"Lost axis angle changed last frame");
        }
    }
    std::cout<<"Axis angle: "<<cases<<" independent frame, correction, construction and persistence cases passed\n";
}

void axis_angle_widget() {
    auto cylinder=std::make_shared<kernel::SurfaceGeometry>();cylinder->kind=kernel::SurfaceGeometry::Kind::Cylinder;
    cylinder->axis={0,0,1};cylinder->radial={1,0,0};cylinder->radius=10.;
    auto zero=std::make_shared<kernel::SurfaceGeometry>();zero->kind=kernel::SurfaceGeometry::Kind::Plane;zero->axis={1,0,0};zero->radial={0,1,0};
    auto replacement=std::make_shared<kernel::SurfaceGeometry>(*zero);replacement->axis={0,1,0};replacement->radial={1,0,0};
    auto stop=std::make_shared<kernel::SurfaceGeometry>(*zero);stop->axis={0,0,1};
    kernel::ViewerReferenceGeometry geometry;
    geometry.triangle_references={{"cylinder","face",{},cylinder},{"zero","plane",{},zero},{"replacement","plane",{},replacement},{"stop","plane",{},stop}};
    auto c=plane("cylinder");c.semantic_key="face";c.use_axis=true;c.supports_offset=false;c.orientation_drives_rotation=true;c.orientation_role="front";
    auto s=plane("stop");s.offset=12.;s.orientation_role="position_only";
    auto a=plane("zero");a.orientation_only=true;a.supports_offset=false;a.orientation_drives_rotation=true;a.orientation_role="direction";
    document::Placement resolved;resolved.references={c,s,a};resolved.rotation_offset_x=13.;resolved.rotation_offset_y=-17.;resolved.rotation_offset_z=23.;
    require(document::resolve_placement(resolved,geometry),"Direction fixture failed");
    QWidget owner;auto* layout=new QVBoxLayout(&owner);ui::ContainerPlacementSection section(&owner,layout,true);
    section.set_surface_resolver([&](const auto& ref){return document::placement_surface(ref,geometry);});
    section.set_branch_geometry_resolver([&]() -> const auto& {return geometry;});
    section.initialize_from_references(resolved.references,{});section.initialize_numeric_values(resolved);
    section.set_remaining_translation_dof(0);section.set_remaining_rotation_dof(0);
    section.set_changed_callback([&] {
        auto pending=section.numeric_placement();pending.references=section.combined_references(3);kernel::Vec3 base;bool driven{};
        require(document::resolve_placement(pending,geometry,&base,&driven),"Axis angle widget edit failed");resolved=pending;
        section.set_orientation_base_rotation(base,driven);section.set_resolved_rotation({pending.rotation_x,pending.rotation_y,pending.rotation_z});
        section.set_rotation_constraint_state(document::orientation_constraint_state(pending.references,geometry,true,{pending.x,pending.y,pending.z}));
        section.set_translation_constraint_state(document::point_constraint_state(pending.references,geometry,{pending.x,pending.y,pending.z}),{pending.x,pending.y,pending.z});
    });
    const auto type=[&]{return qobject_cast<QComboBox*>(section.reference_table()->cellWidget(2,2));};
    const auto field=[&]{return qobject_cast<QDoubleSpinBox*>(section.reference_table()->cellWidget(2,3));};
    require(type()&&type()->findData(2)>=0,"Direction row does not offer Angle for an axis");
    const auto before=resolved;type()->setCurrentIndex(type()->findData(2));
    near(resolved.rotation_x,before.rotation_x,"Direction to Angle jumped RX");near(resolved.rotation_y,before.rotation_y,"Direction to Angle jumped RY");near(resolved.rotation_z,before.rotation_z,"Direction to Angle jumped RZ");
    for(double value:{30.,-45.,450.,90.}) {
        field()->setValue(value);near(resolved.x,0.,"Axis angle widget moved X");near(resolved.y,0.,"Axis angle widget moved Y");near(resolved.z,12.,"Axis angle widget moved Z");
        near(resolved.references[2].offset,value+90.,"Axis angle field conversion failed");
        near(resolved.rotation_offset_x,13.,"Axis angle changed correction");
    }
    field()->findChild<QToolButton*>("numericValueLockButton")->click();
    const auto fixed=resolved;
    auto next=section.prepare_reference(2,plane("replacement"));
    require(next.use_angle&&next.offset_locked,"Locked axis-angle replacement lost its mode or lock");
    near(std::remainder(next.offset-fixed.references[2].offset,360.),-90.,"Locked axis-angle replacement did not measure the changed zero plane");
    require(section.set_reference(2,next,QStringLiteral("Replacement plane"),nullptr),"Axis angle plane replacement failed");
    near(resolved.rotation_x,fixed.rotation_x,"Locked axis angle replacement jumped RX");near(resolved.rotation_y,fixed.rotation_y,"Locked axis angle replacement jumped RY");near(resolved.rotation_z,fixed.rotation_z,"Locked axis angle replacement jumped RZ");
    require(field()->isReadOnly(),"Axis angle lock ignored");
    field()->findChild<QToolButton*>("numericValueLockButton")->click();field()->setValue(0.);
    type()->setCurrentIndex(type()->findData(3));
    require(!section.references()[2].use_angle&&section.references()[2].orientation_only,"Angle to Direction changed row contract");
    std::cout<<"Axis angle widget: Direction conversion, corrections, repeated edits and locked plane replacement passed\n";
}
