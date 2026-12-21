// The list refers to the current mesh only. The definition retains authored
// member identities and embeds one copy of each used section.
void prune_profiles(wire::Definition& d){
    std::vector<unsigned> ids(d.profiles.size()+1);
    for(const auto& section:d.sections)ids.at(section.profile)=1;
    unsigned n=0;
    for(unsigned i=1;i<ids.size();++i)if(ids[i]){
        if(n!=i-1)d.profiles[n]=std::move(d.profiles[i-1]);
        ids[i]=++n;
    }
    d.profiles.resize(n);
    for(auto& section:d.sections)if(section.profile)section.profile=ids[section.profile];
}

void section_wire(kernel::ViewerMesh& out,const wire::Definition& d,int index,V a,V b,V center,double unit){
    using namespace kernel;
    const auto& sec=d.sections.at(index);
    if(!sec.profile)return;
    const auto x=dimension_unit(dimension_sub(b,a));
    const auto ref=dimension_cross({0,0,1},x);
    const auto y0=dimension_unit(std::hypot(ref.x,ref.y,ref.z)>1e-10?ref:dimension_cross(x,{1,0,0}));
    const auto angle=std::remainder(sec.profile_deg,360.)*std::numbers::pi/180.;
    const auto y=dimension_add(dimension_scale(y0,std::cos(angle)),dimension_scale(dimension_cross(x,y0),std::sin(angle)));
    const auto z=dimension_cross(x,y);
    for(const auto& loop:d.profiles.at(sec.profile-1).loops){
        auto& e=out.edges.emplace_back();
        e.reference={"wire:profile:"+std::to_string(index),"fem:region:wire:profile",{}};
        e.color="#28D5CC";e.overlay=true;
        const auto add=[&](double u,double v){
            e.points.push_back(dimension_add(center,dimension_add(dimension_scale(y,u/unit),dimension_scale(z,v/unit))));
        };
        for(const auto& p:loop){
            add(p.y,p.z);
            const int count=int(std::ceil(std::abs(p.sweep)*36/std::numbers::pi));
            for(int j=1;j<count;++j){
                const double t=p.sweep*j/count,c=std::cos(t),s=std::sin(t);
                add(p.cy+(p.y-p.cy)*c-(p.z-p.cz)*s,p.cz+(p.y-p.cy)*s+(p.z-p.cz)*c);
            }
        }
        e.points.push_back(e.points.front());
    }
}

