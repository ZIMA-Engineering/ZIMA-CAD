// Keep evaluated native bindings addressable by stable IDs after save/reopen.
PlanarMechanismDefinition PreparedSpatialMotion::derived_definition() const {
    if(!source_current(*session_)||derived_.empty())fail(MotionPreparationIssue::InvalidDefinition,document_id_);
    const auto& source=session_->document();const auto found=std::ranges::find(source.mechanisms,mechanism_id_,&PlanarMechanismDefinition::id);
    if(found==source.mechanisms.end())fail(MotionPreparationIssue::MissingDefinition,mechanism_id_);
    auto result=*found;result.components.clear();result.joints.clear();result.driven_joint_id.clear();
    for(std::size_t i=0;i<poses_.size();++i)result.components.push_back({poses_[i].occurrence_id,definition().bodies[i].grounded,false});
    for(const auto& item:derived_) {
        MechanismJoint joint;const auto previous=std::ranges::find(found->joints,item.id,&MechanismJoint::id);if(previous!=found->joints.end())joint=*previous;
        joint.id=item.id;joint.kind=item.kind==DerivedJointKind::Revolute?MechanismJointKind::Revolute:item.kind==DerivedJointKind::Prismatic?MechanismJointKind::Prismatic:
            item.kind==DerivedJointKind::Spherical?MechanismJointKind::Spherical:item.kind==DerivedJointKind::Cylindrical?MechanismJointKind::Cylindrical:MechanismJointKind::Fixed;
        joint.references.reset();joint.placement_reference=PlacementReferenceBinding{item.occurrence_id,item.row_id};joint.coordinate_reference.reset();
        const auto& coordinate=definition().joints[item.control_joint];joint.lower=coordinate.lower;joint.upper=coordinate.upper;
        for(const auto& row:source.find_occurrence(item.occurrence_id)->placement_references)if(!row.offset_locked&&
            ((item.kind==DerivedJointKind::Prismatic&&row.mate_type==MateKind::PlaneCoincident&&(row.lower_limit||row.upper_limit))||
             (item.kind!=DerivedJointKind::Prismatic&&row.mate_type==MateKind::PlaneAngle)))
            joint.coordinate_reference=PlacementReferenceBinding{item.occurrence_id,row.id};
        result.joints.push_back(std::move(joint));
    }
    for(const auto& joint:found->joints)if(joint.placement_reference&&!source.find_placement_reference(*joint.placement_reference)&&
        std::ranges::none_of(result.joints,[&](const auto& j){return j.id==joint.id;})) {
        result.joints.push_back(joint);
        for(const auto& member:found->components)if(member.occurrence_id==joint.placement_reference->occurrence_id&&
            std::ranges::none_of(result.components,[&](const auto& m){return m.occurrence_id==member.occurrence_id;}))result.components.push_back(member);
    }
    return result;
}
