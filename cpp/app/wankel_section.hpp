#pragma once
#include <zima/mechanisms/wankel_chamber.hpp>
#include <QPainter>
#include <QWidget>

namespace zima::app {

// The same ideal section as the analytical example, in the stationary frame.
// Sampling here is exclusively for painting the two circular boundaries.
class WankelSection final : public QWidget {
    using Model = mechanisms::WankelChamber;
    double shaft_{}, pressure_{};
public:
    explicit WankelSection(QWidget* parent): QWidget(parent) {
        setObjectName("wankelSection");
        setFixedWidth(172);
        setToolTip(tr("One chamber with a prescribed pressure difference. R = 105 mm, e = 15 mm, b = 80 mm, h = 21 mm."));
    }
    void set_state(double angle,double pressure) {
        shaft_=angle;
        pressure_=pressure;
        update();
    }
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const auto ink=palette().text().color();
        const bool dark=palette().base().color().lightness()<128;
        const QColor accent=dark?QColor("#ffb04e"):QColor("#ad5100");
        const QColor rotor=dark?QColor("#38cef0"):QColor("#007798");
        p.fillRect(rect(),palette().base());
        const auto state=Model::evaluate(shaft_,pressure_);
        const auto row=fontMetrics().height()+1;
        const auto diagram=height()-row*5-12;
        const auto number=[&](double v){return locale().toString(std::abs(v)<1.e-10?0.:v,'g',5);};
        const auto line=[&](int i,const QString& name,double value,const QString& unit) {
            const QRect label(7,diagram+6+i*row,width()-14,row);
            p.setPen(ink);
            p.drawText(label,Qt::AlignVCenter|Qt::AlignLeft,name);
            p.drawText(label,Qt::AlignVCenter|Qt::AlignRight,number(value)+" "+unit);
        };
        line(0,"θ",shaft_*180./Model::pi,"°");
        line(1,"Δp",pressure_,"MPa");
        line(2,"F",state.inward_force_n,"N");
        line(3,"M",state.torque_nm,"N·m");
        line(4,"V",state.volume_cm3,"cm³");
        if(diagram<=10)return;
        p.translate(width()/2.,diagram/2.+2.);
        const auto scale=std::min((width()-12.)/240.,(diagram-8.)/186.);
        p.scale(scale,-scale);
        const auto polar=[](double r,double a){return QPointF(r*std::cos(a),r*std::sin(a));};
        const double a=shaft_/3.,sweep=2.*Model::pi/3.,normal=a+sweep/2.;
        const double half=std::asin(Model::chord/(2.*Model::flank_radius));
        const auto center=polar(Model::eccentricity,shaft_);
        QPolygonF wall,piston,gas;
        for(int k=0;k<3;++k) {
            const auto mid=normal+k*sweep;
            const auto c=center-polar(Model::center_offset,mid);
            for(int j=0;j<=96;++j) {
                const double t=a+sweep*(k+j/96.);
                const auto point=polar(Model::radius,t)+polar(Model::eccentricity,3.*t);
                wall<<point;
                piston<<(c+polar(Model::flank_radius,mid+half*(j/48.-1.)));
                if(k==0)gas<<point;
            }
        }
        for(int j=96;j>=0;--j)gas<<piston[j];
        auto fill=accent;fill.setAlpha(100);
        p.setPen(Qt::NoPen);p.setBrush(fill);p.drawPolygon(gas);
        p.setPen(QPen(ink,2.));p.setBrush(Qt::NoBrush);p.drawPolygon(wall);
        fill=rotor;fill.setAlpha(40);
        p.setPen(QPen(rotor,2.));p.setBrush(fill);p.drawPolygon(piston);
        p.setPen(QPen(ink,2.));p.drawLine(QPointF(),center);
        p.setBrush(ink);p.drawEllipse(QPointF(),3.,3.);p.drawEllipse(center,3.,3.);
        if(pressure_==0.)return;
        const auto end=center+polar(Model::radius/2.+Model::rise,normal);
        const auto tip=pressure_>0.?center:end;
        const auto back=pressure_>0.?normal:normal+Model::pi;
        p.setPen(QPen(accent,3.5));p.drawLine(center,end);
        for(double direction:{-.45,.45})p.drawLine(tip,tip+polar(14.,back+direction));
    }
};
}
