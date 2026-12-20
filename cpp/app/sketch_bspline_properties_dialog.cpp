#include "sketch_bspline_properties_dialog.hpp"
#include <zima/ui/unit_spin_box.hpp>

#include "spline_preview.hpp"
#include <zima/sketcher/point_ownership.hpp>
#include <QComboBox>
#include <QHBoxLayout>
#include <QSignalBlocker>
#include <numbers>
#include <QDoubleSpinBox>
#include <QCheckBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QLabel>
#include <QSpinBox>

namespace zima::app {

SketchBSplinePropertiesDialog::SketchBSplinePropertiesDialog(
    unsigned degree, bool closed,
    std::vector<std::array<double, 2>> control_points,
    CommitCallback commit, QWidget* parent)
    : PropertiesSubWindow(tr("B-spline"), parent),
      commit_(std::move(commit)), original_points_(control_points) {
    setAttribute(Qt::WA_DeleteOnClose, true);
    setMinimumWidth(390);
    auto* form = new QFormLayout;
    degree_ = new QSpinBox(this);
    degree_->setObjectName("bsplineDegree");
    degree_->setRange(1, static_cast<int>(control_points.size() - 1));
    degree_->setValue(static_cast<int>(degree));
    form->addRow(tr("Stupeň"), degree_);
    closed_ = new QCheckBox(tr("Uzavřená periodická křivka"), this);
    closed_->setObjectName("bsplineClosed");
    closed_->setChecked(closed);
    form->addRow(tr("Tvar"), closed_);
    content_layout()->addLayout(form);

    auto* points = new QGridLayout;
    points->addWidget(new QLabel(tr("Řídicí bod"), this), 0, 0);
    points->addWidget(new QLabel(QStringLiteral("X"), this), 0, 1);
    points->addWidget(new QLabel(QStringLiteral("Y"), this), 0, 2);
    for (std::size_t index = 0; index < control_points.size(); ++index) {
        auto* x = new zima::ui::UnitDoubleSpinBox(zima::ui::InputQuantity::Length,this);
        auto* y = new zima::ui::UnitDoubleSpinBox(zima::ui::InputQuantity::Length,this);
        x->setObjectName(QString("splineX%1").arg(index));
        y->setObjectName(QString("splineY%1").arg(index));
        for (auto* value : {x, y}) {
            value->setRange(-1'000'000.0, 1'000'000.0);
            value->set_display_decimals(zima::ui::numeric_decimal_places(this,3));
        }
        x->setValue(control_points[index][0]);
        y->setValue(control_points[index][1]);
        displayed_points_.push_back({x->value(),y->value()});
        x_.push_back(x);
        y_.push_back(y);
        points->addWidget(new QLabel(tr("P%1").arg(index + 1), this), index + 1, 0);
        points->addWidget(x, index + 1, 1);
        points->addWidget(y, index + 1, 2);
    }
    content_layout()->addLayout(points);
    error_ = new QLabel(this);
    error_->setStyleSheet("color: #c64b4b;");
    content_layout()->addWidget(error_);
}

void SketchBSplinePropertiesDialog::set_exact_geometry(bool source_linked) {
    exact_geometry_=true;
    degree_->setEnabled(false);
    closed_->setEnabled(false);
    for (auto* value : x_) value->setReadOnly(source_linked);
    for (auto* value : y_) value->setReadOnly(source_linked);
}

void SketchBSplinePropertiesDialog::set_preview(const sketcher::Sketch& sketch,const sketcher::SketchBSpline& curve) {
    auto* preview=new SplinePreview(this);
    content_layout()->insertWidget(1,preview);
    preview->interpolating=curve.interpolating;
    if(curve.interpolating)degree_->setEnabled(false);
    const auto fixed=sketcher::externally_linked_point_ids(sketch);
    auto draft=std::make_shared<sketcher::Sketch>();
    draft->bsplines.push_back(curve);
    for(std::size_t i=0;i<x_.size();++i) {
        const auto& id=curve.control_point_ids[i];
        const auto* point=sketch.find_point(id);
        draft->points.push_back(*point);
        if(point->fixed||fixed.contains(id)){
            x_[i]->setReadOnly(true);y_[i]->setReadOnly(true);
        }
    }
    auto* segment=new QWidget(this);
    auto* row=new QHBoxLayout(segment);row->setContentsMargins(0,0,0,0);
    auto* end=new QComboBox(segment);
    end->addItems({tr("Počáteční bod"),tr("Koncový bod")});
    auto* angle=new ui::UnitDoubleSpinBox(ui::InputQuantity::Angle,segment);
    auto* length=new ui::UnitDoubleSpinBox(ui::InputQuantity::Length,segment);
    angle->setObjectName("poleAngle");length->setObjectName("poleLength");
    angle->setRange(-360.,360.);length->setRange(0.,3.e6);
    angle->set_display_decimals(6);length->set_display_decimals(7);
    row->addWidget(end);row->addWidget(new QLabel(tr("Úhel"),segment));row->addWidget(angle);
    row->addWidget(new QLabel(tr("Délka"),segment));row->addWidget(length);
    content_layout()->insertWidget(2,segment);
    const auto root=[this,end]{return end->currentIndex()?x_.size()-1:std::size_t(0);};
    const auto adjacent=[root]{return root()?root()-1:1;};
    const auto refresh=[this,draft,preview,segment,root,adjacent,angle,length] {
        auto& curve=draft->bsplines.front();
        curve.degree=degree_->value();curve.closed=closed_->isChecked();
        preview->loop=curve.closed;
        QPolygonF controls;
        const auto coords=values();
        for(std::size_t i=0;i<coords.size();++i) {
            draft->points[i].x=coords[i][0];draft->points[i].y=coords[i][1];
            controls<<QPointF(coords[i][0],coords[i][1]);
        }
        segment->setVisible(!curve.closed&&!curve.interpolating&&!exact_geometry_);
        segment->setEnabled(!x_[adjacent()]->isReadOnly());
        const auto delta=controls[adjacent()]-controls[root()];
        const QSignalBlocker a(angle),l(length);
        angle->setValue(std::atan2(delta.y(),delta.x())*180./std::numbers::pi);
        length->setValue(std::hypot(delta.x(),delta.y()));
        try {preview->set(sketcher::sketch_curve_geometry(*draft,curve.id),controls);}
        catch(const std::exception&){preview->clear();}
    };
    const auto move=[this,refresh,draft](int i,QPointF p){
        if(x_[i]->isReadOnly())return;
        const auto& ids=draft->bsplines.front().control_point_ids;
        for(std::size_t j=0;j<ids.size();++j)if(ids[j]==ids[i]){
            const QSignalBlocker x(x_[j]),y(y_[j]);
            x_[j]->setValue(p.x());y_[j]->setValue(p.y());
        }
        refresh();
    };
    preview->move=move;
    for(const auto& field:{angle,length})connect(field,&QDoubleSpinBox::valueChanged,this,
        [this,move,angle,length,root,adjacent]{
            const auto v=values()[root()];
            const double a=angle->value()*std::numbers::pi/180.;
            move(int(adjacent()),QPointF(v[0],v[1])+QPointF(std::cos(a),std::sin(a))*length->value());
        });
    for(auto* field:x_)connect(field,&QDoubleSpinBox::valueChanged,this,refresh);
    for(auto* field:y_)connect(field,&QDoubleSpinBox::valueChanged,this,refresh);
    connect(end,&QComboBox::currentIndexChanged,this,refresh);
    connect(degree_,&QSpinBox::valueChanged,this,refresh);
    connect(closed_,&QCheckBox::toggled,this,refresh);
    refresh();
}

std::vector<std::array<double,2>> SketchBSplinePropertiesDialog::values() const {
    std::vector<std::array<double, 2>> points;
    points.reserve(x_.size());
    for (std::size_t index = 0; index < x_.size(); ++index) {
        points.push_back({
            x_[index]->value()==displayed_points_[index][0] ? original_points_[index][0] : x_[index]->value(),
            y_[index]->value()==displayed_points_[index][1] ? original_points_[index][1] : y_[index]->value()});
    }
    return points;
}

bool SketchBSplinePropertiesDialog::submit() {
    const auto points=values();
    for(std::size_t index=1;index<points.size();++index){
        if (!exact_geometry_ && points[index] == points[index - 1]) {
            error_->setText(tr("Sousední řídicí body musí být odlišné."));
            return false;
        }
    }
    try {
        commit_(static_cast<unsigned>(degree_->value()), closed_->isChecked(), points);
    } catch (const std::exception& failure) {
        error_->setText(QString::fromUtf8(failure.what()));
        return false;
    }
    return true;
}

}  // namespace zima::app
