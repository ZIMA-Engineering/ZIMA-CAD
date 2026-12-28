void MechanismDefinitionDialog::set_flexible_inputs(FlexibleInputs inputs) {
    flexible_inputs_=std::move(inputs);refresh_flexibility();
}
void MechanismDefinitionDialog::add_flexibility() {
    if(!flexible_inputs_)return;
    for(const auto& member:pending.components) {
        std::vector<FlexibleInput> choices;try{choices=flexible_inputs_(member.occurrence_id);}catch(const std::exception&){continue;}
        for(const auto& choice:choices) {
            if(std::ranges::any_of(pending.flexibility,[&](const auto& b){return b.occurrence_id==member.occurrence_id&&b.input_id==choice.input_id;}))continue;
            MechanismFlexibilityBinding binding{member.occurrence_id,choice.definition_id,choice.input_id,{}};
            const bool rotary=choice.kind==mechanisms::FlexibilityKind::SpiralSpring;
            auto joint=std::ranges::find(pending.joints,rotary?MechanismJointKind::Revolute:MechanismJointKind::Prismatic,&MechanismJoint::kind);
            if(joint==pending.joints.end()&&choice.kind==mechanisms::FlexibilityKind::LeafSpring)
                joint=std::ranges::find(pending.joints,MechanismJointKind::Revolute,&MechanismJoint::kind);
            if(choice.kind==mechanisms::FlexibilityKind::Hose)
                binding.hose_ends=MechanismHoseEnds{member.occurrence_id,{}};
            else if(joint!=pending.joints.end())binding.joint_id=joint->id;
            pending.flexibility.push_back(std::move(binding));status_->clear();refresh_flexibility();notify();return;
        }
    }
    status_->setText(tr("Define flexibility in a Part before adding its input."));
}
void MechanismDefinitionDialog::refresh_flexibility() {
    const bool spatial=pending.kinematics==MechanismKinematics::Spatial;
    findChild<QPushButton*>("addFlexibleInput")->setEnabled(spatial&&bool(flexible_inputs_));
    flexibility_->setVisible(!pending.flexibility.empty());
    const bool ends=std::ranges::any_of(pending.flexibility,[](const auto& b){return bool(b.hose_ends);});
    const bool ratios=std::ranges::any_of(pending.flexibility,[](const auto& b){return !b.hose_ends;});
    flexibility_->setColumnHidden(3,!ratios);
    for(int col:{4,5})flexibility_->setColumnHidden(col,!ends);
    flexibility_->setHorizontalHeaderLabels({tr("Component"),tr("Flexible input"),ends?tr("Drive"):tr("Driving joint"),
        tr("Ratio"),tr("Hose start"),tr("Hose end"),{}});
    rows(flexibility_,int(pending.flexibility.size()),3);
    for(int row=0;row<int(pending.flexibility.size());++row) {
        const auto& binding=pending.flexibility[row];
        auto* member=new QComboBox(this);member->setObjectName("flexibleMember");
        for(const auto& m:pending.components)member->addItem(member_label(m.occurrence_id),QString::fromStdString(m.occurrence_id));
        if(member->findData(QString::fromStdString(binding.occurrence_id))<0)member->addItem(member_label(binding.occurrence_id),QString::fromStdString(binding.occurrence_id));
        member->setCurrentIndex(member->findData(QString::fromStdString(binding.occurrence_id)));flexibility_->setCellWidget(row,0,member);
        connect(member,&QComboBox::currentIndexChanged,this,[this,row,member]{
            auto& b=pending.flexibility[row];b.occurrence_id=member->currentData().toString().toStdString();b.definition_id.clear();b.input_id.clear();b.hose_ends.reset();
            refresh_flexibility();notify();
        });
        std::vector<FlexibleInput> choices;if(flexible_inputs_)try{choices=flexible_inputs_(binding.occurrence_id);}catch(const std::exception&){}
        auto* input=new QComboBox(this);input->setObjectName("flexiblePartInput");input->addItem(tr("Vyberte…"),QString{});
        std::optional<mechanisms::FlexibilityKind> kind;
        for(const auto& choice:choices) {
            input->addItem(QString::fromStdString(choice.name),QString::fromStdString(choice.input_id));
            if(choice.input_id==binding.input_id&&choice.definition_id==binding.definition_id)kind=choice.kind;
        }
        const bool missing=!binding.input_id.empty()&&!kind;
        if(missing)input->addItem(tr("Missing flexible input"),QString::fromStdString(binding.input_id));
        input->setCurrentIndex(missing?input->count()-1:std::max(0,input->findData(QString::fromStdString(binding.input_id))));flexibility_->setCellWidget(row,1,input);
        connect(input,&QComboBox::currentIndexChanged,this,[this,row,input,choices]{
            auto& b=pending.flexibility[row];b.input_id=input->currentData().toString().toStdString();b.definition_id.clear();
            b.hose_ends.reset();
            if(const auto c=std::ranges::find(choices,b.input_id,&FlexibleInput::input_id);c!=choices.end()) {
                b.definition_id=c->definition_id;
                if(c->kind==mechanisms::FlexibilityKind::Hose) {
                    b.joint_id.clear();b.ratio=1;b.hose_ends=MechanismHoseEnds{b.occurrence_id,{}};
                }
            }
            refresh_flexibility();notify();
        });
        auto* joint=new QComboBox(this);joint->setObjectName("flexibleJoint");joint->addItem(tr("Vyberte…"),QString{});
        const bool hose=kind==mechanisms::FlexibilityKind::Hose||binding.hose_ends.has_value();
        if(hose)joint->addItem(tr("Moving fittings"));
        for(const auto& j:pending.joints) {
            const bool linear=j.kind==MechanismJointKind::Prismatic;
            if(linear?kind==mechanisms::FlexibilityKind::SpiralSpring:
                j.kind!=MechanismJointKind::Revolute||kind==mechanisms::FlexibilityKind::HelicalSpring||kind==mechanisms::FlexibilityKind::Hose)continue;
            auto label=QString::fromStdString(j.name.empty()?j.id:j.name);
            if(kind==mechanisms::FlexibilityKind::LeafSpring)label+=linear?QStringLiteral(" (mm)"):QStringLiteral(" (°)");
            joint->addItem(label,QString::fromStdString(j.id));
        }
        if(!binding.joint_id.empty()&&joint->findData(QString::fromStdString(binding.joint_id))<0)joint->addItem(tr("Unresolved connection"),QString::fromStdString(binding.joint_id));
        joint->setCurrentIndex(binding.hose_ends?1:std::max(0,joint->findData(QString::fromStdString(binding.joint_id))));flexibility_->setCellWidget(row,2,joint);
        connect(joint,&QComboBox::currentIndexChanged,this,[this,row,joint,hose](int index){
            auto& b=pending.flexibility[row];
            b.joint_id=joint->currentData().toString().toStdString();
            if(hose&&index==1) {
                b.ratio=1;b.hose_ends=MechanismHoseEnds{b.occurrence_id,{}};
            }else if(!b.hose_ends)return;
            else b.hose_ends.reset();
            refresh_flexibility();notify();
        });
        if(binding.hose_ends) {
            for(int col:{4,5}) {
                auto* carrier=new QComboBox(this);
                carrier->setObjectName(col==4?"hoseFirstMember":"hoseLastMember");
                carrier->setToolTip(tr("The fitting follows this component from its construction position. Select the hose itself to keep the fitting fixed on it."));
                carrier->addItem(tr("Vyberte…"),QString{});
                for(const auto& m:pending.components)
                    carrier->addItem(member_label(m.occurrence_id),QString::fromStdString(m.occurrence_id));
                const auto id=QString::fromStdString(col==4?binding.hose_ends->first_occurrence:binding.hose_ends->last_occurrence);
                if(carrier->findData(id)<0)carrier->addItem(tr("Unresolved connection"),id);
                carrier->setCurrentIndex(carrier->findData(id));
                flexibility_->setCellWidget(row,col,carrier);
                connect(carrier,&QComboBox::currentIndexChanged,this,[this,row,col,carrier] {
                    auto& target=*pending.flexibility[row].hose_ends;
                    (col==4?target.first_occurrence:target.last_occurrence)=carrier->currentData().toString().toStdString();
                    notify();
                });
            }
        }else {
            auto* ratio=new ui::UnitDoubleSpinBox(ui::InputQuantity::Scalar,this);ratio->setObjectName("flexibleRatio");ratio->set_display_decimals(8);ratio->setRange(-1e9,1e9);ratio->setValue(binding.ratio);
            ratio->setToolTip(kind==mechanisms::FlexibilityKind::LeafSpring?
                tr("A sliding joint drives end travel in mm. A rotary joint drives the bend angle. A negative ratio reverses the direction."):
                tr("Relative to the construction position. The Part's limits also limit the joint."));flexibility_->setCellWidget(row,3,ratio);
            connect(ratio,&QDoubleSpinBox::valueChanged,this,[this,row](double value){pending.flexibility[row].ratio=value;});
        }
        auto* remove=ui::build_reference_row_indicator([this,row]{pending.flexibility.erase(pending.flexibility.begin()+row);refresh_flexibility();notify();});
        ui::set_reference_row_populated(remove,true);remove->setToolTip(tr("Remove this flexible input coupling."));flexibility_->setCellWidget(row,6,remove);
    }
}
