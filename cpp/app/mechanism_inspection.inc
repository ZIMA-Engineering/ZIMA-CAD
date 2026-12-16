// Included by workspace/toolbars.cpp. Inspection consumes current native frames
// and the existing motion publication; it never prepares or commits a mechanism.
QString AssemblyWorkspaceWindow::mechanism_reference_hover_label(const viewer::ViewerCandidate& offered) const {
    const auto candidate=placement_reference_source_candidate(offered);
    const auto* displayed=workspace_.open_assembly(workspace_.displayed_document_id());
    const QStringList cache_key{QString::number(viewer_->base_mesh_revision()),
        QString::number(displayed?displayed->session.data_generation():0),tr("Osa"),
        QString::fromStdString(candidate.owner_id),QString::fromStdString(candidate.semantic_key),QString::fromStdString(candidate.instance_path)};
    if(viewer_->property("mechanismHoverKey").toStringList()==cache_key)
        return viewer_->property("mechanismHoverLabel").toString();
    auto entity=reference_display_label(kernel::EdgeReference{candidate.owner_id,candidate.semantic_key,candidate.instance_path},viewer_->mesh().original_references);
    if(candidate.semantic_key.starts_with("origin:axis:"))entity=tr("Osa")+QStringLiteral(" ")+QString::fromStdString(candidate.semantic_key.substr(12)).toUpper();
    if(candidate.semantic_key.starts_with("origin:plane:"))entity=tr("Rovina")+QStringLiteral(" ")+QString::fromStdString(candidate.semantic_key.substr(13)).toUpper();
    const auto* top=workspace_.open_assembly(workspace_.displayed_document_id());if(!top)return entity.value_or(QString{});
    QString name=QString::fromStdString(top->session.document().name);
    if(!candidate.instance_path.empty())try {
        if(const auto address=workspace_.resolve_occurrence(workspace_.displayed_document_id(),assembly::InstancePath::decode(candidate.instance_path)))
            if(const auto* owner=workspace_.open_assembly(address->owner_assembly_document_id))
                if(const auto* part=owner->session.document().find_occurrence(address->occurrence_id))name=QString::fromStdString(part->name);
    }catch(const std::invalid_argument&){}
    const auto label=entity?name+QStringLiteral(" — ")+*entity:name;
    viewer_->setProperty("mechanismHoverKey",cache_key);viewer_->setProperty("mechanismHoverLabel",label);
    return label;
}
void AssemblyWorkspaceWindow::refresh_mechanism_motion_tree() {
    const auto* motion=MechanismMotionController::find(this);if(!motion||!motion->active()||motion->derived_joints().empty())return;
    const QSignalBlocker block(tree_);
    QTreeWidgetItem* parent=nullptr;
    for(QTreeWidgetItemIterator it(tree_);*it;++it)if((*it)->data(0,Qt::UserRole+3)=="mechanism-definition"&&
        (*it)->data(0,Qt::UserRole).toString().toStdString()==motion->mechanism_id()){parent=*it;break;}
    if(!parent)return;
    for(int i=parent->childCount()-1;i>=0;--i) {
        const auto role=parent->child(i)->data(0,Qt::UserRole+3);
        if(role!="mechanism-anchor"&&role!="mechanism-motor"&&role!="assembly-construction")delete parent->takeChild(i);
    }
    const auto add=[&](const std::string& id,const QString& name,const char* icon,const char* role){
        auto* item=new QTreeWidgetItem(parent,{name});item->setData(0,Qt::UserRole,QString::fromStdString(id));
        for(int key:{Qt::UserRole+1,Qt::UserRole+2})item->setData(0,key,parent->data(0,key));
        item->setData(0,Qt::UserRole+3,role);item->setData(0,Qt::UserRole+4,QString::fromStdString(motion->mechanism_id()));item->setIcon(0,resource_icon(icon));
        item->setData(0,Qt::UserRole+5,true);
    };
    const auto& document=workspace_.open_assembly(workspace_.active_document_id())->session.document();
    for(const auto& joint:motion->derived_joints()) {
        using K=assembly::DerivedJointKind;
        const auto label=joint.kind==K::Spherical?tr("Spherical joint"):joint.kind==K::Cylindrical?tr("Cylindrical joint"):
            joint.kind==K::Revolute?tr("Revolute joint"):joint.kind==K::Prismatic?tr("Sliding joint"):tr("Rigid connection");
        const auto* part=document.find_occurrence(joint.occurrence_id);
        add(joint.id,label+QStringLiteral(" — ")+QString::fromStdString(part?part->name:joint.occurrence_id),
            joint.kind==K::Spherical?"mechanism-spherical":joint.kind==K::Revolute?"rotation-clockwise":joint.kind==K::Fixed?"assembly":"axis","mechanism-joint");
    }
    // Evaluation may discover additional members without rebuilding the scene.
    // Move their existing native Point rows, retaining reference children and
    // ordinary selection/inspection behavior. Shared members can expose the
    // same Point in more than one mechanism, never duplicate its native data.
    for(const auto& grip:motion->grips())if(grip.attached) {
        QTreeWidgetItem* point=nullptr;
        for(QTreeWidgetItemIterator it(tree_);*it;++it)
            if((*it)->data(0,Qt::UserRole+3)=="assembly-construction"&&
               (*it)->data(0,Qt::UserRole).toString().toStdString()==grip.id&&
               (*it)->data(0,Qt::UserRole+1)==parent->data(0,Qt::UserRole+1)) {
                point=*it;if(point->parent()==parent)break;
            }
        if(!point||point->parent()==parent)continue;
        if(point->parent()->data(0,Qt::UserRole+3)=="mechanism-definition")point=point->clone();
        else point->parent()->takeChild(point->parent()->indexOfChild(point));
        point->setData(0,Qt::UserRole+2,parent->data(0,Qt::UserRole+2));
        point->setData(0,Qt::UserRole+4,QString::fromStdString(motion->mechanism_id()));
        parent->addChild(point);
    }
    parent->setExpanded(true);
}
std::string AssemblyWorkspaceWindow::selected_mechanism_id() const {
    const auto id=workspace_.active_document_id(),path=workspace_.active_occurrence_path();
    const auto* owner=workspace_.open_assembly(id);if(!owner)return {};
    const auto* top=workspace_.open_assembly(workspace_.displayed_document_id());
    if(!top||id!=active_mechanism_document_||path!=active_mechanism_path_||
        workspace_.displayed_document_id()!=active_mechanism_top_||owner->runtime_identity!=active_mechanism_identity_||
        top->runtime_identity!=active_mechanism_top_identity_)return {};
    const auto& definitions=owner->session.document().mechanisms;
    return std::ranges::any_of(definitions,[&](const auto& value){return value.id==active_mechanism_id_;})?active_mechanism_id_:std::string{};
}

