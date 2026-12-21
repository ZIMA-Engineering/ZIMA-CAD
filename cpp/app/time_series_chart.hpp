#pragma once
#include <QMouseEvent>
#include <QPainter>
#include <QWidget>
#include <algorithm>
#include <cmath>
#include <functional>
#include <optional>
#include <vector>

namespace zima::app {
// Shared time plot with a common knot grid and a draggable time cursor.
class TimeSeriesChart : public QWidget {
public:
    struct Line {
        int channel;
        QString name;
        std::vector<double> y;
    };
    explicit TimeSeriesChart(QWidget* owner):QWidget(owner) {
        setCursor(Qt::CrossCursor);
    }

    std::function<void(double)> seek;
    std::vector<Line> lines;
    QString unit, error;
    QString axis_label{"t [s]"};
    std::vector<double> load_times;
    std::optional<double> load_value;
    double duration{},time{};
    QRectF plot;
    double value(const Line& line)const {
        if(load_value)return *load_value;
        if(!load_times.empty()) {
            const auto next=std::ranges::lower_bound(load_times,time);
            if(next==load_times.begin())return line.y.front();
            if(next==load_times.end())return line.y.back();
            const auto i=std::size_t(next-load_times.begin());
            return std::lerp(line.y[i-1],line.y[i],(time-next[-1])/(*next-next[-1]));
        }
        const auto i=std::clamp(time/duration,0.,1.)*(line.y.size()-1);
        const auto a=std::size_t(i);
        return std::lerp(line.y[a],line.y[std::min(a+1,line.y.size()-1)],i-a);
    }
    void scale() {
        double lo=0.,hi=0.;
        bool empty=true;
        for(const auto& line:lines) {
            const auto [a,b]=std::minmax_element(line.y.begin(),line.y.end());
            lo=empty?*a:std::min(lo,*a);hi=empty?*b:std::max(hi,*b);empty=false;
        }
        const auto span=hi-lo;
        if(span<1.e-7*std::max({1.,std::abs(lo),std::abs(hi)})) {
            const auto margin=std::max(1.,std::abs(lo)*.1);
            lo-=margin;hi+=margin;
        }
        const auto rough=(hi-lo)/4.;
        const auto magnitude=std::pow(10.,std::floor(std::log10(rough)));
        step_=std::ceil(rough/magnitude)*magnitude;
        bottom_=std::floor(lo/step_)*step_;
        intervals_=std::max(1,int(std::ceil((hi-bottom_)/step_)));
        update();
    }
protected:
    void mousePressEvent(QMouseEvent* e) override {
        if(e->button()==Qt::LeftButton&&plot.contains(e->position())) {
            dragging_=true;scrub(e);
        }
    }
    void mouseMoveEvent(QMouseEvent* e) override {
        if(dragging_&&(e->buttons()&Qt::LeftButton))scrub(e);
    }
    void mouseReleaseEvent(QMouseEvent* e) override {
        if(e->button()==Qt::LeftButton&&dragging_){dragging_=false;scrub(e);}
    }
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        const auto pal=palette();
        const auto ink=pal.text().color();
        p.fillRect(rect(),pal.base());
        const bool dark=pal.base().color().lightness()<128;
        const QColor colors[]={dark?QColor("#38cef0"):QColor("#007798"),
            dark?QColor("#ffb04e"):QColor("#ad5100"),dark?QColor("#c79aff"):QColor("#7941a7")};
        p.setPen(ink);
        if(lines.empty()){plot={};p.drawText(rect(),Qt::AlignCenter|Qt::TextWordWrap,error.isEmpty()?tr("Add curve"):error);return;}
        const auto fm=fontMetrics();
        const auto row=fm.height()+3;
        const auto number=[&](double v){return locale().toString(std::abs(v)<1.e-9?0.:v,'g',6);};
        const auto top=row*int(lines.size())+10;
        const auto seconds=[&](double t) {
            if(t==0)return QStringLiteral("0");
            return duration>=.1&&duration<1.e4?locale().toString(t,'f',2):locale().toString(t,'g',4);
        };
        int left=std::max(fm.horizontalAdvance(unit)+12,fm.horizontalAdvance(axis_label)+fm.horizontalAdvance(seconds(0.))/2+13);
        for(int i=0;i<=intervals_;++i)
            left=std::max(left,fm.horizontalAdvance(number(bottom_+i*step_))+13);
        const auto right=std::max(22,fm.horizontalAdvance(seconds(duration))/2+7);
        plot=QRectF(left,top+row,width()-left-right,height()-top-2*row-10);
        if(plot.width()<=0||plot.height()<=0){plot={};return;}
        const auto y=[&](double v){return plot.bottom()-(v-bottom_)/(step_*intervals_)*plot.height();};
        const auto x=[&](double t){return plot.left()+t*plot.width();};
        auto grid=ink;grid.setAlpha(45);
        p.drawText(QRect(2,top-row/2,left-9,row),Qt::AlignRight|Qt::AlignVCenter,unit);
        for(int i=0;i<=intervals_;++i) {
            const auto val=bottom_+i*step_,pos=y(val);
            p.setPen(grid);p.drawLine(QPointF(plot.left(),pos),QPointF(plot.right(),pos));
            p.setPen(ink);p.drawText(QRectF(0,pos-row*.5,left-7,row),Qt::AlignRight|Qt::AlignVCenter,number(val));
        }
        const auto ticks=std::clamp(int(plot.width()/95),2,5);
        for(int i=0;i<=ticks;++i) {
            const double phase=double(i)/ticks,pos=x(phase);
            p.setPen(grid);p.drawLine(QPointF(pos,plot.top()),QPointF(pos,plot.bottom()));
            p.setPen(ink);p.drawText(QRectF(pos-52,plot.bottom()+3,104,row),Qt::AlignCenter,seconds(phase*duration));
        }
        p.drawText(QRectF(2,plot.bottom()+3,left-7,row),Qt::AlignLeft|Qt::AlignVCenter,axis_label);
        const double cursor=x(std::clamp(time/duration,0.,1.));
        p.setPen(QPen(ink,1.,Qt::DashLine));
        p.drawLine(QPointF(cursor,plot.top()),QPointF(cursor,plot.bottom()));
        p.setRenderHint(QPainter::Antialiasing);
        int i=0;
        for(const auto& line:lines) {
            const auto col=colors[i];
            const auto current=value(line);
            const auto label=number(current)+" "+unit;
            const auto lineY=5+row*i++;
            p.setPen(QPen(col,2.5));p.drawLine(10,lineY+row/2,30,lineY+row/2);
            p.setPen(ink);
            p.drawText(QRect(38,lineY,width()-50,row),Qt::AlignVCenter|Qt::AlignLeft,
                fm.elidedText(line.name,Qt::ElideMiddle,width()-60-fm.horizontalAdvance(label)));
            p.setPen(col);p.drawText(QRect(0,lineY,width()-10,row),Qt::AlignRight|Qt::AlignVCenter,label);
            QPolygonF path;path.reserve(line.y.size());
            for(std::size_t j=0;j<line.y.size();++j)
                path<<QPointF(x(load_times.empty()?double(j)/(line.y.size()-1):load_times[j]/duration),y(line.y[j]));
            p.setPen(QPen(col,2.));p.drawPolyline(path);
            p.setBrush(col);p.setPen(QPen(pal.base().color(),1.5));
            p.drawEllipse(QPointF(cursor,y(current)),4.5,4.5);
        }
    }
private:
    bool dragging_{};
    double bottom_{},step_{1.};
    int intervals_{1};
    void scrub(QMouseEvent* e) {
        if(seek&&plot.width()>0)seek(duration*std::clamp((e->position().x()-plot.left())/plot.width(),0.,1.));
    }
};
} // namespace zima::app
