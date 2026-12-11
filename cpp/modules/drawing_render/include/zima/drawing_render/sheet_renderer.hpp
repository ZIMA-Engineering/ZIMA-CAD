#pragma once
#include <zima/drawing/drawing_document.hpp>
#include <zima/drawing/measurement_dimension.hpp>
#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>
#include <QImage>
#include <set>
#include <algorithm>
#include <functional>
#include <zima/drawing_render/witness_edits.hpp>
namespace zima::drawing_render {
QString drawing_font_family();
// One painter for the interactive canvas and exported sheets. All geometry is
// already calculated ZIMA data; no QWidget, event loop or kernel is used here.
class SheetRenderer {
public:
    virtual ~SheetRenderer() = default;
    void set_render_sheet(const drawing::DrawingSheet* sheet) {sheet_=sheet;shaded_cache_.clear();stroke_cache_.clear();bounds_cache_.clear();layout_cache_.reset();}
    void set_render_context(drawing::TitleBlockContext context) {title_block_context_=std::move(context);layout_cache_.reset();}
    void set_view_description_contexts(std::map<std::string,drawing::TitleBlockContext> contexts) {view_description_contexts_=std::move(contexts);}
    void set_view_description_context(const std::string& id,drawing::TitleBlockContext context) {view_description_contexts_[id]=std::move(context);}
    void set_native_text_output(bool enabled) {native_text_output_=enabled;}
    // Export metadata follows the authored visibility, not pen color/dashing.
    void set_hidden_edge_output(std::function<void(bool)> output) {hidden_edge_output_=std::move(output);}
    void paint_sheet(QPainter&,double zoom,QPointF origin,bool printing);
protected:
    enum class AnnotationKind { Caption, SectionLabel, Dimension, SectionEnd, Model, Balloon, View, Text, DetailLabel, Symbol };
    struct AnnotationKey {
        AnnotationKind kind{};std::string view,id;int end{};
        std::string branch;
        bool operator==(const AnnotationKey&)const=default;
    };
    struct AnnotationHandle {
        AnnotationKey key;QPointF point;QPainterPath hit;
        zima::drawing::Point2 direction{};double offset{},minimum{};QRectF text_hit;
    };
    std::vector<AnnotationKey> entity_selection_;
    struct WitnessHandle {AnnotationKey key;std::size_t segment;WitnessGeometry geometry;};
    std::vector<WitnessHandle> witness_handles_;
    bool entity_selected(AnnotationKey key) const {
        key.end=0;
        return std::ranges::any_of(entity_selection_,[&](const auto& selected){
            return selected.kind==key.kind&&selected.view==key.view&&selected.id==key.id&&
                (selected.branch.empty()||selected.branch==key.branch);
        });
    }
    std::set<std::string> model_offered_;
    std::function<void(const std::string&)> model_pick_;
    std::map<std::string,zima::drawing::TitleBlockTextTarget> title_targets_;
    std::map<std::string,drawing::DrawingView> staged_model_previews_;
    std::vector<AnnotationHandle> annotation_handles_;
    std::optional<AnnotationKey> selected_annotation_,hovered_annotation_;
    struct ShadedCache {double resolution{};QRectF bounds;kernel::ImmutableVector<drawing::ProjectedTriangle> triangles;QImage image;};
    std::map<std::string,ShadedCache> shaded_cache_;
    struct BoundsCache {
        kernel::ImmutableVector<drawing::ProjectedEdge> edges;
        kernel::ImmutableVector<drawing::ProjectedTriangle> triangles;
        QRectF bounds;
    };
    mutable std::map<std::string,BoundsCache> bounds_cache_;
    QRectF model_bounds(const drawing::DrawingView&) const;
    struct StrokeCache {
        kernel::ImmutableVector<drawing::ProjectedEdge> inputs;
        std::map<unsigned,std::pair<drawing::ProjectedEdge,QPainterPath>> groups;
    };
    std::map<std::string,StrokeCache> stroke_cache_;
    bool native_text_output_{};
    std::function<void(bool)> hidden_edge_output_;
    bool show_paper_border_{true};
    std::string selected_;
    std::string hovered_;
    std::string selected_field_,hovered_field_;
    std::vector<std::pair<std::string,QPolygonF>> field_regions_;
    std::optional<zima::drawing::DrawingView> preview_;
    std::optional<QRectF> preview_frame_bounds_;
    std::optional<drawing::TemplateLayout> layout_cache_;
    std::optional<drawing::DrawingText> text_preview_;
    std::optional<symbols::Placement> symbol_preview_;
    std::optional<zima::drawing::TitleBlockContext> title_block_context_;
    std::map<std::string,drawing::TitleBlockContext> view_description_contexts_;
    const drawing::DrawingSheet* sheet_{};
    virtual const drawing::DrawingDimension* pending_dimension() const {return nullptr;}
    virtual const std::vector<drawing::DrawingBalloon>* pending_balloons() const {return nullptr;}
    virtual void paint_reference_overlay(QPainter&) {}
    QColor annotation_color(const AnnotationKey&,QColor,bool) const;
    QRectF view_bounds_at(const drawing::DrawingView&,double,QPointF) const;
    QString label_text(const drawing::DrawingView&,bool,bool printing=false) const;
    QString description_text(const drawing::DrawingView&,const drawing::ViewDescriptionRow&) const;
    QRectF label_bounds(const drawing::DrawingView&,bool,double,QPointF) const;
};
}
