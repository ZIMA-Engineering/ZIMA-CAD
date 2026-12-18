#pragma once
#include <QWidget>
#include <QPainter>
#include <QPainterPath>
#include <cmath>
#include <numbers>

namespace zima::app {
// Explanation only: no model calculation, picking or persisted geometry.
class FlexibilityDiagram final : public QWidget {
public:
    explicit FlexibilityDiagram(QWidget* parent):QWidget(parent) {
        setObjectName("flexibilityDiagram");setFixedHeight(158);
        setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
    }
    void set_leaf(bool value) {
        leaf_=value;
        setAccessibleName(tr(value?"Leaf spring":"Helical spring"));
        setToolTip(tr(value?
            "The fixed end stays in place. The leaf bends; the moving end rotates with it.":
            "The triangle shows displacement: zero at the fixed end, maximum at the moving end."));
        update();
    }
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing);
        p.translate((width()-460.)/2.,0.);
        const QColor ink=palette().color(QPalette::Text),motion("#00BBDD");
        p.setPen(QPen(ink,1.3));
        constexpr double left=65,y=93,length=250;
        const auto dimension=[&](double from,double to,double height,const QString& text) {
            p.setPen(QPen(ink,1));p.drawLine(QPointF(from,height),QPointF(to,height));
            for(double x:{from,to})p.drawLine(QPointF(x,height-5),QPointF(x,height+5));
            p.drawText(QRectF(from,height+2,to-from,18),Qt::AlignCenter,text);
        };
        p.drawLine(QPointF(left,y-18),QPointF(left,y+18));
        for(int i=-18;i<18;i+=6)p.drawLine(QPointF(left,y+i),QPointF(left-7,y+i+5));
        QPainterPath shape;shape.moveTo(left,y);
        QPointF end;
        if(!leaf_) {
            QPainterPath triangle;triangle.moveTo(left,44);triangle.lineTo(left+length,44);
            triangle.lineTo(left+length,12);triangle.closeSubpath();
            p.fillPath(triangle,QColor(0,187,221,35));p.setPen(QPen(motion,1.3));p.drawPath(triangle);
            p.drawText(QRectF(left-12,24,24,18),Qt::AlignCenter,QStringLiteral("0"));
            p.drawText(QRectF(left+length+5,9,65,20),Qt::AlignLeft,QStringLiteral("ΔL"));
            shape.lineTo(left+15,y);
            for(int i=0;i<=480;++i) {
                const double t=double(i)/480;
                shape.lineTo(left+15+(length-30)*t, y-13*std::sin(t*16*std::numbers::pi));
            }
            end={left+length,y};shape.lineTo(end);
            p.setPen(QPen(ink,1,Qt::DashLine));p.drawLine(QPointF(end.x()-45,58),QPointF(end.x()-45,137));
            dimension(left,end.x()-45,119,QStringLiteral("L₀"));
            dimension(end.x()-45,end.x(),119,QStringLiteral("+ΔL"));
            p.drawText(QRectF(330,76,125,34),Qt::AlignCenter,QStringLiteral("L = L₀ + ΔL"));
        }else {
            constexpr double angle=std::numbers::pi/6,radius=length/angle;
            p.setPen(QPen(ink,1,Qt::DashLine));p.drawLine(QPointF(left,y),QPointF(left+length,y));
            for(int i=1;i<=80;++i) {
                const double a=angle*i/80;
                end={left+radius*std::sin(a),y-radius*(1-std::cos(a))};shape.lineTo(end);
            }
            p.setPen(QPen(ink,1,Qt::DashLine));p.drawLine(end,end+QPointF(40,0));
            p.drawLine(QPointF(left+length,y),QPointF(end.x()+40,y));
            p.setPen(QPen(QColor("#B268EF"),1.8));
            const double x=end.x()+34;
            p.drawLine(QPointF(x,y),QPointF(x,end.y()));
            for(double dx:{-4.,4.})p.drawLine(QPointF(x,end.y()),QPointF(x+dx,end.y()+7));
            p.drawText(QRectF(x+7,(end.y()+y)/2-11,90,22),Qt::AlignVCenter,QStringLiteral("+ΔL"));
            dimension(left,left+length,119,QStringLiteral("L₀"));
        }
        p.setPen(QPen(ink,3,Qt::SolidLine,Qt::RoundCap));p.drawPath(shape);
        p.setPen(Qt::NoPen);p.setBrush(QColor("#8ACF6A"));p.drawEllipse(QPointF(left,y),4,4);
        p.setBrush(motion);p.drawEllipse(end,4,4);
        p.setPen(ink);p.drawText(QRectF(0,138,140,20),Qt::AlignCenter,tr("Fixed attachment"));
        p.drawText(QRectF(235,138,225,20),Qt::AlignCenter,tr("Moving attachment"));
    }
private:
    bool leaf_{};
};
}
