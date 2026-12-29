// Disposable topology derived from exact native placement equations. Neither
// the persisted schema nor the shared placement solver is changed by inference.
std::optional<MechanismFollower> PreparedSpatialMotion::prepare_placement_motion(const AssemblyDocument& source,const PlanarMechanismDefinition& authored) {
    if(!authored.couplings.empty()||std::ranges::any_of(authored.flexibility,
        [](const auto& b){return !b.hose_ends;}))fail(MotionPreparationIssue::UnsupportedReference,authored.id);
    std::optional<MechanismFollower> inferred;
    AssemblyDocument geometry=source;
    for(auto& c:geometry.components) {
        c.visible=true;
        std::erase_if(c.placement_references,[](const auto& r){return r.mate_type==MateKind::GearTeeth;});
    }
    AssemblyDocument mobility=geometry;
    for(auto& c:mobility.components)std::erase_if(c.placement_references,[](const auto& r){return !r.offset_locked&&
        (r.mate_type==MateKind::PlaneAngle||(r.mate_type==MateKind::PlaneCoincident&&(r.lower_limit||r.upper_limit)));});
    mechanisms::TransmissionDefinition d;d.independent_inputs=true;d.position_tolerance=linear_tolerance;d.angle_tolerance=angular_tolerance;
    std::map<std::string,std::size_t> members;const auto suppressed=source.effectively_suppressed_occurrences();
    for(const auto& part:geometry.components) {
        const auto anchored=std::ranges::find(authored.components,part.occurrence_id,&MechanismComponent::occurrence_id);
        const bool fixed=part.grounded||(anchored!=authored.components.end()&&anchored->grounded);
        if(suppressed.contains(part.occurrence_id)||(!fixed&&part.placement_references.empty()))continue;
        if(part.source_missing)fail(MotionPreparationIssue::MissingComponent,part.occurrence_id);
        if(!fixed&&!part.value_locks.empty())fail(MotionPreparationIssue::UnreleasedConstraint,part.occurrence_id);
        members.emplace(part.occurrence_id,d.bodies.size());d.bodies.push_back({part.occurrence_id,frame(part.placement),fixed});poses_.emplace_back(part.occurrence_id);
    }
    const auto world=d.bodies.size();d.bodies.push_back({source.document_id+":world",{},true});
    const auto body=[&](const MateReference& r){
        if(r.instance_path.occurrence_ids.empty())return world;
        const auto found=members.find(r.instance_path.occurrence_ids.front());
        if(found==members.end())fail(MotionPreparationIssue::MissingComponent,r.instance_path.occurrence_ids.front());return found->second;
    };
    for(const auto& [id,child]:members) {
        if(d.bodies[child].grounded)continue;
        const auto& part=*geometry.find_occurrence(id);const auto& relaxed=*mobility.find_occurrence(id);
        const ComponentPlacementReference *bearing=nullptr,*point=nullptr,*coordinate=nullptr,*linear=nullptr;
        std::optional<PointSupport> guide;
        for(const auto& row:part.placement_references) {
            if(body(row.component_reference)!=child)fail(MotionPreparationIssue::InvalidDefinition,row.id);
            if(row.mate_type==MateKind::AxisCoincident&&!bearing)bearing=&row;
            if(row.mate_type==MateKind::PointCoincident) {
                if(point_support_pair(row.component_reference.kind,row.target_reference.kind)) {
                    const auto contact=retain_point_support(d,geometry,row,child,body(row.target_reference));
                    if(!guide)guide=contact;
                }else if(!point)point=&row;
            }
            if(row.mate_type==MateKind::PlaneCoincident&&!row.offset_locked&&(row.lower_limit||row.upper_limit)) {
                if(linear)fail(MotionPreparationIssue::UnsupportedReference,row.id);linear=&row;
            }
            if(row.mate_type==MateKind::PlaneAngle&&!row.offset_locked) {
                if(coordinate)fail(MotionPreparationIssue::UnsupportedReference,row.id);coordinate=&row;
            }
        }
        const auto* support=bearing?bearing:point?point:&part.placement_references.front();
        const auto parent=body(support->target_reference);if(parent==child)fail(MotionPreparationIssue::InvalidGrounding,id);
        const int freedom=mobility.component_constraint_state(id).remaining_dof;
        DerivedMotionJoint descriptor;descriptor.id="placement:"+support->id;descriptor.row_id=support->id;descriptor.occurrence_id=id;descriptor.child=child;
        const auto previous=std::ranges::find_if(authored.joints,[&](const auto& j){return j.placement_reference&&j.placement_reference->occurrence_id==id&&j.placement_reference->row_id==support->id;});
        if(previous!=authored.joints.end())descriptor.id=previous->id;
        Vec3 center=d.bodies[child].construction.translation,direction{0,0,1};
        if(bearing) {
            const auto a=geometry.resolve_axis(bearing->component_reference),b=geometry.resolve_axis(bearing->target_reference);
            if(a.status!=MateStatus::Valid||b.status!=MateStatus::Valid)fail(MotionPreparationIssue::MissingReference,bearing->id);
            direction=unit(b.axis.direction,bearing->id);center=a.axis.point;
            if(bearing->offset!=0||bearing->lower_limit||bearing->upper_limit||norm(cross(unit(a.axis.direction,id),direction))>angular_tolerance||
                norm(cross(sub(a.axis.point,b.axis.point),direction))>linear_tolerance)fail(MotionPreparationIssue::InvalidFrame,bearing->id);
            const auto at=std::ranges::find(relaxed.placement_references,bearing->id,&ComponentPlacementReference::id);
            const bool rotates=mobility.component_axis_rotation(id,std::size_t(at-relaxed.placement_references.begin()),.5).has_value();
            const auto allows_slide=[&](double sign) {
                const auto probe=scale(direction,sign*(guide?1.e-4:1.));
                return norm(sub(mobility.component_drag_translation(id,probe),probe))<linear_tolerance;
            };
            const bool slides=allows_slide(1.)||(guide&&allows_slide(-1.));
            if(freedom==0)descriptor.kind=DerivedJointKind::Fixed;
            else if(freedom==1&&rotates)descriptor.kind=DerivedJointKind::Revolute;
            else if(freedom==1&&slides)descriptor.kind=DerivedJointKind::Prismatic;
            else if(freedom==2&&rotates&&slides)descriptor.kind=DerivedJointKind::Cylindrical;
            else fail(MotionPreparationIssue::UnsupportedReference,bearing->id);
        }else if(point) {
            const auto a=geometry.resolve_point(point->component_reference),b=geometry.resolve_point(point->target_reference);
            if(a.status!=MateStatus::Valid||b.status!=MateStatus::Valid)fail(MotionPreparationIssue::MissingReference,point->id);
            if(point->offset!=0||point->lower_limit||point->upper_limit||norm(sub(a.point,b.point))>linear_tolerance)fail(MotionPreparationIssue::InvalidFrame,point->id);
            center=a.point;
            if(freedom==3)descriptor.kind=DerivedJointKind::Spherical;
            else if(freedom==0)descriptor.kind=DerivedJointKind::Fixed;
            else fail(MotionPreparationIssue::UnsupportedReference,point->id);
        }else if(guide&&freedom==(guide->planar?5:4)) {
            // A ball joint on a translating base, with one or two independent
            // slides. Persist the original placement binding for regeneration.
            center=guide->point;
            descriptor.kind=DerivedJointKind::Spherical;
        }else if(guide&&freedom==1&&!guide->planar) {
            center=guide->point;direction=guide->direction;
            const auto slide=mobility.component_drag_translation(id,scale(direction,1.e-4));
            const auto back=mobility.component_drag_translation(id,scale(direction,-1.e-4));
            if(std::max(norm(slide),norm(back))<1.e-5)fail(MotionPreparationIssue::UnsupportedReference,id);
            descriptor.kind=DerivedJointKind::Prismatic;
        }else if(freedom==0)descriptor.kind=DerivedJointKind::Fixed;
        else fail(MotionPreparationIssue::UnsupportedReference,id);
        if(descriptor.kind==DerivedJointKind::Spherical&&(coordinate||linear))fail(MotionPreparationIssue::UnsupportedReference,id);
        // A world plane parallel to a bearing locates its axial construction
        // datum. Motion carries this offset with the bearing's parent frame.
        // Other cross-link constraints are never silently released.
        for(const auto& row:part.placement_references) {
            const auto target=body(row.target_reference);
            if(row.mate_type==MateKind::PointCoincident&&point_support_pair(row.component_reference.kind,row.target_reference.kind))continue;
            if(target!=parent&&!(d.bodies[target].grounded&&d.bodies[parent].grounded)) {
                if(target!=world||!bearing||row.mate_type!=MateKind::PlaneCoincident||row.lower_limit||row.upper_limit)fail(MotionPreparationIssue::UnreleasedConstraint,row.id);
                const auto p=geometry.resolve_plane(row.target_reference);
                if(p.status!=MateStatus::Valid||norm(cross(unit(p.plane.normal,row.id),direction))>angular_tolerance)fail(MotionPreparationIssue::UnreleasedConstraint,row.id);
            }
            if(row.mate_type==MateKind::PlaneCoincident||row.mate_type==MateKind::PlaneAngle) {
                const auto measured=geometry.measure_placement_reference(row);
                if(!measured||!std::isfinite(*measured))fail(MotionPreparationIssue::MissingReference,row.id);
                const auto error=row.mate_type==MateKind::PlaneAngle?std::remainder(*measured-row.offset,360.):*measured-row.offset;
                if(std::abs(error)>1e-7)fail(MotionPreparationIssue::BranchMismatch,row.id);
            }else if(row.mate_type==MateKind::PointCoincident) {
                const auto a=geometry.resolve_point(row.component_reference),b=geometry.resolve_point(row.target_reference);
                if(a.status!=MateStatus::Valid||b.status!=MateStatus::Valid)fail(MotionPreparationIssue::MissingReference,row.id);
                if(row.offset!=0||row.lower_limit||row.upper_limit||norm(sub(a.point,b.point))>linear_tolerance)fail(MotionPreparationIssue::UnsupportedReference,row.id);
                if(descriptor.kind==DerivedJointKind::Spherical&&norm(sub(a.point,center))>linear_tolerance)fail(MotionPreparationIssue::UnsupportedReference,row.id);
            }else if(row.mate_type==MateKind::AxisCoincident) {
                const auto a=geometry.resolve_axis(row.component_reference),b=geometry.resolve_axis(row.target_reference);
                if(a.status!=MateStatus::Valid||b.status!=MateStatus::Valid)fail(MotionPreparationIssue::MissingReference,row.id);
                if(row.offset!=0||row.lower_limit||row.upper_limit||norm(cross(unit(a.axis.direction,id),unit(b.axis.direction,id)))>angular_tolerance||
                    norm(cross(sub(a.axis.point,b.axis.point),unit(b.axis.direction,id)))>linear_tolerance)fail(MotionPreparationIssue::InvalidFrame,row.id);
            }else fail(MotionPreparationIssue::UnsupportedReference,row.id);
        }
        Vec3 linear_direction=direction;
        if(linear) {
            const auto plane=geometry.resolve_plane(linear->target_reference),moving=geometry.resolve_plane(linear->component_reference);
            if(plane.status!=MateStatus::Valid||moving.status!=MateStatus::Valid)fail(MotionPreparationIssue::MissingReference,linear->id);
            linear_direction=scale(unit(plane.plane.normal,linear->id),linear->flip?-1.:1.);
            if(!bearing||norm(cross(linear_direction,direction))>angular_tolerance||norm(sub(linear_direction,unit(moving.plane.normal,id)))>angular_tolerance)
                fail(MotionPreparationIssue::UnsupportedReference,linear->id);
        }
        const auto append=[&](std::size_t a,std::size_t b,Vec3 axis,mechanisms::JointKind kind,bool fixed,std::string suffix){
            mechanisms::TransmissionJoint j;j.id=descriptor.id+suffix;j.parent=a;j.child=b;j.kind=kind;j.fixed=fixed;
            const auto inverse=d.bodies[a].construction.inverse();j.point=inverse.point(center);j.direction=inverse.direction(axis);
            descriptor.coordinates.push_back(d.joints.size());d.joints.push_back(j);
            if(linear&&kind==mechanisms::JointKind::Prismatic){auto& slide=d.joints.back();slide.construction_coordinate=linear->offset;slide.lower=linear->lower_limit;slide.upper=linear->upper_limit;}
        };
        if(descriptor.kind==DerivedJointKind::Spherical) {
            auto a=parent;
            // A part pinned to a native Assembly Point on a whole route can
            // translate along that route while retaining its rotations. Keep
            // the construction mate and its station untouched. Additional
            // placement equations must not be silently released.
            if(!authored.follower&&point&&parent==world&&part.placement_references.size()==1) {
                for(const auto& target:source.constructions) {
                    const auto& id=point->target_reference.owner_id;
                    if(target.kind!=document::ConstructionKind::Point||
                            (target.id!=id&&target.entity_id!=id&&target.container_origin.id!=id))continue;
                    if(target.references.empty())break;
                    const auto& ref=target.references.front();
                    if(ref.orientation_only||!ref.instance_path.empty()||
                            !ref.semantic_key.starts_with(kernel::placement_route_prefix))break;
                    if(target.suppressed||!target.reference_valid)fail(MotionPreparationIssue::MissingReference,target.id);
                    if(inferred)fail(MotionPreparationIssue::UnsupportedReference,target.id);
                    inferred=MechanismFollower{target.id,ref.owner_id,ref.semantic_key};
                    if(ref.semantic_key==kernel::placement_route_key("curve:segment:")) {
                        const auto route=std::ranges::find(source.constructions,ref.owner_id,&document::ConstructionObject::entity_id);
                        if(route==source.constructions.end())fail(MotionPreparationIssue::MissingReference,ref.owner_id);
                        inferred->curve_id=route->id;inferred->sketch_entity_id.clear();
                    }
                    auto& guide=follower_.emplace();guide.body=child;
                    guide.local=d.bodies[child].construction.inverse_point(center);
                    for(int i=0;i<3;++i) {
                        const auto b=d.bodies.size();
                        d.bodies.push_back({descriptor.id+":guide"+std::to_string(i),d.bodies[child].construction,false});
                        const auto axis=i==0?Vec3{1,0,0}:i==1?Vec3{0,1,0}:Vec3{0,0,1};
                        append(a,b,axis,mechanisms::JointKind::Prismatic,false,":guide"+std::to_string(i));
                        // Internal coordinates are never independent UI controls.
                        descriptor.coordinates.pop_back();
                        a=b;
                    }
                    break;
                }
            }
            const auto slides=[&](bool after) {
                if(!guide||point||guide->inverse!=after)return;
                const auto n=guide->direction;
                const auto u=guide->planar?unit(cross(n,std::abs(n.z)<.9?Vec3{0,0,1}:Vec3{0,1,0}),id):n;
                const auto count=guide->planar?2:1;
                for(int k=0;k<count;++k) {
                    const bool last=after&&k+1==count;
                    const auto b=last?child:d.bodies.size();
                    if(!last)d.bodies.push_back({descriptor.id+":contact"+std::to_string(k),d.bodies[child].construction,false});
                    const auto axis=k?cross(n,u):u;
                    append(a,b,axis,mechanisms::JointKind::Prismatic,false,":contact"+std::to_string(k));
                    if(guide->segment_length) {
                        auto& j=d.joints.back();
                        const auto t=dot(sub(center,guide->origin),n);
                        j.lower=after?t-*guide->segment_length:-t;
                        j.upper=after?t:*guide->segment_length-t;
                        j.lower=std::min(*j.lower,0.);j.upper=std::max(*j.upper,0.);
                    }
                    descriptor.coordinates.pop_back();
                    a=b;
                }
            };
            slides(false);
            for(int i=0;i<3;++i) {
                const bool last=i==2&&!(guide&&!point&&guide->inverse);
                const auto b=last?child:d.bodies.size();if(!last)d.bodies.push_back({descriptor.id+":frame"+std::to_string(i),d.bodies[child].construction,false});
                const auto axis=d.bodies[parent].construction.direction(i==0?Vec3{1,0,0}:i==1?Vec3{0,1,0}:Vec3{0,0,1});
                append(a,b,axis,mechanisms::JointKind::Revolute,false,i==2?"":":"+std::to_string(i));a=b;
            }
            slides(true);
        }else {
            auto a=parent;
            if(descriptor.kind==DerivedJointKind::Cylindrical) {
                const auto b=d.bodies.size();d.bodies.push_back({descriptor.id+":slide",d.bodies[child].construction,false});
                append(a,b,linear_direction,mechanisms::JointKind::Prismatic,false,":slide");a=b;
            }
            if(coordinate) {
                if(descriptor.kind!=DerivedJointKind::Revolute&&descriptor.kind!=DerivedJointKind::Cylindrical)fail(MotionPreparationIssue::UnsupportedReference,coordinate->id);
                const auto positive=unit(geometry.placement_reference_angle_axis(*coordinate),coordinate->id);
                if(norm(cross(positive,direction))>angular_tolerance)fail(MotionPreparationIssue::InvalidFrame,coordinate->id);
                if(dot(positive,direction)<0)direction=scale(direction,-1.);
            }
            append(a,child,descriptor.kind==DerivedJointKind::Prismatic?linear_direction:direction,descriptor.kind==DerivedJointKind::Prismatic?mechanisms::JointKind::Prismatic:mechanisms::JointKind::Revolute,descriptor.kind==DerivedJointKind::Fixed,"");
            if(coordinate) {
                auto& j=d.joints.back();const double factor=std::numbers::pi/180.;j.construction_coordinate=coordinate->offset*factor;
                if(coordinate->lower_limit)j.lower=*coordinate->lower_limit*factor;if(coordinate->upper_limit)j.upper=*coordinate->upper_limit*factor;
            }
        }
        descriptor.control_joint=d.joints.size()-1;derived_.push_back(std::move(descriptor));
    }
    d.driven_joint=std::size_t(std::ranges::find_if(d.joints,[](const auto& j){return !j.fixed;})-d.joints.begin());
    if(d.driven_joint==d.joints.size())fail(MotionPreparationIssue::InvalidDefinition,authored.id);
    try {mechanism_=std::make_unique<mechanisms::TransmissionMechanism>(std::move(d));}
    catch(const std::exception&){fail(MotionPreparationIssue::InvalidGrounding,authored.id);}
    return inferred;
}
