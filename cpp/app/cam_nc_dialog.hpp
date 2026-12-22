#pragma once
#include <zima/document/cam_definition.hpp>
#include <zima/ui/properties_subwindow.hpp>
#include "playback_controls.hpp"
#include <QCheckBox>
#include <QComboBox>
#include <QTimer>
#include <QElapsedTimer>
#include <QEvent>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QSlider>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>
#include <numbers>
#include <map>

namespace zima::app {
// Presentation-only wire; exact simulation always consumes the native sweeps.
inline std::vector<kernel::ViewerEdge> cam_path_wire(const cam::CompiledProgram& program){
    std::vector<kernel::ViewerEdge> edges;edges.reserve(program.motions.size());
    for(const auto& motion:program.motions){kernel::ViewerEdge edge;edge.overlay=true;edge.color=motion.kind==cam::MotionKind::Rapid?"#FF3030":"#FFD530";
        edge.preview_terminal_dashed=motion.kind==cam::MotionKind::Rapid;edge.reference={motion.operation_id,motion.block_id,{}};
        int segments=1;if(motion.kind==cam::MotionKind::ArcClockwise||motion.kind==cam::MotionKind::ArcCounterclockwise){
            const auto radius=std::hypot(motion.start.x-motion.center.x,motion.start.y-motion.center.y);
            const auto angle=radius>.02?2*std::acos(std::clamp(1-.02/radius,-1.,1.)):std::numbers::pi/16;
            segments=std::max(2,int(std::ceil(std::abs(motion.sweep_radians)/std::max(angle,1e-6))));}
        for(int i=0;i<=segments;++i)edge.points.push_back(cam::point_at(motion,double(i)/segments));edges.push_back(std::move(edge));}
    return edges;
}
inline std::vector<kernel::ViewerEdge> cam_tool_wire(const cam::Tool& tool,cam::Point tip){
    std::vector<kernel::ViewerEdge> edges;const auto origin=cam::tool_origin(tool,tip);
    for(bool cutting:{true,false}){const auto& stations=cutting?tool.cutting:tool.non_cutting;
        const auto color=cutting?"#FFD530":"#FF3030";
        for(const auto& station:stations){kernel::ViewerEdge ring;ring.overlay=true;ring.color=color;
            for(int i=0;i<=64;++i){const auto angle=2*std::numbers::pi*i/64;ring.points.push_back({origin.x+station.radius_mm*std::cos(angle),origin.y+station.radius_mm*std::sin(angle),origin.z+station.z_mm});}edges.push_back(std::move(ring));}
        for(int i=0;i<8;++i){kernel::ViewerEdge side;side.overlay=true;side.color=color;const auto angle=2*std::numbers::pi*i/8;
            for(const auto& s:stations)side.points.push_back({origin.x+s.radius_mm*std::cos(angle),origin.y+s.radius_mm*std::sin(angle),origin.z+s.z_mm});edges.push_back(std::move(side));}}
    return edges;
}
class CamNcDialog final : public ui::PropertiesSubWindow, private PlaybackControls {
public:
    using Present=std::function<void(std::vector<kernel::ViewerEdge>,bool)>;
    std::function<void(const std::string&)> export_program;
    CamNcDialog(std::shared_ptr<const document::CamCalculated> result,Present publish_view,QWidget* parent,
        std::map<std::string,QString> clampings={})
        :PropertiesSubWindow(tr("Generic NC program"),parent),result_(std::move(result)),present_(std::move(publish_view)),
         program_(cam::compile(result_->program,result_->machine,result_->tools,result_->machine_work_origin)),paths_(cam_path_wire(program_)),clampings_(std::move(clampings)) {
        setObjectName("camNcDialog");setAttribute(Qt::WA_DeleteOnClose);setProperty("expandBottomTable",true);
        help_=new QLabel(this);help_->setWordWrap(true);content_layout()->addWidget(help_);
        report_=new QLabel(this);report_->setObjectName("camNcReport");report_->setWordWrap(true);content_layout()->addWidget(report_);
        lines_=new QListWidget(this);lines_->setObjectName("camNcLines");lines_->setMinimumHeight(220);content_layout()->addWidget(lines_,1);
        for(std::size_t i=0;i<program_.lines.size();++i){auto* row=new QListWidgetItem(QString::number(i+1)+"  "+QString::fromStdString(program_.lines[i]),lines_);
            row->setData(Qt::UserRole,QString::fromStdString(program_.line_block_ids[i]));}
        // Motion IDs occur once, in program order. Keep the original text
        // rows so spindle/feed changes are visible but consume no travel time.
        for(int i=0;i<lines_->count()&&motion_rows_.size()<program_.motions.size();++i) {
            const auto& m=program_.motions[motion_rows_.size()];
            if(program_.line_block_ids[i]!=m.block_id)continue;
            motion_rows_.push_back(i);
            times_.push_back(times_.back()+60.*cam::length_mm(m)/m.feed_mm_min);
        }
        add_playback(this,content_layout(),"camNc");
        auto* row=new QHBoxLayout;
        content_layout()->addLayout(row);
        previous_=new QPushButton(this);next_=new QPushButton(this);
        previous_->setObjectName("camNcPrevious");next_->setObjectName("camNcNext");
        row->addWidget(previous_);row->addWidget(next_);
        fraction_=new QSlider(Qt::Horizontal,this);
        fraction_->setObjectName("camNcFraction");fraction_->setRange(0,1000);row->addWidget(fraction_,1);
        auto* options=new QHBoxLayout;
        content_layout()->addLayout(options);
        remaining_=new QCheckBox(this);remaining_->setObjectName("camNcRemaining");
        options->addWidget(remaining_,1);
        speed_label_=new QLabel(this);options->addWidget(speed_label_);
        auto* speed=new QComboBox(this);speed->setObjectName("camNcSpeed");options->addWidget(speed);
        speed_label_->setBuddy(speed);
        for(double rate:{.25,.5,1.,2.,5.,10.,50.})speed->addItem(locale().toString(rate)+" ×",rate);
        speed->setCurrentIndex(speed->findData(1.));
        connect(speed,&QComboBox::currentIndexChanged,this,[this,speed]{
            if(timer_.isActive()) {
                advance();
                start_seconds_=seconds_;
                clock_.restart();
            }
            rate_=speed->currentData().toDouble();
        });
        timer_.setInterval(33);
        connect(&timer_,&QTimer::timeout,this,[this]{advance();});
        connect(play_,&QAction::triggered,this,[this]{
            if(seconds_>=duration())seconds_=0.;
            start_seconds_=seconds_;
            clock_.start();timer_.start();seek(seconds_);
        });
        connect(pause_,&QAction::triggered,this,[this]{pause();});
        connect(stop_,&QAction::triggered,this,[this]{timer_.stop();seek(0.);});
        connect(this,&QDialog::finished,&timer_,qOverload<>(&QTimer::stop));
        connect(timeline_,&QSlider::sliderPressed,this,[this]{pause();});
        connect(timeline_,&QSlider::valueChanged,this,[this](int value){
            timer_.stop();seek(duration()*(value/1000.));
        });
        connect(lines_,&QListWidget::currentRowChanged,this,[this](int){select_fraction(0.);});
        connect(lines_,&QListWidget::itemPressed,this,[this]{pause();});
        connect(previous_,&QPushButton::clicked,this,[this]{step(-1);});
        connect(next_,&QPushButton::clicked,this,[this]{step(1);});
        connect(fraction_,&QSlider::sliderPressed,this,[this]{pause();});
        connect(fraction_,&QSlider::valueChanged,this,[this](int value){select_fraction(value/1000.);});
        connect(remaining_,&QCheckBox::toggled,this,[this]{present();});
        export_=new QPushButton(this);export_->setObjectName("camNcExport");content_layout()->addWidget(export_,0,Qt::AlignLeft);
        connect(export_,&QPushButton::clicked,this,[this]{pause();if(export_program)export_program(program_text());});
        collisions_=new QListWidget(this);collisions_->setObjectName("camNcCollisions");collisions_->setMaximumHeight(130);content_layout()->addWidget(collisions_);
        for (const auto& collision : result_->collisions) add_motion_report(collision.block_id);
        for (const auto& warning : result_->warnings) add_motion_report(warning.block_id);
        // A contact summary describes the whole setup. It has no NC row.
        for (std::size_t i = 0; i < result_->contacts.size(); ++i) new QListWidgetItem(collisions_);
        collisions_->setFixedHeight(std::min(5,collisions_->count())*(fontMetrics().height()+8)+2*collisions_->frameWidth());
        connect(collisions_, &QListWidget::currentRowChanged, this, [this](int row) {
            const auto* report = collisions_->item(row);
            if (!report) return;
            pause();
            const auto target = report->data(ProgramRowRole);
            if (target.isValid()) lines_->setCurrentRow(target.toInt());
        });
        retranslate();set_initial_size({680,0});present();
    }
    const cam::CompiledProgram& program()const{return program_;}
    std::string program_text()const{std::string text;for(const auto& line:program_.lines){text+=line;text+='\n';}return text;}
protected:
    bool submit()override{return true;}
    void changeEvent(QEvent* e)override{PropertiesSubWindow::changeEvent(e);if(e->type()==QEvent::LanguageChange&&collisions_)retranslate();}
private:
    std::shared_ptr<const document::CamCalculated> result_;Present present_;cam::CompiledProgram program_;std::vector<kernel::ViewerEdge> paths_;
    std::map<std::string,QString> clampings_;
    QLabel *help_{},*report_{};QListWidget *lines_{},*collisions_{};QPushButton *previous_{},*next_{},*export_{};QSlider* fraction_{};QCheckBox* remaining_{};
    QLabel* speed_label_{};
    QTimer timer_;
    QElapsedTimer clock_;
    std::vector<int> motion_rows_;
    std::vector<double> times_{0.};
    double start_seconds_{},seconds_{},phase_{},rate_{1.};
    static constexpr int ProgramRowRole = Qt::UserRole + 1;
    void add_motion_report(const std::string& block_id) {
        auto* report = new QListWidgetItem(collisions_);
        report->setData(Qt::UserRole, QString::fromStdString(block_id));
        // Header lines have empty IDs. Only a real block can be a jump target.
        if (block_id.empty()) return;
        const auto& ids = program_.line_block_ids;
        const auto it = std::ranges::find(ids, block_id);
        if (it != ids.end()) report->setData(ProgramRowRole, static_cast<int>(it - ids.begin()));
    }
    void set_motion_report_text(int row, const QString& kind, const QString& detail) {
        auto* report = collisions_->item(row);
        const auto target = report->data(ProgramRowRole);
        const auto number = target.isValid() ? QString::number(target.toInt() + 1) : QStringLiteral("—");
        report->setText(tr("Line %1: %2 — %3").arg(number, kind, detail));
    }
    double duration()const{return times_.back();}
    void update_transport() {
        const bool available=duration()>0.&&std::isfinite(duration());
        show_playback(timer_.isActive(),available?seconds_/duration():0.,available?duration():0.);
        if(!available)play_->setEnabled(false);
        timeline_->setEnabled(available);stop_->setEnabled(available);
    }
    void pause() {
        timer_.stop();update_transport();
    }
    void advance() {
        // Each run at a constant speed has one clock origin, independent of frame rate.
        seek(start_seconds_+clock_.nsecsElapsed()*1.e-9*rate_);
    }
    void seek(double seconds) {
        if(motion_rows_.empty())return;
        seconds_=std::clamp(seconds,0.,duration());
        std::size_t index=motion_rows_.size()-1;
        phase_=1.;
        if(seconds_<duration()) {
            const auto end=std::upper_bound(times_.begin(),times_.end(),seconds_);
            index=std::size_t(end-times_.begin()-1);
            phase_=(seconds_-times_[index])/(times_[index+1]-times_[index]);
        } else timer_.stop();
        if(lines_->currentRow()!=motion_rows_[index]) {
            const QSignalBlocker block(lines_);
            lines_->setCurrentRow(motion_rows_[index]);
        }
        present();
    }
    void select_fraction(double value) {
        timer_.stop();
        const int row=lines_->currentRow();
        const auto it=std::lower_bound(motion_rows_.begin(),motion_rows_.end(),row);
        const auto i=std::size_t(it-motion_rows_.begin());
        phase_=it!=motion_rows_.end()&&*it==row?value:0.;
        seconds_=phase_>0.?std::lerp(times_[i],times_[i+1],phase_):times_[i];
        present();
    }
    void step(int direction) {
        pause();
        const auto row=lines_->currentRow();
        if(direction>0) {
            const auto it=std::upper_bound(motion_rows_.begin(),motion_rows_.end(),row);
            if(it!=motion_rows_.end())lines_->setCurrentRow(*it);
        } else {
            const auto it=std::lower_bound(motion_rows_.begin(),motion_rows_.end(),row);
            if(it!=motion_rows_.begin())lines_->setCurrentRow(*std::prev(it));
        }
    }
    void present() {
        update_transport();
        auto edges=paths_;
        const auto row=lines_->currentRow();
        const auto it=std::lower_bound(motion_rows_.begin(),motion_rows_.end(),row);
        const bool selected=it!=motion_rows_.end()&&*it==row;
        fraction_->setEnabled(selected);
        {const QSignalBlocker block(fraction_);fraction_->setValue(qRound(phase_*1000.));}
        if(selected) {
            const auto i=std::size_t(it-motion_rows_.begin());
            const auto& move=program_.motions[i];
            edges[i].color="#00D1FF";
            const auto tool=std::ranges::find(result_->tools,move.tool_id,&cam::Tool::id);
            if(tool!=result_->tools.end()) {
                auto wire=cam_tool_wire(*tool,cam::point_at(move,phase_));
                edges.insert(edges.end(),std::make_move_iterator(wire.begin()),std::make_move_iterator(wire.end()));
            }
        }
        present_(std::move(edges),remaining_->isChecked());
    }
    void retranslate(){set_internal_title(tr("Generic NC program"));help_->setText(tr("Generic NC requires a controller postprocessor before machine use. Select a motion line to inspect the tool; stepping does not recalculate material."));
        play_->setText(tr("Start playback"));pause_->setText(tr("Pause playback"));stop_->setText(tr("Stop playback"));
        speed_label_->setText(tr("Playback speed"));timeline_->setAccessibleName(tr("Animation time"));
        update_transport();
        previous_->setText(tr("Previous motion"));next_->setText(tr("Next motion"));remaining_->setText(tr("Show calculated remaining stock"));
        export_->setText(tr("Export generic NC text…"));
        report_->setText(tr("Removed material: %1 mm³. Collisions: %2. Missing target material: %3 mm³. Clamping warnings: %4.").arg(result_->removed_mm3,0,'g',10).arg(result_->collisions.size()).arg(result_->missing_target_mm3,0,'g',10).arg(result_->warnings.size()));collisions_->setVisible(collisions_->count()>0);
        for(int i=0;i<int(result_->collisions.size());++i){const auto& c=result_->collisions[i];QString kind;
            switch(c.kind){case cam::CollisionKind::RapidStock:kind=tr("Rapid move intersects stock");break;case cam::CollisionKind::CuttingFixture:kind=tr("Cutter intersects fixture");break;
            case cam::CollisionKind::NonCuttingStock:kind=tr("Shank intersects stock");break;case cam::CollisionKind::NonCuttingFixture:kind=tr("Shank intersects fixture");break;case cam::CollisionKind::TargetGouge:kind=tr("Cutter removes target material");break;
            case cam::CollisionKind::CuttingClamping:kind=tr("Cutter intersects clamping exclusion");break;case cam::CollisionKind::NonCuttingClamping:kind=tr("Shank intersects clamping exclusion");break;}
            if(clampings_.contains(c.obstacle_id))kind+=" ("+clampings_.at(c.obstacle_id)+")";
            const auto tool=std::ranges::find(result_->tools,c.tool_id,&cam::Tool::id);
            set_motion_report_text(i, kind, QString::fromStdString(tool==result_->tools.end()?c.tool_id:tool->name));
        }
        int row=int(result_->collisions.size());const auto clamp_name=[&](const std::string& id){return clampings_.contains(id)?clampings_.at(id):tr("Clamping");};
        for(const auto& w:result_->warnings){
            const auto detail=w.kind==cam::ClampingWarningKind::BelowJawTop?tr("Removed below jaw top: %1 mm³").arg(w.removed_mm3,0,'g',10):tr("Lost contact: %1 mm²").arg(w.lost_contact_mm2,0,'g',10);
            set_motion_report_text(row++, clamp_name(w.clamping_id), detail);
        }
        for(const auto& c:result_->contacts)collisions_->item(row++)->setText(tr("%1: remaining contact %2 of %3 mm².").arg(clamp_name(c.clamping_id)).arg(c.remaining_mm2,0,'g',10).arg(c.initial_mm2,0,'g',10));
        if(!result_->contacts.empty())help_->setText(help_->text()+" "+tr("Geometric contact does not establish sufficient holding force."));
    }
};
} // namespace zima::app
