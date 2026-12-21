// Shared by the section and finite-wing studies. Standard air is evaluated
// at full precision. Only measured inputs use the rounded editor values.
class AirControls final:public QWidget {
    QComboBox* mode_;
    QDoubleSpinBox *height_,*temperature_,*pressure_;
    QLabel* report_;
    double manual_T_=15.,manual_p_=101.325;
    bool manual() const {return mode_->currentIndex()==1;}
    void sync() {
        height_->setEnabled(!manual());
        temperature_->setEnabled(manual());
        pressure_->setEnabled(manual());
        const auto air=flow::Air::standard(height_->value());
        QSignalBlocker t(temperature_),p(pressure_);
        temperature_->setValue(manual()?manual_T_:air.temperature_K-273.15);
        pressure_->setValue(manual()?manual_p_:air.pressure_Pa*.001);
    }
public:
    AirControls(QWidget* parent,const std::function<void()>& modified,bool compact=false):QWidget(parent) {
        auto* layout=new QVBoxLayout(this);
        layout->setContentsMargins(0,0,0,0);
        auto* row=new QHBoxLayout;
        layout->addLayout(row);
        mode_=new QComboBox(this);
        mode_->setObjectName("airMode");
        mode_->addItems({tr("Standard atmosphere"),tr("Measured air")});
        row->addWidget(mode_,1);
        const auto add=[&](const QString& name,const char* id,double lo,double hi,int digits,const QString& unit) {
            auto* spin=new ui::DecimalDoubleSpinBox(this);
            spin->setObjectName(id);
            spin->setDecimals(digits);spin->setRange(lo,hi);spin->setSuffix(unit);
            spin->setKeyboardTracking(false);
            auto* label=new QLabel(name,this);
            label->setBuddy(spin);
            row->addWidget(label);row->addWidget(spin,1);
            return spin;
        };
        height_=add(tr("Altitude"),"airAltitude",0.,20000.,0," m");
        height_->setSingleStep(500.);
        height_->setToolTip(tr("Geopotential altitude above sea level"));
        if(compact){row=new QHBoxLayout;layout->addLayout(row);}
        temperature_=add(tr("Air temperature"),"airTemperature",-100.,100.,2," °C");
        pressure_=add(tr("Absolute pressure"),"airPressure",1.,200.,3," kPa");
        report_=new QLabel(this);
        report_->setObjectName("airReport");
        report_->setWordWrap(true);
        layout->addWidget(report_);
        sync();
        connect(mode_,&QComboBox::currentIndexChanged,this,[this,modified]{sync();modified();});
        connect(height_,&QDoubleSpinBox::valueChanged,this,[this,modified]{sync();modified();});
        connect(temperature_,&QDoubleSpinBox::valueChanged,this,[this,modified](double t){manual_T_=t;modified();});
        connect(pressure_,&QDoubleSpinBox::valueChanged,this,[this,modified](double p){manual_p_=p;modified();});
    }
    void store(AirfoilLoadSettings& load) const {
        load.manual_air=manual();load.altitude_m=height_->value();
        load.temperature_C=manual_T_;load.pressure_kPa=manual_p_;
    }
    void restore(const AirfoilLoadSettings& load) {
        manual_T_=load.temperature_C;manual_p_=load.pressure_kPa;
        height_->setValue(load.altitude_m);
        mode_->setCurrentIndex(load.manual_air?1:0);
    }
    flow::Air state() const {
        return manual()?flow::Air::measured(manual_T_,manual_p_*1000.):flow::Air::standard(height_->value());
    }
    void report(double speed,std::optional<double> chord) {
        const auto a=state();
        const auto number=[&](double v){return locale().toString(v,'g',5);};
        report_->setToolTip(chord?tr("Dry air. Re uses the root chord. T₀ is the ideal stagnation temperature of the air."):
                                   tr("Dry air. T₀ is the ideal stagnation temperature of the air."));
        auto text=QStringLiteral("ρ  %1 kg/m³     ·     q  %2 Pa     ·     a  %3 m/s     ·     M  %4")
            .arg(number(a.density()),number(a.dynamic_pressure(speed)),number(a.sound_speed()),number(speed/a.sound_speed()));
        if(chord)text+=QStringLiteral("     ·     Re  ")+(*chord>0.?number(a.reynolds(speed,*chord)):QStringLiteral("—"));
        report_->setText(text+QStringLiteral("     ·     T₀  %1 °C").arg(locale().toString(a.stagnation_C(speed),'f',3)));
    }
};
