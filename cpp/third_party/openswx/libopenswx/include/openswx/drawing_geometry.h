// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors

#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "openswx/document.h"

namespace openswx {

/// Drawing coordinates are stored in metres, matching the source XML.
struct Vec2 {
  double x = 0.0;
  double y = 0.0;
};

struct Vec3 {
  double x = 0.0;
  double y = 0.0;
  double z = 0.0;
};

struct Line3D {
  Vec3 start;
  Vec3 end;
  uint64_t source_offset = 0;
  uint8_t source_record_type = 0;
};

/// Colour and reflection of a face, body or component, with the values of the
/// SolidWorks API: factors from 0 to 1 for the light of the scene.
struct DrawingMaterial {
  uint32_t rgb = 0xC0C0C0u;
  double ambient = 1.0;
  double diffuse = 1.0;
  double specular = 1.0;
  double shininess = 0.3125;
  double transparency = 0.0;
  double emission = 0.0;

  bool operator==(const DrawingMaterial &) const = default;
};

/// One cached face mesh recovered from Contents/VBLists. Coordinates remain
/// in the source model unit (metres for the drawing caches observed so far).
/// The triangles are expanded from SolidWorks triangle strips.
struct FaceTessellation {
  uint64_t source_offset = 0;
  /// Exact descriptor-table offset and the nearest preceding model-reference
  /// offset. One face class can contain several view/configuration groups.
  uint64_t source_table_offset = 0;
  uint64_t source_group_offset = 0;
  /// Source model stem recovered from the nearest preceding serialized
  /// SLDPRT/SLDASM path. Drawing-view bucket references may append an
  /// internal numeric instance suffix to this value.
  std::string referenced_document;
  std::vector<Vec3> vertices;
  std::vector<Vec3> normals;
  std::vector<uint32_t> strip_lengths;
  std::vector<std::array<uint32_t, 3>> triangles;
  /// The own material of the face, or otherwise that of its body.
  std::optional<DrawingMaterial> material;
};

/// A component of an assembly as stored with the face meshes in
/// Contents/VBLists.
struct DrawingComponent {
  uint64_t source_offset = 0;
  /// Path like "sub-1@top/part-2@sub". The mesh of the component is absent if
  /// an earlier component of the same model already has it.
  std::string name;
  std::string referenced_document;
  std::string configuration;
  /// Configuration of the top assembly that has the component at this place.
  std::string top_configuration;
  /// Equals FaceTessellation::source_group_offset for the faces of its own.
  uint64_t source_group_offset = 0;
  /// Place in the top assembly, also for components of subassemblies:
  /// p * scale * rotation + translation, with p as a row and the rotation row
  /// by row.
  std::array<double, 9> rotation = {1, 0, 0, 0, 1, 0, 0, 0, 1};
  Vec3 translation;
  double scale = 1.0;
  /// Replaces the materials of all faces.
  std::optional<DrawingMaterial> material;
};

/// One cached SolidWorks visual-property definition recovered from
/// Contents/VBLists. SolidWorks COLORREF has already been converted to the
/// canonical 0xRRGGBB representation used by SVG entities.
/// The remaining material fields, including transparency, are not confirmed.
enum class DrawingAppearanceScope {
  kClassDefinition,
  kInlineUnresolved,
};

struct DrawingAppearance {
  std::string name;
  uint32_t rgb = 0xC0C0C0u;
  double opacity = 1.0;
  uint64_t source_offset = 0;
  DrawingAppearanceScope scope = DrawingAppearanceScope::kClassDefinition;
  /// True only after ambient/diffuse/specular material response has been
  /// decoded as well as the base colour.
  bool has_material_response = false;
};

enum class DrawingLightKind {
  kAmbient,
  kDirectional,
};

/// Cached SolidWorks scene-light record. The property order matches the
/// public SolidWorks light API: ambient, diffuse, specular, colour, enabled,
/// fixed, and (for directional lights) X/Y/Z direction.
struct DrawingSceneLight {
  DrawingLightKind kind = DrawingLightKind::kAmbient;
  std::string name;
  double ambient = 0.0;
  double diffuse = 0.0;
  double specular = 0.0;
  uint32_t rgb = 0xFFFFFFu;
  bool enabled = true;
  /// The direction belongs to the model, otherwise to the view.
  bool fixed_to_model = false;
  /// Points to the light.
  Vec3 direction;
  uint64_t source_offset = 0;
};

struct LineVisibilitySpan {
  double start_fraction = 0.0;
  double end_fraction = 1.0;
  bool hidden = false;
};

struct Rect2 {
  Vec2 min;
  Vec2 max;
};

enum class LinePattern {
  kSolid,
  kHidden,
  kCenter,
  kChain,
  kChainThick,
  kPhantom,
  kStitch,
};

struct LineStyle {
  uint32_t rgb = 0;
  LinePattern pattern = LinePattern::kSolid;
  int source_line_style = 0;
  int source_line_weight = 0;
};

struct Line2D {
  Vec2 start;
  Vec2 end;
  LineStyle style;
  std::string source_table;
};

/// A circular display-list arc in sheet coordinates. Positive normal_z means
/// counter-clockwise traversal from start to end in the sheet coordinate system.
struct Arc2D {
  Vec2 start;
  Vec2 end;
  Vec2 center;
  double normal_z = 1.0;
  LineStyle style;
  std::string source_table;
  /// The sector between the arc and its center is filled with the line colour.
  bool filled = false;
};

struct FilledTriangle2D {
  std::array<Vec2, 3> points;
  uint32_t rgb = 0xD9D9D9u;
  double opacity = 1.0;
  std::string source_table;
};

/// A filled area, for example a part of a logo. A point is inside if it is
/// inside an odd number of loops, or, with `winding`, if the loops run around it
/// in one direction more often than in the other.
struct FilledRegion2D {
  std::vector<std::vector<Vec2>> loops;
  uint32_t rgb = 0x000000u;
  std::string source_table;
  bool winding = false;
};

enum class TextAnchor {
  kStart,
  kMiddle,
  kEnd,
};

struct TextAnnotation {
  std::string text;
  Vec2 origin;
  double rotation_radians = 0.0;
  double height = 0.0;
  double width = 0.0;
  std::string font_family;
  std::string source_table;
  TextAnchor anchor = TextAnchor::kStart;
  // Cached advance of the complete text run. This differs from width, which
  // may describe a containing table cell rather than the rendered glyphs.
  double rendered_width = 0.0;
  /// Binary drawing caches store cap heights; Tables XML uses an em size.
  bool height_is_cap_height = true;
  bool bold = false;
  bool italic = false;
  bool underline = false;
  uint32_t rgb = 0;
};

/// An RGBA sketch bitmap placed in sheet-space. The serialized placement is
/// the lower-left sheet point; pixel rows still run from the visual top edge.
struct RasterImage2D {
  Vec2 bottom_left;
  double width = 0.0;
  double height = 0.0;
  uint32_t pixel_width = 0;
  uint32_t pixel_height = 0;
  std::vector<uint8_t> rgba;
  std::string source_table;
  /// The complete PNG file as stored in the drawing. `rgba` is empty then.
  std::vector<uint8_t> png;
};

enum class DimensionOrientation {
  kHorizontal,
  kVertical,
};

/// A displayed linear drawing dimension recovered from Definition.
/// measured_value_m is the model-space value; paper_length_m is populated
/// while composing a sheet once the owning drawing-view scale is known.
struct Dimension {
  std::string text;
  Vec2 text_origin;
  double measured_value_m = 0.0;
  double paper_length_m = 0.0;
  DimensionOrientation orientation = DimensionOrientation::kHorizontal;
  uint64_t source_offset = 0;
  std::string source_table;
};

/// A BOM item balloon recovered from the drawing annotation cache. Both
/// points are already in sheet-space metres; the leader anchor references
/// model geometry while text_origin is the displayed item-number centre.
struct BomBalloon {
  std::string text;
  Vec2 text_origin;
  Vec2 leader_anchor;
  uint64_t source_offset = 0;
  std::string source_table;
  /// DisplayLists may already contain the native leader polyline.  In that
  /// case the SVG writer must only add the recovered arrowhead and label.
  bool has_cached_leader = false;
  Vec2 cached_leader_point;
  /// Native displayed text height recovered from the balloon note record.
  /// Zero means that the record layout did not expose a trustworthy metric.
  double text_height_m = 0.0;
};

using DrawingEntity =
    std::variant<Line2D, Arc2D, FilledTriangle2D, FilledRegion2D, RasterImage2D,
                 TextAnnotation, Dimension, BomBalloon>;

/// The symbols of texts, such as the diameter sign, that a drawing refers to
/// by name.
struct DisplaySymbols {
  std::vector<Line2D> lines;
  std::vector<Arc2D> arcs;
  /// Names of the symbols whose shape is not known, such as "WELD-FILL".
  std::vector<std::string> unknown;
};

struct DrawingSheetGeometry {
  std::string name;
  /// The number of sheets in the document, including this one.
  std::size_t sheet_count = 0;
  std::vector<DrawingEntity> entities;
  double width_m = 0.0;
  double height_m = 0.0;
  /// Document print widths indexed by swLineWeights_e values 0..7.
  std::array<double, 8> line_weights_m{};
  /// Views whose model edges are missing from `entities`, because no cached
  /// edges could be assigned to them or their placement was not found.
  std::vector<std::string> views_without_edges;
  /// Views with the same direction, scale and bounds as another one. Their
  /// edges were assigned in the order of the views, which is nearly always
  /// right, but the file does not confirm it.
  std::vector<std::string> views_matched_by_order;
  /// Names of the symbols in texts that are missing from `entities`, because
  /// their shape is not known.
  std::vector<std::string> unknown_symbols;
};

struct DrawingGeometry {
  std::vector<DrawingSheetGeometry> sheets;
};

/// One cached SolidWorks drawing view recovered from Contents/VBLists.
/// Geometry is projected into the view plane and scaled to paper metres.
struct CachedDrawingView {
  uint64_t source_offset = 0;
  std::string name;
  std::string referenced_document;
  Vec3 direction;
  double scale_denominator = 1.0;
  /// Compact 0x01/0x03 edge records are a suppressed hidden-edge cache. Their
  /// presence is the confirmed signature of a shaded-with-edges drawing view.
  bool has_suppressed_edge_cache = false;
  /// The bucket has no other edges than the suppressed ones, so `source_lines`
  /// contains these, also those that are hidden.
  bool only_suppressed_edges = false;
  /// The edges are records of older versions. They do not tell the hatch and
  /// the profile of break-outs from the edges, unless they are sorted.
  bool has_legacy_records = false;
  /// Older versions store visible edges, hidden edges and hatch in separate
  /// lists. If these were read, hidden edges have the record type 0x33.
  bool edges_are_sorted = false;
  /// Detail, broken and cropped views have their edges in the plane and scale of
  /// the sheet, relative to the center of the placement, not in the model.
  bool on_sheet = false;
  /// Names of the components with edges in this view. See DrawingComponent.
  std::vector<std::string> components;
  std::vector<Line3D> source_lines;
  /// The hatch of cut faces, if the cache tells it from the edges.
  std::vector<Line3D> hatch_lines;
  /// Where the profile of a break-out cuts the visible faces.
  std::vector<Line3D> break_out_lines;
  /// Edges that are not drawn, except tangent ones. In views that show hidden
  /// edges, these are edges below other lines.
  std::vector<Line3D> suppressed_lines;
  DrawingSheetGeometry geometry;
};

/// How a drawing view shows its model, with the values of swDisplayMode_e.
enum class DrawingDisplayMode {
  kWireframe = 0,
  kHiddenLinesVisible = 1,
  kHiddenLinesRemoved = 2,
  kShaded = 3,
};

struct DrawingViewPlacement {
  uint64_t source_offset = 0;
  std::string name;
  std::array<double, 9> model_to_view{};
  Vec3 translation;
  double scale = 1.0;
  Rect2 outer_bounds;
  Rect2 clip_bounds;
  /// The view ends at the ellipse in clip_bounds. ReadViewPlacements() does not
  /// tell this.
  bool round_clip = false;
  /// Serialized sheet-space view reference point. Its exact role is not yet
  /// resolved and it is not necessarily the visual midpoint of outer_bounds.
  Vec2 center;
  /// Empty when the record after the placement was not recognized.
  std::optional<DrawingDisplayMode> display_mode;
  /// Shaded view whose edges are not shown.
  bool shaded_without_edges = false;
  /// Alternate position view. The view that it belongs to is the next one
  /// that is not an alternate position itself.
  bool alternate_position = false;
  /// The requested names do not include this view. KeyWords lists a section or
  /// detail view by its title, while its object keeps the original name.
  bool renamed = false;
  /// Offset of the view name in Contents/Definition. The view caches have this
  /// order, while the placement of a view follows those of nested views.
  uint64_t name_offset = 0;
};

/// The embedded objects of a drawing.
struct OleItems {
  /// Their pictures, from bottom to top.
  std::vector<DrawingEntity> entities;
  /// The numbers of the objects that contain no supported picture.
  std::vector<uint32_t> unsupported;
};

/// A Contents/SketchBitmapN stream.
struct SketchBitmapStream {
  /// Without the directory.
  std::string_view name;
  std::span<const uint8_t> data;
};

/// Reads the XML stored in the modern swXmlContents/Tables stream.
class DrawingGeometryReader {
 public:
  [[nodiscard]] static Result<DrawingGeometry> ReadTablesXml(
      std::span<const uint8_t> xml);

