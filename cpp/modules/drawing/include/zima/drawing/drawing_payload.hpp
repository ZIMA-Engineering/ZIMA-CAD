#pragma once
#include <zima/drawing/drawing_document.hpp>
#include <functional>
#include <map>
#include <optional>

namespace zima::drawing::detail {
// Signed offset from the paper silhouette, in sheet millimetres. Linked
// views have no saved projection from which to recover this layout setting.
struct PaperClearance {
    std::size_t segment;
    Point2 outward;
    double gap;
};
using LinkedViews=std::map<std::string,std::map<std::string,PaperClearance>>;

class PaperLayout {
public:
    explicit PaperLayout(const DrawingView& view):view_(view){}
    [[nodiscard]] std::optional<PaperClearance> capture(const DrawingDimension&);
    void restore(DrawingDimension&,const PaperClearance&);
private:
    const DrawingView& view_;
    std::map<std::pair<double,double>,std::pair<double,double>> extents_;
    std::optional<std::pair<double,double>> extent(Point2 direction);
};

// Rebuild each distinct source and camera once after resolving linked files.
void rebuild_open_views(DrawingDocument&,const LinkedViews&);
// Only resolve model dependencies and rebuild projections for a drawing
// accepted by the predicate on its stored definition.
[[nodiscard]] std::optional<DrawingDocument> load_drawing_if(
    const std::filesystem::path&,const std::function<bool(const DrawingDocument&)>&);
// Decode authored data without a model workspace. The public native loader
// resolves all linked views together before publishing the document.
[[nodiscard]] DrawingDocument read_drawing_payload(
    const std::filesystem::path&,LinkedViews& linked_views);
}
