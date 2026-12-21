// Included in the Mechanisms toolbar; all work stays in the active immediate
// owner and uses its already published exact reference geometry.
auto* define=findChild<QAction*>("defineMechanismAction");
if(!define) {
    define=new QAction(resource_icon("new"),tr("Define mechanism"),this);define->setObjectName("defineMechanismAction");
    connect(define,&QAction::triggered,this,[this,define] {
        const auto mechanism_id=define->data().toString().toStdString();define->setData({});
        const auto joint_id=define->property("mechanismJoint").toString().toStdString();define->setProperty("mechanismJoint",{});
        const auto member_id=define->property("mechanismMember").toString().toStdString();define->setProperty("mechanismMember",{});
        const auto authoring_command=define->property("mechanismAuthoringCommand");define->setProperty("mechanismAuthoringCommand",{});
        if(properties_dialog_||!active_sketch_id_.empty())return;
        delete MechanismMotionController::find(this);
        const auto owner_id=workspace_.active_document_id(),top_id=workspace_.displayed_document_id(),prefix=workspace_.active_occurrence_path();
        auto* owner=workspace_.open_assembly(owner_id);const auto* top=workspace_.open_assembly(top_id);if(!owner||!top)return;
        const auto identity=owner->runtime_identity,top_identity=top->runtime_identity;
        const auto generation=owner->session.data_generation(),top_generation=top->session.data_generation();
        const auto& source=owner->session.document();assembly::PlanarMechanismDefinition initial;
        std::vector<std::string> selected;
        const auto append_selected=[&](const std::string& path) {
            if(!path.starts_with(prefix))return;
            const auto local=assembly::InstancePath::decode(path.substr(prefix.size()));if(local.occurrence_ids.size()!=1)return;
            const auto& id=local.occurrence_ids.front();const auto* component=source.find_occurrence(id);
            if(component&&!component->source_missing&&!source.effectively_suppressed_occurrences().contains(id)&&std::ranges::find(selected,id)==selected.end())selected.push_back(id);
        };
        if(const auto* primary=tree_->currentItem();primary&&primary->isSelected()&&primary->data(0,Qt::UserRole+3).toString().endsWith("-occurrence"))
            append_selected(primary->data(0,Qt::UserRole+1).toString().toStdString());
        for(const auto* item:tree_->selectedItems())if(item->data(0,Qt::UserRole+3).toString().endsWith("-occurrence"))
            append_selected(item->data(0,Qt::UserRole+1).toString().toStdString());
        if(selected.empty())if(const auto candidate=viewer_->confirmed_candidate();candidate&&candidate->kind==viewer::CandidateKind::Occurrence)
            append_selected(candidate->instance_path);
        if(!mechanism_id.empty()) {
            const auto found=std::ranges::find(source.mechanisms,mechanism_id,&assembly::PlanarMechanismDefinition::id);if(found==source.mechanisms.end())return;initial=*found;
        }else {
            if(authoring_command.isValid())initial.kinematics=assembly::MechanismKinematics::Spatial;
            for(unsigned n=1;;++n){initial.name=tr("Mechanism").toStdString()+" "+std::to_string(n);if(std::ranges::none_of(source.mechanisms,[&](const auto& m){return m.name==initial.name;}))break;}
            if(!authoring_command.isValid())for(const auto& id:selected)if(const auto* c=source.find_occurrence(id))initial.components.push_back({id,c->grounded,false});
        }
        const auto flexible_sources=std::make_shared<workspace::MechanismPartSources>(workspace_);
        const auto current=[this,owner_id,top_id,prefix,identity,top_identity,generation,top_generation,flexible_sources] {
            const auto* a=workspace_.open_assembly(owner_id);const auto* b=workspace_.open_assembly(top_id);
            return a&&b&&a->runtime_identity==identity&&b->runtime_identity==top_identity&&a->session.data_generation()==generation&&
                (prefix.empty()||b->session.data_generation()==top_generation)&&workspace_.active_document_id()==owner_id&&
                workspace_.displayed_document_id()==top_id&&workspace_.active_occurrence_path()==prefix&&flexible_sources->current();
        };
        auto* dialog=new MechanismDefinitionDialog(source,initial,[this,owner_id,current](auto value) {
            if(!current())throw std::runtime_error("The editing context changed. Reopen mechanism properties.");
            auto& session=workspace_.open_assembly(owner_id)->session;
            const auto& definitions=session.document().mechanisms;
            const auto found=std::ranges::find(definitions,value.id,&assembly::PlanarMechanismDefinition::id);
            if(found!=definitions.end()&&*found==value)return;
            auto next=session.document();const auto destination=std::ranges::find(next.mechanisms,value.id,&assembly::PlanarMechanismDefinition::id);
            if(destination==next.mechanisms.end())next.mechanisms.push_back(std::move(value));else *destination=std::move(value);
            next.validate_mechanisms();session.commit(std::move(next));
        },this);
        dialog->set_pitch_source([this,owner_id,current,flexible_sources](const std::string& id)->const document::PartDocument* {
            if(!current())return nullptr;
            const auto* part=workspace_.open_assembly(owner_id)->session.document().find_occurrence(id);
            if(!part||part->source_kind!=assembly::ComponentSourceKind::Part)return nullptr;
            try {return &flexible_sources->get(*part).document();}
            catch(const std::exception&){return nullptr;}
        });
        dialog->set_flexible_inputs([this,owner_id,current,flexible_sources](const std::string& occurrence) {
            std::vector<MechanismDefinitionDialog::FlexibleInput> result;if(!current())return result;
            const auto* part=workspace_.open_assembly(owner_id)->session.document().find_occurrence(occurrence);
            if(!part||part->source_kind!=assembly::ComponentSourceKind::Part)return result;
            const auto& doc=flexible_sources->get(*part).document();
            for(const auto& definition:doc.flexibility)result.push_back({definition.id,definition.input_id,definition.name,definition.kind});
            return result;
        });
        if(!joint_id.empty())dialog->edit_joint(joint_id);
        if(!member_id.empty())dialog->edit_anchor(member_id);
        if(authoring_command.isValid())dialog->begin_command(static_cast<MechanismDefinitionDialog::AuthoringCommand>(authoring_command.toInt()),selected);
        properties_dialog_=dialog;properties_dialog_instance_path_=prefix;
        const auto index=std::make_shared<ComponentReferenceKindIndex>();index->rebuild(viewer_->mesh().original_references);
        const auto wire=std::make_shared<const std::vector<kernel::ViewerEdge>>(viewer_->mesh().edges);
        const auto local_reference=[this,prefix,index](const viewer::ViewerCandidate& offered)->std::optional<assembly::MateReference> {
            if(!placement_reference_candidate_has_stable_geometry(offered))return {};
            const auto candidate=placement_reference_source_candidate(offered);
            if(!candidate.instance_path.starts_with(prefix)||candidate.owner_id.empty()||candidate.semantic_key.empty())return {};
            if(candidate.kind!=viewer::CandidateKind::Vertex&&candidate.kind!=viewer::CandidateKind::Axis&&candidate.kind!=viewer::CandidateKind::Plane&&candidate.kind!=viewer::CandidateKind::Face)return {};
            return assembly::MateReference{index->kind(candidate),assembly::InstancePath::decode(candidate.instance_path.substr(prefix.size())),candidate.owner_id,candidate.semantic_key};
        };
        const auto member=[prefix](const viewer::ViewerCandidate& c)->std::string {
            if(c.kind!=viewer::CandidateKind::Occurrence||!c.instance_path.starts_with(prefix))return {};
            const auto path=assembly::InstancePath::decode(c.instance_path.substr(prefix.size()));return path.occurrence_ids.size()==1?path.occurrence_ids.front():std::string{};
        };
        const auto guide_row=[dialog,prefix](const viewer::ViewerCandidate& c) {
            if(!c.instance_path.starts_with(prefix))return -1;
            const auto path=assembly::InstancePath::decode(c.instance_path.substr(prefix.size()));
            if(path.occurrence_ids.size()>1)return -1;
            return dialog->guide_row(path.occurrence_ids.empty()?std::string{}:path.occurrence_ids.front(),c.owner_id,c.semantic_key);
        };
        dialog->changed=[this,dialog,current,prefix,wire,local_reference,member,guide_row] {
            const bool active=dialog->active_input()!=MechanismDefinitionDialog::Input::None;
            viewer_->clear_selection();viewer_->set_visible_reference_selection(active,active);
            const bool guide=dialog->active_input()==MechanismDefinitionDialog::Input::Guide;
            viewer_->set_selection_contract(guide?
                std::vector{viewer::CandidateKind::SketchSegment,viewer::CandidateKind::SketchCurve,viewer::CandidateKind::Edge}:
                dialog->active_input()==MechanismDefinitionDialog::Input::Member?
                std::vector{viewer::CandidateKind::Occurrence}:std::vector{viewer::CandidateKind::Occurrence,viewer::CandidateKind::Vertex,viewer::CandidateKind::Axis,viewer::CandidateKind::Plane,viewer::CandidateKind::Face});
            viewer_->set_placement_route_offers(guide);
            viewer_->set_candidate_filter([dialog,current,local_reference,member,active,guide_row,guide](const auto& c) {
                if(!active||!current())return false;
                if(guide)return guide_row(c)>0;
                if(dialog->active_input()==MechanismDefinitionDialog::Input::Member)return dialog->accepts_member(member(c));
                if(dialog->accepts_partner(member(c)))return true;
                const auto ref=local_reference(c);return ref&&dialog->accepts_reference(*ref);
            });
            feature_reference_pick_=[dialog,current,local_reference,member,guide_row](const auto& c) {
                if(!current())return;
                if(dialog->active_input()==MechanismDefinitionDialog::Input::Guide)dialog->select_guide(guide_row(c),c.semantic_key);
                else if(dialog->active_input()==MechanismDefinitionDialog::Input::Member)dialog->set_member(member(c));
                else if(dialog->accepts_partner(member(c)))dialog->set_partner(member(c));
                else if(const auto ref=local_reference(c))dialog->set_reference(*ref);
            };
            feature_reference_end_=[dialog]{dialog->end_input();};tree_->setProperty("commandSelectionActive",active);
            std::vector<kernel::ViewerEdge> inspection;
            for(const auto& id:dialog->inspected_members())for(auto edge:*wire)if(edge.reference.instance_path.starts_with(prefix+assembly::InstancePath{}.child(id).encoded())) {
                edge.overlay=true;edge.color="#00D1FF";inspection.push_back(std::move(edge));
            }
            if(guide&&dialog->pending.follower) {
                const auto& binding=*dialog->pending.follower;
                const auto path=binding.path_document_id.empty()?std::string{}:binding.carrier_id;
                const auto instance=prefix+(path.empty()?std::string{}:assembly::InstancePath{}.child(path).encoded());
                const auto row=dialog->findChild<QComboBox*>("followerPath")->currentIndex();
                if(row>0)for(const auto& edge:*wire) {
                    const auto& ref=edge.reference;
                    if(ref.instance_path!=instance||row!=dialog->guide_row(path,ref.owner_id,ref.semantic_key))continue;
                    auto& shown=inspection.emplace_back(edge);shown.overlay=true;shown.color="#46DE65";
                }
            }
            viewer_->set_transient_edges(std::move(inspection));std::set<viewer::EdgeKey> references;
            for(const auto& r:dialog->inspected_references())references.emplace(r.owner_id,r.semantic_key,prefix+r.instance_path.encoded());
            viewer_->set_constraint_reference_highlights({},std::move(references));
        };
        connect(dialog,&QDialog::finished,this,[this,id=initial.id](int result) {
            properties_dialog_=nullptr;properties_dialog_instance_path_.clear();feature_reference_pick_={};feature_reference_end_={};
            viewer_->set_transient_edges({});viewer_->set_constraint_reference_highlights({},{});viewer_->set_visible_reference_selection(false,false);
            viewer_->set_placement_route_offers(false);viewer_->set_candidate_filter({});viewer_->set_selection_contract({});viewer_->clear_selection();tree_->setProperty("commandSelectionActive",false);
            preserve_view_on_refresh_=true;refresh_tabs();refresh_scene();
            if(result==QDialog::Accepted)activate_mechanism(id);
        });
        update_application_actions();rebuild_application_toolbar();dialog->show();dialog->changed();
    });
}
define->setText(tr("Define mechanism"));define->setEnabled(!properties_dialog_&&active_sketch_id_.empty());
for(int command:{0,3,1,2,6,4,5}) {
    const char* names[]={"groundMechanismComponentAction","addMechanismRevoluteAction","addMechanismPrismaticAction","fixMechanismComponentsAction","defineMechanismMotorAction","mechanismFollowerAction","mechanismGearPairAction"};
    const char* icons[]={"mechanism-ground","new","axis","assembly","mechanism-motor","point","mech"};
    const QString label=command==0?tr("Fix to Assembly"):command==1?tr("Add revolute joint"):
        command==2?tr("Add sliding joint"):command==3?tr("Fix parts together"):command==4?tr("Motor properties"):command==6?tr("Gear pair"):tr("Point on path");
    auto* action=findChild<QAction*>(names[command]);
    if(!action) {
        action=new QAction(resource_icon(icons[command]),label,this);action->setObjectName(names[command]);
        connect(action,&QAction::triggered,this,[this,define,command] {
            if(properties_dialog_||!active_sketch_id_.empty()||active_application_!=ApplicationMode::Mechanisms)return;
            const auto* owner=workspace_.open_assembly(workspace_.active_document_id());if(!owner)return;
            const auto& definitions=owner->session.document().mechanisms;
            const auto selected=selected_mechanism_id();
            if(selected.empty()) {
                const auto message=tr("Select a mechanism in the Tree.");state_->setText(message);command_guidance_->set_message(message,false);return;
            }
            const auto found=std::ranges::find(definitions,selected,&assembly::PlanarMechanismDefinition::id);
            if(command==3&&found!=definitions.end()&&found->kinematics!=assembly::MechanismKinematics::Spatial) {
                const auto message=tr("Rigid connections require a spatial mechanism.");state_->setText(message);command_guidance_->set_message(message,false);return;
            }
            define->setData(QString::fromStdString(selected));define->setProperty("mechanismAuthoringCommand",command);define->trigger();
        });
    }
    bool enabled=define->isEnabled()&&!selected_mechanism_id().empty();
    if((command==5||command==6)&&enabled) {
        const auto* owner=workspace_.open_assembly(workspace_.active_document_id());
        enabled=owner&&std::ranges::any_of(owner->session.document().mechanisms,[&](const auto& m){
            return m.id==selected_mechanism_id()&&m.kinematics==assembly::MechanismKinematics::Spatial;
        });
    }
    action->setText(label);action->setEnabled(enabled);add_command(action);
}
