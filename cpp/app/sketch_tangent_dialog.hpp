#pragma once
#include "equation_curve_dialog.hpp"
#include <zima/viewer/mesh_view.hpp>
#include <QPointer>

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
    using LocalRay=std::function<std::pair<kernel::Vec3,kernel::Vec3>(kernel::Vec3,kernel::Vec3)>;
    QPointer<viewer::MeshView> view_;
    LocalRay local_;
    int side_{};
    QPointF offset_,press_;
    bool moved_{};
    static constexpr double deg=180./std::numbers::pi;
    void refresh(bool update_fields) {
        const auto v=value_?QPointF((*value_)[0],(*value_)[1]):automatic_;
        if(update_fields) {
            const QSignalBlocker a(angle_),l(length_),m(automaticBox_);
            length_->setValue(std::hypot(v.x(),v.y()));
            angle_->setValue(std::atan2(v.y(),v.x())*deg);
            automaticBox_->setChecked(!value_);
        }
        auto& handles=std::ranges::find(draft_.bsplines,id_,&sketcher::SketchBSpline::id)->handles;
        if(value_)handles[point_]=*value_;
        else handles.erase(point_);
        if(!view_)return;
        const auto curve=sketcher::sketch_curve_geometry(draft_,id_);
        viewer::MeshView::TangentPreview preview;
        preview.owner=draft_.id;
        preview.curve="bspline:"+id_;
        const auto world=[this](QPointF p){return draft_.world_point(p.x(),p.y());};
        preview.grips={world(center_-v),world(center_+v)};
        // Only this wire changes during the drag. The solver receives the
        // unrounded handle at confirmation, never the display samples.
        const auto spans=(curve.poles.size()-1)/3;
        const auto count=std::max<std::size_t>(128,spans*24);
        preview.wire.reserve(count+1);
        for(std::size_t i=0;i<=count;++i) {
            const auto p=kernel::bspline_value(curve,double(i)/count);
            preview.wire.push_back(draft_.world_point(p.x,p.y));
        }
        view_->set_tangent_preview(std::move(preview));
    }
    void drag(QPointF pos) {
        if(!side_||(!moved_&&pos==press_))return;
        moved_=true;
        auto ray=view_->ray_at(pos+offset_);
        if(!ray)return;
        if(local_)ray=local_(ray->first,ray->second);
        const auto p=draft_.intersect_ray(ray->first,ray->second);
        if(!p)return;
        const auto v=(QPointF((*p)[0],(*p)[1])-center_)*side_;
        const auto r=std::hypot(v.x(),v.y());
        if(!std::isfinite(r)||r<length_->minimum()||r>length_->maximum())return;
        value_=std::array<double,2>{v.x(),v.y()};
        refresh(true);
    }
    bool eventFilter(QObject* target,QEvent* event) override {
        if(view_&&target==view_&&isVisible()) {
            switch(event->type()) {
            case QEvent::MouseButtonPress:
            case QEvent::MouseButtonDblClick: {
                auto* e=static_cast<QMouseEvent*>(event);
                if(e->button()!=Qt::LeftButton)break;
                press_=e->position();moved_=false;side_=0;
                const auto grips=view_->tangent_grip_positions();
                double nearest=10.;
                for(int i=0;i<2;++i)if(grips[i]) {
                    const auto distance=QLineF(*grips[i],press_).length();
                    if(distance<nearest) {
                        nearest=distance;side_=i?1:-1;offset_=*grips[i]-press_;
                    }
                }
                return true;
            }
            case QEvent::MouseMove: {
                auto* e=static_cast<QMouseEvent*>(event);
                if(side_&&(e->buttons()&Qt::LeftButton)){drag(e->position());return true;}
                if(!e->buttons())return true;
                break;
            }
            case QEvent::MouseButtonRelease: {
                auto* e=static_cast<QMouseEvent*>(event);
                if(e->button()!=Qt::LeftButton)break;
                drag(e->position());side_=0;return true;
            }
            case QEvent::UngrabMouse: side_=0;break;
            default: break;
            }
        }
        return PropertiesSubWindow::eventFilter(target,event);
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
                        std::string point,Commit commit,viewer::MeshView& view,LocalRay local={})
        :PropertiesSubWindow(tr("Edit tangent"),owner),commit_(std::move(commit)),
         draft_(s),id_(curve.id),point_(std::move(point)),view_(&view),local_(std::move(local)) {
        setAttribute(Qt::WA_DeleteOnClose);
        setObjectName("splineTangentDialog");
        const auto* p=s.find_point(point_);
        center_=QPointF(p->x,p->y);
        const auto index=std::ranges::find(curve.control_point_ids,point_)-curve.control_point_ids.begin();
        auto& handles=std::ranges::find(draft_.bsplines,id_,&sketcher::SketchBSpline::id)->handles;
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
        view_->set_selection_suspended(true);
        connect(this,&QDialog::finished,this,[this]{detach();});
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
        set_initial_size({310,0});
    }
    ~SketchTangentDialog() override {detach();}
private:
    void detach() {
        if(!view_)return;
        view_->set_tangent_preview({});
        view_->set_selection_suspended(false);
        view_=nullptr;
    }
};
}
