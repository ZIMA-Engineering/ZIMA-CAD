#pragma once
#include <zima/kernel/geometry_kernel.hpp>
#include <zima/document/part_document.hpp>
#include <QPointer>
#include <QVariant>
#include <QWidget>
#include <memory>

namespace zima::app {
inline void append_construction_constraint_references(
        std::vector<document::ConstructionReference>& references,const document::ConstructionObject& object) {
    references.insert(references.end(),object.references.begin(),object.references.end());
    for(const auto& end:object.axis_ends)if(end.up_to)references.push_back(end.target);
    for(const auto& point:object.curve_points)append_construction_constraint_references(references,point);
}
struct ConstructionConstraintInputs {
    kernel::ViewerReferenceGeometry geometry;
};
}
Q_DECLARE_METATYPE(std::shared_ptr<const zima::app::ConstructionConstraintInputs>)

namespace zima::app {
// Borrowed by the synchronous shared placement widgets only. Picking and
// display numbering continue to use the complete reference packet. This
// scope owns exact selected supports and restores any enclosing publication.
class ScopedConstructionConstraintInputs {
    QPointer<QWidget> dialog_;
    QVariant previous_;
public:
    ScopedConstructionConstraintInputs(QWidget* dialog,const kernel::ViewerReferenceGeometry* geometry)
        : dialog_(geometry?dialog:nullptr) {
        if(!dialog_)return;
        previous_=dialog_->property("constructionConstraintInputs");
        auto inputs=std::make_shared<ConstructionConstraintInputs>();inputs->geometry=*geometry;
        dialog_->setProperty("constructionConstraintInputs",QVariant::fromValue(
            std::shared_ptr<const ConstructionConstraintInputs>{std::move(inputs)}));
    }
    ~ScopedConstructionConstraintInputs() {
        if(dialog_)dialog_->setProperty("constructionConstraintInputs",previous_);
    }
    ScopedConstructionConstraintInputs(const ScopedConstructionConstraintInputs&)=delete;
    ScopedConstructionConstraintInputs& operator=(const ScopedConstructionConstraintInputs&)=delete;
};
}