class MemberAssignment final:public ui::PropertiesSubWindow {
    const wire::Definition& initial_;
    std::optional<document::TrussProfile> shape_;
    QTableWidget* table_=new QTableWidget(0,3);
    QLineEdit* angle_{};
    QLineEdit* torsion_{};
    QLabel* caption_{};
    QPushButton* browse_{};
    std::set<int> inspected_;
    QLineEdit *temperature_{},*expansion_{};
    const wire::Mesh* cable_mesh_{};
    QCheckBox* cable_{};
    QLineEdit* tension_{};
    void read_tension(){
        if(!tension_||tension_->isModified()||picked.empty())return;
        const auto initial=initial_.sections.at(*picked.begin()).cable_initial_N.value_or(0.);
        for(auto i:picked)if(initial_.sections.at(i).cable_initial_N.value_or(0.)!=initial){
            tension_->clear();
            return;
        }
        auto format=locale();format.setNumberOptions(QLocale::OmitGroupSeparator);
        tension_->setText(format.toString(initial,'g',17));
    }
    QComboBox *source_{},*axis_{};
    QLabel* material_note_{};
    MaterialAxes* axes_{};
    std::array<std::optional<wire::MaterialInput>,3> catalog_{};
    std::map<std::string,std::array<std::optional<wire::MaterialInput>,3>> sources_;
    // Resolve each distinct occurrence only once in this editing session.
    const wire::MaterialInput* choice(int member)const{
        const auto& s=initial_.sections.at(member);
        const auto& path=initial_.sketches.at(s.sketch).occurrence;
        const auto sel=source_->currentIndex();
        if(sel==2)return nullptr;
        const auto it=sources_.find(path);
        if(!sel&&it==sources_.end())return nullptr;
        const auto& options=sel?catalog_:it->second;
        if(options[0]&&!options[0]->material.axis)return &*options[0];
        const auto& opt=options.at(axis_->currentIndex());
        return opt?&*opt:nullptr;
    }
    void update_material(){
        bool valid=!picked.empty(),directional=false;
        const wire::MaterialInput* first=nullptr;
        bool mixed=false;
        for(auto i:picked){
            if(source_->currentIndex()==2)break;
            const auto& s=initial_.sections.at(i);
            const auto& path=initial_.sketches.at(s.sketch).occurrence;
            if(source_->currentIndex()==0&&!sources_.contains(path)&&part_material){
                auto& input=sources_[path];
                try{input=part_material(initial_.sketches.at(s.sketch));}
                catch(const std::exception&){valid=false;}
            }
            const auto* mat=choice(i);
            if(!mat){valid=false;directional=true;continue;}
            if(mat->material.axis)directional=true;
            if(!first)first=mat;
            if(mat->material!=first->material||mat->young_MPa!=first->young_MPa)mixed=true;
        }
        if(source_->currentIndex()==1&&!catalog_[0]&&!catalog_[1]&&!catalog_[2])valid=false;
        browse_->setEnabled(source_->currentIndex()==1);
        axis_->setEnabled(directional);
        axes_->select(directional?axis_->currentIndex()+1:0);
        QString note;
        if(source_->currentIndex()==2)note=tr("Keep E and G as numeric values. Use the study density.");
        else if(picked.empty())note=tr("Pick members in the 3D view. Pick again to remove.");
        else if(!valid)note=tr("Choose a material with density, E and G for this direction, or use numeric properties.");
        else if(mixed)note=tr("Each member uses its source Part material.");
        else if(first)note=QString::fromStdString(first->material.name)+"\nE = "+number(first->young_MPa,7)+" MPa     G = "+
            number(first->material.shear_MPa,7)+" MPa\nρ = "+number(first->material.density_kg_m3,7)+" kg/m³";
        int row=0;
        bool thermal_load=false;
        for(int i:picked){
            auto* item=static_cast<ui::ReferenceCellItem*>(table_->item(row++,1));
            const auto* mat=choice(i);
            const auto& section=initial_.sections.at(i);
            thermal_load|=mat&&section.temperature.delta_K!=0.;
            auto text=target(true,i);
            if(mat)text+=" · "+member_material_text(mat->material);
            else if(source_->currentIndex()==2)text+=" · "+tr("Numeric properties");
            if(item&&item->reference()!=text){
                item->set_reference(text);item->setText(text);item->setToolTip(text);
            }
        }
        if(thermal_load)note+="\n"+tr("Active thermal loads keep their expansion coefficient. Check it in Thermal expansion.");
        material_note_->setText(note);
        buttons()->button(QDialogButtonBox::Ok)->setEnabled(valid);
    }
    QCheckBox* all_{};
    QPushButton* component_{};
    QComboBox* occurrences_{};
    std::optional<document::MemberTemperature> original_;
    document::MemberTemperature inputs()const{
        if(expansion_->text().isEmpty()&&value(temperature_)==0.)return {};
        const double alpha=original_&&expansion_->text()==number(original_->expansion_per_K*1.e6)?original_->expansion_per_K:value(expansion_)*1.e-6;
        return {value(temperature_),alpha};
    }
    static double value(const QLineEdit* input){
        bool ok=false;
        QLocale locale;locale.setNumberOptions(QLocale::RejectGroupSeparator);
        const auto text=input->text().trimmed();
        auto v=locale.toDouble(text,&ok);
        if(!ok)v=text.toDouble(&ok);
        if(!ok||!std::isfinite(v))throw std::invalid_argument("Invalid section value");
        return v;
    }
    wire::Definition definition(bool preview)const{
        auto d=initial_;
        if(source_){
            if(preview)return d;
            for(auto i:picked){
                auto& s=d.sections.at(i);
                if(source_->currentIndex()==2)s.material.reset();
                else if(const auto* mat=choice(i))mat->assign(s);
                else throw std::invalid_argument("Incomplete member material");
            }
            document::validate_truss(d,true);
            return d;
        }
        if(cable_){
            if(preview)return d;
            std::optional<double> initial;
            if(cable_->isChecked())initial=value(tension_);
            for(auto i:picked)d.sections.at(i).cable_initial_N=initial;
            document::validate_truss(d,true);
            return d;
        }
        if(temperature_){
            if(preview)return d;
            const auto temp=inputs();
            if(temp.delta_K!=0&&temp.expansion_per_K==0)throw std::invalid_argument("Missing expansion coefficient");
            for(auto i:picked)d.sections.at(i).temperature=temp;
            document::validate_truss(d,true);
            return d;
        }
        if(!shape_||picked.empty())return d;
        const auto& p=*shape_;
        const auto it=std::ranges::find(d.profiles,p);
        const auto id=unsigned(it-d.profiles.begin())+1;
        if(it==d.profiles.end())d.profiles.push_back(p);
        const double degrees=value(angle_);
        for(int i:picked){
            auto& m=d.sections.at(i);
            m.profile=id;m.profile_deg=degrees;m.area_mm2=p.area_mm2;
            if(d.frame){
                m.bending.iy_mm4=p.iy_mm4;m.bending.iz_mm4=p.iz_mm4;
                m.bending.roll_deg=degrees+p.principal_deg;
                if(!preview)m.bending.torsion_mm4=value(torsion_);
            }
        }
        if(!preview){prune_profiles(d);document::validate_truss(d,true);}
        return d;
    }
    void refresh(){
        buttons()->button(QDialogButtonBox::Ok)->setEnabled((temperature_||shape_||cable_)&&!picked.empty()&&!choosing());
        if(source_)update_material();
        if(all_){
            const QSignalBlocker block(all_);all_->setChecked(picked.size()==initial_.sections.size());
        }
        if(shape_)caption_->setText(QString::fromStdString(shape_->name)+"\nA = "+number(shape_->area_mm2,8)+
            " mm²    Iy = "+number(shape_->iy_mm4,8)+" mm⁴    Iz = "+number(shape_->iz_mm4,8)+" mm⁴");
        if(!preview||choosing())return;
        try{const auto d=definition(true);preview(d);}
        catch(const std::exception&){preview(initial_);}
    }
    void rows(){
        table_->setRowCount(0);table_->setRowCount(int(picked.size())+1);
        int row=0;
        for(int i:picked){
            auto* item=new ui::ReferenceCellItem;
            auto text=target(true,i);
            item->set_reference(text);item->setText(text);
            item->set_inspected(inspected_.contains(i));
            table_->setItem(row,1,item);
            auto* indicator=ui::build_reference_row_indicator([this,i]{toggle(i);});
            ui::set_reference_row_populated(indicator,true);table_->setCellWidget(row,0,indicator);
            auto* eye=ui::build_reference_inspection_button(true,inspected_.contains(i),[this,i,item](bool checked){
                if(checked)inspected_.insert(i);else inspected_.erase(i);
                item->set_inspected(checked);table_->viewport()->update();refresh();
            });
            table_->setCellWidget(row++,2,ui::centered_cell_widget(eye));
        }
        auto* add=ui::build_reference_row_indicator([]{});
        ui::set_reference_row_populated(add,false);table_->setCellWidget(row,0,add);
        auto* pending=new ui::ReferenceCellItem;
        pending->set_active_input(picking);table_->setItem(row,1,pending);
        table_->scrollToBottom();refresh();
    }
public:
    bool picking{true};
    std::set<int> picked;
    std::function<void()> browse;
    std::function<std::array<std::optional<wire::MaterialInput>,3>(const document::TrussSketch&)> part_material;
    bool material()const{return source_!=nullptr;}
    int material_axis(int i)const{
        const auto* input=source_?choice(i):nullptr;
        return input?int(input->material.axis):0;
    }
    void begin_material(std::set<int> selection){
        if(!selection.empty()){
            const auto& s=initial_.sections.at(*selection.begin());
            if(s.material){
                const auto axis=std::max(1u,s.material->axis)-1;
                axis_->setCurrentIndex(int(axis));
                if(!s.material->from_part){
                    catalog_[axis]=wire::MaterialInput{*s.material,s.young_MPa,s.temperature.expansion_per_K};
                    source_->setCurrentIndex(1);
                }
            }
        }
        select_members(std::move(selection));
    }
    void load_material(const QString& path){
        if(path.isEmpty())return;
        try{
            const auto values=document::load_material_library(std::filesystem::u8path(path.toStdString()));
            for(unsigned i=0;i<3;++i)catalog_[i]=wire::member_material(values,false,i+1);
            source_->setCurrentIndex(1);
            axis_->setCurrentIndex(0);
            refresh();
        }catch(const std::exception&){
            catalog_={};refresh();
            show_submission_error(tr("Choose a material with density, E and G for this direction, or use numeric properties."));
        }
    }
    void select_members(std::set<int> selection){
        inspected_.clear();picked=std::move(selection);rows();
    }
    std::function<void(const wire::Definition&)> preview;
    std::function<void(wire::Definition)> commit;
    std::function<void(bool)> switch_view;
    std::function<void(const std::string&)> choose_part;
    bool choosing()const{return component_&&component_->isChecked();}
    bool thermal()const{return temperature_!=nullptr;}
    MemberAssignment(QWidget* parent,const wire::Definition& data,bool heat,const std::vector<wire::Occurrence>& available,
                     const wire::Mesh* cable_mesh=nullptr,bool materials=false)
        :PropertiesSubWindow(materials?tr("Member material"):cable_mesh?tr("Cable"):heat?tr("Thermal expansion"):tr("Assign section"),parent),
         initial_(data),cable_mesh_(cable_mesh){
        setObjectName("wireFemProfiles");setAttribute(Qt::WA_DeleteOnClose);setProperty("expandBottomTable",true);
        set_initial_size({445,data.frame?510:435});
        auto* hint=new QLabel(tr("Pick members in the 3D view. Pick again to remove."));
        hint->setWordWrap(true);content_layout()->addWidget(hint);
        if(materials){
            setObjectName("wireFemMaterials");set_initial_size({540,525});
            auto* form=new QFormLayout;
            source_=new QComboBox;source_->setObjectName("wireMaterialSource");
            source_->addItems({tr("From Part"),tr("From library"),tr("Numeric properties")});
            auto* top=new QHBoxLayout;top->addWidget(source_,1);
            browse_=new QPushButton(tr("Choose material…"));browse_->setObjectName("wireMaterialChoose");
            top->addWidget(browse_);form->addRow(top);
            axis_=new QComboBox;axis_->setObjectName("wireMaterialAxis");
            for(int i=1;i<=3;++i)axis_->addItem(tr("Axis %1").arg(i));
            form->addRow(tr("Along member"),axis_);
            material_note_=new QLabel;material_note_->setWordWrap(true);material_note_->setTextFormat(Qt::PlainText);
            form->addRow(material_note_);
            axes_=new MaterialAxes;
            auto* line=new QHBoxLayout;line->addLayout(form,2);line->addWidget(axes_,1);
            content_layout()->addLayout(line);
            auto* tip=new QLabel(tr("Only this study changes. For directional materials, torsion uses G12 for axes 1 and 2, G13 for axis 3."));
            tip->setWordWrap(true);content_layout()->addWidget(tip);
            auto* group=new QHBoxLayout;
            all_=new QCheckBox(tr("All members"));all_->setObjectName("wireAllMaterials");
            group->addWidget(all_);
            auto* cables=new QPushButton(tr("Select cables"));cables->setObjectName("wireMaterialCables");
            cables->setEnabled(wire::has_cables(data));group->addWidget(cables);
            content_layout()->addLayout(group);
            connect(cables,&QPushButton::clicked,this,[this]{
                std::set<int> sel;
                for(int i=0;i<int(initial_.sections.size());++i)if(initial_.sections[i].cable_initial_N)sel.insert(i);
                select_members(std::move(sel));
            });
            connect(all_,&QCheckBox::toggled,this,[this](bool on){
                std::set<int> sel;
                if(on)for(int i=0;i<int(initial_.sections.size());++i)sel.insert(i);
                select_members(std::move(sel));
            });
            connect(source_,&QComboBox::currentIndexChanged,this,[this]{refresh();});
            connect(axis_,&QComboBox::currentIndexChanged,this,[this]{refresh();});
            connect(browse_,&QPushButton::clicked,this,[this]{if(browse)browse();});
        }else if(cable_mesh_){
            setObjectName("wireFemCables");
            set_initial_size({465,460});
            cable_=new QCheckBox(tr("Cable"));
            cable_->setObjectName("wireCableEnabled");cable_->setChecked(true);
            tension_=new QLineEdit("0");tension_->setObjectName("wireCableTension");
            auto* form=new QFormLayout;
            form->addRow(cable_);
            form->addRow(tr("Initial tension per cable [N]"),tension_);
            connect(cable_,&QCheckBox::toggled,tension_,&QWidget::setEnabled);
            auto* help=new QLabel(tr("Straight cables carry tension only. Static analysis ignores sag. Clear Cable to restore ordinary members."));
            help->setWordWrap(true);
            form->addRow(help);
            auto* axes=new QHBoxLayout;
            for(int axis=0;axis<3;++axis){
                const auto name=QString(QChar('X'+axis));
                auto* pick=new QPushButton(name);
                pick->setObjectName("wireCableAxis"+name);
                pick->setAutoDefault(false);
                axes->addWidget(pick);
                connect(pick,&QPushButton::clicked,this,[this,axis]{
                    std::set<int> parallel;
                    for(std::size_t i=0;i<cable_mesh_->members.size();++i){
                        const auto& m=cable_mesh_->members[i];
                        if(m.arc.sweep)continue;
                        const auto delta=kernel::dimension_sub(cable_mesh_->nodes[m.b],cable_mesh_->nodes[m.a]);
                        const XYZ components{delta.x,delta.y,delta.z};
                        if(std::hypot(components[(axis+1)%3],components[(axis+2)%3])<=wire::tolerance_mm)
                            parallel.insert(int(i));
                    }
                    inspected_.clear();
                    picked=std::move(parallel);
                    read_tension();
                    rows();
                });
            }
            form->addRow(tr("Select parallel members"),axes);
            content_layout()->addLayout(form);
        }else if(heat){
            setObjectName("wireFemTemperature");
            set_initial_size({440,415});
            auto* form=new QFormLayout;
            temperature_=new QLineEdit("0");temperature_->setObjectName("wireDeltaT");
            expansion_=new QLineEdit;expansion_->setObjectName("wireAlpha");
            form->addRow(tr("Temperature change ΔT [K]"),temperature_);
            form->addRow(tr("Expansion coefficient α [10⁻⁶/K]"),expansion_);
            content_layout()->addLayout(form);
            auto* help=new QLabel(tr("Enter a negative change for cooling. Set ΔT to zero to remove the thermal load."));
            help->setWordWrap(true);content_layout()->addWidget(help);
            all_=new QCheckBox(tr("All members"));all_->setObjectName("wireAllTemperatures");
            content_layout()->addWidget(all_);
            connect(all_,&QCheckBox::toggled,this,[this](bool on){
                inspected_.clear();picked.clear();
                if(on)for(int i=0;i<int(initial_.sections.size());++i)picked.insert(i);
                rows();
            });
        }else{
            angle_=new QLineEdit("0");caption_=new QLabel;browse_=new QPushButton(tr("Choose profile…"));
            browse_->setObjectName("wireFemChooseProfile");
            connect(browse_,&QPushButton::clicked,this,[this]{browse();});
            auto* choices=new QHBoxLayout;choices->addWidget(browse_);content_layout()->addLayout(choices);
            if(std::ranges::any_of(available,[](const auto& a){return !a.path.empty();})){
                component_=new QPushButton(tr("Choose from assembly…"));component_->setObjectName("wireChooseOccurrence");
                component_->setCheckable(true);choices->addWidget(component_);
                occurrences_=new QComboBox;occurrences_->setObjectName("wireProfileOccurrences");
                occurrences_->addItem(tr("Pick a part in the view or select it here."));
                for(const auto& a:available)if(!a.path.empty())occurrences_->addItem(QString::fromStdString(a.name),QString::fromStdString(a.path));
                occurrences_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
                occurrences_->hide();content_layout()->addWidget(occurrences_);
                connect(component_,&QPushButton::toggled,this,[this,hint](bool on){
                    hint->setVisible(!on);occurrences_->setVisible(on);occurrences_->setCurrentIndex(0);
                    browse_->setEnabled(!on);table_->setEnabled(!on);switch_view(on);refresh();
                });
                connect(occurrences_,&QComboBox::activated,this,[this](int i){
                    if(i>0)choose_part(occurrences_->itemData(i).toString().toStdString());
                });
            }
            caption_->setWordWrap(true);caption_->setTextFormat(Qt::PlainText);content_layout()->addWidget(caption_);
            auto* form=new QFormLayout;
            auto* spin=new QHBoxLayout;
            angle_->setObjectName("wireFemProfileAngle");spin->addWidget(angle_);
            for(int turn:{-90,90}){
                auto* b=new QPushButton(turn>0?"+90°":"−90°");spin->addWidget(b);
                connect(b,&QPushButton::clicked,this,[this,turn]{
                    try{angle_->setText(number(value(angle_)+turn));}catch(const std::exception&){angle_->setFocus();}
                });
            }
            form->addRow(tr("Profile angle [°]"),spin);
            if(data.frame){
                torsion_=new QLineEdit;
                torsion_->setObjectName("wireFemProfileJ");
                form->addRow("J [mm⁴]",torsion_);
                auto* note=new QLabel(tr("Enter the torsion constant J from the section table. E and G stay unchanged."));
                note->setWordWrap(true);form->addRow(note);
            }
            content_layout()->addLayout(form);
        }
        table_->setObjectName("wireFemProfileMembers");
        table_->horizontalHeader()->hide();table_->setSelectionMode(QAbstractItemView::NoSelection);
        table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
        table_->setColumnWidth(0,30);table_->setColumnWidth(2,32);
        table_->horizontalHeader()->setSectionResizeMode(1,QHeaderView::Stretch);
        ui::install_reference_cell_delegate(table_);content_layout()->addWidget(table_,1);
        connect(table_,&QTableWidget::cellClicked,this,[this](int row,int col){
            if(col!=1)return;
            picking=true;
            static_cast<ui::ReferenceCellItem*>(table_->item(table_->rowCount()-1,1))->set_active_input(true);
            table_->viewport()->update();
            if(row<table_->rowCount()-1)table_->scrollToBottom();
        });
        if(angle_)connect(angle_,&QLineEdit::textChanged,this,[this]{refresh();});
        rows();
    }
    void end(){
        picking=false;
        static_cast<ui::ReferenceCellItem*>(table_->item(table_->rowCount()-1,1))->set_active_input(false);
        table_->viewport()->update();
    }
    bool inspecting(int i)const{return inspected_.contains(i);}
    void toggle(int i){
        if(cable_mesh_&&cable_mesh_->members.at(i).arc.sweep){
            show_submission_error(tr("Select straight members only."));
            return;
        }
        if(picked.erase(i))inspected_.erase(i);
        else{
            picked.insert(i);
            const auto& s=initial_.sections.at(i);
            if(temperature_){
                if(picked.size()==1&&!temperature_->isModified()&&!expansion_->isModified()){
                    original_=s.temperature;
                    temperature_->setText(number(s.temperature.delta_K));
                    expansion_->setText(s.temperature.expansion_per_K?number(s.temperature.expansion_per_K*1.e6):QString{});
                }
            }else if(!source_&&!cable_&&!shape_&&s.profile){
                shape_=initial_.profiles.at(s.profile-1);
                angle_->setText(number(s.profile_deg));
                if(initial_.frame)torsion_->setText(number(s.bending.torsion_mm4));
            }
        }
        read_tension();
        rows();
    }
    void from_assembly(document::TrussProfile p,std::optional<double> angle){
        if(initial_.frame&&shape_!=p)torsion_->clear();
        shape_=std::move(p);
        if(angle)angle_->setText(number(*angle));
        component_->setChecked(false);
    }
    void end_component(){if(choosing())component_->setChecked(false);}
    void load(const QString& path){
        try{
            const QFileInfo info(path);
            if(info.suffix().compare("prtz",Qt::CaseInsensitive))throw std::invalid_argument("Expected a Part");
            auto profile=ui::run_background_task([&]{
                return document::read_member_profile(document::PartDocument::load(std::filesystem::u8path(path.toStdString())),
                                                     info.completeBaseName().toStdString());
            });
            if(initial_.frame&&shape_!=profile)torsion_->clear();
            shape_=std::move(profile);refresh();
        }catch(const std::exception&){
            show_submission_error(tr("Select a Part whose first body starts with a closed sketch of lines and circular arcs."));
        }
    }
    bool submit()override{
        if((!source_&&!shape_&&!temperature_&&!cable_)||picked.empty()||choosing())return false;
        try{commit(definition(false));return true;}
        catch(const std::exception& e){
            if(qEnvironmentVariableIsSet("ZIMA_VERIFY_WIRE_FEM"))std::cerr<<"Assign section "<<e.what()<<std::endl;
            if(source_){show_submission_error(tr("Choose a material with density, E and G for this direction, or use numeric properties."));return false;}
            if(cable_){show_submission_error(tr("Enter a nonnegative initial tension."));return false;}
            if(temperature_){show_submission_error(tr("Check ΔT and enter a nonzero expansion coefficient for a thermal load."));return false;}
            show_submission_error(tr("Check the profile angle and enter a positive torsion constant for a frame."));return false;}
    }
};