  /// Reverse-engineered reader for uiViewBucket_c cached edge polylines in the
  /// modern Contents/VBLists stream. Curved edges use the same record as
  /// straight edges with a point count greater than two.
  [[nodiscard]] static Result<std::vector<CachedDrawingView>> ReadViewBuckets(
      std::span<const uint8_t> vb_lists);

  /// Reads uoTempFaceTessData_c descriptor tables from Contents/VBLists.
  /// This is the cached model-face tessellation needed for later hidden-line
  /// classification; it is intentionally not added to sheet output yet.
  [[nodiscard]] static Result<std::vector<FaceTessellation>>
  ReadFaceTessellations(std::span<const uint8_t> vb_lists);

  /// Reads the components of assemblies whose model is known, in file order.
  [[nodiscard]] static std::vector<DrawingComponent>
  ReadComponents(std::span<const uint8_t> vb_lists);

  /// Reads confirmed moVisualProperties_c definitions from Contents/VBLists.
  /// This exposes definitions only; ownership is deliberately left unresolved
  /// when more than one appearance is present.
  [[nodiscard]] static std::vector<DrawingAppearance> ReadAppearances(
      std::span<const uint8_t> vb_lists);

  /// Reads the material of the model or assembly itself. It applies to faces
  /// without one of their own.
  [[nodiscard]] static std::optional<DrawingMaterial>
  ReadModelMaterial(std::span<const uint8_t> vb_lists);

