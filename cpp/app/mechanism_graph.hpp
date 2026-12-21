#pragma once
#include "mechanism_load_plot.hpp"
#include "load_history_text.hpp"
#include "fem_load_snapshot.hpp"
#include "wankel_section.hpp"
#include "time_series_chart.hpp"
#include <QCheckBox>
#include <QLabel>
#include <QLineEdit>
#include <QComboBox>
#include <QHBoxLayout>
#include <QPainter>
#include <QPushButton>
#include <QVBoxLayout>
#include <functional>

namespace zima::app {

class MechanismChart final : public TimeSeriesChart {
public:
    explicit MechanismChart(QWidget* owner):TimeSeriesChart(owner) {
        setObjectName("mechanismChart");
        setMinimumHeight(232);
        setToolTip(tr("Drag to seek. Speed, acceleration and path length are numerical estimates in simulation time."));
    }
};

class MechanismGraph final : public QWidget {
    using Data=MechanismSamples;
    Data data_;
    QComboBox *quantity_,*signal_;
    QPushButton* toggle_;
    MechanismChart* chart_;
    QComboBox *domain_,*output_;
    QWidget* input_row_;
    QLineEdit* knots_;
    QCheckBox* repeat_;
    QLabel* input_unit_;
    WankelSection* section_;
    QWidget* study_;
    QPushButton *solve_,*transfer_;
    std::optional<RotorFemResponse> response_;
    double peak_pressure_{};
    std::optional<MechanismLoadPlot> load_;
    struct Draft { QString points; bool repeat{}; };
    std::array<Draft,10> drafts_{};
    std::optional<std::size_t> draft_;
    std::function<std::optional<double>()> drive_;
    std::array<std::vector<int>,3> selected_;
    bool example()const{return quantity_->currentData().toInt()==Wankel;}
    void clear_chart() {
        chart_->lines.clear();
        chart_->load_times.clear();
        chart_->load_value.reset();
        chart_->error.clear();
        section_->hide();
        transfer_->setEnabled(false);
        solve_->setEnabled(false);
        load_.reset();
    }
    void cursor() {
        if(!load_)return;
        const auto angle=example()||load_->history.axis()==analysis::LoadAxis::Degrees ? drive_() : std::nullopt;
        chart_->load_value=load_->evaluate(chart_->time,angle);
        if(example()&&angle) {
            const auto pressure=load_->history.evaluate(chart_->time,*angle*180./std::numbers::pi);
            if(pressure)section_->set_state(*angle,*pressure,load_->output>=MechanismLoadPlot::Stress,peak_pressure_);
        }
    }
    void plot_load() {
        using namespace zima::analysis;
        if(!draft_)return;
        auto& current=drafts_[*draft_];
        current={knots_->text(),repeat_->isChecked()};
        clear_chart();
        const auto axis=domain_->currentIndex()==1?LoadAxis::Degrees:LoadAxis::Seconds;
        const auto quantity=example()?LoadQuantity::PressureMPa:LoadQuantity(output_->currentIndex());
        const auto history=parse_load_history(current.points,axis,quantity,current.repeat);
        if(!history) {
            chart_->error=tr("Enter increasing x=value pairs separated by semicolons. For a cycle, match the first and last values.");
        } else {
            const auto result=example()?MechanismLoadPlot::Output(output_->currentIndex()):MechanismLoadPlot::Input;
            load_.emplace(MechanismLoadPlot{*history,result,response_?&*response_:nullptr});
            std::vector<double> values;
            if(load_->sample(data_,chart_->load_times,values)) {
                chart_->unit=output_->currentData().toString();
                chart_->lines.push_back({-1,output_->currentText(),std::move(values)});
                peak_pressure_=0.;
                if(example())for(const auto& knot:history->knots())
                    peak_pressure_=std::max(peak_pressure_,std::abs(knot.value));
                section_->setVisible(example());
                transfer_->setEnabled(quantity!=LoadQuantity::CurrentA);
                solve_->setEnabled(!response_);
                cursor();
            } else {
                clear_chart();
                chart_->error=tr("Too many cycles to plot. Increase the period.");
            }
        }
        chart_->scale();
    }
    void select_load() {
        if(quantity_->currentData().toInt()<Load)return;
        const auto angular=domain_->currentIndex()==1;
        const auto slot=std::size_t(example()?4:output_->currentIndex())*2+angular;
        auto& current=drafts_[slot];
        if(current.points.isNull()) {
            if(example()&&angular)current={QStringLiteral("0=0; 90=0.1; 225=0.1; 360=0; 1080=0"),true};
            else {
                const auto end=angular?360.:data_.duration;
                const double peak=(example()||output_->currentIndex()==int(analysis::LoadQuantity::PressureMPa)) ? .1 : 1.;
                current={QStringLiteral("0=0; %1=%2; %3=0").arg(end/2.,0,'g',8).arg(peak).arg(end,0,'g',8),false};
            }
        }
        draft_=slot;
        domain_->setToolTip(domain_->currentData(Qt::ToolTipRole).toString());
        const QSignalBlocker edit(knots_),cycle(repeat_);
        knots_->setText(current.points);
        repeat_->setChecked(current.repeat);
        input_unit_->setText((angular?QStringLiteral("θ [°]"):QStringLiteral("t [s]"))+" → "+
            (example()?QStringLiteral("Δp [MPa]"):output_->currentData().toString()));
        plot_load();
    }
    void add_results() {
        output_->addItem(tr("Peak von Mises stress"),"MPa");
        output_->addItem(tr("Peak displacement"),"µm");
        output_->addItem(tr("Support reaction"),"N");
    }
    void configure_load() {
        const QSignalBlocker o(output_),d(domain_);
        output_->clear();
        domain_->clear();
        domain_->addItem(tr("Time [s]"));
        if(data_.drive_channel) {
            domain_->addItem(tr("Drive angle [°]"));
            domain_->setItemData(1,data_.channels.at(*data_.drive_channel).name,Qt::ToolTipRole);
        }
        if(example()) {
            domain_->setCurrentIndex(1);
            output_->addItem(tr("Pressure difference"),"MPa");
            output_->addItem(tr("Inward force"),"N");
            output_->addItem(tr("Shaft torque"),"N·m");
            output_->addItem(tr("Chamber volume"),"cm³");
            if(response_)add_results();
            output_->setCurrentIndex(MechanismLoadPlot::ShaftTorque);
        } else {
            output_->addItem(tr("Force [N]"),"N");
            output_->addItem(tr("Pressure [MPa]"),"MPa");
            output_->addItem(tr("Heat input [W]"),"W");
            output_->addItem(tr("Current [A]"),"A");
        }
        select_load();
    }
    std::vector<int>& selected(){return selected_[int(Data::kind(quantity_->currentData().toInt()))];}
    void buttons() {
        const auto& ids=selected();
        const bool present=std::ranges::find(ids,signal_->currentData().toInt())!=ids.end();
        toggle_->setText(present?tr("Remove curve"):tr("Add curve"));
        toggle_->setEnabled(signal_->currentIndex()>=0&&(present||ids.size()<3));
        toggle_->setToolTip(!present&&ids.size()>=3?tr("Remove a curve before adding a fourth one."):QString{});
    }
    void refresh() {
        const int q=quantity_->currentData().toInt();
        const bool loading=q==Load||q==Wankel;
        const bool study=example()&&bool(solve_rotor);
        const bool resize=loading==input_row_->isHidden()||study==study_->isHidden();
        study_->setVisible(study);
        draft_.reset();
        clear_chart();
        signal_->setVisible(!loading);
        toggle_->setVisible(!loading);
        domain_->setVisible(loading);
        output_->setVisible(loading);
        input_row_->setVisible(loading);
        if(resize&&isVisible()&&layout_changed)layout_changed();
        if(loading){configure_load();return;}
        const auto kind=Data::kind(q);
        const auto previous=signal_->currentData();
        const QSignalBlocker blocker(signal_);
        signal_->clear();
        for(int i=0;i<int(data_.channels.size());++i) {
            const auto& ch=data_.channels[i];
            if(ch.kind==kind)signal_->addItem(ch.name,i);
        }
        if(const auto i=signal_->findData(previous);i>=0)signal_->setCurrentIndex(i);
        auto& ids=selected();
        chart_->unit=quantity_->itemData(quantity_->currentIndex(),Qt::UserRole+1).toString();
        for(auto index:ids) {
            auto values=data_.series(index,q);
            if(!values.empty())chart_->lines.push_back({index,data_.channels[index].name,std::move(values)});
        }
        chart_->scale();buttons();
    }
public:
    enum { Load=Data::Z+1, Wankel };
    std::function<void()> layout_changed;
    std::function<void(const std::string&)> solve_rotor;
    std::function<void(const FemLoadSnapshot&)> copy_load;
    void set_response(RotorFemResponse response) {
        response_=std::move(response);
        section_->set_response(&*response_);
        add_results();
        output_->setCurrentIndex(MechanismLoadPlot::Stress);
    }
    explicit MechanismGraph(QWidget* owner):QWidget(owner) {
        auto* layout=new QVBoxLayout(this);layout->setContentsMargins(0,0,0,0);
        auto* row=new QHBoxLayout;
        quantity_=new QComboBox(this);quantity_->setObjectName("mechanismQuantity");
        signal_=new QComboBox(this);signal_->setObjectName("mechanismSignal");
        signal_->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        toggle_=new QPushButton(this);toggle_->setObjectName("mechanismToggleCurve");
        row->addWidget(quantity_);row->addWidget(signal_,1);row->addWidget(toggle_);
        domain_=new QComboBox(this);domain_->setObjectName("loadAxis");
        for(auto* box:{quantity_,domain_})box->setSizeAdjustPolicy(QComboBox::AdjustToContents);
        output_=new QComboBox(this);output_->setObjectName("loadOutput");
        output_->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        row->addWidget(domain_);row->addWidget(output_,1);
        layout->addLayout(row);
        input_row_=new QWidget(this);
        auto* editor=new QHBoxLayout(input_row_);editor->setContentsMargins(0,0,0,0);
        input_unit_=new QLabel(input_row_);
        knots_=new QLineEdit(input_row_);knots_->setObjectName("loadKnots");
        knots_->setMaxLength(4096);
        knots_->setToolTip(tr("Linear interpolation. Outside the range the end values are held. Player session only."));
        input_unit_->setBuddy(knots_);
        repeat_=new QCheckBox(tr("Repeat"),input_row_);repeat_->setObjectName("loadRepeat");
        editor->addWidget(input_unit_);editor->addWidget(knots_,1);editor->addWidget(repeat_);
        transfer_=new QPushButton(tr("Copy to FEM"),input_row_);
        transfer_->setObjectName("copyLoadToFem");
        transfer_->setToolTip(tr("Copy the input history and cursor for a matching FEM condition in this window. Only the chosen value is saved."));
        editor->addWidget(transfer_);
        layout->addWidget(input_row_);
        study_=new QWidget(this);
        auto* options=new QHBoxLayout(study_);options->setContentsMargins(0,0,0,0);
        solve_=new QPushButton(tr("Solve rotor"),study_);
        solve_->setObjectName("solveRotor");
        options->addWidget(solve_);
        auto* assumptions=new QLabel(tr("Linear statics · rotor blank, fixed bore, one flank")+"\n"+tr("E = 210 GPa, ν = 0.30 · color = von Mises [MPa]"),study_);
        options->addWidget(assumptions,1);
        layout->addWidget(study_);
        connect(solve_,&QPushButton::clicked,this,[this]{
            if(solve_rotor&&example()&&load_&&!response_)solve_rotor(data_.rotor_id);
        });
        connect(transfer_,&QPushButton::clicked,this,[this]{
            if(!copy_load||!load_||load_->history.quantity()==analysis::LoadQuantity::CurrentA)return;
            double coordinate=chart_->time;
            if(load_->history.axis()==analysis::LoadAxis::Degrees) {
                const auto angle=drive_();
                if(!angle)return;
                coordinate=*angle*180./std::numbers::pi;
            }
            copy_load({load_->history,coordinate});
        });
        auto* plot=new QHBoxLayout;
        chart_=new MechanismChart(this);plot->addWidget(chart_,1);
        section_=new WankelSection(this);plot->addWidget(section_);
        layout->addLayout(plot);
        connect(output_,&QComboBox::currentIndexChanged,this,[this]{select_load();});
        connect(domain_,&QComboBox::currentIndexChanged,this,[this]{select_load();});
        connect(knots_,&QLineEdit::textChanged,this,[this]{plot_load();});
        connect(repeat_,&QCheckBox::toggled,this,[this]{plot_load();});
        connect(quantity_,&QComboBox::currentIndexChanged,this,[this]{refresh();});
        connect(signal_,&QComboBox::currentIndexChanged,this,[this]{buttons();});
        connect(toggle_,&QPushButton::clicked,this,[this] {
            auto& ids=selected();
            const auto index=signal_->currentData().toInt();
            if(!std::erase(ids,index)&&ids.size()<3)ids.push_back(index);
            refresh();
        });
    }
    void reset() {
        data_={};selected_={};drafts_={};drive_={};draft_.reset();
        clear_chart();chart_->plot={};hide();
        response_.reset();section_->set_response(nullptr);
    }
    bool ready()const{return !data_.channels.empty();}
    void set_time(double t){chart_->time=t;if(isVisible()){cursor();chart_->update();}}
    void set_samples(Data data,std::function<void(double)> seek,std::function<std::optional<double>()> drive) {
        drive_=std::move(drive);
        data_=std::move(data);
        chart_->seek=std::move(seek);chart_->duration=data_.duration;
        const QSignalBlocker blocker(quantity_);
        quantity_->clear();
        const QString labels[]={tr("Angle change"),tr("Angular velocity"),tr("Angular acceleration"),
            tr("Slide travel"),tr("Slide velocity"),tr("Slide acceleration"),
            tr("Path length"),tr("Speed"),tr("Acceleration"),"X","Y","Z"};
        const QString units[]={"°","°/s","°/s²","mm","mm/s","mm/s²","mm","mm/s","mm/s²","mm","mm","mm"};
        for(int i=0;i<int(data_.channels.size());++i) {
            const auto& ch=data_.channels[i];
            auto& ids=selected_[int(ch.kind)];
            if(ids.empty()||(ch.body&&ids.size()<2))ids.push_back(i);
        }
        for(int i=0;i<int(std::size(labels));++i) {
            if(selected_[int(Data::kind(i))].empty())continue;
            quantity_->addItem(labels[i],i);
            quantity_->setItemData(quantity_->count()-1,units[i],Qt::UserRole+1);
        }
        quantity_->addItem(tr("Load history"),Load);
        if(!data_.rotor_id.empty())quantity_->addItem(tr("Wankel · example"),Wankel);
        refresh();
    }
};
}
