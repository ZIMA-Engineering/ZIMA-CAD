#pragma once
#include <zima/ui/properties_subwindow.hpp>
#include <zima/workspace/screw_flight.hpp>
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPainterPath>
#include <QVBoxLayout>
#include <functional>
#include <numbers>

namespace zima::app {
class ScrewFlightDialog final: public ui::PropertiesSubWindow {
    using Flight=kernel::ScrewFlight;
    Flight pending_;
    QComboBox *output_,*cut_;
    QLineEdit* name_;
    QDoubleSpinBox *gap_,*kerf_;
    QLabel *summary_,*preview_;
    void refresh() {
        gap_->setEnabled(pending_.cut==Flight::Cut::Angle);
        kerf_->setEnabled(pending_.cut==Flight::Cut::Slit||(gap_->isEnabled()&&pending_.gap==0));
        preview_->clear();
        try {
            const auto b=kernel::develop_flight(pending_);
            const auto number=[this](double x){return locale().toString(x,'f',3);};
            summary_->setText(tr("Blank Ø%1 / Ø%2 mm\nCutout %3° (calculated %4°)")
                .arg(number(2*b.inside),number(2*b.outside),number(b.gap_degrees),number(b.theoretical_gap)));
            QPixmap image(216,216);image.fill(Qt::transparent);
            QPainter painter(&image);painter.setRenderHint(QPainter::Antialiasing);
            painter.translate(108,108);painter.rotate(90);
            const auto arc=[](QPainterPath& path,double r,double half,bool inner) {
                const double a=half*180/std::numbers::pi;
                path.arcTo(QRectF(-r,-r,2*r,2*r),inner?-a:a,(inner?-1:1)*(360-2*a));
            };
            QPainterPath outline;
            outline.moveTo(98*std::cos(b.outer_half_angle),-98*std::sin(b.outer_half_angle));
            arc(outline,98,b.outer_half_angle,false);
            arc(outline,98*b.inside/b.outside,b.inner_half_angle,true);
            outline.closeSubpath();
            painter.fillPath(outline,QColor(35,180,210,65));
            painter.setPen(QPen(QColor("#00B9DB"),3));painter.drawPath(outline);
            painter.end();image.setDevicePixelRatio(2);preview_->setPixmap(image);
        } catch(const std::invalid_argument&) {
            summary_->setText(tr("Invalid screw flight dimensions or cut."));
        }
    }
    bool submit() override {
        const auto error=generate(pending_,output_->currentIndex(),name_->text().trimmed());
        if(!error.isEmpty())show_submission_error(error);
        return error.isEmpty();
    }
public:
    std::function<QString(const Flight&,int,QString)> generate;
    explicit ScrewFlightDialog(const Flight& initial,const QString& stem,QWidget* parent)
        :PropertiesSubWindow(tr("Screw flight"),parent),pending_(initial) {
        setObjectName("screwFlightDialog");set_initial_size({500,720});
        setAttribute(Qt::WA_DeleteOnClose);
        auto* form=new QFormLayout;
        content_layout()->addLayout(form);
        output_=new QComboBox(this);output_->setObjectName("flightOutput");
        output_->addItems({tr("Formed segment"),tr("Flat blank"),tr("DXF cutting path")});
        name_=new QLineEdit(stem,this);name_->setObjectName("flightName");
        form->addRow(tr("Output"),output_);form->addRow(tr("Název souboru"),name_);
        const auto input=[&](const QString& label,const char* key,double Flight::*member,double low=0.,double high=1.e6) {
            auto* spin=new QDoubleSpinBox(this);spin->setObjectName(key);
            spin->setDecimals(6);spin->setRange(low,high);spin->setValue(pending_.*member);
            spin->setSuffix(member==&Flight::sweep||member==&Flight::gap?QStringLiteral("°"):QStringLiteral(" mm"));
            connect(spin,&QDoubleSpinBox::valueChanged,this,[this,member](double v){pending_.*member=v;refresh();});
            form->addRow(label,spin);return spin;
        };
        input(tr("Inner diameter"),"flightBore",&Flight::bore);
        input(tr("Outer diameter"),"flightOD",&Flight::diameter);
        input(tr("Stoupání"),"flightPitch",&Flight::pitch);
        input(tr("Tloušťka"),"flightThickness",&Flight::thickness);
        input(tr("Segment angle"),"flightSweep",&Flight::sweep,0,360);
        auto* left=new QCheckBox(tr("Left-hand helix"),this);left->setChecked(pending_.left);
        connect(left,&QCheckBox::toggled,this,[this](bool v){pending_.left=v;});
        form->addRow(QString{},left);
        cut_=new QComboBox(this);cut_->setObjectName("flightCut");
        cut_->addItems({tr("Automaticky"),tr("Custom angle"),tr("Single slit")});
        cut_->setCurrentIndex(int(pending_.cut));form->addRow(tr("Cutout"),cut_);
        connect(cut_,&QComboBox::currentIndexChanged,this,[this](int i){pending_.cut=Flight::Cut(i);refresh();});
        gap_=input(tr("Cutout angle"),"flightGap",&Flight::gap,0,359.999999);
        kerf_=input(tr("Kerf width"),"flightKerf",&Flight::kerf);
        input(tr("Blank inner Ø correction"),"flightBoreDelta",&Flight::bore_correction,-1.e6);
        input(tr("Blank outer Ø correction"),"flightODDelta",&Flight::diameter_correction,-1.e6);
        auto* row=new QHBoxLayout;preview_=new QLabel(this);summary_=new QLabel(this);
        row->addWidget(preview_);row->addWidget(summary_,1);content_layout()->addLayout(row);
        auto* note=new QLabel(tr("Approximate blank. Check a trial piece. At 0° the DXF uses a single cut line."),this);
        note->setWordWrap(true);content_layout()->addWidget(note);refresh();
    }
};
}
