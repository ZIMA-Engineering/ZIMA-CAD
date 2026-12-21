#pragma once
#include <zima/mechanisms/wankel_chamber.hpp>
#include "rotor_fem_response.hpp"
#include <QPainter>
#include <QWidget>
#include <algorithm>

namespace zima::app {

// The same ideal section as the analytical example, in the stationary frame.
// Sampling here is exclusively for painting the two circular boundaries.
class WankelSection final : public QWidget {
    using Model = mechanisms::WankelChamber;
    double shaft_{}, pressure_{}, unit_stress_{}, peak_pressure_{}, intensity_{-1.};
    QImage field_;
    bool show_field_{};
    static QColor stress_color(double fraction) {
        return QColor::fromHsvF(.68*(1.-std::clamp(fraction,0.,1.)),.86,.94);
    }
public:
    explicit WankelSection(QWidget* parent): QWidget(parent) {
        setObjectName("wankelSection");
        setFixedWidth(172);
        setToolTip(tr("One chamber with a prescribed pressure difference. R = 105 mm, e = 15 mm, b = 80 mm, h = 21 mm."));
    }
    // Store one scalar index per pixel of the real front mesh. Recolour the
    // palette during playback on a fixed scale for the entire input history.
    // Quantization is for display only. Index zero is outside the material.
    void set_response(const RotorFemResponse* response) {
        show_field_=false;
        field_={};
        if(!response)return;
        unit_stress_=response->stress_MPa;
        intensity_=-1.;
        field_=QImage(630,630,QImage::Format_Grayscale8);
        field_.fill(0);
        QPainter p(&field_);
        p.translate(315,315);p.scale(3.,3.);
        p.setPen(Qt::NoPen);
        for(const auto& triangle:response->front) {
            QPolygonF polygon;
            for(const auto& v:triangle.points)polygon<<QPointF(v.x,v.y);
            const int v=1+qRound(254.*std::clamp(triangle.stress_MPa/unit_stress_,0.,1.));
            p.setBrush(QColor(v,v,v));
            p.drawPolygon(polygon);
        }
        p.end();
        field_.reinterpretAsFormat(QImage::Format_Indexed8);
    }
    void set_state(double angle,double pressure,bool field,double peak_pressure) {
        show_field_=field&&!field_.isNull();
        peak_pressure_=peak_pressure;
        const double intensity=peak_pressure>0.?std::abs(pressure)/peak_pressure:0.;
        if(show_field_&&intensity_!=intensity) {
            intensity_=intensity;
            QList<QRgb> colors(256);
            colors[0]=qRgba(0,0,0,0);
            for(int i=1;i<256;++i)colors[i]=stress_color((i-1)*intensity/254.).rgb();
            field_.setColorTable(colors);
        }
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
        if(!show_field_)line(4,"V",state.volume_cm3,"cm³");
        else {
            const auto peak=peak_pressure_*unit_stress_;
            line(4,"0",peak,"MPa");
            const int y=diagram+6+4*row+row/2;
            QLinearGradient colors(21,y,66,y);
            for(int i=0;i<=10;++i)colors.setColorAt(.1*i,stress_color(.1*i));
            if(peak>0.)p.fillRect(QRect(21,y-4,45,8),colors);
        }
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
        if(show_field_) {
            p.save();
            p.setRenderHint(QPainter::SmoothPixmapTransform);
            p.translate(center);p.rotate(a*180./Model::pi);
            p.drawImage(QRectF(-105.,-105.,210.,210.),field_);
            p.restore();
        }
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
