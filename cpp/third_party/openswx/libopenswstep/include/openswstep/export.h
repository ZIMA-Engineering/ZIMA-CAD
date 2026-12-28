// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors
#ifndef OPENSWSTEP_EXPORT_H_
#define OPENSWSTEP_EXPORT_H_

/// @file
/// @brief Exact STEP export of selected SolidWorks/Parasolid body geometry.

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <vector>

#include "openparasolid/brep.h"
#include "openparasolid/schema.h"
#include "openswx/container.h"

/// @brief Bounded, kernel-independent STEP export using openswx and
/// openparasolid. Input models and payloads are borrowed during calls; output
/// documents own all data. Units and stream/body selection are always explicit.
namespace openswstep {
/// @brief Explicit source length unit; coordinates are retained without
/// scaling.
enum class LengthUnit {
  kUnspecified,  ///< Invalid until the caller supplies the source unit.
  kMetre,        ///< Coordinates and tolerances are expressed in metres.
  kMillimetre,   ///< Coordinates and tolerances are expressed in millimetres.
};

/// @brief Caller settings and positive resource budgets for one selected body.
struct ExportOptions {
  /// Required source unit. No unit is guessed from model coordinates.
  LengthUnit length_unit = LengthUnit::kUnspecified;
  /// Positive absolute binding tolerance and base STEP length uncertainty in
  /// source units. Used source edge tolerances can raise only the output
  /// uncertainty, as described by use_source_edge_tolerances.
  double tolerance = 1e-7;
  /// Honor positive transmitted EDGE tolerances for that edge's explicit geometry
  /// recovery, endpoint membership and adjacent face-loop joins. Certified tolerant
  /// circular edges retain their source pcurves, and STEP
  /// length uncertainty records the maximum used tolerance. False requires
  /// every binding and recovery check to meet tolerance alone.
  bool use_source_edge_tolerances = true;
  /// Product name, printable ASCII, at most 1024 bytes. Quotes are escaped.
  std::string product_name = "SolidWorks body";
  /// Aggregate cap on generated STEP instances, including product metadata.
  uint64_t max_entities = 1000000;
  /// Cap on the complete owned Part 21 output, including its header.
  uint64_t max_output_bytes = 128u * 1024u * 1024u;
  /// Shared boundary-check budget across the selected body: segment,
  /// containment, separation, convex corners, curved hole/edge and polygon
  /// vertex/edge pairs, curved-hole extrema, cut pairs and spherical cap
  /// selections. Each cylindrical/conical patch or annular sector consumes five
  /// checks. Profiled cylinder bands consume one check per edge and one per
  /// cut pair. Split torus cuts consume one check per arc in addition to the
  /// cut-pair check. Concave minor-arc contours share chord-polygon, join-cone
  /// and nonadjacent envelope checks, including a preceding convex attempt.
  /// Automatic closed tolerant-ring recovery charges both its preflight and
  /// final Bernstein certificates to this same budget.
  /// Cylinder/rational-carrier recovery charges source controls, trace
  /// subdivisions and 128*(p+1)*(q+1) units per bounded tensor cell, including
  /// its master graph checks. Swept/plane recovery charges 128 units per chart
  /// point plus 128 for frame work. Variable-strip certificates share the
  /// rectangular attempt's budget; their polynomial flux charges
  /// 32*(p+1)*p*(p+1) coefficient-product units. Rational graphs charge
  /// derivative products/subdivisions; strip UV curves charge 256*(p+2) units
  /// plus restrictions; weighted flux shares the budget. Open B-spline wires
  /// consume one endpoint separation check per interior control point. Partial
  /// or unclamped restriction also charges the original control count for
  /// copying and the new control count at each homogeneous knot insertion.
  /// Planar polynomial spline bounds consume one plane check per control;
  /// cubics additionally consume one derivative-cone check per Bezier piece.
  /// Both C1 and explicitly verified tangent joins consume one check each. Each
  /// piece restriction is charged separately. Face preparation and final edge
  /// serialization share this budget, including restriction work in both stages
  /// and the existing corner checks. Spline-hole envelopes additionally charge
  /// one check per retained control and their own interval restriction work.
  /// The certificates of one fitted blend face take up to about four million
  /// checks, so that bodies with many of them need a large budget.
  uint64_t max_polygon_checks = 200000000;
  /// Limits for sequential decoding of an extracted binary payload.
  openparasolid::SchemaLimits parsing;
  /// Limits for building the source model graph.
  openparasolid::ModelOptions model;
  /// Limits and optional intersection settings for complete body binding.
  /// binding.intersection is empty by default. For metre-based inputs, a
  /// starting profile is IntersectionEvaluationOptions with chart_tolerance
  /// 1e-7 and solve_tolerance 1e-9, at export tolerance 1e-6 or 1e-7.
  /// All distance goals use source units; scale them for millimetre inputs.
  /// Limited plane/cone/torus recovery requires solve_tolerance <= tolerance/16.
  /// These settings enable supported solves, not saved-state selection or
  /// unsupported geometry. See README.md, "Explicit intersection settings".
  openparasolid::BodyGeometryBindingOptions binding;
  /// Optional directed fin intervals; supplied intervals take precedence.
  /// Missing closed tolerant-ring intervals may be resolved by the exporter
  /// only after the paired circular pcurves are certified.
  std::vector<openparasolid::FinParameterInterval> fin_intervals;
  /// Optional directed natural-edge wire intervals; other wires use inference.
  std::vector<openparasolid::WireParameterInterval> wire_intervals;
};

/// @brief Export counts for a successfully serialized complete selected body.
struct ExportStatistics {
  uint64_t entities = 0;  ///< Number of generated Part 21 instances.
  uint64_t vertices =
      0;               ///< STEP vertices, including synthetic conic ring seams.
  uint64_t edges = 0;  ///< Distinct exported topological edges.
  uint64_t faces =
      0;  ///< Exported planar, cylindrical, conical or toroidal faces.
  uint64_t shells = 0;  ///< Exported sheet or solid shells.
  uint64_t solids = 0;  ///< Exported manifold solid representations.

