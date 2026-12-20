#pragma once
#include "resource_icon.hpp"
#include "file_dialog.hpp"
#include "fem_video_export.hpp"
#include <zima/ui/operation_activity.hpp>
#include <zima/document/file_path.hpp>
#include <QScopeGuard>
#include "tool_button_style.hpp"
#include <zima/ui/decimal_spin_box.hpp>
#include <zima/ui/properties_subwindow.hpp>
#include <QAction>
#include <QFormLayout>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSlider>
#include <QToolButton>
#include <QVariantAnimation>
#include <QVBoxLayout>
#include <cmath>
#include <functional>
#include <numbers>

namespace zima::app {
class FemDeformationSettingsDialog final : public ui::PropertiesSubWindow {
public:
    FemDeformationSettingsDialog(double scale,double speed,double suggested,double phase,
            std::function<void(double,double)> preview,std::function<void(double,double)> commit,
            std::function<QString(double)> save_video,QWidget* parent)
        : PropertiesSubWindow(tr("Deformation player"),parent),commit_(std::move(commit)),preview_(std::move(preview)) {
        setObjectName("femDeformationSettingsDialog");setAttribute(Qt::WA_DeleteOnClose);
        auto* playback=new QHBoxLayout;
        const auto action=[&](const char* icon,const QString& text,const char* name) {
            auto* value=new QAction(resource_icon(icon),text,this);
            value->setObjectName(QString::fromLatin1(name)+"Action");
            auto* button=new QToolButton(this);button->setDefaultAction(value);
            button->setObjectName(QString::fromLatin1(name)+"Button");
            button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
            button->setStyleSheet(command_button_style());playback->addWidget(button);
            return value;
        };
        play_=action("media-play",tr("Start playback"),"femPlayerPlay");
        pause_=action("media-pause",tr("Pause playback"),"femPlayerPause");
        stop_=action("media-stop",tr("Stop playback"),"femPlayerStop");
        timeline_=new QSlider(Qt::Horizontal,this);timeline_->setObjectName("femPlayerTimeline");timeline_->setRange(0,1000);
        timeline_->setAccessibleName(tr("Animation time"));playback->addWidget(timeline_,1);
        time_=new QLabel(this);time_->setObjectName("femPlayerTime");
        time_->setFixedWidth(time_->fontMetrics().horizontalAdvance(tr("%1 / %2 s").arg(locale().toString(30.,'f',2),locale().toString(30.,'f',2)))+12);
        playback->addWidget(time_);
        content_layout()->addLayout(playback);
        auto* settings=new QWidget(this);
        auto* form=new QFormLayout;
        settings->setLayout(form);
        scale_=new ui::DecimalDoubleSpinBox(this);scale_->setObjectName("femMagnification");
        scale_->setRange(0,1000000);scale_->setDecimals(3);scale_->setValue(scale);scale_->setSuffix(" ×");
        form->addRow(tr("Deformation magnification"),scale_);
        auto* automatic=new QPushButton(tr("Fit magnification to model"),this);
        automatic->setObjectName("femAutomaticMagnification");
        connect(automatic,&QPushButton::clicked,this,[this,suggested]{scale_->setValue(suggested);});form->addRow({},automatic);
        duration_=new ui::DecimalDoubleSpinBox(this);duration_->setObjectName("femAnimationDuration");
        duration_->setRange(.3,30);duration_->setDecimals(2);duration_->setValue(3/speed);duration_->setSuffix(" s");
        form->addRow(tr("Cycle duration"),duration_);content_layout()->addWidget(settings);
        auto* explanation=new QLabel(tr("Animation interpolates the static result. Values and colors always show the calculated load case."),this);
        explanation->setWordWrap(true);form->addRow(explanation);
        auto* save=new QPushButton(resource_icon("export"),tr("Save video"),this);save->setObjectName("femSaveVideo");
        content_layout()->addWidget(save);
        status_=new QLabel(this);status_->setObjectName("femVideoStatus");
        // Export progress and a long destination path must not resize the
        // player or move its controls while playback/settings are in use.
        status_->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        status_->setFixedHeight(status_->fontMetrics().lineSpacing()+6);
        content_layout()->addWidget(status_);
        connect(save,&QPushButton::clicked,this,[this,save_video] {
            animation_.pause();
            try {status_->setText(save_video(duration_->value()));}
            catch(const std::exception& error){status_->setText(tr(error.what()));}
            status_->setToolTip(status_->text());
        });
        animation_.setStartValue(0.);animation_.setEndValue(1.);animation_.setLoopCount(-1);
        animation_.setDuration(qRound(1000*duration_->value()));
        connect(&animation_,&QVariantAnimation::stateChanged,this,[this] {
            refresh_playback();
        });
        connect(&animation_,&QVariantAnimation::valueChanged,this,[this](const QVariant& value){present(value.toDouble());});
        connect(play_,&QAction::triggered,this,[this] {
            if(animation_.state()==QAbstractAnimation::Paused)animation_.resume();else animation_.start();
        });
        connect(pause_,&QAction::triggered,this,[this]{animation_.pause();});
        connect(stop_,&QAction::triggered,this,[this]{animation_.stop();animation_.setCurrentTime(0);present(0);});
        connect(timeline_,&QSlider::valueChanged,this,[this](int value) {
            animation_.pause();animation_.setCurrentTime(qRound(animation_.duration()*value/1000.));
            present(value/1000.);
        });
        connect(scale_,&QDoubleSpinBox::valueChanged,this,[this]{present(timeline_->value()/1000.);});
        connect(duration_,&QDoubleSpinBox::valueChanged,this,[this](double seconds) {
            const auto phase=timeline_->value()/1000.;const bool running=animation_.state()==QAbstractAnimation::Running;
            animation_.pause();animation_.setDuration(qRound(1000*seconds));animation_.setCurrentTime(qRound(animation_.duration()*phase));
            present(phase);if(running)animation_.resume();
        });
        animation_.start();animation_.pause();animation_.setCurrentTime(qRound(animation_.duration()*phase));
        present(phase);refresh_playback();set_initial_size({540,0});
    }
    void set_anchor(QWidget* view){anchor_=view;place_bottom_right();}
    void set_export_progress(int value,int total){status_->setText(tr("Saving video: %1 / %2 frames").arg(value).arg(total));}
protected:
    bool submit()override{animation_.pause();commit_(scale_->value(),3/duration_->value());return true;}
private:
    void refresh_playback() {
        const bool running=animation_.state()==QAbstractAnimation::Running;
        play_->setEnabled(!running);pause_->setEnabled(running);
    }
    void present(double phase) {
        const QSignalBlocker blocker(timeline_);timeline_->setValue(qRound(1000*phase));
        time_->setText(tr("%1 / %2 s").arg(locale().toString(phase*duration_->value(),'f',2),locale().toString(duration_->value(),'f',2)));
        preview_(scale_->value(),.5-.5*std::cos(phase*2*std::numbers::pi));
    }
    void place_bottom_right() {
        if(anchor_&&parentWidget())move(anchor_->mapTo(parentWidget(),QPoint(anchor_->width()-width()-12,anchor_->height()-height()-12)));
    }
    QDoubleSpinBox *scale_{},*duration_{};std::function<void(double,double)> commit_,preview_;
    QVariantAnimation animation_;QAction *play_{},*pause_{},*stop_{};QSlider* timeline_{};QLabel *time_{},*status_{};QWidget* anchor_{};
};

inline QString export_deformation_video(QWidget* owner,QDialog* dialog,
        std::filesystem::path suggested,const QMap<QString,QString>& translations,
        double duration,double& fraction,const std::function<void()>& update,
        const std::function<QImage()>& capture){
    suggested.replace_extension(".mp4");
    const auto path=save_file(owner,QObject::tr("Save video"),QString::fromStdString(document::path_to_utf8(suggested)),
        QObject::tr("MP4 video (*.mp4)"),"mp4",translations);
    if(path.isEmpty())return {};
    const auto restore=qScopeGuard([&,initial=fraction]{fraction=initial;update();});
    ui::OperationActivity::InputBlock input;
    write_fem_video(path,duration,[&](double phase){
        fraction=.5-.5*std::cos(phase*2*std::numbers::pi);update();
        return capture();
    },[dialog](int value,int total){
        if(auto* player=dynamic_cast<FemDeformationSettingsDialog*>(dialog))player->set_export_progress(value,total);
    });
    return QObject::tr("Video saved: %1").arg(path);
}
} // namespace zima::app
