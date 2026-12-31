#pragma once
#include "resource_icon.hpp"
#include <zima/viewer/mesh_view.hpp>
#include <zima/viewer/picking.hpp>
#include <QApplication>
#include <QCloseEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLocale>
#include <QMouseEvent>
#include <QToolButton>
#include <QVector4D>
#include <algorithm>
#include <cmath>

namespace zima::app {

// The widget owns the complete session. Nothing is attached to a document,
// camera, named view, stored section, command history or settings object.
class QuickClipPreview final : public QFrame {
    using Vec = kernel::Vec3;
    viewer::MeshView& view_;
    const std::size_t revision_;
    QLabel* hint_;
    QToolButton* flip_;
    Vec inward_{}, anchor_{};
    bool picked_{}, dragging_{}, reversed_{};
    double depth_{}, start_depth_{}, mm_per_pixel_{};
    QPointF start_;

    static double dot(Vec a, Vec b) { return a.x*b.x+a.y*b.y+a.z*b.z; }

    bool pick(QPointF position) {
        const auto ray=view_.ray_at(position);
        if(!ray)return false;
        const auto& [eye,dir]=*ray;
        // A single query against the displayed occurrences, independent of
        // the ordinary feature filter. Never reach through a curved face.
        const auto hits=viewer::ordered_ray_candidates(view_.mesh(),eye,dir,true);
        if(hits.empty())return false;
        const auto& face=hits.front().reference;
        const auto& plane=face.surface?face.surface:face.contour_surface;
        if(!plane||plane->kind!=kernel::SurfaceGeometry::Kind::Plane)return false;
        const auto n=plane->axis;
        const auto length=std::sqrt(dot(n,n)),projection=dot(n,dir);
        if(!(length>1.e-12&&std::abs(projection)>1.e-10*length))return false;
        const double t=(dot(n,plane->origin)-dot(n,eye))/projection;
        if(!std::isfinite(t))return false;
        anchor_={eye.x+t*dir.x,eye.y+t*dir.y,eye.z+t*dir.z};
        const double scale=std::copysign(1./length,projection);
        inward_={n.x*scale,n.y*scale,n.z*scale};
        return true;
    }

    void position_strip() {
        adjustSize();
        move(std::max(0,(view_.width()-width())/2),8);
    }

    void preview() {
        const double side=reversed_?-1.:1.;
        view_.setProperty("quickClipPlane",QVector4D(float(side*inward_.x),float(side*inward_.y),
            float(side*inward_.z),float(-side*(dot(inward_,anchor_)+depth_))));
        hint_->setText(tr("Drag vertically to move the plane") + QStringLiteral("   ") +
                       QLocale().toString(depth_,'f',2) + QStringLiteral(" mm"));
        position_strip();
        view_.update();
    }

public:
    static QuickClipPreview* active(viewer::MeshView& view) {
        return dynamic_cast<QuickClipPreview*>(
            view.findChild<QFrame*>("quickClipPreview",Qt::FindDirectChildrenOnly));
    }

    // Document transitions deliberately block user Close events. Retiring
    // transient view state is synchronous, even inside that input block.
    void finish() {
        if(objectName().isEmpty())return;
        qApp->removeEventFilter(this);
        setObjectName({});
        view_.setProperty("quickClipPlane",QVariant{});
        hide();
        view_.update();
        deleteLater();
    }

protected:
    void closeEvent(QCloseEvent* event) override {
        finish();
        QFrame::closeEvent(event);
    }

    bool eventFilter(QObject* object,QEvent* event) override {
        const auto type=event->type();
        if(object==&view_) {
            if(type==QEvent::Hide || (type==QEvent::Paint&&revision_!=view_.base_mesh_revision())) {
                finish();
                return false;
            }
            if(type==QEvent::Resize)position_strip();
        }
        if(type==QEvent::ShortcutOverride||type==QEvent::KeyPress) {
            const auto* target=qobject_cast<QWidget*>(object);
            if(!target||target->window()!=window())return false;
            if(static_cast<QKeyEvent*>(event)->key()==Qt::Key_Escape) {
                event->accept();
                if(type==QEvent::KeyPress)close();
                return true;
            }
        }
        if(type==QEvent::Shortcut&&window()->isActiveWindow()) { close();return false; }
        if(object!=&view_) {
            if(type==QEvent::MouseButtonPress) {
                const auto* widget=qobject_cast<QWidget*>(object);
                if(widget&&widget!=this&&!isAncestorOf(widget)&&widget->window()==window())close();
            }
            return false;
        }
        if(type==QEvent::ContextMenu)return true;
        if(type!=QEvent::MouseButtonPress&&type!=QEvent::MouseButtonDblClick&&
           type!=QEvent::MouseButtonRelease&&type!=QEvent::MouseMove)return false;
        const auto* mouse=static_cast<QMouseEvent*>(event);
        if(type==QEvent::MouseMove) {
            if(dragging_&&(mouse->buttons()&Qt::LeftButton)) {
                depth_=start_depth_+(mouse->position().y()-start_.y())*mm_per_pixel_;
                preview();
                return true;
            }
            return !mouse->buttons(); // keep navigation, skip ordinary hover
        }
        if(mouse->button()==Qt::RightButton) {
            if(type==QEvent::MouseButtonPress&&picked_)flip_->click();
            return true;
        }
        if(mouse->button()!=Qt::LeftButton)return false;
        dragging_=false;
        if(type==QEvent::MouseButtonPress) {
            start_=mouse->position();
            if(!picked_) {
                if(!pick(start_))return true;
                picked_=true;
                flip_->show();
                preview();
            }
            start_depth_=depth_;
            mm_per_pixel_=view_.world_length_for_pixels_at(anchor_,1.);
            dragging_=true;
        }
        return true;
    }

public:
    explicit QuickClipPreview(viewer::MeshView& view)
        :QFrame(&view),view_(view),revision_(view.base_mesh_revision()) {
        setObjectName("quickClipPreview");
        setAutoFillBackground(true);
        setFrameShape(QFrame::StyledPanel);
        auto* bar=new QHBoxLayout(this);
        bar->setContentsMargins(8,4,4,4);
        hint_=new QLabel(tr("Select a planar face"),this);
        bar->addWidget(hint_);
        flip_=new QToolButton(this);
        flip_->setObjectName("quickClipReverse");
        flip_->setText(tr("Reverse direction"));
        flip_->setCheckable(true);
        flip_->hide();
        bar->addWidget(flip_);
        connect(flip_,&QToolButton::toggled,this,[this](bool on){reversed_=on;preview();});
        auto* exit=new QToolButton(this);
        exit->setObjectName("quickClipClose");
        exit->setIcon(resource_icon("close"));
        exit->setToolTip(tr("Close preview") + QStringLiteral(" (Esc)"));
        bar->addWidget(exit);
        connect(exit,&QToolButton::clicked,this,&QWidget::close);
        show();
        position_strip();
        qApp->installEventFilter(this);
    }
};
} // namespace zima::app
