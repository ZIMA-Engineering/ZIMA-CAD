// Independent six-axis pose acceptance and real native wrist inspection.
void pose_matrix() {
    mechanisms::TransmissionDefinition d;d.independent_inputs=true;
    for(int i=0;i<7;++i)d.bodies.push_back({std::to_string(i),{},i==0});
    const std::array<kernel::Vec3,6> centers{{{0,0,0},{0,0,100},{150,0,100},{260,0,100},{260,0,100},{260,0,100}}};
    const std::array<kernel::Vec3,6> axes{{{0,0,1},{0,1,0},{0,1,0},{1,0,0},{0,1,0},{1,0,0}}};
    for(std::size_t i=0;i<6;++i)d.joints.push_back({std::to_string(i),mechanisms::JointKind::Revolute,i,i+1,centers[i],axes[i]});
    mechanisms::TransmissionMechanism m(d);
    const kernel::RigidTransform local{kernel::inertia_frame({13,-21,17}),{320,4,8}};
    std::vector<double> timings;
    for(int sequence=0;sequence<4;++sequence) {
        m.reset();for(std::size_t i=0;i<6;++i)check(m.move_joint(i,.25*std::sin(i+sequence*.3)).valid(),"Pose seed failed");
        for(int step=0;step<40;++step) {
            const auto saved=m.capture_pose();
            for(std::size_t i=0;i<6;++i)check(m.move_joint(i,m.coordinate(i)+.004*std::sin(i+step*.13)).valid(),"Pose reference FK failed");
            const auto target=m.poses()[6]*local;
            check(m.restore_pose(saved),"Pose seed restoration failed");
            const auto start=std::chrono::steady_clock::now();const auto result=m.move_frame(6,local,target);
            timings.push_back(std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count());
            if(!result.valid())std::cerr<<"Pose residual p="<<result.position_error<<" a="<<result.angle_error<<" iterations="<<result.iterations<<std::endl;
            check(result.valid(),"Six-axis pose IK rejected reachable target");
            const auto actual=m.poses()[6]*local;near(actual.translation,target.translation);
            for(auto axis:axes)near(actual.direction(axis),target.direction(axis));
        }
        const auto accepted=m.poses();auto impossible=m.poses()[6]*local;impossible.translation.x+=10000;
        check(!m.move_frame(6,local,impossible).valid()&&m.poses()==accepted,"Unreachable pose changed accepted state");
    }
    // Closed ellipse in an inclined frame. Prescribe the tracked point and
    // both orientation planes independently of the joint coordinates.
    // The target orientation changes despite the fixed offset to the wrist.
    m.reset();
    const std::array<double,6> start{.25,-.46,.82,.27,-.55,.45};
    for(std::size_t i=0;i<6;++i)check(m.move_joint(i,start[i]).valid(),"Ellipse seed failed");
    const auto base=m.poses()[6]*local;
    const kernel::RigidTransform plane{kernel::inertia_frame({18,9,-25}),base.translation};
    for(int direction:{1,-1}) {
        for(int i=1;i<=360;++i) {
            const double a=direction*i*std::numbers::pi/180.;
            const auto target_position=plane.point({6*(std::cos(a)-1),4*std::sin(a),0});
            const kernel::RigidTransform tilt{kernel::inertia_frame({2*std::sin(a),0,1-std::cos(a)}),{}};
            const kernel::RigidTransform target{(base*tilt).rotation,target_position};
            std::array<double,6> previous;
            for(std::size_t j=0;j<6;++j)previous[j]=m.coordinate(j);
            check(m.move_frame(6,local,target).valid(),"Closed oriented tool path rejected");
            const auto actual=m.poses()[6]*local;
            near(actual.translation,target_position);
            near(actual.direction({0,0,1}),target.direction({0,0,1}));
            near(actual.direction({0,1,0}),target.direction({0,1,0}));
            for(std::size_t j=0;j<6;++j)
                check(std::abs(m.coordinate(j)-previous[j])<.05,"Unexpected joint jump on ellipse");
        }
        for(std::size_t j=0;j<6;++j)
            check(std::abs(m.coordinate(j)-start[j])<1e-8,"Closed tool path changed solution branch");
    }
    std::cout<<"Oriented tool ellipse: 720 poses in both directions, offset frame and branch verified\n";
    std::ranges::sort(timings);
    std::cout<<"Six-axis pose: 160 successive reachable frames, independent position/axis equations, transformed tool frame, atomic unreachable target; solver p50_ms="<<timings[timings.size()/2]<<" max_ms="<<timings.back()<<std::endl;
}
void inspect_robot_wrist(const std::filesystem::path& path) {
    const auto doc=AssemblyDocument::load(path);
    for(std::size_t i=4;i<doc.components.size();++i) {
        const auto& c=doc.components[i];std::cout<<"PART "<<i+1<<" "<<c.name<<" placement "<<c.placement.x<<","<<c.placement.y<<","<<c.placement.z<<" rot "<<c.placement.rotation_x<<","<<c.placement.rotation_y<<","<<c.placement.rotation_z<<std::endl;
        std::set<std::pair<std::string,std::string>> seen;
        const auto& refs=c.calculated_source->mesh.original_references;
        for(const auto& f:refs.triangle_references) {
            if(!seen.insert({f.owner_id,f.semantic_key}).second)continue;
            const auto s=f.surface?f.surface:f.contour_surface;if(!s)continue;
            if(s->kind!=kernel::SurfaceGeometry::Kind::Plane&&s->kind!=kernel::SurfaceGeometry::Kind::Cylinder)continue;
            std::cout<<" face "<<f.owner_id<<" "<<f.semantic_key<<" kind="<<int(s->kind)<<" o="<<s->origin.x<<","<<s->origin.y<<","<<s->origin.z<<" a="<<s->axis.x<<","<<s->axis.y<<","<<s->axis.z<<" r="<<s->radius<<" area="<<f.measured_area.value_or(0)<<std::endl;
        }
        for(const auto& a:refs.axes)std::cout<<" axis "<<a.reference.owner_id<<" "<<a.reference.semantic_key<<" p="<<a.point.x<<","<<a.point.y<<","<<a.point.z<<" d="<<a.direction.x<<","<<a.direction.y<<","<<a.direction.z<<std::endl;
    }
}
void complete_robot_wrist(const std::filesystem::path& input,const std::filesystem::path& output) {
    check(!std::filesystem::exists(output),"Wrist output must be new");
    auto doc=AssemblyDocument::load(input);check(doc.components.size()==7&&doc.mechanisms.size()==1,"Expected complete GP10");
    const auto original=doc.serialized();
    const auto ref=[&](std::size_t part,const char* key,MateReferenceKind kind) {
        const auto& c=doc.components[part];std::string owner=c.source_document_id+":origin";
        if(std::string_view(key).starts_with("step:")) {
            const auto& faces=c.calculated_source->mesh.original_references.triangle_references;
            const auto found=std::ranges::find(faces,key,&kernel::FaceReference::semantic_key);
            check(found!=faces.end(),"Exact wrist face missing");owner=found->owner_id;
        }
        return MateReference{kind,InstancePath{}.child(c.occurrence_id),owner,key};
    };
    auto& wrist=doc.components[5];auto& tool=doc.components[6];
    wrist.placement_references={
        {MateKind::AxisCoincident,ref(5,"step:face:#210701",MateReferenceKind::CylinderFace),ref(4,"step:face:#159570",MateReferenceKind::CylinderFace)},
        {MateKind::PlaneCoincident,ref(5,"origin:plane:xy",MateReferenceKind::Face),ref(4,"origin:plane:xy",MateReferenceKind::Face)},
        {MateKind::PlaneAngle,ref(5,"origin:plane:xz",MateReferenceKind::Face),ref(4,"origin:plane:xz",MateReferenceKind::Face),135.}};
    tool.placement_references={
        {MateKind::AxisCoincident,ref(6,"step:face:#115342",MateReferenceKind::CylinderFace),ref(5,"step:face:#319541",MateReferenceKind::CylinderFace)},
        {MateKind::PlaneCoincident,ref(6,"step:face:#142066",MateReferenceKind::Face),ref(5,"step:face:#364195",MateReferenceKind::Face)}};
    const auto& parent_pose=doc.components[4].placement;
    const kernel::RigidTransform parent_frame{kernel::inertia_frame({parent_pose.rotation_x,parent_pose.rotation_y,parent_pose.rotation_z}),{parent_pose.x,parent_pose.y,parent_pose.z}};
    kernel::RigidTransform seating{kernel::inertia_frame({0,0,135}),{}};
    const auto source_center=seating.direction({-570,910,0});
    seating.translation={-.5-source_center.x,399.5-source_center.y,-source_center.z};
    const auto initial=parent_frame*seating;
    const auto& r=initial.rotation;const double degrees=180./std::numbers::pi;
    wrist.placement={initial.translation.x,initial.translation.y,initial.translation.z,
        std::atan2(r[7],r[8])*degrees,std::asin(std::clamp(-r[6],-1.,1.))*degrees,std::atan2(r[3],r[0])*degrees};
    tool.placement=wrist.placement;
    auto& seat_row=tool.placement_references.back();
    const auto seat_a=doc.resolve_plane(seat_row.component_reference),seat_b=doc.resolve_plane(seat_row.target_reference);
    check(seat_a.status==MateStatus::Valid&&seat_b.status==MateStatus::Valid,"Tool seat plane missing");
    const auto na=seat_a.plane.normal,nb=seat_b.plane.normal;
    seat_row.flip=na.x*nb.x+na.y*nb.y+na.z*nb.z<0;
    const auto angle=doc.measure_placement_reference(wrist.placement_references.back());
    check(angle.has_value(),"Wrist construction angle missing");wrist.placement_references.back().offset=*angle;
    // Keep already authored construction poses exact while solving only the two
    // explicitly requested new attachments through the ordinary native solver.
    std::array<bool,5> grounded;for(int i=0;i<5;++i){grounded[i]=doc.components[i].grounded;doc.components[i].grounded=true;}
    doc.calculate_placement_references();for(int i=0;i<5;++i)doc.components[i].grounded=grounded[i];
    for(int i=5;i<7;++i)for(const auto& row:doc.components[i].placement_references) {
        if(row.mate_type==MateKind::AxisCoincident) {
            const auto a=doc.resolve_axis(row.component_reference),b=doc.resolve_axis(row.target_reference);
            check(a.status==MateStatus::Valid&&b.status==MateStatus::Valid,"Wrist axis missing");
            const kernel::Vec3 delta{a.axis.point.x-b.axis.point.x,a.axis.point.y-b.axis.point.y,a.axis.point.z-b.axis.point.z};
            near(kernel::Vec3{delta.y*b.axis.direction.z-delta.z*b.axis.direction.y,delta.z*b.axis.direction.x-delta.x*b.axis.direction.z,delta.x*b.axis.direction.y-delta.y*b.axis.direction.x},{});
            continue;
        }
        const auto measured=doc.measure_placement_reference(row);
        check(measured&&std::abs(*measured-row.offset)<1e-6,"Wrist native placement equation failed");
    }
    check(doc.constructions.size()==1&&doc.constructions.front().kind==document::ConstructionKind::Point,"Expected existing end grip");
    auto& point=doc.constructions.front();point.references.clear();
    for(int axis=0;axis<3;++axis)point.references.push_back({InstancePath{}.child(tool.occurrence_id).encoded(),tool.source_document_id+":origin",
        axis==0?"origin:plane:yz":axis==1?"origin:plane:xz":"origin:plane:xy",axis==0?-570.:axis==1?813.:0.,true});
    doc.resolve_constructions();check(point.reference_valid,"Tool Point reference failed");
    AssemblySession session(doc);PreparedSpatialMotion motion(session,doc.mechanisms.front().id,{},true);
    check(motion.derived_joints().size()==6,"Wrist did not produce all six native joints");
    doc.mechanisms.front()=motion.derived_definition();
    for(int i=0;i<5;++i)check(doc.serialized()["components"][i]==original["components"][i],"Wrist changed an existing arm component");
    doc.save(output);const auto reopened=AssemblyDocument::load(output);check(reopened.mechanisms==doc.mechanisms&&reopened.constructions==doc.constructions,"Completed robot changed on reopen");
    std::cout<<"GP10 wrist: two exact cylinder/plane attachments, six inferred joints, existing Point ID attached to final tool, original five arm components unchanged, native reopen passed\n";
}
