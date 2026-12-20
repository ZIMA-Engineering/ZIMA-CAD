#pragma once
#include <zima/sketcher/curve_geometry.hpp>
#include <QMouseEvent>
#include <QPainter>
#include <QWidget>
#include <functional>
#include <optional>

namespace zima::app {
// This widget only displays the draft. Screen coordinates never define the spline.
class SplinePreview final : public QWidget {
    QPolygonF path_,controls_;
    QPointF center_;
    double scale_{1.};
    std::optional<int> drag_;
    QPointF offset_,press_;
    bool moved_{};
    QPointF project(QPointF p) const {
        return QPointF(width()*.5,height()*.5)+QPointF(p.x()-center_.x(),center_.y()-p.y())*scale_;
    }
    void fit() {
        if(drag_)return;
        auto rect=path_.boundingRect();
        for(auto p:controls_)rect=rect.united(QRectF(p,QSizeF(1.e-9,1.e-9)));
        center_=rect.center();
        scale_=std::min((width()-36.)/std::max(rect.width(),1.e-9),
                        (height()-36.)/std::max(rect.height(),1.e-9));
    }
public:
    std::function<void(int,QPointF)> move;
    bool tangent{},interpolating{},loop{};
    QPolygonF fitPoints;
    explicit SplinePreview(QWidget* parent):QWidget(parent) {
        setMinimumSize(320,196);
        setObjectName("splinePreview");
    }
    void set(const kernel::BSplineGeometry& c,QPolygonF controls={}) {
        controls_=std::move(controls);
        path_.clear();
        for(unsigned i=0;i<=320;++i) {
            const auto v=kernel::bspline_value(c,i/320.);
            path_<<QPointF(v.x,v.y);
        }
        fit();update();
    }
    void clear() {path_.clear();controls_.clear();update();}
protected:
    void resizeEvent(QResizeEvent*) override {fit();}
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.fillRect(rect(),palette().base());
        p.setRenderHint(QPainter::Antialiasing);
        if(path_.isEmpty())return;
        p.setPen(QPen(palette().mid().color(),1,Qt::DotLine));
        const auto origin=project({});
        p.drawLine(QPointF(0,origin.y()),QPointF(width(),origin.y()));
        p.drawLine(QPointF(origin.x(),0),QPointF(origin.x(),height()));
        QPolygonF curve,polygon;
        for(auto v:path_)curve<<project(v);
        for(auto v:controls_)polygon<<project(v);
        p.setPen(QPen(QColor("#00acd4"),2));
        p.drawPolyline(curve);
        p.setPen(QPen(QColor("#71afdb"),1,Qt::DashLine));
        if(!interpolating){
            p.drawPolyline(polygon);
            if(loop&&polygon.size()>1)p.drawLine(polygon.front(),polygon.back());
        }
        p.setPen(Qt::NoPen);p.setBrush(QColor("#ed922d"));
        for(auto point:fitPoints)p.drawEllipse(project(point),4,4);
        for(int i=0;i<polygon.size();++i) {
            auto v=polygon[i];
            if(interpolating){
                p.drawEllipse(v,4,4);
            } else if(tangent) {
                if(i==1)continue;
                p.setBrush(QColor("#b779e9"));
                p.drawPolygon(QPolygonF{v+QPointF(-6,0),v+QPointF(0,-6),v+QPointF(6,0),v+QPointF(0,6)});
            } else {
                p.setPen(QPen(QColor("#71afdb"),2));p.setBrush(Qt::NoBrush);
                p.drawRect(QRectF(v-QPointF(4,4),QSizeF(8,8)));
            }
        }
    }
    void mousePressEvent(QMouseEvent* e) override {
        if(e->button()!=Qt::LeftButton||!move)return;
        for(int i=0;i<controls_.size();++i) {
            if(tangent&&i==1)continue;
            if(QLineF(project(controls_[i]),e->position()).length()<9) {drag_=i;press_=e->position();moved_=false;offset_=project(controls_[i])-e->position();return;}
        }
    }
    void mouseMoveEvent(QMouseEvent* e) override {
        if(!drag_||!move)return;
        if(!moved_&&e->position()==press_)return;
        moved_=true;
        const auto d=(e->position()+offset_-QPointF(width()*.5,height()*.5))/scale_;
        move(*drag_,center_+QPointF(d.x(),-d.y()));
    }
    void mouseReleaseEvent(QMouseEvent* e) override {
        if(e->button()==Qt::LeftButton&&drag_) {mouseMoveEvent(e);drag_.reset();fit();update();}
    }
};

}
