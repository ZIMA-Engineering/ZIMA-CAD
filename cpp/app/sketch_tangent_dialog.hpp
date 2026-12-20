#pragma once
#include "equation_curve_dialog.hpp"

namespace zima::app {

class SketchTangentDialog final : public ui::PropertiesSubWindow {
    using Handle=std::optional<std::array<double,2>>;
    using Commit=std::function<void(Handle)>;
    Commit commit_;
    sketcher::Sketch draft_;
    std::string id_,point_;
    QPointF center_,automatic_;
    Handle initial_,value_;
    QCheckBox* automaticBox_;
    ui::UnitDoubleSpinBox *length_,*angle_;
    SplinePreview* preview_;
    static constexpr double deg=180./std::numbers::pi;
    void refresh(bool update_fields) {
        const auto v=value_?QPointF((*value_)[0],(*value_)[1]):automatic_;
        if(update_fields) {
            const QSignalBlocker a(angle_),l(length_),m(automaticBox_);
            length_->setValue(std::hypot(v.x(),v.y()));
            angle_->setValue(std::atan2(v.y(),v.x())*deg);
            automaticBox_->setChecked(!value_);
        }
        auto& handles=draft_.bsplines.front().handles;
        if(value_)handles[point_]=*value_;
        else handles.erase(point_);
        preview_->set(sketcher::sketch_curve_geometry(draft_,id_),{center_-v,center_,center_+v});
    }
    bool submit() override {
        if(value_==initial_)return true;
        try {commit_(value_);return true;}
        catch(const std::exception&) {
            show_submission_error(tr("Spline properties conflict with the Sketch constraints."));
            return false;
        }
    }
public:
    SketchTangentDialog(QWidget* owner,const sketcher::Sketch& s,const sketcher::SketchBSpline& curve,
                        std::string point,Commit commit)
        :PropertiesSubWindow(tr("Edit tangent"),owner),commit_(std::move(commit)),
         id_(curve.id),point_(std::move(point)) {
        setAttribute(Qt::WA_DeleteOnClose);
        setObjectName("splineTangentDialog");
        draft_.bsplines.push_back(curve);
        preview_=new SplinePreview(this);
        preview_->tangent=true;
        for(const auto& key:curve.control_point_ids) {
            const auto* p=s.find_point(key);
            draft_.points.push_back(*p);
            preview_->fitPoints<<QPointF(p->x,p->y);
        }
        const auto index=std::ranges::find(curve.control_point_ids,point_)-curve.control_point_ids.begin();
        center_=preview_->fitPoints[index];
        auto& handles=draft_.bsplines.front().handles;
        if(handles.contains(point_)) {
            value_=initial_=handles.at(point_);
            handles.erase(point_);
        }
        const auto c=sketcher::sketch_curve_geometry(draft_,id_);
        const bool last=3*index+1==c.poles.size();
        const auto& pole=c.poles[last?3*index-1:3*index+1];
        automatic_=(QPointF(pole.x,pole.y)-center_)*(last?-1:1);
        auto* form=new QFormLayout;
        automaticBox_=new QCheckBox(tr("Automaticky"),this);
        angle_=new ui::UnitDoubleSpinBox(ui::InputQuantity::Angle,this);
        length_=new ui::UnitDoubleSpinBox(ui::InputQuantity::Length,this);
        angle_->setRange(-360.,360.);
        length_->setRange(1.e-7,1.e6);
        angle_->set_display_decimals(6);
        length_->set_display_decimals(7);
        angle_->setObjectName("tangentAngle");
        length_->setObjectName("tangentLength");
        form->addRow(automaticBox_);
        form->addRow(tr("Úhel"),angle_);
        form->addRow(tr("Length"),length_);
        content_layout()->addLayout(form);
        content_layout()->addWidget(preview_);
        refresh(true);
        const auto manual=[this] {
            const double a=angle_->value()/deg,r=length_->value();
            value_=std::array<double,2>{r*std::cos(a),r*std::sin(a)};
            const QSignalBlocker b(automaticBox_);
            automaticBox_->setChecked(false);
            refresh(false);
        };
        connect(angle_,&QDoubleSpinBox::valueChanged,this,manual);
        connect(length_,&QDoubleSpinBox::valueChanged,this,manual);
        connect(automaticBox_,&QCheckBox::toggled,this,[this,manual](bool on) {
            if(!on)manual();
            else {value_.reset();refresh(true);}
        });
        preview_->move=[this](int i,QPointF p) {
            const auto v=(p-center_)*(i==0?-1:1);
            const auto r=std::hypot(v.x(),v.y());
            if(r<length_->minimum()||r>length_->maximum())return;
            value_=std::array<double,2>{v.x(),v.y()};
            refresh(true);
        };
    }
};
}
