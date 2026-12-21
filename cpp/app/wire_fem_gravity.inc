// Study-local body load, expressed in the model axes rather than the camera.
class MemberGravityDialog final:public ui::PropertiesSubWindow {
    using Gravity=document::MemberGravity;
    QCheckBox* enabled_;
    QLineEdit *azimuth_,*elevation_,*acceleration_,*density_;
    QLabel* summary_;
    double volume_m3_;
    Gravity settings_;
    static double value(QLineEdit* field){
        auto locale=QLocale();
        locale.setNumberOptions(QLocale::RejectGroupSeparator);
        bool ok=false;
        const auto text=field->text().trimmed();
        auto v=locale.toDouble(text,&ok);
        if(!ok)v=text.toDouble(&ok);
        if(!ok||!std::isfinite(v))throw std::invalid_argument("Invalid gravity input");
        return v;
    }
    void update_preview(){
        Gravity next=settings_;
        next.enabled=enabled_->isChecked();
        if(next.enabled){
            try{
                next.azimuth_deg=value(azimuth_);
                next.elevation_deg=value(elevation_);
                next.density_kg_m3=value(density_);
                next.acceleration_m_s2=value(acceleration_);
                const double mass=volume_m3_*next.density_kg_m3;
                const double weight=mass*next.acceleration_m_s2;
                if(std::abs(next.elevation_deg)>90.||next.density_kg_m3<=0.||next.acceleration_m_s2<=0.||
                   !std::isfinite(weight)||weight<=0.)throw std::invalid_argument("Invalid gravity range");
                summary_->setText(tr("Member mass")+"   "+number(mass,7)+" kg     ·     "+tr("Weight")+"   "+number(weight,7)+" N");
            }catch(const std::invalid_argument&){
                summary_->setText(tr("Enter positive density and acceleration. Elevation must be between −90° and +90°."));
                buttons()->button(QDialogButtonBox::Ok)->setEnabled(false);
                next.enabled=false;
                if(preview)preview(next);
                return;
            }
        }else summary_->clear();
        buttons()->button(QDialogButtonBox::Ok)->setEnabled(true);
        settings_=next;
        if(preview)preview(next);
    }
public:
    std::function<void(Gravity)> preview,commit;
    MemberGravityDialog(const wire::Mesh& mesh,const wire::Definition& data,QWidget* parent)
        :PropertiesSubWindow(tr("Gravity"),parent),
         volume_m3_(wire::member_mass_kg(mesh,data)/data.gravity.density_kg_m3),settings_(data.gravity){
        setObjectName("wireFemGravityDialog");setAttribute(Qt::WA_DeleteOnClose);set_initial_size({475,400});
        enabled_=new QCheckBox(tr("Include self-weight"));
        enabled_->setObjectName("wireGravityEnabled");enabled_->setChecked(settings_.enabled);
        content_layout()->addWidget(enabled_);
        auto* panel=new QWidget;
        auto* form=new QFormLayout(panel);form->setContentsMargins(0,0,0,0);
        content_layout()->addWidget(panel);
        panel->setEnabled(settings_.enabled);
        const auto field=[&](const QString& name,const QString& title,double v){
            auto* input=new QLineEdit(number(v));input->setObjectName("wireGravity"+name);
            form->addRow(title,input);
            connect(input,&QLineEdit::textChanged,this,[this]{update_preview();});
            return input;
        };
        auto* axes=new QHBoxLayout;
        for(int i=0;i<6;++i){
            auto* button=new QPushButton(QString(i%2?"−":"+")+QChar('X'+i/2));
            button->setObjectName("wireGravityAxis"+QString::number(i));button->setAutoDefault(false);
            axes->addWidget(button);
            connect(button,&QPushButton::clicked,this,[this,i]{
                constexpr int az[]={0,180,90,-90,0,0};
                {QSignalBlocker block(azimuth_);azimuth_->setText(number(az[i]));}
                {QSignalBlocker block(elevation_);elevation_->setText(number(i==4?90.:i==5?-90.:0.));}
                update_preview();
            });
        }
        form->addRow(tr("Direction"),axes);
        azimuth_=field("Azimuth",tr("Azimuth [°]"),settings_.azimuth_deg);
        elevation_=field("Elevation",tr("Elevation [°]"),settings_.elevation_deg);
        auto* hint=new QLabel(tr("Azimuth runs from +X toward +Y. Elevation is measured from the XY plane toward +Z."));
        hint->setWordWrap(true);form->addRow(hint);
        auto* planets=new QHBoxLayout;
        const auto preset=[&](const QString& name,const QString& text,double g){
            auto* button=new QPushButton(text);
            button->setObjectName("wireGravity"+name);button->setAutoDefault(false);
            planets->addWidget(button);
            connect(button,&QPushButton::clicked,this,[this,g]{acceleration_->setText(number(g));});
        };
        preset("Earth",tr("Earth"),9.80665);
        preset("Mars",tr("Mars"),3.71);
        preset("Moon",tr("Moon"),1.62);
        form->addRow(tr("Presets"),planets);
        acceleration_=field("Acceleration",tr("Acceleration")+" [m/s²]",settings_.acceleration_m_s2);
        density_=field("Density",tr("Density")+" [kg/m³]",settings_.density_kg_m3);
        auto* note=new QLabel(tr("One density applies to all members. Only the static load includes self-weight."));
        note->setWordWrap(true);form->addRow(note);
        summary_=new QLabel;summary_->setWordWrap(true);summary_->setObjectName("wireGravitySummary");
        content_layout()->addWidget(summary_);
        connect(enabled_,&QCheckBox::toggled,panel,&QWidget::setEnabled);
        connect(enabled_,&QCheckBox::toggled,this,[this]{update_preview();});
        update_preview();
    }
    bool submit()override{
        try{commit(settings_);return true;}
        catch(const std::exception&){show_submission_error(tr("Could not save gravity settings."));return false;}
    }
};