  /// Actual STEP length uncertainty, including any used source edge tolerance.
  double length_uncertainty = 0;
};

/// @brief Owned ISO 10303-21/AP214 document; no source model lifetime
/// dependency.
struct StepDocument {
  std::string text;             ///< Complete STEP text, using LF line endings.
  ExportStatistics statistics;  ///< Counts of the serialized representation.
};

/// @brief Binds and exports one body in source coordinates, without
/// tessellation. Supports LINE/CIRCLE/ELLIPSE wire bodies and open
/// B_CURVE wires with three spatial coordinates, including unclamped axes.
/// Rational homogeneous controls become Cartesian poles plus positive STEP
/// weights; degree and directed source endpoints are retained. Complete domains
/// preserve knots and controls unchanged for clamped axes; partial or unclamped
/// domains use homogeneous knot insertion and cropping, with original
/// parameters and retained interior knots. Rounded restricted endpoints must
/// still meet the named source vertex tolerance. Source trim wrappers and
/// caller wire intervals can select partial domains. The natural source domain
/// is U[p] through U[N] in the expanded knot vector, with degree p and control
/// count N; exterior knots do not allow extrapolation. All retained interior
/// control points must lie strictly between the endpoint planes normal to the
/// endpoint chord, with tolerance/roundoff clearance. Positive weights then
/// exclude ambiguous interior occurrences of the edge endpoints. This is not a
/// wire self-intersection certificate. Periodic or closed spline wires remain
/// unsupported. The planar polynomial face subset is described below.
/// Open clamped polynomial SWEPT_SURF patches with two matching B_CURVE
/// profiles and two straight generators are serialized as exact degree-(p,1)
/// B-spline surfaces. The source degree, knots and sweep displacement units are
/// preserved. Complete control comparisons certify translated profiles; the
/// oriented parameter rectangle and an injective transverse projection certify
/// the patch. Signed solid volume uses analytic polynomial surface flux,
/// without tessellation. Single-span polynomial/rational quadratic/cubic sweeps
/// support variable-height strips with corresponding graph profiles and two
/// straight generators. Positive whole-profile gap bounds certify the oriented
/// region; outward Bernstein-product flux bounds must certify positive shell
/// volume. Direct PLANE/SWEPT_SURF intersections can supply exact source-weight
/// edges when the plane is transverse, the section is globally injective across
/// the sweep, and every chart chord has a global monotone projection.
/// Construction error and conditioned endpoint uncertainty share the unchanged
/// caller tolerance. Explicit intersection solver settings remain required.
/// Writer-local curves and section parameters leave the source model and chart
/// units unchanged (XT 5.2.1: Curves, p. 34; 5.2.1.4: B_CURVE, p. 38; 5.2.2.10:
/// Swept_surf, p. 67). Rational strips require identical stored profile
/// weights; explicit rational UV curves have degree p+1 and certified 3D
/// lifting error. Weighted flux uses a W^3 denominator and bounded outward
/// integration. Open limited PLANE/CONE and PLANE/ring-TORUS intersections
/// (including recognized toroidal SPUN_SURF) support tolerance-bounded cubic
/// B_CURVE recovery with paired accurate uses and explicit solver settings.
/// Support-equation Bernstein bounds certify regular trace tubes; source charts
/// select the branch rather than defining an interpolated polyline. Single
/// contractible analytic trim loops use interval UV separation and bounded
/// surface flux. Source topology and export uncertainty remain unchanged
/// (XT 5.2.1: Curves; 5.2.2: Surfaces). Closed/singular sections, apex trims and
/// multiply trimmed general analytic patches remain unsupported.
/// Multispan variable strips, trim wrappers, other implicit
/// intersections and multiply trimmed sweeps remain unsupported. Supports
/// simple concave planar LINE/CIRCLE/ELLIPSE and polynomial quadratic or cubic
/// B_CURVE loops, with disjoint unnested holes. Bounded Bezier control hull
/// subdivision is used only for validation; source edges stay unsplit. Geometry
/// inside an admitted endpoint tolerance ball is treated consistently with
/// source topology joins. Other nonadjacent source pieces require strict
/// separation. Positive-weight rational conic hulls cover exact arcs; general
/// rational spline boundaries remain unsupported.
/// @see openparasolid::InvertSurface, XT 5.2.2.10 SWEPT_SURF (p. 67),
/// 5.2.1.4 B_CURVE (p. 38), 5.2.2.9 B_SURFACE (p. 63).
/// Supports point-only acorns, and planar
/// polygon faces with LINE edges, one outer loop and disjoint, nonnested
/// polygonal and full-circle hole loops. Source loop order does not determine
/// the outer loop. Planar faces also support one-edge full CIRCLE/ELLIPSE disks
/// and circular faces with disjoint polygonal and/or circular holes. Complete
/// CYLINDER/CONE bands use two coaxial full-circle loops at distinct axial
/// levels and positive cut radii. CYLINDER/CONE also support a single four-edge
/// loop with two coaxial circular arcs and two straight LINE generators,
/// spanning less than one full turn. A complete cone cap additionally supports
/// one full circular cut and an isolated vertex at its certified apex. The
/// singular point is implicit in the CONICAL_SURFACE; only the circular
/// FACE_OUTER_BOUND is serialized, matching native SolidWorks AP214 output.
/// No regular source edge or face is dropped. Additional loops, partial apex
/// cuts and apices shared with other face boundaries remain unsupported.
/// Generators follow the respective
/// cylinder/cone profile. Full-azimuth CYLINDER bands also support monotone
/// CIRCLE/ELLIPSE arc profiles with isolated axial LINE steps. Whole supporting
/// conics must project onto the cylinder circle; complete profile axial ranges
/// must be separated by more than two tolerances. Overlapping ranges remain
/// unsupported. Exact transverse and axial flux terms are retained for solid
/// patches and variable-height complete cylinder bands. SPHERE faces use one
/// full latitude circle for a cap or two full coaxial latitude circles for a
/// band, away from the poles. Native SPHERE frames may align with the first
/// cut after whole-support and circle-frame error bounds are deducted from
/// the unchanged tolerance (XT 5.2.2.4: Sphere, p. 57). Noncoaxial cut pairs
/// remain unsupported. Winding selects either cap, including caps larger
/// than a hemisphere. A complete boundary-free TORUS face is supported when
/// its finite radii satisfy r > tolerance and R-r > tolerance (XT 5.2.2.5:
/// Torus, p. 58). One shared check certifies the whole regular ring; the source
/// face retains an empty STEP bound set and its analytic full-turn volume.
/// No source seams or vertices are invented. Other boundary-free supports
/// remain unsupported. Regular ring-torus sectors also support two complete
/// meridian circles in planes containing the torus axis. Whole-profile and
/// plane bounds certify their unchanged circles; winding selects minor or
/// major azimuth sectors. One shared check establishes inner-ring separation.
/// Full meridians on spindle/horn supports and negative major radii remain
/// unsupported. TORUS bands use two coaxial full-circle cuts; winding
/// selects the meridian interval, including periodic seams and complementary
/// bands. The entire interval must keep R+r*cos(v) above the source tolerance.
/// This also supports regular positive-sheet trims of spindle/horn supports;
/// both endpoint values and every interior cosine minimum are checked. Each
/// complete cut can also comprise monotone arcs on one supporting circle,
/// retaining the individual source edges. Unbounded SPUN_SURF circular
/// generators in an axial meridian plane of a regular ring torus use the
/// equivalent TOROIDAL_SURFACE with corrected normal orientation. A circular
/// pole-to-pole meridian centered on the spin axis uses an equivalent
/// SPHERICAL_SURFACE. Its complete half-turn, meridian frame and source normal
/// are certified within the unchanged length tolerance. Full circular cuts may
/// be oblique to the source spin axis; the equivalent sphere frame aligns with
/// the cut, retaining exact source edges. Other bounded generators, tilted/skew
/// circle planes and other generators remain unsupported.
/// Open rational quadratic/cubic SWEPT_SURF patches additionally support four
/// rectangular boundary edges with identical corresponding profile weights.
/// Exact rational tensor surfaces retain these weights on both linear-axis
/// rows (XT 5.2.1.4: B_CURVE, p. 38; 5.2.2.10: Swept_surf, p. 67).
/// Convex rational planar caps and rational flux use outward-rounded bounded
/// integral enclosures. Their uncertainties must certify positive shell volume;
/// no fitted geometry is emitted. General rational B_SURF trims remain
/// unsupported.
/// The inexpensive convex path supports a single
/// LINE/CIRCLE/ELLIPSE contour, including split conics, elliptic arcs and
/// two-edge segments/lenses. A hole-free convex contour may additionally use
/// polynomial quadratic/cubic B_CURVE edges, including smooth multi-span
/// sections. Each selected knot span is restricted to a Bezier piece for
/// validation; all three/four controls must lie in the face plane within length
/// tolerance. Their convex hull certifies the whole selected curve. Nonnegative
/// tangent turning shorter than pi excludes derivative reversals. Cubic middle
/// derivative controls must lie in their ordered endpoint tangent cone;
/// nonnegative curvature Bernstein coefficients certify the whole piece. Zero
/// middle controls are allowed when endpoint derivatives remain nonzero. The
/// sufficient cone certificate can reject other valid convex cubics. Existing
/// convex corners and one-full-revolution checks remain in force. Polynomial
/// area is integrated analytically; no control polygon replaces the source
/// curve. At full-degree knots, internal tangent directions must agree within
/// an angular allowance bounded by 1e-10 radians and the source
/// tolerance/perimeter ratio, divided across the pieces. Lower multiplicities
/// prove C1 continuity; rounded piece tangents must agree with the shared
/// source derivative within the length tolerance/perimeter ratio divided across
/// pieces. Its signed roundoff correction changes no source geometry or STEP
/// uncertainty. Speeds may differ; genuine internal kinks leave this convex
/// path and require the independent simple-loop certificate.
/// Source traversal order determines accumulated area and tangent turning. The
/// selected spline is serialized once per source edge, preserving interior
/// knots and multiplicities; validation pieces do not change output topology.
/// Partial/unclamped source axes use exact knot insertion and cropping; edge
/// endpoint certificates and source vertex tolerances still apply. Rational
/// spline face bounds and polynomial degrees above three remain unsupported.
/// Simple internal kinks and curved holes can use the general certificate
/// described above. Convex LINE/CIRCLE outer
/// contours also support polygonal and complete circular holes. Circles and
/// polygon vertices are checked against all supporting tangent half-planes,
/// with two tolerances of clearance. Convexity contains entire polygon edges
/// and interiors. Shared polygon/disk checks exclude intersections and nesting.
/// Each circle/outer-edge, polygon-vertex/outer-edge and circle/circle pair
/// consumes one check, alongside polygon segment/containment comparisons.
/// Polygonal or complete circular outer bounds also support convex multi-edge
/// LINE/CIRCLE/ELLIPSE holes, optionally containing supported polynomial
/// quadratic/cubic B_CURVE edges. Restricted spline control hulls and analytic
/// conic extrema provide inflated enclosing rectangles that conservatively
/// certify containment and separation; only original curves and
/// analytic areas are exported. If rectangles cannot certify separation or
/// containment, the independent simple-region path retries all original loops
/// using bounded Bezier hull subdivision under the same work budget. Only
/// uncertified actual contours remain unsupported. Each curved edge consumes
/// one envelope check plus its corner check; spline holes additionally charge
/// one check per retained control and all restriction/curve-certificate work.
/// Original and envelope-augmented mixed-boundary checks both share the budget.
/// Planar annular sectors support
/// two concentric circular arcs joined by two radial lines, including major
/// sectors. Single hole-free LINE/CIRCLE contours with minor arcs also support
/// concave corners when chord simplicity, adjacent departure cones and
/// nonadjacent sagitta envelopes certify separation. These checks can reject
/// valid close contours; exported curves and areas remain exact source
/// geometry. The independent control-hull path extends the certified subset
/// to simple nonconvex curves and mixed holes. Its winding polygon explicitly
/// closes already certified endpoint gaps within the unchanged source
/// tolerance, including the last/first join. Each chord and connector consumes
/// a shared budget check; neither becomes an exported edge or changes area.
/// Uncertified envelopes, other non-planar trimming contours, spherical pole
/// cuts, uncertified apex loops, explicit seam fins and torus intervals
/// reaching the axis or inner sheet remain unsupported. Specialized planar
/// paths retain their narrower hole subsets; elliptic holes can use the general
/// curved-region path. Paired tolerant edges without a recorded 3D curve can
/// use an exact constant-profile circular SP_CURVE on a recognized spun torus
/// and a quadratic polynomial planar SP_CURVE. Whole-span Bernstein bounds
/// certify radial agreement, monotone azimuth and branch selection. STEP
/// SURFACE_CURVE retains the original planar PCURVE and the affine-mapped
/// rotational PCURVE, with the exact rotational circle as its 3D master.
/// Transmitted positive EDGE tolerances may be honored separately from binding
/// tolerance; ExportStatistics::length_uncertainty reports the output maximum.
/// Complete rings can be vertex-free or retain one source seam vertex. Missing
/// ring intervals use stored trim order only after paired full-turn proof;
/// generic reader inference remains unchanged. Quadratic ring pcurves with one
/// inactive exterior knot on each side and endpoint multiplicity two can be
/// clamped exactly to their natural domain without changing controls or
/// polynomial pieces. Other periodic layouts, rational/partial-domain or other
/// fin-specific mappings remain unsupported outside the following subset.
/// Vertex-bounded CYLINDER/rational B_SURF minor arcs retain affine source
/// pcurves after whole-trace outward tensor bounds. Open piecewise-Bezier
/// carriers have positive weights and axis degrees one to three. A recorded
/// trimmed master must match the circle or a certified plane-intersection
/// graph on that same carrier, with one active chart chord and explicit solver
/// settings. Source allowances remain opt-in. This edge mapping does not
/// establish support for general B_SURF face trimming. Sheet orientation is
/// propagated across shared edges. Solid export requires one material region
/// with one closed, connected shell, consistent face-side uses and positive
/// signed volume. Foreign geometry, other tolerant fin curves, isolated face
/// loops, compound bodies, general bodies and other curve/surface types return
/// explicit errors. Existing finite membership checks are retained; no global
/// intersection or full CAD-kernel validity certificate is implied.
/// @see Parasolid XT Format Reference (July 2022), 4.3.3-4.3.10 (topology),
/// 5.2.1.1-5.2.1.3 (line/circle/ellipse), 5.2.1.4 (B_curve, p.
/// 38), 5.2.2.1-5.2.2.3 (plane/cylinder/cone), 5.2.2.4 (sphere), 5.2.2.5
/// (torus), 5.2.2.11 (Spun_surf, p. 68), 5.2.8 (senses), 5.2.1.8 (SP_curve, p.
/// 51), 5.3.4.1 (geometry attachment) and 5.3.11 (Edge, p. 98).
/// @param model Borrowed model with stream-local node identities.
/// @param body Explicit BODY identity in this model.
/// @param options Units, tolerances and bounded work/storage settings.
/// @return Complete owned document, or ParseError with source context. No
/// partial document is returned. Calls on independent inputs may run
/// concurrently.
[[nodiscard]] openparasolid::Result<StepDocument> ExportBody(
    const openparasolid::Model& model, openparasolid::NodeId body,
    const ExportOptions& options);

/// @brief Sequentially decodes a complete ordinary transmit/partition then
/// exports.
/// @param data Borrowed extracted binary stream, starting at its prologue.
/// @param body Explicit stream-local BODY identity.
/// @param options Export, parser and model budgets.
/// @param catalog Optional matching reviewed base schema; null uses the
/// built-in subset.
/// @return Complete document or explicit failure. Unapplied deltas and
/// incomplete reports are rejected, preserving the first sequential diagnostic
/// if present.
[[nodiscard]] openparasolid::Result<StepDocument> ExportParasolid(
    std::span<const uint8_t> data, openparasolid::NodeId body,
    const ExportOptions& options,
    const openparasolid::SchemaCatalog* catalog = nullptr);

/// @brief Exports an explicitly selected libopenswx extraction payload.
/// Ghost/history payloads and unknown kinds are rejected; no history is
/// guessed.
/// @param payload Borrowed extraction result; its bytes are decoded
/// independently.
/// @param body Explicit BODY identity within this payload.
/// @param options Export and source decoding settings.
/// @param catalog Optional reviewed schema catalog for this payload.
/// @return Complete document or explicit failure; no assembly placement is
/// applied.
[[nodiscard]] openparasolid::Result<StepDocument> ExportPayload(
    const openswx::ParasolidPayload& payload, openparasolid::NodeId body,
    const ExportOptions& options,
    const openparasolid::SchemaCatalog* catalog = nullptr);

/// @brief File adapter: inspects a modern SolidWorks container and selects a
/// payload.
/// @param input Source file. Size is bounded by options.parsing.max_input_bytes
/// before invoking libopenswx; its container/extraction checks remain in force.
/// @param payload_index Zero-based index in ExtractParasolidStreams().payloads;
/// no configuration, body, component placement or active payload is guessed.
/// @param body Explicit BODY identity within the selected payload.
/// @param options Export and source decoding settings.
/// @param catalog Optional matching reviewed schema catalog.
/// @return Complete document or explicit failure. Extraction issues are errors.
[[nodiscard]] openparasolid::Result<StepDocument> ExportSolidWorksFile(
    const std::filesystem::path& input, std::size_t payload_index,
    openparasolid::NodeId body, const ExportOptions& options,
    const openparasolid::SchemaCatalog* catalog = nullptr);

/// @brief File adapter writing a complete in-memory document, replacing the
/// target. Serialize first so unsupported inputs never open/truncate the output
/// file. An I/O error may leave a partial file and must be handled by the
/// caller.
/// @param document Previously generated complete STEP document.
/// @param output Destination path; parent directories must already exist.
/// @return Written byte count, or kIo on open/write/close failure.
[[nodiscard]] openparasolid::Result<uint64_t> WriteStepFile(
    const StepDocument& document, const std::filesystem::path& output);
}  // namespace openswstep
#endif  // OPENSWSTEP_EXPORT_H_
