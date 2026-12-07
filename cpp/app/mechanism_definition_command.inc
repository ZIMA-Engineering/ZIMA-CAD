// Included in the Mechanisms toolbar; all work stays in the active immediate
// owner and uses its already published exact reference geometry.
auto* define=findChild<QAction*>("defineMechanismAction");
if(!define) {
    define=new QAction(resource_icon("new"),tr("Define planar mechanism"),this);define->setObjectName("defineMechanismAction");
    connect(define,&QAction::triggered,this,[this,define] {
        const auto mechanism_id=define->data().toString().toStdString();define->setData({});
        if(properties_dialog_||!active_sketch_id_.empty())return;
        const auto owner_id=workspace_.active_document_id(),top_id=workspace_.displayed_document_id(),prefix=workspace_.active_occurrence_path();
        auto* owner=workspace_.open_assembly(owner_id);const auto* top=workspace_.open_assembly(top_id);if(!owner||!top)return;
        const auto identity=owner->runtime_identity,top_identity=top->runtime_identity;
        const auto generation=owner->session.data_generation(),top_generation=top->session.data_generation();
        const auto& source=owner->session.document();assembly::PlanarMechanismDefinition initial;
        if(!mechanism_id.empty()) {
            const auto found=std::ranges::find(source.mechanisms,mechanism_id,&assembly::PlanarMechanismDefinition::id);if(found==source.mechanisms.end())return;initial=*found;
        }else {
            for(unsigned n=1;;++n){initial.name=tr("Mechanism").toStdString()+" "+std::to_string(n);if(std::ranges::none_of(source.mechanisms,[&](const auto& m){return m.name==initial.name;}))break;}
            std::set<std::string> selected;
            for(const auto* item:tree_->selectedItems())if(item->data(0,Qt::UserRole+3).toString().endsWith("-occurrence")) {
                const auto path=item->data(0,Qt::UserRole+1).toString().toStdString();if(!path.starts_with(prefix))continue;
                const auto local=assembly::InstancePath::decode(path.substr(prefix.size()));if(local.occurrence_ids.size()==1)selected.insert(local.occurrence_ids.front());
            }
            if(const auto candidate=viewer_->confirmed_candidate()) {
                const auto& c=*candidate;if(c.kind==viewer::CandidateKind::Occurrence&&c.instance_path.starts_with(prefix)) {
                    const auto path=assembly::InstancePath::decode(c.instance_path.substr(prefix.size()));if(path.occurrence_ids.size()==1)selected.insert(path.occurrence_ids.front());
                }
            }
            for(const auto& id:selected)if(const auto* c=source.find_occurrence(id);c&&!c->source_missing)initial.components.push_back({id,c->grounded,false});
        }
        const auto current=[this,owner_id,top_id,prefix,identity,top_identity,generation,top_generation] {
            const auto* a=workspace_.open_assembly(owner_id);const auto* b=workspace_.open_assembly(top_id);
            return a&&b&&a->runtime_identity==identity&&b->runtime_identity==top_identity&&a->session.data_generation()==generation&&
                (prefix.empty()||b->session.data_generation()==top_generation)&&workspace_.active_document_id()==owner_id&&
                workspace_.displayed_document_id()==top_id&&workspace_.active_occurrence_path()==prefix;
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
        dialog->changed=[this,dialog,current,prefix,wire,local_reference,member] {
            const bool active=dialog->active_input()!=MechanismDefinitionDialog::Input::None;
            viewer_->clear_selection();viewer_->set_visible_reference_selection(active,active);
            viewer_->set_selection_contract(dialog->active_input()==MechanismDefinitionDialog::Input::Member?
                std::vector{viewer::CandidateKind::Occurrence}:std::vector{viewer::CandidateKind::Vertex,viewer::CandidateKind::Axis,viewer::CandidateKind::Plane,viewer::CandidateKind::Face});
            viewer_->set_candidate_filter([dialog,current,local_reference,member,active](const auto& c) {
                if(!active||!current())return false;
                if(dialog->active_input()==MechanismDefinitionDialog::Input::Member)return dialog->accepts_member(member(c));
                const auto ref=local_reference(c);return ref&&dialog->accepts_reference(*ref);
            });
            feature_reference_pick_=[dialog,current,local_reference,member](const auto& c) {
                if(!current())return;
                if(dialog->active_input()==MechanismDefinitionDialog::Input::Member)dialog->set_member(member(c));
                else if(const auto ref=local_reference(c))dialog->set_reference(*ref);
            };
            feature_reference_end_=[dialog]{dialog->end_input();};tree_->setProperty("commandSelectionActive",active);
            std::vector<kernel::ViewerEdge> inspection;
            for(const auto& id:dialog->inspected_members())for(auto edge:*wire)if(edge.reference.instance_path.starts_with(prefix+assembly::InstancePath{}.child(id).encoded())) {
                edge.overlay=true;edge.color="#00D1FF";inspection.push_back(std::move(edge));
            }
            viewer_->set_transient_edges(std::move(inspection));std::set<viewer::EdgeKey> references;
            for(const auto& r:dialog->inspected_references())references.emplace(r.owner_id,r.semantic_key,prefix+r.instance_path.encoded());
            viewer_->set_constraint_reference_highlights({},std::move(references));
        };
        connect(dialog,&QDialog::finished,this,[this] {
            properties_dialog_=nullptr;properties_dialog_instance_path_.clear();feature_reference_pick_={};feature_reference_end_={};
            viewer_->set_transient_edges({});viewer_->set_constraint_reference_highlights({},{});viewer_->set_visible_reference_selection(false,false);
            viewer_->set_candidate_filter({});viewer_->set_selection_contract({});viewer_->clear_selection();tree_->setProperty("commandSelectionActive",false);
            preserve_view_on_refresh_=true;refresh_tabs();refresh_scene();
        });
        update_application_actions();rebuild_application_toolbar();dialog->show();dialog->changed();
    });
}
define->setText(tr("Define planar mechanism"));define->setEnabled(!properties_dialog_&&active_sketch_id_.empty());add_command(define);
