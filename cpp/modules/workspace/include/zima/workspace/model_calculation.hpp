#pragma once
#include <zima/workspace/workspace.hpp>
#include <zima/workspace/reference_index.hpp>
#include <zima/kernel/occt_kernel.hpp>
#include <optional>
#include <set>
#include <functional>
#include <stdexcept>

namespace zima::workspace {

class PartReferenceConvergenceError final : public std::runtime_error {
public:
    static constexpr const char* message =
        "Part placement references did not converge during regeneration";
    PartReferenceConvergenceError() : std::runtime_error(message) {}
};

// Owner-thread scope for dispatching only calculation on private candidate data.
// The runner waits for completion; Workspace commits stay on their caller thread.
// Native/CLI callers retain synchronous execution without an installed runner.
class CalculationExecutionScope final {
public:
    using Runner = std::function<void(std::function<void()>)>;
    explicit CalculationExecutionScope(Runner runner);
    ~CalculationExecutionScope();
    CalculationExecutionScope(const CalculationExecutionScope&) = delete;
    CalculationExecutionScope& operator=(const CalculationExecutionScope&) = delete;
private:
    Runner previous_;
};

// Runtime validation of an explicit calculation. Recovery is the default;
// feature editing can reject errors only at its rollback boundary.
struct PartCalculationPolicy {
    bool reject_errors{};
    std::string edited_document_id;
    std::optional<std::size_t> edited_history_limit;
    bool refresh_physical_properties{};
    // Offline verification may require complete persisted/viewer packets for
    // every history boundary. Ordinary interactive calculation keeps the
    // final-boundary-first policy and its compact intermediate packets.
    bool publish_complete_history{};
    // The command proved that every local Sketch projection frame and its
    // persisted external-reference state are unchanged. The settling
    // calculation still verifies an identical calculated source prefix before
    // reusing those projections. This also applies to a newly appended
    // terminal derived-state operation whose complete input prefix is intact.
    bool reuse_unchanged_local_sketch_references{};
    // The command proved that no persisted placement, construction, Sketch or
    // later history object consumes a changed terminal result. Once the
    // calculation also proves an identical source prefix, the document's
    // already resolved reference state remains current.
    bool reuse_unchanged_reference_resolution{};
    // Nonempty only when the command proved that the changed or newly appended
    // terminal definition produces one native operation with this owner.
    std::string unchanged_last_operation_owner;
    // Internal calculation boundary used to complete one deferred history
    // packet. It never changes the authored cursor or persisted document.
    std::optional<std::size_t> calculation_operation_limit;
    // A displayed rollback input needs the complete terminal body. Private
    // dependency preparation may publish only its requested references.
    bool require_complete_terminal{};
    // A cold explicit regeneration still recalculates native OCCT geometry.
    // This independently verified saved calculation supplies only immutable
    // stable-reference frames for unchanged operation-output fingerprints, so
    // a kernel replay cannot reverse an existing face side or placement.
    const std::vector<kernel::BodyResult>* history_reference_baseline{};
};

// Validated new definitions and already failed features retain their native
// history entry even when geometry cannot be calculated. Editing a working
// feature retains its established atomic rejection contract.
[[nodiscard]] PartCalculationPolicy feature_definition_calculation_policy(
    const document::PartDocument& before,
    const std::vector<kernel::BodyResult>& previous,
    const std::string& container_id);

[[nodiscard]] std::vector<kernel::BodyResult> calculate_part(
    const kernel::OcctKernel& kernel, const document::PartDocument& document,
    const std::vector<kernel::BodyResult>* previous = nullptr,
    const PartCalculationPolicy& policy = {});
[[nodiscard]] std::vector<kernel::BodyResult> calculate_part_with_resolved_references(
    const kernel::OcctKernel& kernel, document::PartDocument& document,
    const std::vector<kernel::BodyResult>* previous = nullptr,
    const PartCalculationPolicy& policy = {});
// Read-only Tree validation of placed features and attached sheets against their stored
// input boundaries. Does not materialize a mesh, solve placement or call OCCT.
[[nodiscard]] std::map<std::string,HistoryReferenceStatus>
cached_history_placement_reference_status(const document::PartDocument& document,
    const std::vector<kernel::BodyResult>& calculated);
// Explicit interactive calculation also resolves Assembly-owned cutter references.
// Workspace's dependency refresh continues using its existing cached-cut path.
void calculate_resolved_assembly_cuts(
    const kernel::OcctKernel& kernel, assembly::AssemblyDocument& document,
    bool refresh_physical_properties=false,const Workspace* authoritative_sources=nullptr,
    bool recover_errors=false);

struct PartRegenerationResult { bool references_changed{}; };
struct HistoryCursorChange {
    bool changed{};
    bool boundary_materialized{};
};
// Synchronous operations on the Workspace owner thread. No activation or View work.
[[nodiscard]] PartRegenerationResult regenerate_part(
    Workspace& workspace, const kernel::OcctKernel& kernel,
    const std::string& document_id, const PartCalculationPolicy& policy = {});
// Return the first intentionally deferred intermediate viewer boundary. The
// final body, suppressed/failed rows and already complete rows are excluded.
[[nodiscard]] std::optional<std::size_t> deferred_part_history_boundary(
    const document::PartDocument& document,
    const std::vector<kernel::BodyResult>& calculated_boundaries);
// Complete one deferred boundary on private candidate data. This function is
// safe to run on a worker; publishing and stale-snapshot checks remain with the
// Workspace owner thread.
[[nodiscard]] bool complete_part_history_boundary(
    const kernel::OcctKernel& kernel,const document::PartDocument& document,
    std::vector<kernel::BodyResult>& calculated_boundaries,
    std::size_t operation_count,const std::string& known_body_id = {},
    std::size_t known_body_index = 0);
// Complete one deferred intermediate OCCT/viewer boundary without changing
// authored data or creating an Undo transaction. Returns true only when a
// missing boundary was published into the existing calculated state.
[[nodiscard]] bool materialize_part_history_boundary(
    Workspace& workspace,const kernel::OcctKernel& kernel,
    const std::string& document_id,std::size_t operation_count);
// Complete the exact body immediately before a persisted history container.
// First operations have no input and already-complete inputs are left intact.
[[nodiscard]] bool materialize_part_history_input_boundary(
    Workspace& workspace,const kernel::OcctKernel& kernel,
    const std::string& document_id,const std::string& container_id);
void regenerate_assembly(Workspace& workspace, const kernel::OcctKernel& kernel,
    const std::string& document_id, const PartCalculationPolicy& policy = {});

// Explicit physical measurement of existing calculated inputs; no history replay
// or Undo transaction. The cache generation changes only when analysis is completed.
void calculate_body_properties(Workspace& workspace, const kernel::OcctKernel& kernel,
    const std::string& document_id, const document::BodyProperties& position);

// Complete exact aggregate properties on an already calculated private Part
// snapshot. This never replays history or changes authored geometry. Callers
// may publish the result only after matching runtime identity, revision and
// data generation on the Workspace owner thread.
[[nodiscard]] bool complete_part_physical_analysis(
    const kernel::OcctKernel&, document::PartDocument&,
    std::vector<kernel::BodyResult>&, bool include_final_body = true);

void append_reference_geometry(
    zima::kernel::ViewerReferenceGeometry& target,
    zima::kernel::ViewerReferenceGeometry source);

// An optional explicit Body scopes a new, uncommitted Sketch to its insertion
// cursor. Persisted Sketches always retain their own earlier-history boundary.
// An explicitly identified new Section Sketch may reference the complete Part.
std::set<std::string> sketch_external_reference_source_owners(
    const zima::document::PartDocument& document,
    const std::string& sketch_id, const std::string& draft_body_id = {},
    bool draft_section = false);

zima::kernel::ViewerReferenceGeometry sketch_external_reference_source_geometry(
    const zima::document::PartDocument& document,
    const std::vector<zima::kernel::BodyResult>& calculated_boundaries);

zima::kernel::ViewerReferenceGeometry construction_reference_source_geometry(
    const std::vector<zima::kernel::BodyResult>& calculated_boundaries);

zima::kernel::ViewerReferenceGeometry part_construction_dimension_geometry(
    const zima::document::PartDocument& document,
    const std::vector<zima::kernel::BodyResult>& calculated_boundaries);

bool refresh_sketch_external_references(
    zima::document::PartDocument& document,
    const std::vector<zima::kernel::BodyResult>& calculated_boundaries,
    const kernel::OcctKernel* explicit_kernel = nullptr);

bool prune_missing_drill_point_references(
    zima::document::PartDocument& document,
    const std::vector<zima::kernel::BodyResult>& boundaries);

bool refresh_assembly_sketch_external_references(
    zima::assembly::AssemblyDocument& document);

} // namespace zima::workspace
