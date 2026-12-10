#pragma once
#include <string_view>
#include <zima/drawing/drawing_document.hpp>
namespace zima::drawing {
inline bool non_drawing_axis(std::string_view semantic) {
  return semantic.starts_with("origin:axis:") || semantic.starts_with("sketch_axis:") ||
      semantic=="axis:x" || semantic=="axis:y" || semantic=="axis:z";
}
inline bool origin_annotation(const ModelAnnotationReference& reference) {
  return non_drawing_axis(reference.semantic_id);
}
// Source geometry must already be transformed into the displayed source frame.
// Each packet supplies its actual owning document and exact occurrence path.
struct ModelSymmetryPlane {
  kernel::AxisReference reference;
  kernel::MirrorPlane plane;
};
struct ModelAnnotationSource {
  std::string document_id, instance_path;
  std::vector<kernel::ViewerDimension> dimensions;
  std::vector<kernel::ViewerEdge> construction;
  std::vector<kernel::ViewerAxis> axes;
  kernel::ModelEnvelope envelope;
  std::vector<kernel::DimensionLayoutEntry> layouts;
  std::map<kernel::ObjectEnvelopeKey,kernel::ModelEnvelope> object_frames;
  // Exact axis reference (owner, semantic); the packet supplies the occurrence.
  std::map<std::pair<std::string,std::string>,kernel::ModelEnvelope> axis_frames;
  // Thread measuring metadata also accompanies child Parts whose modeling
  // dimensions are deliberately excluded from Assembly Show/Erase.
  std::map<std::string,ThreadDesignation> threads;
  std::vector<symbols::Placement> symbols;
  // Transient exact source planes. Each view stores an ordinary Axis snapshot
  // only when the plane projects edge-on; no document format field is added.
  std::vector<ModelSymmetryPlane> symmetry_planes;
};
ModelAnnotation project_model_annotation(const DrawingView&,ModelAnnotation);
kernel::ViewerDimension drawing_model_dimension(const DrawingView&,const ModelAnnotation&);
kernel::ModelEnvelope drawing_dimension_envelope(const DrawingView&,const ModelAnnotation&);
struct AxisAnnotationGeometry {
  Point2 center;
  std::vector<std::vector<Point2>> curves;
};
inline bool circular_axis_annotation(const ModelAnnotation& item) {
  return item.kind==ModelAnnotationKind::Axis&&item.source.semantic_id=="gear:pitch-circle"&&
      item.model_dimension&&item.model_dimension->kind==kernel::ViewerDimensionKind::Diameter;
}
inline bool pitch_line_annotation(const ModelAnnotation& item) {
  return item.kind==ModelAnnotationKind::Axis&&
      (item.source.semantic_id=="gear:pitch-cylinder:first"||item.source.semantic_id=="gear:pitch-cylinder:second")&&
      item.model_dimension&&item.model_dimension->kind==kernel::ViewerDimensionKind::Diameter;
}
// Exact finite generatrix of the pitch cylinder in an axial view. The camera
// selects a signed radial branch; presentation padding never changes contacts.
std::optional<std::array<kernel::Vec3,2>> pitch_line_endpoints(const DrawingView&,const ModelAnnotation&);
// Displayed axis strokes in view model units, shared by rendering and picking.
AxisAnnotationGeometry axis_annotation_geometry(const DrawingView &, const ModelAnnotation &);
void refresh_model_annotations(DrawingView &,
                               std::span<const ModelAnnotationSource>);
std::string serialize_model_annotations(const std::vector<ModelAnnotation> &);
std::vector<ModelAnnotation> deserialize_model_annotations(const std::string &);
enum class ShowEraseMode { Show, Erase };
enum class ShowEraseSelection { KeepSelected, RemoveSelected };
// Read-only queries share the picker rules without copying annotation geometry.
std::vector<ModelAnnotationReference> show_erase_candidates(
    std::span<const ModelAnnotation>, ShowEraseMode, const std::set<ModelAnnotationKind>&);
class ShowEraseSession {
public:
  explicit ShowEraseSession(const DrawingView &view);
  std::vector<ModelAnnotationReference>
  candidates(ShowEraseMode, const std::set<ModelAnnotationKind> &) const;
  std::vector<ModelAnnotation>
  preview(ShowEraseMode, ShowEraseSelection,
          const std::set<ModelAnnotationKind> &,
          const std::set<ModelAnnotationReference> &selected) const;

private:
  std::vector<ModelAnnotation> initial_;
};
} // namespace zima::drawing
