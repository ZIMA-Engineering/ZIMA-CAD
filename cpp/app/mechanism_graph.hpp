#pragma once
#include "mechanism_load_plot.hpp"
#include "fem_load_snapshot.hpp"
#include "wankel_section.hpp"
#include <QCheckBox>
#include <QLabel>
#include <QLineEdit>
#include <QComboBox>
#include <QHBoxLayout>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QVBoxLayout>
#include <functional>

namespace zima::app {

class MechanismChart final : public QWidget {
public:
    struct Line {
        int channel;
        QString name;
        std::vector<double> y;
    };
    explicit MechanismChart(QWidget* owner):QWidget(owner) {
        setObjectName("mechanismChart");
        setMinimumHeight(232);
        setCursor(Qt::CrossCursor);
        setToolTip(tr("Drag to seek. Speed, acceleration and path length are numerical estimates in simulation time."));
    }
    std::function<void(double)> seek;
    std::vector<Line> lines;
    QString unit, error;
    std::vector<double> load_times;
    std::optional<double> load_value;
    double duration{},time{};
    QRectF plot;
    double value(const Line& line)const {
        if(load_value)return *load_value;
        if(!load_times.empty()) {
            const auto next=std::ranges::lower_bound(load_times,time);
            if(next==load_times.begin())return line.y.front();
            if(next==load_times.end())return line.y.back();
            const auto i=std::size_t(next-load_times.begin());
            return std::lerp(line.y[i-1],line.y[i],(time-next[-1])/(*next-next[-1]));
        }
        const auto i=std::clamp(time/duration,0.,1.)*(line.y.size()-1);
        const auto a=std::size_t(i);
        return std::lerp(line.y[a],line.y[std::min(a+1,line.y.size()-1)],i-a);
    }
    void scale() {
        double lo=0.,hi=0.;
        bool empty=true;
        for(const auto& line:lines) {
            const auto [a,b]=std::minmax_element(line.y.begin(),line.y.end());
            lo=empty?*a:std::min(lo,*a);hi=empty?*b:std::max(hi,*b);empty=false;
        }
        const auto span=hi-lo;
        if(span<1.e-7*std::max({1.,std::abs(lo),std::abs(hi)})) {
            const auto margin=std::max(1.,std::abs(lo)*.1);
            lo-=margin;hi+=margin;
        }
        const auto rough=(hi-lo)/4.;
        const auto magnitude=std::pow(10.,std::floor(std::log10(rough)));
        step_=std::ceil(rough/magnitude)*magnitude;
        bottom_=std::floor(lo/step_)*step_;
        intervals_=std::max(1,int(std::ceil((hi-bottom_)/step_)));
        update();
    }
protected:
    void mousePressEvent(QMouseEvent* e) override {
        if(e->button()==Qt::LeftButton&&plot.contains(e->position())) {
            dragging_=true;scrub(e);
        }
    }
    void mouseMoveEvent(QMouseEvent* e) override {
        if(dragging_&&(e->buttons()&Qt::LeftButton))scrub(e);
    }
    void mouseReleaseEvent(QMouseEvent* e) override {
        if(e->button()==Qt::LeftButton&&dragging_){dragging_=false;scrub(e);}
    }
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        const auto pal=palette();
        const auto ink=pal.text().color();
        p.fillRect(rect(),pal.base());
        const bool dark=pal.base().color().lightness()<128;
        const QColor colors[]={dark?QColor("#38cef0"):QColor("#007798"),
            dark?QColor("#ffb04e"):QColor("#ad5100"),dark?QColor("#c79aff"):QColor("#7941a7")};
        p.setPen(ink);
        if(lines.empty()){plot={};p.drawText(rect(),Qt::AlignCenter|Qt::TextWordWrap,error.isEmpty()?tr("Add curve"):error);return;}
        const auto fm=fontMetrics();
        const auto row=fm.height()+3;
        const auto number=[&](double v){return locale().toString(std::abs(v)<1.e-9?0.:v,'g',6);};
        const auto top=row*int(lines.size())+10;
        const auto seconds=[&](double t) {
            if(t==0)return QStringLiteral("0");
            return duration>=.1&&duration<1.e4?locale().toString(t,'f',2):locale().toString(t,'g',4);
        };
        int left=std::max(fm.horizontalAdvance(unit)+12,fm.horizontalAdvance("t [s]")+fm.horizontalAdvance(seconds(0.))/2+13);
        for(int i=0;i<=intervals_;++i)
            left=std::max(left,fm.horizontalAdvance(number(bottom_+i*step_))+13);
        const auto right=std::max(22,fm.horizontalAdvance(seconds(duration))/2+7);
        plot=QRectF(left,top+row,width()-left-right,height()-top-2*row-10);
        if(plot.width()<=0||plot.height()<=0){plot={};return;}
        const auto y=[&](double v){return plot.bottom()-(v-bottom_)/(step_*intervals_)*plot.height();};
        const auto x=[&](double t){return plot.left()+t*plot.width();};
        auto grid=ink;grid.setAlpha(45);
        p.drawText(QRect(2,top-row/2,left-9,row),Qt::AlignRight|Qt::AlignVCenter,unit);
        for(int i=0;i<=intervals_;++i) {
            const auto val=bottom_+i*step_,pos=y(val);
            p.setPen(grid);p.drawLine(QPointF(plot.left(),pos),QPointF(plot.right(),pos));
            p.setPen(ink);p.drawText(QRectF(0,pos-row*.5,left-7,row),Qt::AlignRight|Qt::AlignVCenter,number(val));
        }
        const auto ticks=std::clamp(int(plot.width()/95),2,5);
        for(int i=0;i<=ticks;++i) {
            const double phase=double(i)/ticks,pos=x(phase);
            p.setPen(grid);p.drawLine(QPointF(pos,plot.top()),QPointF(pos,plot.bottom()));
            p.setPen(ink);p.drawText(QRectF(pos-52,plot.bottom()+3,104,row),Qt::AlignCenter,seconds(phase*duration));
        }
        p.drawText(QRectF(2,plot.bottom()+3,left-7,row),Qt::AlignLeft|Qt::AlignVCenter,"t [s]");
        const double cursor=x(std::clamp(time/duration,0.,1.));
        p.setPen(QPen(ink,1.,Qt::DashLine));
        p.drawLine(QPointF(cursor,plot.top()),QPointF(cursor,plot.bottom()));
        p.setRenderHint(QPainter::Antialiasing);
        int i=0;
        for(const auto& line:lines) {
            const auto col=colors[i];
            const auto current=value(line);
            const auto label=number(current)+" "+unit;
            const auto lineY=5+row*i++;
            p.setPen(QPen(col,2.5));p.drawLine(10,lineY+row/2,30,lineY+row/2);
            p.setPen(ink);
            p.drawText(QRect(38,lineY,width()-50,row),Qt::AlignVCenter|Qt::AlignLeft,
                fm.elidedText(line.name,Qt::ElideMiddle,width()-60-fm.horizontalAdvance(label)));
            p.setPen(col);p.drawText(QRect(0,lineY,width()-10,row),Qt::AlignRight|Qt::AlignVCenter,label);
            QPolygonF path;path.reserve(line.y.size());
            for(std::size_t j=0;j<line.y.size();++j)
                path<<QPointF(x(load_times.empty()?double(j)/(line.y.size()-1):load_times[j]/duration),y(line.y[j]));
            p.setPen(QPen(col,2.));p.drawPolyline(path);
            p.setBrush(col);p.setPen(QPen(pal.base().color(),1.5));
            p.drawEllipse(QPointF(cursor,y(current)),4.5,4.5);
        }
    }
private:
    bool dragging_{};
    double bottom_{},step_{1.};
    int intervals_{1};
    void scrub(QMouseEvent* e) {
        if(seek&&plot.width()>0)seek(duration*std::clamp((e->position().x()-plot.left())/plot.width(),0.,1.));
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
        const auto history=MechanismLoadPlot::parse(current.points,axis,quantity,current.repeat);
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
