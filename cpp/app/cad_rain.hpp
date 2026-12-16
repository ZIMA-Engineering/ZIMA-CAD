#pragma once

#include <zima/ui/operation_activity.hpp>
#include <QApplication>
#include <QElapsedTimer>
#include <QFontDatabase>
#include <QtMath>
#include <QPainter>
#include <QPointer>
#include <QTimer>
#include <QWidget>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <functional>

namespace zima::app {

// One opaque canvas over the current view. Animation never requests model
// geometry or a viewer refresh. The existing activity indicator stays on top.
class CadRain final : public QWidget {
public:
    CadRain(QWidget* window, ui::OperationActivity* activity,
            std::function<QWidget*()> idle_canvas,
            int step_ms=4000)
        : QWidget(window), activity_(activity), idle_canvas_(std::move(idle_canvas)),
          step_ms_(step_ms) {
        setObjectName("cadRain");
        setAttribute(Qt::WA_OpaquePaintEvent);
        setFocusPolicy(Qt::NoFocus);
        setMouseTracking(true);
        hide();
        delay_.setSingleShot(true);
        delay_.setTimerType(Qt::PreciseTimer);
        connect(&delay_, &QTimer::timeout, this, [this] { try_start(); });
        frame_.setInterval(50);
        connect(&frame_, &QTimer::timeout, this, [this] {
            auto* view=canvas();
            if(!view || view!=view_ || !view->isVisible()) { reset(); return; }
            const QRect area(view->mapTo(parentWidget(),QPoint{}),view->size());
            if(geometry()!=area)setGeometry(area);
            update();
        });
    }