  /// Reads class-level and inline moAmbientLight_c/moDirectionLight_c records
  /// from Contents/VBLists. Values are exposed for diagnostics first.
  [[nodiscard]] static std::vector<DrawingSceneLight> ReadSceneLights(
      std::span<const uint8_t> vb_lists);

  /// Splits an edge into exact visible/hidden parameter intervals by clipping
  /// it against projected tessellation triangles and their depth planes.
  /// View-space positive Z is nearer to the observer, matching the confirmed
  /// SolidWorks drawing-view matrices.
  [[nodiscard]] static std::vector<LineVisibilitySpan>
  SplitLineByTessellation(
      const Line3D& line, std::span<const FaceTessellation> faces,
      const std::array<double, 9>& model_to_view);

  /// Compatibility helper: true when at least half the edge is hidden.
  [[nodiscard]] static bool IsLineHiddenByTessellation(
      const Line3D& line, std::span<const FaceTessellation> faces,
      const std::array<double, 9>& model_to_view);

  /// Clips one projected triangle to a drawing-view rectangle and triangulates
  /// the remaining convex polygon as a fan. Empty output means fully clipped.
  [[nodiscard]] static std::vector<std::array<Vec2, 3>> ClipTriangleToRect(
      const std::array<Vec2, 3>& triangle, const Rect2& bounds);

