#pragma once
#include <QColor>
#include <QFont>
#include <QFontMetricsF>
#include <QPainter>
#include <QPainterPath>
#include <QString>
#include <QCoreApplication>
#include <QVariant>
#include <span>
#include <algorithm>
#include <zima/viewer/dimension_presentation.hpp>

namespace zima::viewer {
// This display-only representation never enters a document or dimension value.
// Only generated deviation text is split; user text overrides stay literal.
inline QString dimension_render_text(const kernel::DimensionTextStyle& style, QString text) {
    const auto* app=QCoreApplication::instance();
    if(!app || !style.text_override.empty())return text;
    const bool bracket=app->property("zimaToleranceParentheses").toBool();
    const bool pair=style.tolerance_mode=="deviations";
    const bool stacked=pair&&app->property("zimaStackedTolerances").toBool();
    if(!stacked&&!bracket)return text;
    const bool symmetric=style.tolerance_mode=="symmetric";
    if(!pair&&!symmetric&&style.tolerance_mode!="single_deviation")return text;
    QString upper,lower;
    const auto suffix=[&](bool inch) {
        const auto numeric=[&](const std::string& raw) {
            auto value=QString::fromStdString(kernel::dimension_decimal_text(raw));
            if(inch) {
                value.replace(',','.');
                if(value.startsWith("0."))value.remove(0,1);
                else if(value.startsWith("+0.")||value.startsWith("-0."))value.remove(1,1);
            }
            return value;
        };
        if(!pair)return (symmetric?QStringLiteral(" ±"):QStringLiteral(" "))+
            numeric(symmetric?style.symmetric_tolerance:style.single_tolerance);
        upper=numeric(style.upper_tolerance);lower=numeric(style.lower_tolerance);
        return " "+QString::fromStdString(kernel::dimension_signed_deviation(upper.toStdString(),'+'))+
            " /"+QString::fromStdString(kernel::dimension_signed_deviation(lower.toStdString(),'-'));
    };
    auto tail=suffix(false);
    if(style.value_unit=="in"&&!text.endsWith(tail))tail=suffix(true);
    if(!text.endsWith(tail)||tail.trimmed().isEmpty())return text;
    text.chop(tail.size());
    if(!stacked)return text+" ("+tail.mid(1)+")";
    const auto deviation=[&](QString value,QChar sign) {
        bool ok=false;const auto number=QString(value).replace(',','.').toDouble(&ok);
        if(ok&&number==0&&style.value_unit!="in")return QStringLiteral("0");
        if(value.startsWith('+')||value.startsWith('-'))return value;
        return sign+value;
    };
    const auto rows=text+QChar(0x1f)+deviation(upper,'+')+QChar(0x1f)+deviation(lower,'-');
    return bracket?rows+QChar(0x1f)+"()":rows;
}
inline QString dimension_render_text(const kernel::ViewerDimension& d,QString text) {
    return d.source_text_style?dimension_render_text(*d.source_text_style,std::move(text)):text;
}
// A generated secondary indication is outside the authoritative specification.
// Like the stacked-deviation separator, this encoding is display-only.
inline QString dimension_secondary_text(QString primary,const QString& secondary) {
    return secondary.isEmpty()?primary:primary+QChar(0x1e)+secondary;
}
inline QString dimension_primary_text(const QString& text) {
    const auto parts=text.split(QChar(0x1e));
    return parts.size()==2?parts.front():text;
}
inline double dimension_frame_padding(const QFont& font) {
    return .2 * QFontMetricsF(font).capHeight();
}
struct DimensionTextRun {
    QString text;
    QPointF baseline;
    double scale{1};
    double height_scale{scale};
};
inline std::vector<DimensionTextRun> dimension_text_runs(const QFont& font,const QString& text,bool basic=false) {
    const auto sections=text.split(QChar(0x1e));
    const auto primary=sections.size()==2?sections.front():text;
    const auto parts=primary.split(QChar(0x1f));
    const QFontMetricsF metrics(font);
    std::vector<DimensionTextRun> runs{{primary,{}}};
    const bool enclosed=parts.size()==4&&parts[3]=="()";
    if(parts.size()==3||enclosed) {
        constexpr double tolerance_scale=.75;
        const auto decimal=[&](const QString& value){auto index=value.indexOf(',');if(index<0)index=value.indexOf('.');return tolerance_scale*metrics.horizontalAdvance(index<0?value:value.left(index));};
        const double left=metrics.horizontalAdvance(parts[0]+" "),align=std::max(decimal(parts[1]),decimal(parts[2]));
        runs={{parts[0],{}},{parts[1],{left+align-decimal(parts[1]),-metrics.height()*tolerance_scale},tolerance_scale},{parts[2],{left+align-decimal(parts[2]),0},tolerance_scale}};
        if(enclosed) {
            // Use one pair around the deviation column. Fit the glyphs to
            // both rows while preserving their baselines and decimal stops.
            QRectF ink;
            for(int i:{1,2}) {
                const auto box=metrics.tightBoundingRect(runs[i].text);
                ink=ink.united(QRectF(runs[i].baseline+box.topLeft()*tolerance_scale,box.size()*tolerance_scale));
            }
            const auto open=metrics.tightBoundingRect("(");
            const double scale=ink.height()/std::max(1.,open.height());
            const double y=ink.center().y()-scale*open.center().y();
            const double gap=.12*metrics.capHeight();
            // Stretch just the height to keep the bracket stroke weight
            // consistent with the nominal, also in vector output.
            const double shift=left+open.right()+gap-ink.left();
            for(int i:{1,2})runs[i].baseline.rx()+=shift;
            runs.push_back({"(",{left,y},1.,scale});
            runs.push_back({")",{ink.right()+shift+gap-metrics.tightBoundingRect(")").left(),y},1.,scale});
        }
    }
    if(sections.size()==2) {
        double right=0;
        for(const auto& run:runs)right=std::max(right,run.baseline.x()+run.scale*metrics.horizontalAdvance(run.text));
        runs.push_back({sections.back(),{right+metrics.horizontalAdvance(" ")+(basic?2*dimension_frame_padding(font):0),0}});
    }
    return runs;
}
inline double dimension_text_width(const QFont& font,const QString& text,bool basic=false) {
    const QFontMetricsF metrics(font);double width=0;
    for(const auto& run:dimension_text_runs(font,text,basic))width=std::max(width,run.baseline.x()+run.scale*metrics.horizontalAdvance(run.text));
    return width + (basic ? 2 * dimension_frame_padding(font) : 0);
}
struct DimensionTextLabel {
    QString text;
    QPointF baseline;
    double angle{};
    QFont font;
    QColor color;
    bool basic{};
    double frame_width{1.5};
};
inline QRectF dimension_text_box(const QFont& font, const QString& text, double padding, bool basic=false) {
    const QFontMetricsF metrics(font);
    QRectF bounds;
    for(const auto& run:dimension_text_runs(font,text,basic)){
        QTransform transform;transform.translate(run.baseline.x(),run.baseline.y());transform.scale(run.scale,run.height_scale);
        bounds=bounds.united(transform.mapRect(metrics.tightBoundingRect(run.text)));
    }
    bounds.setLeft(std::min(0., bounds.left()));
    bounds.setRight(std::max(dimension_text_width(font,text,basic)-(basic?2*dimension_frame_padding(font):0), bounds.right()));
    if(basic)padding+=dimension_frame_padding(font);
    return bounds.adjusted(-padding, -padding, padding, padding);
}
// Keep the opaque label background clear of its own dimension stroke,
// including descenders and font rounding at different paper zoom levels.
inline double dimension_text_clearance(const QFont& font, const QString& text,
                                       double padding, double stroke_width, double minimum_gap, bool basic=false) {
    return std::max(minimum_gap, dimension_text_box(font,text,padding,basic).bottom()+stroke_width*.5+padding*.5);
}
// Painting, text picking and grip layout must use the same font and clearance.
template<class Project>
DimensionPresentation dimension_text_presentation(const kernel::ViewerDimension& dimension,
    Project project, const QFont& font, const QString& text, double padding,
    double stroke_width, double arrow=10, double minimum_gap=3, bool angular_leaders=false,
    double witness_extension=6, bool angular_text_shelf=true) {
    const bool basic=kernel::dimension_is_basic(dimension);
    const auto bounds = dimension_text_box(font,text,padding,basic);
    const double gap = std::max(minimum_gap,bounds.bottom()+stroke_width*.5+padding*.5);
    auto result=dimension_presentation(dimension,project,dimension_text_width(font,text,basic),arrow,
        gap,angular_leaders,basic?bounds.translated(dimension_frame_padding(font),0):bounds,
        witness_extension,angular_text_shelf);
    if(basic) {
        const double angle=result.text_angle*std::numbers::pi/180.;
        result.text_baseline+=dimension_frame_padding(font)*QPointF(std::cos(angle),std::sin(angle));
    }
    return result;
}
// Stable input order is the annotation order: each later label masks earlier
// labels as well as all geometry painted before this final text layer.
template<class PaintBackground>
void paint_dimension_text_layer(QPainter& painter, std::span<const DimensionTextLabel> labels,
                                double padding, PaintBackground background) {
    for(const auto& label:labels) {
        if(label.text.isEmpty())continue;
        QTransform transform;
        transform.translate(label.baseline.x(),label.baseline.y());
        transform.rotate(label.angle);
        QPainterPath mask;
        mask.addRect(dimension_text_box(label.font,label.text,padding,label.basic));
        painter.save();
        background(painter,transform.map(mask));
        painter.setTransform(transform,true);
        painter.setFont(label.font);
        painter.setPen(label.color);
        for(const auto& run:dimension_text_runs(label.font,label.text,label.basic)){
            painter.save();painter.translate(run.baseline);painter.scale(run.scale,run.height_scale);painter.drawText(QPointF{},run.text);painter.restore();
        }
        if(label.basic) {
            painter.setBrush(Qt::NoBrush);
            painter.setPen(QPen(label.color,label.frame_width));
            painter.drawRect(dimension_text_box(label.font,dimension_primary_text(label.text),0,true));
        }
        painter.restore();
    }
}
} // namespace zima::viewer
