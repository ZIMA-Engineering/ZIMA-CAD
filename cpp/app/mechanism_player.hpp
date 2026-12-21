#pragma once
#include "playback_controls.hpp"
#include "mechanism_graph.hpp"
#ifdef ZIMA_ENABLE_FEM_MESHER
#include "wankel_fem.hpp"
#include <zima/ui/background_task.hpp>
#include <zima/workspace/mechanism_part_sources.hpp>
#endif
#include "mechanism_motion_controller.hpp"
#include "fem_video_export.hpp"
#include "file_dialog.hpp"
#include <zima/assembly/motion_program.hpp>
#include <zima/document/file_path.hpp>
#include <zima/ui/decimal_spin_box.hpp>
#include <zima/ui/operation_activity.hpp>
#include <zima/ui/properties_subwindow.hpp>
#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QPushButton>
#include <QScopeGuard>
#include <QTimer>
#include <cmath>
#include <numbers>

namespace zima::app {
// Only a transient pose belongs to the player. The prepared controller owns
// the clock, the native joint coordinates and publication to the existing View.
class MechanismPlayer final : public ui::PropertiesSubWindow, private PlaybackControls {
public:
    MechanismPlayer(QWidget* parent,MechanismMotionController& control,bool motor,bool program,
                    std::filesystem::path suggested,const QMap<QString,QString>& translations)
        : PropertiesSubWindow(tr("Player"),parent),motion_(&control) {
        setObjectName("mechanismPlayerDialog");setAttribute(Qt::WA_DeleteOnClose);
        add_playback(this,content_layout(),"mechanismPlayer");
        auto* form=new QFormLayout;
        source_=new QComboBox(this);source_->setObjectName("mechanismPlayerSource");
        if(program)source_->addItem(tr("Motion program"),true);
        if(motor)source_->addItem(tr("Motor"),false);
        source_->setEnabled(program&&motor);form->addRow(tr("Motion"),source_);
        speed_=new ui::DecimalDoubleSpinBox(this);speed_->setObjectName("mechanismPlayerSpeed");
        speed_->setRange(.01,100.);speed_->setDecimals(2);speed_->setSingleStep(.25);
        speed_->setValue(1.);speed_->setSuffix(" ×");form->addRow(tr("Playback speed"),speed_);
        loop_=new QCheckBox(tr("Loop"),this);loop_->setObjectName("mechanismPlayerLoop");form->addRow({},loop_);
        content_layout()->addLayout(form);
        save_=new QPushButton(resource_icon("export"),tr("Save video"),this);save_->setObjectName("mechanismSaveVideo");
        graphs_=new QPushButton(resource_foreground_icon("sketch-spline"),tr("Graphs"),this);
        graphs_->setObjectName("mechanismGraphs");graphs_->setCheckable(true);
        auto* actions=new QHBoxLayout;
        actions->addWidget(graphs_);actions->addWidget(save_);content_layout()->addLayout(actions);
        graph_=new MechanismGraph(this);graph_->hide();
        content_layout()->addWidget(graph_);
        graph_->copy_load=[this](const FemLoadSnapshot& load) {
            if(!available())return;
            load.publish(parentWidget());
            message(tr("History copied. Open a matching FEM condition to select a value."));
        };
#ifdef ZIMA_ENABLE_FEM_MESHER
        graph_->solve_rotor=[this](std::string id) {
            pause();
            if(!available()||!ready_)return;
            auto& m=*motion_;
            const auto* part=m.session_->document().find_occurrence(id);
            if(!part||!m.workspace_){message(tr("The rotor does not match the Wankel example."));return;}
            QPointer<MechanismPlayer> guard(this);
            try {
                message(tr("Solving the rotor at 1 MPa…"));
                if(!m.sources_)m.sources_=std::make_unique<workspace::MechanismPartSources>(*m.workspace_);
                auto response=ui::run_background_task([part=m.sources_->get(*part).current_state_copy()]{
                    return solve_wankel_rotor(part);
                });
                if(!guard)return;
                if(!available()||!ready_||!m.sources_||!m.sources_->current(true)) {
                    message(tr("The source or View changed. Prepare motion again."));refresh();return;
                }
                message(tr("Rotor · %1 tetrahedra · proportional loading").arg(response.elements));
                graph_->set_response(std::move(response));
            }catch(const std::exception& e) {
                if(guard)message(tr(e.what()));
            }
        };
#endif
        graph_->layout_changed=[this]{
            const auto corner=geometry().bottomRight();
            resize(width(),std::min(parentWidget()->height(),collapsed_.height()+graph_->sizeHint().height()+12));
            move(corner-QPoint(width()-1,height()-1));
        };
        connect(graphs_,&QPushButton::toggled,this,[this](bool show){
            if(show&&!graph_->ready()) {
                pause();
                if(!sample_motion()) {
                    graphs_->setChecked(false);refresh();
                    message(tr("Cannot plot the full motion. Check the drive limits and program."));
                    return;
                }
                message({});
            }
            const auto corner=geometry().bottomRight();
            if(show)collapsed_=size();
            graph_->setVisible(show);
            if(show)graph_->set_time(elapsed_);
            const auto size=show?QSize(std::max(610,collapsed_.width()),collapsed_.height()+graph_->sizeHint().height()+12):collapsed_;
            if(size.isValid()) {
                resize(size.boundedTo(parentWidget()->size()));
                move(corner-QPoint(width()-1,height()-1));
            }
        });
        status_=new QLabel(this);status_->setObjectName("mechanismPlayerStatus");
        status_->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        status_->setFixedHeight(status_->fontMetrics().lineSpacing()+6);content_layout()->addWidget(status_);
        control.stop_motor();
        if(control.input_active())control.finish_input(true);
        control.view_->set_motion_control_callbacks({},{},{},{});
        if(control.spatial_)spatial_=control.spatial_->capture_pose();
        else planar_=control.motion_->capture_pose();
        trace_=control.trace_;traced_=control.trace_pose_;
        control.playback_tick_=[this,guard=QPointer<MechanismPlayer>(this)](double seconds){
            if(!guard||!available()||!motion_->motor_running_)return;
            const auto time=origin_+seconds*speed_->value();
            if(time<duration_){seek(time);return;}
            if(loop_->isChecked()) {
                origin_=std::fmod(time,duration_);motion_->motor_clock_.restart();
                seek(origin_);
            }else {pause();seek(duration_);}
        };
        connect(source_,&QComboBox::currentIndexChanged,this,[this]{configure();});
        connect(play_,&QAction::triggered,this,[this]{
            if(!available())return;
            if(elapsed_>=duration_&&!seek(0))return;
            auto& m=*motion_;
            origin_=elapsed_;m.motor_running_=true;m.motor_clock_.start();m.motor_timer_->start();
            m.set_status(program_?tr("Program running."):tr("Motor running."));message({});refresh();
        });
        connect(pause_,&QAction::triggered,this,[this]{pause();});
        connect(stop_,&QAction::triggered,this,[this]{pause();seek(0);});
        connect(timeline_,&QSlider::sliderPressed,this,[this]{pause();});
        connect(timeline_,&QSlider::valueChanged,this,[this](int value){pause();seek(duration_*(value/1000.));});
        connect(speed_,&QDoubleSpinBox::valueChanged,this,[this]{
            if(available()&&motion_->motor_running_){origin_=elapsed_;motion_->motor_clock_.restart();}
            refresh();
        });
        connect(save_,&QPushButton::clicked,this,[this,suggested,translations]{
            pause();
            auto file=suggested;file.replace_extension(".mp4");
            const auto path=save_file(parentWidget(),tr("Save video"),QString::fromStdString(document::path_to_utf8(file)),
                tr("MP4 video (*.mp4)"),"mp4",translations);
            if(path.isEmpty())return;
            try {export_video(path);message(tr("Video saved: %1").arg(path));}
            catch(const std::exception& e){message(tr(e.what()));}
        });
        connect(this,&QDialog::finished,this,[this](int result){
            if(!motion_)return;
            auto& m=*motion_;
            m.playback_tick_={};m.stop_motor();
            if(!m.active())return;
            if(result!=QDialog::Accepted&&!restore())return;
            m.install_controls();
            m.set_status(program_?tr("Program paused."):tr("Motor paused."));
        });
        configure();set_initial_size({540,0});
    }
    void anchor(QWidget* view) {
        move(view->mapTo(parentWidget(),QPoint(view->width()-width()-12,view->height()-height()-12)));
    }
    void export_video(const QString& path) {
        if(!available()||!ready_)throw std::runtime_error("The source or View changed. Prepare motion again.");
        auto& m=*motion_;
        const auto time=elapsed_;
        const auto recording=m.trace_pose_;m.trace_pose_.reset();
        const auto restore_frame=qScopeGuard([&]{
            if(available()) {seek(time);if(available())motion_->trace_pose_=recording;}
        });
        ui::OperationActivity::InputBlock input;
        write_fem_video(path,duration_/speed_->value(),[this](double phase){
            if(!seek(phase*duration_))throw std::runtime_error("This position or orientation is not reachable. The last valid pose is retained.");
            return motion_->view_->grabFramebuffer();
        },[this](int n,int total){message(tr("Saving video: %1 / %2 frames").arg(n).arg(total));});
    }
protected:
    bool submit() override {pause();return true;}
private:
    bool available()const{return motion_&&motion_->active();}
    void message(const QString& text){status_->setText(text);status_->setToolTip(text);}
    void refresh() {
        const bool ok=ready_&&available();
        show_playback(ok&&motion_->motor_running_,elapsed_/duration_,duration_);
        graphs_->setEnabled(ok);
        graph_->set_time(elapsed_);
        if(!ok){play_->setEnabled(false);graphs_->setChecked(false);graph_->reset();}
        stop_->setEnabled(ok);timeline_->setEnabled(ok);save_->setEnabled(ok);
    }
    void pause() {
        if(available())motion_->pause_motor();
        refresh();
    }
    bool restore() {
        auto& m=*motion_;
        m.trace_=trace_;m.trace_pose_=traced_;
        const bool restored=spatial_?m.spatial_->restore_pose(*m.session_,*spatial_):m.motion_->restore_pose(*m.session_,*planar_);
        if(!restored||!m.publish()){m.source_changed();return false;}
        return true;
    }
    // A common period of the actual prepared gear ratios, in drive turns.
    // Aperiodic drives use a finite inspection window and do not auto-loop.
    int period() const {
        const auto& m=*motion_;
        if(!m.spatial_)return m.motion_->definition().joints[m.motor_joint_].kind==mechanisms::JointKind::Revolute?1:0;
        const auto& d=m.spatial_->definition();
        if(d.joints[m.motor_joint_].kind!=mechanisms::JointKind::Revolute)return 0;
        std::vector<std::optional<double>> rates(d.joints.size());
        rates[m.motor_joint_]=1.;
        bool changed=true;
        while(changed) {
            changed=false;
            for(const auto& c:d.couplings) {
                auto& a=rates[c.first];auto& b=rates[c.second];
                if(a.has_value()==b.has_value())continue;
                if(c.kind!=mechanisms::TransmissionCouplingKind::RotationRatio)return 0;
                if(a)b=*a*c.value;else a=*b/c.value;
                changed=true;
            }
        }
        for(int turns=1;turns<=100;++turns)
            if(std::ranges::all_of(rates,[&](auto r){return !r||std::abs(*r*turns-std::round(*r*turns))<1e-10;}))return turns;
        return 0;
    }
    void configure() {
        if(!available())return;
        auto& m=*motion_;
        m.stop_motor();
        if(ready_&&!restore())return;
        graphs_->setChecked(false);graph_->reset();
        elapsed_=0.;duration_=1.;message({});
        program_=source_->currentData().toBool();
        ready_=program_?m.configure_program():m.configure_motor();
        loop_->setChecked(false);
        if(ready_&&program_)duration_=m.program_->duration();
        else if(ready_) {
            const auto limit=m.motor_speed_>0?m.motor_limits_.upper:m.motor_limits_.lower;
            const auto turns=limit?0:period();
            if(limit)duration_=(*limit-m.motor_origin_)/m.motor_speed_;
            else if(turns)duration_=2*std::numbers::pi*turns/std::abs(m.motor_speed_);
            else duration_=10.;
            loop_->setChecked(turns>0);
        }
        if(!ready_)message(m.status());
        if(!std::isfinite(duration_)||duration_<=0) {
            ready_=false;duration_=1.;message(tr("The drive limit has been reached."));
        }
        refresh();
    }
    bool sample_motion() {
        if(!ready_||!available())return false;
        auto& m=*motion_;
        const auto& doc=m.session_->document();
        const auto def=std::ranges::find(doc.mechanisms,m.mechanism_id_,&assembly::PlanarMechanismDefinition::id);
        if(def==doc.mechanisms.end()||(program_&&!def->program))return false;
        MechanismSamples data;
        data.duration=duration_;
        try {
            data.prepare(doc,*def,m.spatial_.get(),m.motion_.get());
            if(data.channels.empty())return false;
            constexpr int steps=500;
            for(auto& channel:data.channels)channel.values.reserve(steps+1);
            // Borrow only the prepared equations. No Qt events, View updates,
            // trace samples or edits to the player's program while sampling.
            // Restore the exact paused branch on every exit, including failure.
            const auto spatial=m.spatial_?std::optional(m.spatial_->capture_pose()):std::nullopt;
            const auto planar=m.motion_?std::optional(m.motion_->capture_pose()):std::nullopt;
            const auto restore_pose=qScopeGuard([&]{
                if(!(spatial?m.spatial_->restore_pose(*m.session_,*spatial):m.motion_->restore_pose(*m.session_,*planar)))
                    m.source_changed();
            });
            std::optional<assembly::MotionProgramPlayer> program;
            if(program_)program.emplace(*m.session_,*m.spatial_,*def->program);
            else if(!(spatial_?m.spatial_->restore_pose(*m.session_,*spatial_):m.motion_->restore_pose(*m.session_,*planar_)))return false;
            for(int i=0;i<=steps;++i) {
                const auto t=duration_*(double(i)/steps);
                if(program) {
                    if(!program->advance(t))return false;
                }else {
                    auto target=std::fma(m.motor_speed_,t,m.motor_origin_);
                    if(m.motor_limits_.upper)target=std::min(target,*m.motor_limits_.upper);
                    if(m.motor_limits_.lower)target=std::max(target,*m.motor_limits_.lower);
                    const auto result=m.spatial_?m.spatial_->move_joint(*m.session_,m.motor_joint_,target):m.motion_->move_to(*m.session_,target);
                    if(!result.valid())return false;
                }
                if(!data.record(m.spatial_.get(),m.motion_.get()))return false;
            }
        }catch(const std::exception&){return false;}
        if(!available())return false;
        graph_->set_samples(std::move(data),[this](double time){
            pause();
            if(time!=elapsed_)seek(time);
        },[this,id=def->driven_joint_id]()->std::optional<double>{
            return motion_?motion_->joint_coordinate(id):std::nullopt;
        });
        graph_->set_time(elapsed_);
        return true;
    }
    bool seek(double time) {
        if(!ready_||!available()) {message(tr("The source or View changed. Prepare motion again."));refresh();return false;}
        auto& m=*motion_;
        // The program solver integrates forwards. Restart from its authored
        // origin on rewind instead of reversing a potentially different IK branch.
        if(program_&&(!m.program_||time<elapsed_)) {
            const bool running=m.motor_running_;
            m.program_.reset();
            if(!m.configure_program()){pause();message(m.status());return false;}
            if(running){m.motor_running_=true;m.motor_clock_.start();m.motor_timer_->start();origin_=time;}
        }
        if(!(program_?m.position_program(time):m.position_motor(time))) {
            pause();message(m.status());return false;
        }
        elapsed_=time;refresh();return true;
    }
    QPointer<MechanismMotionController> motion_;
    std::optional<assembly::PreparedSpatialMotion::PoseCheckpoint> spatial_;
    std::optional<assembly::PreparedPlanarMotion::PoseCheckpoint> planar_;
    std::vector<kernel::Vec3> trace_;
    std::optional<std::size_t> traced_;
    QComboBox* source_{};QDoubleSpinBox* speed_{};QCheckBox* loop_{};
    QPushButton *save_{},*graphs_{};QLabel* status_{};
    MechanismGraph* graph_{};
    QSize collapsed_;
    bool program_{},ready_{};
    double elapsed_{},origin_{},duration_{1.};
};
} // namespace zima::app
