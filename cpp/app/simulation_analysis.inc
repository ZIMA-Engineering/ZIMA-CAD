void record_pressure_result(QDialog* dialog,const document::CfdStudy& row) {
    if(auto* tunnel=dynamic_cast<WindTunnelDialog*>(dialog))tunnel->record_load(row);
}

namespace {
class LoadAnalysis final:public ui::PropertiesSubWindow {
    std::vector<std::pair<QCheckBox*,simulation::LoadResult>> choices_;
    QLabel* summary_;
    void update_total() {
        std::vector<simulation::LoadResult> inputs;
        for(const auto& [check,data]:choices_)if(check->isChecked())inputs.push_back(data);
        const auto [sum,status]=simulation::combine_loads(inputs);
        const auto xyz=[&](kernel::Vec3 p) {
            return QStringLiteral("(%1, %2, %3)").arg(locale().toString(p.x,'g',8),
                locale().toString(p.y,'g',8),locale().toString(p.z,'g',8));
        };
        summary_->setText(status==simulation::Status::Ok?
            tr("Pressure only · XYZ   F %1 N   M %2 N·m").arg(xyz(sum.force_n),xyz(sum.moment_nm)):
            status==simulation::Status::DuplicateRegion?tr("Select only one pressure study per body occurrence."):
            tr("Select solved 3D studies. Recalculate missing or outdated results."));
    }
    bool submit() override{return true;}
public:
    LoadAnalysis(QWidget* parent,const workspace::Workspace& live)
        :PropertiesSubWindow(tr("Combined pressure loads"),parent) {
        setObjectName("simulationAnalysisDialog");setAttribute(Qt::WA_DeleteOnClose);
        set_initial_size({620,360});
        const auto id=live.active_document_id();
        auto* info=new QLabel(tr("Moments about the document origin. Only current results from this session are available."),this);
        info->setWordWrap(true);content_layout()->addWidget(info);
        summary_=new QLabel(this);summary_->setObjectName("combinedPressure");
        summary_->setWordWrap(true);
        const auto collect=[&](const auto& owner,const auto& lookup) {
            const auto& doc=owner.session.document();
            const auto mm=document::length_unit_mm(doc.document_units.at("Length"));
            auto* session=TunnelSession::for_document(parent,owner.runtime_identity);
            for(const auto& study:doc.cfd_studies) {
                if(!study.settings.contains("tunnelFrame"))continue;
                auto* check=new QCheckBox(QString::fromStdString(study.name).replace("&","&&"),this);
                content_layout()->addWidget(check);check->setEnabled(false);
                const auto it=session->loads.find(study.id);
                if(it==session->loads.end())continue;
                const auto& record=it->second;
                if(record.mm!=mm||record.definition!=study)continue;
                const auto& key=record.source.key;
                const auto* body=lookup(key);
                if(!body)continue;
                if(!body->shares_with(record.source.solid)) {
                    const auto& a=body->scene_independent_data();
                    const auto& b=record.source.solid.scene_independent_data();
                    if(a.kernel_shape.empty()||a.kernel_shape==kernel::kernel_body_compound||
                       a.kernel_shape!=b.kernel_shape||a.kernel_placements!=b.kernel_placements||
                       a.invalid_imported_geometry||!a.calculation_errors.empty())continue;
                }
                check->setEnabled(true);
                choices_.emplace_back(check,simulation::LoadResult{
                    {id,study.id,key.instance_path,key.source_document_id,key.body_id},record.load});
                connect(check,&QCheckBox::toggled,this,[this]{update_total();});
            }
        };
        if(const auto* part=live.open_part(id)) {
            const auto& history=part->session.calculated_boundaries();
            if(!history.empty()&&history.back().calculation_errors.empty())
                collect(*part,[&](const auto& key){return workspace::calculated_material_source(part->session,key.body_id);});
        } else if(const auto* assembly=live.open_assembly(id)) {
            const auto bodies=workspace::assembly_fem_published_bodies(live,id);
            collect(*assembly,[&](const auto& key)->const kernel::BodySnapshot* {
                for(const auto& candidate:bodies)if(candidate.source==key)return &candidate.geometry;
                return nullptr;
            });
        }
        content_layout()->addWidget(summary_);update_total();
    }
};
}
QDialog* simulation_analysis(QWidget* parent,const workspace::Workspace& live) {
    return new LoadAnalysis(parent,live);
}