  /// Reads the confirmed view matrix, scale, placement and clipping rectangle
  /// from Contents/Definition. view_names must come from KeyWords for the
  /// selected drawing sheet.
  [[nodiscard]] static Result<std::vector<DrawingViewPlacement>>
  ReadViewPlacements(std::span<const uint8_t> definition,
                     std::span<const std::string> view_names);

  /// Reads the numbers of the layers that the drawing does not show. The
  /// readers of Contents/DisplayLists leave out everything on them.
  [[nodiscard]] static std::vector<uint32_t>
  ReadHiddenLayers(std::span<const uint8_t> definition);

  /// Reads confirmed two-point line commands from Contents/DisplayLists.
  /// The commands already carry sheet-space coordinates and include cached
  /// dimension, extension, leader, arrow and symbol strokes. Ownership is
  /// assigned by the nearest preceding known drawing-view reference.
  [[nodiscard]] static Result<std::vector<Line2D>> ReadDisplayListLines(
      std::span<const uint8_t> display_lists,
      std::span<const std::string> all_view_names,
      std::span<const std::string> selected_view_names,
      double sheet_width_m,
      double sheet_height_m,
      std::span<const uint32_t> selected_object_ids = {},
      std::span<const std::string> all_sheet_names = {},
      std::string_view selected_sheet_name = {},
      std::span<const uint32_t> hidden_layers = {});