void AssemblyWorkspaceWindow::activate_mechanism(const std::string& id) {
    if(properties_dialog_||!active_sketch_id_.empty())return;
    const auto* owner=workspace_.open_assembly(workspace_.active_document_id());
    const auto* top=workspace_.open_assembly(workspace_.displayed_document_id());
    if(!owner||!top||std::ranges::none_of(owner->session.document().mechanisms,[&](const auto& value){return value.id==id;}))return;
    if(selected_mechanism_id()!=id)delete MechanismMotionController::find(this);
    active_mechanism_id_=id;active_mechanism_document_=workspace_.active_document_id();
    active_mechanism_top_=workspace_.displayed_document_id();active_mechanism_path_=workspace_.active_occurrence_path();
    active_mechanism_identity_=owner->runtime_identity;active_mechanism_top_identity_=top->runtime_identity;
    set_active_application(ApplicationMode::Mechanisms);
    rebuild_application_toolbar();update_assembly_group_states();
}

MechanismMotionController* AssemblyWorkspaceWindow::mechanism_controller(const std::string& mechanism) {
    if(mechanism.empty()||properties_dialog_||!active_sketch_id_.empty()||active_application_!=ApplicationMode::Mechanisms||
        active_browser_||active_file_manager_||active_preview_||active_render_page_)return nullptr;
    if(auto* motion=MechanismMotionController::find(this);motion&&motion->current()&&motion->mechanism_id()==mechanism)return motion;
    delete MechanismMotionController::find(this);
    const auto id=workspace_.active_document_id(),top=workspace_.displayed_document_id(),path=workspace_.active_occurrence_path();
    const auto* owner=workspace_.open_assembly(id);const auto* displayed=workspace_.open_assembly(top);if(!owner||!displayed)return nullptr;
    const auto prefix=assembly::InstancePath::decode(path);kernel::RigidTransform parent;
    if(!path.empty()) {
        const auto x=workspace_.occurrence_direction_to_scene(top,prefix,{1,0,0});
        const auto y=workspace_.occurrence_direction_to_scene(top,prefix,{0,1,0});
        const auto z=workspace_.occurrence_direction_to_scene(top,prefix,{0,0,1});
        parent={{x.x,y.x,z.x,x.y,y.y,z.y,x.z,y.z,z.z},workspace_.occurrence_point_to_scene(top,prefix,{})};
    }
    const auto identity=owner->runtime_identity,display_identity=displayed->runtime_identity;
    const auto generation=owner->session.source_geometry_generation(),display_generation=displayed->session.data_generation();
    auto* motion=new MechanismMotionController(this,viewer_,owner->session,prefix,parent,mechanism,
        [this,id,top,path,identity,display_identity,generation,display_generation]{
            const auto* current=workspace_.open_assembly(id);const auto* shown=workspace_.open_assembly(top);
            return current&&shown&&current->runtime_identity==identity&&shown->runtime_identity==display_identity&&
                current->session.source_geometry_generation()==generation&&
                (path.empty()||shown->session.data_generation()==display_generation)&&workspace_.active_document_id()==id&&
                workspace_.displayed_document_id()==top&&workspace_.active_occurrence_path()==path&&
                active_application_==ApplicationMode::Mechanisms&&!properties_dialog_&&active_sketch_id_.empty()&&
                !active_browser_&&!active_file_manager_&&!active_preview_&&!active_render_page_;
        },[this](const QString& text){
            state_->setText(text);command_guidance_->set_message(text,false);
            const auto* current=MechanismMotionController::find(this);
            for(const auto* name:{"resetMechanismAction","traceMechanismPointAction","saveMechanismPathAction"})
                if(auto* action=findChild<QAction*>(name))action->setEnabled(current&&current->active()&&!properties_dialog_);
            const bool playing=current&&current->program_running(),paused=current&&current->program_paused();
            if(auto* run=findChild<QAction*>("runMotionProgram")) {
                run->setText(playing?tr("Pause program"):paused?tr("Resume program"):tr("Run program"));
                run->setIcon(resource_icon(playing?"media-pause":"media-play"));
            }
            if(auto* motor=findChild<QAction*>("runMechanismMotorAction")) {
                const bool running=current&&current->motor_running()&&!playing;
                motor->setEnabled(!playing&&!paused&&!properties_dialog_&&!selected_mechanism_id().empty());
                motor->setText(running?tr("Pause motor"):tr("Start motor"));
                motor->setIcon(resource_icon(running?"media-pause":"media-play"));
            }
        });
    motion->set_part_sources(workspace_);return motion;
}

