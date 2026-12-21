#pragma once
#include "resource_icon.hpp"
#include "tool_button_style.hpp"
#include <QAction>
#include <QLabel>
#include <QSignalBlocker>
#include <QSlider>
#include <QToolButton>
#include <QVBoxLayout>

namespace zima::app {
// One transport row for results and kinematic previews. Each workspace owns
// its time source and maps the normalized slider to its own physical state.
class PlaybackControls {
protected:
    void add_playback(QWidget* parent,QVBoxLayout* layout,const QString& prefix,
                      bool full_width_slider=false) {
        auto* playback=new QHBoxLayout;
        const auto action=[&](const char* icon,const QString& text,const QString& name) {
            auto* value=new QAction(resource_icon(icon),text,parent);
            value->setObjectName(prefix+name+"Action");
            auto* button=new QToolButton(parent);button->setDefaultAction(value);
            button->setObjectName(prefix+name+"Button");
            button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
            button->setStyleSheet(command_button_style());playback->addWidget(button);
            return value;
        };
        play_=action("media-play",QObject::tr("Start playback"),"Play");
        pause_=action("media-pause",QObject::tr("Pause playback"),"Pause");
        stop_=action("media-stop",QObject::tr("Stop playback"),"Stop");
        timeline_=new QSlider(Qt::Horizontal,parent);timeline_->setObjectName(prefix+"Timeline");timeline_->setRange(0,1000);
        timeline_->setAccessibleName(QObject::tr("Animation time"));
        if(full_width_slider)playback->addStretch();
        else playback->addWidget(timeline_,1);
        time_=new QLabel(parent);time_->setObjectName(prefix+"Time");
        time_->setFixedWidth(time_->fontMetrics().horizontalAdvance(QObject::tr("%1 / %2 s").arg(parent->locale().toString(30.,'f',2),parent->locale().toString(30.,'f',2)))+12);
        playback->addWidget(time_);
        layout->addLayout(playback);
        if(full_width_slider)layout->addWidget(timeline_);
    }
    void show_playback(bool running,double fraction,double duration) {
        play_->setEnabled(!running);pause_->setEnabled(running);
        const QSignalBlocker blocker(timeline_);
        timeline_->setValue(qRound(1000*fraction));
        const auto locale=time_->locale();
        const auto text=QObject::tr("%1 / %2 s").arg(locale.toString(fraction*duration,'f',2),locale.toString(duration,'f',2));
        if(time_->fontMetrics().horizontalAdvance(text)>time_->width())
            time_->setFixedWidth(time_->fontMetrics().horizontalAdvance(text)+12);
        time_->setText(text);
    }
    QAction *play_{},*pause_{},*stop_{};
    QSlider* timeline_{};
    QLabel* time_{};
};
} // namespace zima::app
