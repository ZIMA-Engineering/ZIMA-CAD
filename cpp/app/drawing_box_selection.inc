// Included in DrawingCanvas. Reuse the renderer's prepared visible hit paths;
// box selection never projects geometry or calculates hidden lines.
struct SelectionBox {
    QPointF start,current;
    bool active{},additive{};
    std::optional<AnnotationKey> click_key;
};
std::optional<SelectionBox> selection_box_;

void paint_selection_box(QPainter& painter) const {
    if(!selection_box_||!selection_box_->active)return;
    const auto& box=*selection_box_;
    painter.save();
    painter.setPen(QPen(interaction::selected,1,box.current.x()<box.start.x()?Qt::DashLine:Qt::SolidLine));
    auto fill=interaction::selected;fill.setAlpha(25);painter.setBrush(fill);
    painter.drawRect(QRectF(box.start,box.current).normalized());painter.restore();
}

void select_annotation_box(const SelectionBox& box) {
    struct Hit {AnnotationKey key;QPainterPath path;};
    std::map<std::tuple<int,std::string,std::string,std::string>,Hit> hits;
    const auto append=[&](AnnotationKey key,const QPainterPath& path) {
        if(key.kind==AnnotationKind::View||path.isEmpty())return;
        key.end=0;
        const auto identity=std::tuple{int(key.kind),key.view,key.id,key.branch};
        const auto [it,inserted]=hits.try_emplace(identity,Hit{key,{}});
        // A dimension may contribute overlapping handle/text paths. Treat
        // repeated covered areas as a union, not an odd-even cancellation.
        it->second.path.setFillRule(Qt::WindingFill);
        it->second.path.addPath(path);
    };
    for(const auto& handle:annotation_handles_)append(handle.key,handle.hit);
    for(const auto& [id,polygon]:field_regions_)if(editable_text(id)) {
        QPainterPath path;path.addPolygon(polygon);path.closeSubpath();
        append({AnnotationKind::Text,{},id,0},path);
    }
    if(!box.additive)entity_selection_.clear();
    std::erase_if(entity_selection_,[](const auto& key){return key.kind==AnnotationKind::View;});
    const auto rect=QRectF(box.start,box.current).normalized();
    QPainterPath window;window.addRect(rect);
    const bool crossing=box.current.x()<box.start.x();
    for(const auto& [identity,hit]:hits) {
        const bool selected=crossing?(window.intersects(hit.path)||window.contains(hit.path)):
            rect.contains(hit.path.boundingRect());
        if(selected&&std::ranges::find(entity_selection_,hit.key)==entity_selection_.end())
            entity_selection_.push_back(hit.key);
    }
    setProperty("drawingSelectionCount",int(entity_selection_.size()));
}