  /// Reads opcode-128 circular arcs with payload type 2, or 101 for the circle
  /// of a symbol such as the diameter sign. The payload stores sheet-space
  /// start, end and center points followed by the plane normal.
  [[nodiscard]] static Result<std::vector<Arc2D>> ReadDisplayListArcs(
      std::span<const uint8_t> display_lists,
      std::span<const std::string> all_view_names,
      std::span<const std::string> selected_view_names,
      double sheet_width_m,
      double sheet_height_m,
      std::span<const uint32_t> selected_object_ids = {},
      std::span<const std::string> all_sheet_names = {},
      std::string_view selected_sheet_name = {},
      std::span<const uint32_t> hidden_layers = {});

  /// Reads the filled triangles of Contents/DisplayLists, which are the
  /// arrowheads of dimensions, leaders and section lines. The first point is
  /// the tip.
  [[nodiscard]] static Result<std::vector<FilledTriangle2D>>
  ReadDisplayListTriangles(std::span<const uint8_t> display_lists,
                           std::span<const std::string> all_view_names,
                           std::span<const std::string> selected_view_names,
                           double sheet_width_m,
                           double sheet_height_m,
                           std::span<const uint32_t> selected_object_ids = {},
                           std::span<const std::string> all_sheet_names = {},
                           std::string_view selected_sheet_name = {},
                           std::span<const uint32_t> hidden_layers = {});

  /// Draws the symbols that Contents/DisplayLists only names, as releases
  /// before 2022 do. Files of SolidWorks 2023 and later (16000) also store the
  /// lines and circles of a symbol, which
  /// ReadDisplayListLines and ReadDisplayListArcs return.
  [[nodiscard]] static Result<DisplaySymbols> ReadDisplayListSymbols(
      std::span<const uint8_t> display_lists,
      std::span<const std::string> all_view_names,
      std::span<const std::string> selected_view_names,
      double sheet_width_m,
      double sheet_height_m,
      std::span<const uint32_t> selected_object_ids = {},
      std::span<const std::string> all_sheet_names = {},
      std::string_view selected_sheet_name = {},
      std::span<const uint32_t> hidden_layers = {});

  /// Reads confirmed sheet-space text commands from Contents/DisplayLists.
  /// SolidWorks 19000 uses opcode variants ending in decimal 6 with payload
  /// type 18; their common prefix carries origin, rotation and resolved UTF-16
  /// display text. Sheet-end ownership also recovers cached format text.
  [[nodiscard]] static Result<std::vector<TextAnnotation>> ReadDisplayListText(
      std::span<const uint8_t> display_lists,
      std::span<const std::string> all_view_names,
      std::span<const std::string> selected_view_names,
      double sheet_width_m,
      double sheet_height_m,
      std::span<const uint32_t> selected_object_ids = {},
      std::span<const std::string> all_sheet_names = {},
      std::string_view selected_sheet_name = {},
      std::span<const uint32_t> hidden_layers = {});

  /// Maps serialized display-object IDs to one Definition sheet range. These
  /// IDs are the authoritative owner for DisplayLists annotation commands;
  /// drawing-view references are only a fallback for records without objID.
  [[nodiscard]] static Result<std::vector<uint32_t>> ReadDisplayObjectIds(
      std::span<const uint8_t> definition,
      std::span<const std::string> sheet_names,
      std::string_view sheet_name);

  /// Reads the confirmed SolidWorks 19000 linear-dimension cache layout.
  /// The result contains displayed text, model-space measurement, orientation
  /// and sheet-space text centre. Extension-line attachment points remain a
  /// discovery item.
  [[nodiscard]] static Result<std::vector<Dimension>> ReadLegacyDimensions(
      std::span<const uint8_t> definition,
      std::span<const std::string> sheet_names,
      std::string_view sheet_name);

  /// Reads the confirmed SolidWorks 19000 moDisplayBalloonNote_c layout.
  /// Sheet ownership follows the serialized sheet boundaries in Definition,
  /// matching the established legacy-dimension reader. Auto balloons owned
  /// by moDisplayMagnetLine_c are rejected until their indirect BOM item text
  /// binding is decoded.
  [[nodiscard]] static Result<std::vector<BomBalloon>> ReadLegacyBomBalloons(
      std::span<const uint8_t> definition,
      std::span<const std::string> sheet_names,
      std::string_view sheet_name);