    void configure(bool enabled,std::chrono::milliseconds idle) {
        const bool changed=idle_ms_!=idle.count();
        idle_ms_=int(idle.count());
        if(enabled_==enabled){
            if(enabled&&changed&&!importing_)reset();
            return;
        }
        enabled_=enabled;
        if(enabled)qApp->installEventFilter(this);
        else qApp->removeEventFilter(this);
        reset();
    }
    void begin_import() {
        importing_=true;
        reset();
    }
    void end_import() {
        importing_=false;
        reset();
    }

protected:
    bool eventFilter(QObject* object,QEvent* event) override {
        const auto type=event->type();
        if(object==parentWidget() && (type==QEvent::WindowDeactivate ||
                type==QEvent::WindowActivate || type==QEvent::Hide)) {
            reset();
            return false;
        }
        if(importing_)return false;
        switch(type) {
        case QEvent::ShortcutOverride:
            if(!isHidden()){event->accept();return true;}
            return false;
        case QEvent::MouseMove: case QEvent::MouseButtonPress:
        case QEvent::MouseButtonDblClick: case QEvent::KeyPress:
        case QEvent::Wheel: case QEvent::TouchBegin: case QEvent::TabletPress:
            // No timer restart for each move while drawing.
            if(isHidden()){last_input_.restart();return false;}
            reset();
            return true;
        default: return false;
        }
    }

    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        painter.fillRect(rect(), QColor(2,10,8));
        if(atlas_.isNull() || atlas_.devicePixelRatio()!=devicePixelRatioF())make_atlas();
        const qint64 elapsed=clock_.elapsed();
        const int rows=height()/cell_h+1;
        const qreal scale=atlas_.devicePixelRatio();
        for(int column=0;column*cell_w<width();++column) {
            const unsigned seed=mix(column+71);
            const int length=8+int(seed%22);
            const int span=rows+length+int((seed>>9)%12);
            const int head=int((elapsed/(62+seed%95)+(seed>>15))%span);
            for(int tail=std::max(0,head-rows);tail<length && tail<=head;++tail) {
                const int y=head-tail;
                const unsigned code=mix(seed+unsigned(y)*1193u+unsigned((elapsed+seed%3500)/3500));
                const int tint=tail==0 ? 0 : 1+tail*(levels-1)/length;
                painter.drawPixmap(QRectF(column*cell_w,y*cell_h,cell_w,cell_h),atlas_,
                    QRectF(int(code%glyph_count_)*cell_w*scale,tint*cell_h*scale,cell_w*scale,cell_h*scale));
            }
        }
        const int pulse=int(elapsed%18000)-6000;
        if(pulse>=0 && pulse<4000 && width()>300) {
            painter.setOpacity(std::min({1.,pulse/650.,(4000-pulse)/650.}));
            auto font=QFontDatabase::systemFont(QFontDatabase::FixedFont);
            font.setBold(true);
            font.setPixelSize(std::clamp(width()/36,22,54));
            painter.setFont(font);
            const QRect banner(0,height()/4-font.pixelSize(),width(),2*font.pixelSize());
            painter.fillRect(banner,QColor(2,10,8,207));
            painter.setPen(QColor(192,255,213));
            painter.drawText(banner,Qt::AlignCenter,QStringLiteral("ZIMA-CAD"));
        }
    }

private:
    QWidget* canvas() const {
        if(!activity_ || !parentWidget()->isActiveWindow() || parentWidget()->isMinimized() ||
                QApplication::activeModalWidget() || QApplication::activePopupWidget())return nullptr;
        if(importing_)return activity_->active()?activity_->view():nullptr;
        if(activity_->active() || QApplication::mouseButtons()!=Qt::NoButton ||
                QApplication::keyboardModifiers()!=Qt::NoModifier)return nullptr;
        return idle_canvas_();
    }
    void reset() {
        delay_.stop();
        frame_.stop();
        hide();
        view_.clear();
        if(enabled_) {
            last_input_.start();
            delay_.start(importing_?step_ms_:idle_ms_);
        }
    }
    void try_start() {
        if(!enabled_)return;
        if(!importing_ && last_input_.elapsed()<idle_ms_) {
            delay_.start(std::max(1,idle_ms_-int(last_input_.elapsed())));
            return;
        }
        auto* view=canvas();
        if(!view || !view->isVisible()) {reset();return;}
        view_=view;
        setGeometry(QRect(view->mapTo(parentWidget(),QPoint{}),view->size()));
        setAttribute(Qt::WA_TransparentForMouseEvents,importing_);
        clock_.start();
        show();
        raise();
        if(importing_)activity_->overlay()->raise();
        frame_.start();
    }
    static unsigned mix(unsigned n) {
        n=(n^(n>>16))*0x7feb352du;
        n=(n^(n>>15))*0x846ca68bu;
        return n^(n>>16);
    }
    void make_atlas() {
        const auto symbols=QStringLiteral("0 1 2 3 4 5 6 7 8 9 Ø ± α β π ∠ ⊥ ° X Y Z R M12 H7 R3 + − × / = ∥").split(' ');
        glyph_count_=unsigned(symbols.size());
        const auto scale=devicePixelRatioF();
        atlas_=QPixmap(qCeil(cell_w*glyph_count_*scale),qCeil(cell_h*levels*scale));
        atlas_.setDevicePixelRatio(scale);
        atlas_.fill(Qt::transparent);
        QPainter p(&atlas_);
        auto font=QFontDatabase::systemFont(QFontDatabase::FixedFont);
        for(int x=0;x<symbols.size();++x) {
            font.setPixelSize(symbols[x].size()>2 ? 13 : 17);
            p.setFont(font);
            for(int level=0;level<levels;++level) {
                const double brightness=1.-double(level)/levels;
                p.setPen(level==0 ? QColor(204,255,219) :
                    QColor(int(54*brightness),int(254*brightness),int(118*brightness)));
                p.drawText(QRect(x*cell_w,level*cell_h,cell_w,cell_h),Qt::AlignCenter,symbols[x]);
            }
        }
    }
    static constexpr int cell_w=30,cell_h=22,levels=16;
    QPixmap atlas_;
    unsigned glyph_count_{};
    QPointer<ui::OperationActivity> activity_;
    QPointer<QWidget> view_;
    std::function<QWidget*()> idle_canvas_;
    QTimer delay_,frame_;
    QElapsedTimer clock_,last_input_;
    int idle_ms_{};
    const int step_ms_;
    bool enabled_{},importing_{};
};

} // namespace zima::app