void AssemblyWorkspaceWindow::inspect_mechanism_selection(const std::string& selected_path,bool partners) {
    if(properties_dialog_||!active_sketch_id_.empty()||active_application_!=ApplicationMode::Mechanisms)return;
    const auto id=selected_mechanism_id();auto* motion=mechanism_controller(id);if(!motion)return;
    auto* item=tree_->currentItem();std::string path=selected_path;
    if(path.empty()&&item) {
        const auto role=item->data(0,Qt::UserRole+3).toString();
        if(role.endsWith("-occurrence"))path=item->data(0,Qt::UserRole+1).toString().toStdString();
        else if(role=="mechanism-anchor")path=assembly::InstancePath::decode(workspace_.active_occurrence_path()).child(item->data(0,Qt::UserRole).toString().toStdString()).encoded();
        else if(role=="mechanism-joint"||role=="mechanism-motor") {viewer_->set_feature_selected_edges({});motion->inspect_joint(item->data(0,Qt::UserRole).toString().toStdString());return;}
    }
    const auto prefix=assembly::InstancePath::decode(workspace_.active_occurrence_path());
    const auto selected=assembly::InstancePath::decode(path);
    if(path.empty()||selected.occurrence_ids.size()!=prefix.occurrence_ids.size()+1||selected.parent().value_or(assembly::InstancePath{})!=prefix) {viewer_->set_feature_selected_edges({});motion->inspect_members({});return;}
    const auto member=selected.occurrence_ids.back();std::set<std::string> members{member},connections;
    const auto& definitions=workspace_.open_assembly(workspace_.active_document_id())->session.document().mechanisms;
    const auto definition=std::ranges::find(definitions,id,&assembly::PlanarMechanismDefinition::id);if(definition==definitions.end())return;
    if(partners)for(const auto& joint:definition->joints)if(joint.kind==assembly::MechanismJointKind::Fixed&&joint.references) {
        const auto& first=joint.references->first.instance_path.occurrence_ids;const auto& second=joint.references->second.instance_path.occurrence_ids;
        if(first.size()!=1||second.size()!=1)continue;
        if(first.front()==member){members.insert(second.front());connections.insert(joint.id);}
        else if(second.front()==member){members.insert(first.front());connections.insert(joint.id);}
    }
    // Keep the initiating occurrence current. Related rows are secondary
    // selections and must not feed the ordinary Tree callback recursively.
    const QSignalBlocker block(tree_);
    for(QTreeWidgetItemIterator it(tree_);*it;++it) {
        auto* row=*it;const auto role=row->data(0,Qt::UserRole+3).toString();
        const bool same_owner=row->data(0,Qt::UserRole+2).toString().toStdString()==workspace_.active_document_id()&&
            row->data(0,Qt::UserRole+1).toString().toStdString()==prefix.encoded();
        if(same_owner&&(role=="mechanism-anchor"||role=="mechanism-joint")) {
            const auto identity=row->data(0,Qt::UserRole).toString().toStdString();
            row->setSelected(row->data(0,Qt::UserRole+4).toString().toStdString()==id&&
                (role=="mechanism-anchor"?identity==member:connections.contains(identity)));
        }else if(partners&&role.endsWith("-occurrence")) {
            const auto occurrence=assembly::InstancePath::decode(row->data(0,Qt::UserRole+1).toString().toStdString());
            row->setSelected(occurrence.occurrence_ids.size()==prefix.occurrence_ids.size()+1&&occurrence.parent().value_or(assembly::InstancePath{})==prefix&&members.contains(occurrence.occurrence_ids.back()));
        }
    }
    viewer_->confirm_occurrence(path);
    std::set<viewer::EdgeKey> wires;
    if(partners)for(const auto& edge:viewer_->mesh().edges)if(!edge.overlay&&!edge.construction) {
        const auto occurrence=assembly::InstancePath::decode(edge.reference.instance_path);
        if(occurrence.occurrence_ids.size()<=prefix.occurrence_ids.size()||!std::equal(prefix.occurrence_ids.begin(),prefix.occurrence_ids.end(),occurrence.occurrence_ids.begin()))continue;
        if(members.contains(occurrence.occurrence_ids[prefix.occurrence_ids.size()]))wires.insert(viewer::edge_key(edge.reference));
    }
    viewer_->set_feature_selected_edges(std::move(wires));
    motion->inspect_members({member},std::move(connections));
}