  /// Reads the confirmed legacy weldment/cut-list table grid stored in
  /// Contents/Definition. The decoder uses the native table anchor, serialized
  /// column widths, row height and displayed item-number cells; cell text is a
  /// separate discovery step.
  [[nodiscard]] static Result<std::vector<Line2D>>
  ReadLegacyWeldmentTableLines(
      std::span<const uint8_t> definition,
      std::span<const std::string> sheet_names,
      std::string_view sheet_name);

  /// Reads visible text cells from the same legacy weldment/cut-list table.
  /// Serialized baselines are matched to the confirmed row-height sequence so
  /// suppressed alternative cut-list rows are not emitted.
  [[nodiscard]] static Result<std::vector<TextAnnotation>>
  ReadLegacyWeldmentTableText(
      std::span<const uint8_t> definition,
      std::span<const std::string> sheet_names,
      std::string_view sheet_name);

  /// Reads the confirmed compact sheet-format sketch layout owned by one
  /// drawing sheet. Point records carry sheet-space coordinates and indexed
  /// segment records reference the zero-based point roster. A physical border
  /// signature separates the format run from other sheet-space sketches.
  [[nodiscard]] static Result<std::vector<Line2D>> ReadSheetFormatLines(
      std::span<const uint8_t> definition,
      std::span<const std::string> sheet_names,
      std::string_view sheet_name,
      double sheet_width_m,
      double sheet_height_m,
      bool suppress_bitmap_helpers = false);

  /// Reads static moDisplayNote_c/moNoteData_c text owned by one drawing
  /// sheet. Property-linked and multiline rich-text notes remain unresolved
  /// and are omitted rather than exposing raw SolidWorks $PRP expressions.
  [[nodiscard]] static Result<std::vector<TextAnnotation>>
  ReadSheetFormatText(std::span<const uint8_t> definition,
                      std::span<const std::string> sheet_names,
                      std::string_view sheet_name);

  /// Reads the pictures that moSketchBitmapData_c records in `definition` place
  /// on a sheet. Each record names its stream. Pass the object of one sheet to
  /// get only the pictures of that sheet. Unsupported ones are left out.
  [[nodiscard]] static std::vector<RasterImage2D> ReadSketchBitmaps(
      std::span<const uint8_t> definition,
      std::span<const SketchBitmapStream> sketch_bitmaps);

  /// Reads the embedded OLE objects of one sheet: `item_data` is the stream
  /// OleItemInformation/OLE_Item_Data with their rectangles, images[i] the
  /// PNG preview OleItemInformation/OLE_Item_Image_i (empty when missing).
  [[nodiscard]] static Result<std::vector<RasterImage2D>> ReadOleImages(
      std::span<const uint8_t> item_data,
      std::span<const std::span<const uint8_t>> images,
      std::string_view sheet_name);

  /// Reads the embedded objects themselves from the stream Contents/OleItems.
  /// Most drawings have no PNG previews for ReadOleImages. The stream does not
  /// tell the sheet of an object, so use it only for drawings with one sheet.
  /// Supported are bitmaps and Windows metafiles with filled areas, lines, texts
  /// and bitmaps.
  [[nodiscard]] static Result<OleItems> ReadOleItems(
      std::span<const uint8_t> ole_items);

  /// Reads the Thin, Normal and Thick..Thick6 print widths stored in
  /// Contents/Printing. Values are returned in swLineWeights_e order 0..7.
  [[nodiscard]] static Result<std::array<double, 8>> ReadPrintLineWeights(
      std::span<const uint8_t> printing);

  /// Composes one sheet from KeyWords ownership, Definition placements,
  /// VBLists cached edges, optional DisplayLists annotation strokes and
  /// (when supplied) Tables XML entities. An empty sheet_name selects the
  /// first real sheet in KeyWords. The SectionBodies/View-N streams give the
  /// edges of section views whose cache contains only the hatch.
  [[nodiscard]] static Result<DrawingSheetGeometry> ReadCachedSheet(
      std::span<const uint8_t> keywords,
      std::span<const uint8_t> definition,
      std::span<const uint8_t> vb_lists,
      std::span<const uint8_t> tables,
      std::string_view sheet_name,
      std::span<const uint8_t> display_lists = {},
      std::span<const SketchBitmapStream> sketch_bitmaps = {},
      std::span<const uint8_t> printing = {},
      std::span<const std::span<const uint8_t>> section_bodies = {});
};

}  // namespace openswx
