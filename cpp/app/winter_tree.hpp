#pragma once
#include <QDate>
#include <QPainter>
#include <cmath>

namespace zima::app {
// One decoration for the startup canvas and the empty document area.
// The ordinary wordmark has its own unchanged layout and paint pass.
inline void paint_winter_tree(QPainter& painter, const QRectF& mark, QDate date, bool dark) {
    if (!((date.month()==12 && date.day()>=20) || (date.month()==1 && date.day()<=6))) return;
    const double scale = std::min(mark.width()/1140., (mark.top()-34.)/320.);
    if (scale < .21) return;
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setOpacity(1.);
    painter.translate(mark.center().x(),mark.top()-22.*scale);
    painter.scale(scale,scale);
    const QColor ice=dark?QColor("#9beeff"):QColor("#007d9b");
    const QColor light=dark?QColor("#ffce6f"):QColor("#cf7c0e");
    const auto sparkle=[&](QPointF centre,double radius,QColor color) {
        QPolygonF star;
        for(int i=0;i<8;i++){
            const double a=i*std::acos(-1.)/4;
            star<<centre+QPointF(std::cos(a),std::sin(a))*radius*(i%2?.24:1.);
        }
        painter.setBrush(color);painter.setPen(Qt::NoPen);painter.drawPolygon(star);
    };
    for(int side:{-1,1}) {
        painter.save();
        painter.scale(side,1.);
        // Thin horizon lines and scattered ice crystals.
        QLinearGradient fade(0,0,490,0);
        fade.setColorAt(0,QColor(19,177,214,155));fade.setColorAt(1,Qt::transparent);
        painter.setPen(QPen(QBrush(fade),1.2));
        for(const auto offset:{0.,9.})
            painter.drawLine(QPointF(0,-offset),QPointF(480,-offset));
        for(int i=1;i<72;++i) {
            double x=54+(i*113+side*7)%431,y=18+(i*71+side*37)%244;
            if(x<165-y*.38)continue;
            painter.setOpacity((1.-x/550.)*(.24+(i%6)*.11));
            sparkle({x,-y},i%8?1.8:6.5,i%7?ice:light);
        }
        painter.restore();
    }
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor("#087e99"));
    painter.drawRect(QRectF(-9,-47,18,47));
    // Folded facets, painted back to front.
    for(const auto layer:{QPointF(125,-186),QPointF(96,-231),QPointF(65,-271)}) {
        const double w=layer.x(),y=layer.y(),b=y+w*1.35;
        const QPointF top(0,y),left(-w,b),right(w,b),ridge(0,b-19),front(0,b+10);
        auto facet=[&](QPolygonF path,QColor a,QColor z) {
            QLinearGradient gradient(top,front);
            gradient.setColorAt(0,a);gradient.setColorAt(1,z);
            painter.setBrush(gradient);painter.setPen(Qt::NoPen);painter.drawPolygon(path);
        };
        facet({top,left,ridge},QColor("#61e3eb"),QColor("#079eba"));
        facet({top,ridge,right},QColor("#0bbdd2"),QColor("#075877"));
        facet({left,front,ridge},QColor("#117b99"),QColor("#084e6e"));
        facet({right,front,ridge},QColor("#107593"),QColor("#063c5e"));
        facet({top,QPointF(-w*.54,b-10),left},QColor("#bdfcff"),QColor("#38c8e5"));
        facet({top,right,QPointF(w*.61,b-8)},QColor("#46d4de"),QColor("#08748b"));
        const double snow=w*.18;
        facet({top,top+QPointF(-snow,snow*1.35),top+QPointF(0,snow*.86),
            top+QPointF(snow,snow*1.35)},QColor("#ffffff"),ice);
        painter.setPen(QPen(ice,1.3));
        painter.drawPolyline(QPolygonF{left,top,right});
        for(int i=-2;i<=2;++i){
            QPointF led(i*w*.355,b-27.-std::abs(i)*2.5);
            painter.setPen(Qt::NoPen);painter.setBrush(light);painter.drawEllipse(led,2.7,2.7);
            if(i==1||i==-2)sparkle(led,7.,light);
        }
    }
    QRadialGradient halo(0,-280,42);
    halo.setColorAt(0,QColor(255,215,120,125));halo.setColorAt(1,Qt::transparent);
    painter.setBrush(halo);painter.drawEllipse(QPointF(0,-280),42,42);
    sparkle({0,-280},26.,light);
    sparkle({0,-280},12.,QColor("#fffbe2"));
    painter.restore();
}
}
