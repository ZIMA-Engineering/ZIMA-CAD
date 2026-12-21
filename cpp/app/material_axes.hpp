#pragma once
#include <QPainter>
#include <QWidget>
#include <array>

namespace zima::app {
// Principal material axes in an axonometric view. Colors are accompanied by
// numbers so the controls can also be used without color discrimination.
class MaterialAxes final : public QWidget {
    unsigned active_{};
public:
    explicit MaterialAxes(QWidget* parent=nullptr):QWidget(parent){
        setMinimumSize(142,112);
        setObjectName("materialAxes");
    }
    void select(unsigned axis){active_=axis;update();}
protected:
    void paintEvent(QPaintEvent*)override{
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const auto scale=std::min(width()/240.,height()/177.);
        p.translate(width()/2.-120*scale,height()/2.-88*scale);
        p.scale(scale,scale);
        const bool dark=palette().color(QPalette::Window).lightness()<128;
        const QColor axis[]{dark?"#ff887b":"#b93124",dark?"#83d98b":"#146c34",dark?"#6fc5ff":"#14599f"};
        const QPointF o(65,129),a(113,28),b(-41,-32),c(0,-65);
        const auto side=[&](QPointF u,QPointF v,QPointF w,int alpha){
            auto fill=palette().color(QPalette::WindowText);
            fill.setAlpha(alpha);p.setBrush(fill);
            p.setPen(QPen(palette().color(QPalette::Mid),1.2));
            p.drawPolygon(QPolygonF{u,u+v,u+v+w,u+w});
        };
        side(o+c,a,b,25);side(o,b,c,43);side(o,a,c,15);
        for(int i=1;i<=5;++i){
            p.setPen(QPen(palette().color(QPalette::Mid),.7));
            const auto v=o+c*(i/6.);
            p.drawLine(v,v+a);
        }
        const QPointF ends[]{o+a*1.27,o+b*1.18,o+c*1.55};
        for(unsigned i=0;i<3;++i){
            const auto line=QLineF(o,ends[i]).unitVector();
            const auto dir=line.p2()-line.p1(),normal=QPointF(-dir.y(),dir.x());
            const auto tip=ends[i],base=tip-10*dir;
            p.setPen(QPen(axis[i],active_==i+1?4.:2.2));
            p.drawLine(o,base);
            p.setBrush(axis[i]);p.drawPolygon(QPolygonF{tip,base+3*normal,base-3*normal});
            auto font=p.font();font.setPixelSize(17);font.setBold(true);p.setFont(font);
            p.drawText(QRectF(tip+14*dir-QPointF(9,10),QSizeF(18,20)),Qt::AlignCenter,QString::number(i+1));
        }
    }
};
}
