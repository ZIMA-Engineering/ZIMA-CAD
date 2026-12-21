// The same native pitch supports drive the compact command and Properties.
namespace {
struct GearOption {
    MechanismPitchSupport support;
    QString name;
    int teeth;
};
std::vector<GearOption> gear_options(const document::PartDocument& part,const std::string& path) {
    using Kind=document::gear_geometry::Kind;
    std::vector<GearOption> result;
    for(const auto& owner:part.history) {
        if(owner.suppressed||owner.feature_kind!=document::FeatureKind::MechGear||
                (owner.mech_gear.kind!=Kind::External&&owner.mech_gear.kind!=Kind::Internal))continue;
        result.push_back({{part.document_id,{owner.id,std::string(document::gear_pitch_centerline_key),path}},
            QString::fromStdString(owner.name),int(owner.mech_gear.teeth)});
    }
    return result;
}
}

void MechanismDefinitionDialog::select_gear(const std::string& id) {
    const auto* part=pitch_source_?pitch_source_(id):nullptr;
    if(!part){status_->setText(tr("Unresolved connection"));return;}
    const auto path=InstancePath{{id}}.encoded();
    const auto options=gear_options(*part,path);
    if(options.empty()){status_->setText(tr("Select a component with a cylindrical gear."));return;}
    auto& pitch=*gear_pair_.pitch_transmission;
    auto& selected=member_row_?pitch.second:pitch.first;
    selected={};selected.reference.instance_path=path;
    if(options.size()==1)selected=options.front().support;
    inspected_members_.clear();
    if((member_row_?pitch.first:pitch.second).reference.instance_path.get().empty())
        member_row_=1-member_row_;
    else input_=Input::None;
    refresh();notify();
}

QString MechanismDefinitionDialog::gear_candidate(MechanismCoupling& candidate,bool& replace) const {
    const auto error=pitch_ratio(candidate,candidate.value,&candidate);
    if(!error.isEmpty())return error;
    bool matched=false;
    for(const auto& c:pending.couplings) {
        const bool same=c.first_joint==candidate.first_joint&&c.second_joint==candidate.second_joint;
        const bool reverse=c.first_joint==candidate.second_joint&&c.second_joint==candidate.first_joint;
        if(!same&&!reverse)continue;
        if(matched||c.kind!=MechanismCouplingKind::RotationRatio)return tr("These joints are already coupled.");
        matched=true;
        if(reverse) {
            std::swap(candidate.first_joint,candidate.second_joint);
            std::swap(candidate.pitch_transmission->first,candidate.pitch_transmission->second);
            const auto reversed=pitch_ratio(candidate,candidate.value);
            if(!reversed.isEmpty())return reversed;
        }
        if(c.pitch_transmission&&c.pitch_transmission!=candidate.pitch_transmission)
            return tr("These joints are already coupled.");
        candidate.id=c.id;candidate.handedness=c.handedness;
        replace=!c.pitch_transmission;
    }
    return {};
}

void MechanismDefinitionDialog::refresh_gears() {
    members_->setHorizontalHeaderLabels({"#",{},tr("Component"),{},tr("Cylindrical gear"),tr("Tooth count")});
    rows(members_,2);
    auto& pitch=*gear_pair_.pitch_transmission;
    for(int row=0;row<2;++row) {
        const auto& support=row?pitch.second:pitch.first;
        const auto key=support.reference.instance_path.get();
        const auto path=InstancePath::decode(key);
        const auto id=path.occurrence_ids.empty()?std::string{}:path.occurrence_ids.front();
        const auto* part=!id.empty()&&pitch_source_?pitch_source_(id):nullptr;
        members_->setItem(row,0,new QTableWidgetItem(QString::number(row+1)));
        auto* arrow=ui::build_reference_row_indicator([this,row]{arm(Input::Member,row);});
        ui::set_reference_row_populated(arrow,false);
        arrow->setToolTip(tr("Select a component with a cylindrical gear."));
        members_->setCellWidget(row,1,arrow);
        auto* field=new ui::ReferenceCellItem;
        members_->setItem(row,2,field);
        if(!id.empty())field->set_reference(QString::fromStdString(id));
        field->setText(id.empty()?tr("Vyberte…"):member_label(id));
        field->set_missing(!id.empty()&&!part);
        field->set_active_input(input_==Input::Member&&member_row_==row);
        field->set_inspected(inspected_members_.contains(id));
        auto* eye=ui::build_reference_inspection_button(part!=nullptr,inspected_members_.contains(id),[this,id](bool on) {
            if(on)inspected_members_.insert(id);else inspected_members_.erase(id);
            refresh();notify();
        });
        members_->setCellWidget(row,3,ui::centered_cell_widget(eye));
        if(!part)continue;
        auto options=gear_options(*part,key);
        auto* feature=new QComboBox(members_);feature->setObjectName("pitchFeature");
        feature->addItem(tr("Vyberte…"));
        for(const auto& option:options) {
            feature->addItem(option.name);
            if(option.support==support) {
                feature->setCurrentIndex(feature->count()-1);
                members_->setItem(row,5,new QTableWidgetItem(QString::number(option.teeth)));
            }
        }
        feature->setEnabled(options.size()>1);
        members_->setCellWidget(row,4,feature);
        connect(feature,&QComboBox::currentIndexChanged,this,[this,row,key,options=std::move(options)](int index) {
            if(index<0)return;
            auto& current=*gear_pair_.pitch_transmission;
            auto& chosen=row?current.second:current.first;
            chosen={};chosen.reference.instance_path=key;
            if(index)chosen=options.at(index-1).support;
            refresh();notify();
        });
    }
    auto candidate=gear_pair_;bool replace=false;
    const auto error=gear_candidate(candidate,replace);
    if(!error.isEmpty()){status_->setText(error);return;}
    const auto label=[&](const std::string& id){
        const auto j=std::ranges::find(pending.joints,id,&MechanismJoint::id);
        return QString::fromStdString(j->name.empty()?j->id:j->name);
    };
    auto text=tr("Joint ratio %1 → %2 = %3").arg(label(candidate.first_joint),label(candidate.second_joint),
        QLocale().toString(candidate.value,'g',9));
    if(replace)text+="\n"+tr("OK replaces the manual ratio with a link to these gears.");
    status_->setText(text);
}
