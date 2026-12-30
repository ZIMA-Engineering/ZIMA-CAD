#include "legacy_fasteners.hpp"
#include <zima/assembly/gear_alignment.hpp>
#include <zima/workspace/model_calculation.hpp>
#include <zima/workspace/assembly_weld.hpp>
#include <zima/document/figure_source.hpp>
#include <zima/document/file_path.hpp>
#include <zima/document/component_source.hpp>
#include <zima/document/native_read_capture.hpp>
#include <zima/workspace/assembly_scene.hpp>
#include <zima/workspace/appearance_operations.hpp>
#include <zima/workspace/part_transactions.hpp>
#include <zima/workspace/workspace.hpp>
#include <zima/workspace/component_operations.hpp>
#include <zima/workspace/family_operations.hpp>
#include <zima/workspace/reference_sources.hpp>
#include <zima/workspace/document_dependencies.hpp>
#include <zima/workspace/sketch_operations.hpp>
#include <zima/workspace/sketch_reference_operations.hpp>
#include <zima/document/feature_sketches.hpp>
#include <zima/document/object_annotation_frames.hpp>
#include <zima/assembly/physical_properties.hpp>
#include <zima/assembly/scene_composition.hpp>
#include <zima/kernel/occt_kernel.hpp>
#include <zima/kernel/pattern_geometry.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <set>
#include <stdexcept>
#include <tuple>
#include <unordered_map>
#include <array>
#include <utility>
#include <unordered_set>

namespace zima::workspace {
namespace {

void append_mesh(zima::kernel::ViewerMesh& target,
                 const zima::kernel::ViewerMesh& source) {
    target.images.insert(target.images.end(),source.images.begin(),source.images.end());
    target.points.insert(target.points.end(), source.points.begin(), source.points.end());
    target.axes.insert(target.axes.end(), source.axes.begin(), source.axes.end());
    target.edges.insert(target.edges.end(), source.edges.begin(), source.edges.end());
    target.constraint_markers.insert(target.constraint_markers.end(),
        source.constraint_markers.begin(), source.constraint_markers.end());
    auto& references = target.original_references;
    references.edges.insert(references.edges.end(), source.original_references.edges.begin(), source.original_references.edges.end());
    references.points.insert(references.points.end(), source.original_references.points.begin(), source.original_references.points.end());
    references.axes.insert(references.axes.end(), source.original_references.axes.begin(), source.original_references.axes.end());
    const auto offset = static_cast<std::uint32_t>(references.vertices.size());
    references.vertices.insert(references.vertices.end(),
        source.original_references.vertices.begin(),
        source.original_references.vertices.end());
    for (const auto index : source.original_references.triangles) {
        references.triangles.push_back(offset + index);
    }
    references.triangle_references.insert(references.triangle_references.end(),
        source.original_references.triangle_references.begin(),
        source.original_references.triangle_references.end());
}

zima::kernel::BodyResult part_result(const PartState& part) {
    auto result=zima::document::component_source(part.session.document(),part.session.calculated_boundaries());
    document::figure::hide_facets(result.mesh,part.session.document());
    return result;
}

zima::kernel::BodySnapshot part_snapshot(const PartState& part) {
    if (!part.source_geometry || part.source_generation!=part.session.data_generation()) {
        auto body=part_result(part);
        body.body_boundaries.clear();body.body_inputs.clear();
        part.source_geometry=zima::kernel::BodySnapshot(std::move(body));
        part.source_generation=part.session.data_generation();
    }
    return *part.source_geometry;
}

zima::kernel::Vec3 apply_placement(
    zima::kernel::Vec3 point,
    const zima::assembly::ComponentPlacement& placement,
    bool translate) {
    constexpr double radians = 3.14159265358979323846 / 180.0;
    const double cx = std::cos(placement.rotation_x * radians);
    const double sx = std::sin(placement.rotation_x * radians);
    const double cy = std::cos(placement.rotation_y * radians);
    const double sy = std::sin(placement.rotation_y * radians);
    const double cz = std::cos(placement.rotation_z * radians);
    const double sz = std::sin(placement.rotation_z * radians);
    point = {point.x, cx * point.y - sx * point.z,
             sx * point.y + cx * point.z};
    point = {cy * point.x + sy * point.z, point.y,
             -sy * point.x + cy * point.z};
    point = {cz * point.x - sz * point.y, sz * point.x + cz * point.y,
             point.z};
    if (translate) {
        point.x += placement.x;
        point.y += placement.y;
        point.z += placement.z;
    }
    return point;
}

zima::kernel::Vec3 remove_placement(
    zima::kernel::Vec3 point,
    const zima::assembly::ComponentPlacement& placement,
    bool translate) {
    constexpr double radians = 3.14159265358979323846 / 180.0;
    if (translate) {
        point.x -= placement.x;
        point.y -= placement.y;
        point.z -= placement.z;
    }
    const double cz = std::cos(placement.rotation_z * radians);
    const double sz = std::sin(placement.rotation_z * radians);
    const double cy = std::cos(placement.rotation_y * radians);
    const double sy = std::sin(placement.rotation_y * radians);
    const double cx = std::cos(placement.rotation_x * radians);
    const double sx = std::sin(placement.rotation_x * radians);
    point = {cz * point.x + sz * point.y, -sz * point.x + cz * point.y,
             point.z};
    point = {cy * point.x - sy * point.z, point.y,
             sy * point.x + cy * point.z};
    return {point.x, cx * point.y + sx * point.z,
            -sx * point.y + cx * point.z};
}

struct PersistedOccurrence {
    std::string occurrence_id;
    std::string source_document_id;
    zima::assembly::ComponentSourceKind source_kind;
    zima::assembly::ComponentPlacement placement;
    bool suppressed{};
    bool skeleton{};
};

std::optional<std::vector<PersistedOccurrence>> persisted_occurrence_chain(
    const zima::assembly::AssemblyDocument& top_assembly,
    const zima::assembly::InstancePath& instance_path,
    const zima::assembly::AssemblyDocument* source_override = nullptr) {
    if (instance_path.occurrence_ids.empty()) return std::nullopt;
    std::vector<PersistedOccurrence> result;
    const std::vector<zima::assembly::OccurrenceSnapshot>* snapshots = nullptr;
    const auto* source = source_override && source_override->document_id == top_assembly.document_id
        ? source_override : &top_assembly;
    for (std::size_t depth = 0; depth < instance_path.occurrence_ids.size(); ++depth) {
        if (source) {
            const auto* occurrence = source->find_occurrence(
                instance_path.occurrence_ids[depth]);
            if (occurrence == nullptr) return std::nullopt;
            result.push_back({occurrence->occurrence_id,
                occurrence->source_document_id, occurrence->source_kind,
                occurrence->placement,occurrence->suppressed,assembly::is_skeleton(*occurrence)});
            snapshots = &occurrence->nested_snapshot;
        } else {
            const auto found = std::find_if(snapshots->begin(), snapshots->end(),
                [&](const auto& snapshot) {
                    return snapshot.occurrence_id == instance_path.occurrence_ids[depth];
                });
            if (found == snapshots->end()) return std::nullopt;
            result.push_back({found->occurrence_id, found->source_document_id,
                              found->source_kind, found->placement,found->manually_suppressed||found->dependency_suppressed,assembly::is_skeleton(*found)});
            snapshots = &found->children;
        }
        source = source_override && result.back().source_kind == zima::assembly::ComponentSourceKind::Assembly &&
            result.back().source_document_id == source_override->document_id ? source_override : nullptr;
        if (depth + 1 < instance_path.occurrence_ids.size() &&
            result.back().source_kind != zima::assembly::ComponentSourceKind::Assembly &&
            result.back().source_kind != zima::assembly::ComponentSourceKind::Pattern) return std::nullopt;
    }
    return result;
}

}  // namespace

Workspace::Workspace(const Workspace& other)
    : file_reservation(other.file_reservation), part_write_error(other.part_write_error),
      family_transaction_active(other.family_transaction_active),
      models_(std::make_shared<Models>(other.models())),
      active_document_id_(other.active_document_id_),
      displayed_document_id_(other.displayed_document_id_),
      active_occurrence_path_(other.active_occurrence_path_) {
    for (auto& state : models().documents) {
        if (auto* part = std::get_if<PartState>(&state)) {
            part->session = part->session.workspace_copy();
            // workspace_copy isolates mutable publication/history storage and
            // preserves data_generation. Its immutable source packet still
            // describes these exact inputs; a later edit invalidates it through
            // the ordinary generation check in part_snapshot().
        }
    }
    for (auto& [key, cached] : models().parts) {
        (void)key;
        cached.part.session = cached.part.session.workspace_copy();
    }
}

Workspace Workspace::editor_view() const {
    Workspace result;
    result.models_ = models_;
    result.file_reservation = file_reservation;
    result.part_write_error = part_write_error;
    result.active_document_id_ = active_document_id_;
    result.displayed_document_id_ = displayed_document_id_;
    result.active_occurrence_path_ = active_occurrence_path_;
    return result;
}

Workspace& Workspace::operator=(Workspace&& other) noexcept {
    if(this==&other)return *this;
    // A committed private transaction must remain visible to every window.
    if(models_.use_count()>1 && models_!=other.models_) {
        models()=std::move(other.models());
    } else models_=std::move(other.models_);
    file_reservation=std::move(other.file_reservation);
    part_write_error=std::move(other.part_write_error);
    family_transaction_active=other.family_transaction_active;
    active_document_id_=std::move(other.active_document_id_);
    displayed_document_id_=std::move(other.displayed_document_id_);
    active_occurrence_path_=std::move(other.active_occurrence_path_);
    return *this;
}

Workspace& Workspace::operator=(const Workspace& other) {
    if (this != &other) {
        Workspace copy(other);
        *this = std::move(copy);
    }
    return *this;
}

const std::string& Workspace::id_of(const DocumentState& state) {
    return std::visit([](const auto& document) -> const std::string& {
        using State = std::decay_t<decltype(document)>;
        if constexpr (std::is_same_v<State, PartState>) {
            return document.session.document().document_id;
        } else if constexpr (std::is_same_v<State, AssemblyState>) {
            return document.session.document().document_id;
        } else {
            return document.document().document_id;
        }
    }, state);
}

void Workspace::add_part(
    zima::document::PartDocument document,
    std::vector<zima::kernel::BodyResult> calculated_boundaries,
    std::filesystem::path path,
    zima::document::NativeCalculatedCachePtr native_cache) {
    if (document.document_id.empty() || find(document.document_id) != nullptr) {
        throw std::invalid_argument("Workspace document ID must be non-empty and unique");
    }
    const std::string id = document.document_id;
    reserve_file(path);
    models().documents.push_back(PartState{
        zima::document::DocumentSession(
            std::move(document), std::move(calculated_boundaries),
            std::move(native_cache)),
        std::move(path)});
    if (active_document_id_.empty()) active_document_id_ = id;
    if (displayed_document_id_.empty()) displayed_document_id_ = id;
}

const document::PartDocument* Workspace::cached_part_source_document(
        const std::filesystem::path& requested,const std::string& id) const {
    const auto* session=cached_part_source_session(requested,id);
    return session?&session->document():nullptr;
}
namespace {
const PartState* checked_native_part(const auto& cache,const std::filesystem::path& requested,
                                    const std::string& id,const auto& open_path) {
    if(requested.empty()||id.empty()||id.find(":family:")!=std::string::npos)return nullptr;
    const auto path=std::filesystem::absolute(requested).lexically_normal();
    const auto cached=cache.find({path,id});
    if(cached==cache.end()||cached->second.source_generation||
            !std::filesystem::is_regular_file(path)||
            std::filesystem::last_write_time(path)!=cached->second.modified||
            cached->second.part.session.document().document_id!=id||
            open_path(path,cached->second.modified))return nullptr;
    return &cached->second.part;
}
}
const document::DocumentSession* Workspace::cached_part_source_session(
        const std::filesystem::path& requested,const std::string& id) const {
    if(find(id))return nullptr;
    const auto* part=checked_native_part(models().parts,requested,id,
        [this](const auto& path,auto){return document_id_for_path(path).has_value();});
    return part?&part->session:nullptr;
}

const assembly::AssemblyDocument* Workspace::cached_assembly_source_document(
        const std::filesystem::path& requested,const std::string& id) const {
    if(requested.empty()||id.empty()||id.find(":family:")!=std::string::npos||find(id))return nullptr;
    const auto path=std::filesystem::absolute(requested).lexically_normal();
    const auto cached=models().assemblies.find({path,id});
    if(cached==models().assemblies.end()||cached->second.source_generation||
            !std::filesystem::is_regular_file(path)||
            std::filesystem::last_write_time(path)!=cached->second.modified||
            cached->second.document.document_id!=id||document_id_for_path(path))return nullptr;
    return &cached->second.document;
}

bool Workspace::open_cached_part_source(const std::filesystem::path& requested,
        const std::string& id) {
    if(id.empty() || id.find(":family:")!=std::string::npos || find(id))return false;
    const auto path=std::filesystem::absolute(requested).lexically_normal();
    const auto cached=models().parts.find({path,id});
    if(cached==models().parts.end() || cached->second.source_generation ||
            !std::filesystem::is_regular_file(path) ||
            std::filesystem::last_write_time(path)!=cached->second.modified ||
            cached->second.part.session.document().document_id!=id)return false;
    if(const auto open=document_id_for_path(path);open)return false;
    reserve_file(path);
    // Reserve before moving the cached session, so allocation/reservation
    // failures cannot consume the only hydrated source. Its authored document,
    // calculated history, save state and immutable body snapshots travel together.
    models().documents.reserve(models().documents.size()+1);
    cached->second.part.native_source_checkpoint=PartState::NativeSourceCheckpoint{
        path,cached->second.modified,cached->second.part.session.data_generation(),
        cached->second.part.session.document().dimension_identifiers.allocation_count()};
    models().documents.push_back(std::move(cached->second.part));
    models().parts.erase(cached);
    if(active_document_id_.empty())active_document_id_=id;
    if(displayed_document_id_.empty())displayed_document_id_=id;
    return true;
}

bool Workspace::open_cached_assembly_source(const std::filesystem::path& requested,
        const std::string& id) {
    if(id.empty() || id.find(":family:")!=std::string::npos || find(id))return false;
    const auto path=std::filesystem::absolute(requested).lexically_normal();
    const auto cached=models().assemblies.find({path,id});
    if(cached==models().assemblies.end() || cached->second.source_generation ||
            !std::filesystem::is_regular_file(path) ||
            std::filesystem::last_write_time(path)!=cached->second.modified ||
            cached->second.document.document_id!=id || document_id_for_path(path))return false;
    reserve_file(path);
    // Keep the cache intact until session validation and insertion succeed.
    // Immutable component packets remain shared with the displayed parent.
    AssemblyState state{assembly::AssemblySession(cached->second.document),path};
    state.native_source_checkpoint=AssemblyState::NativeSourceCheckpoint{
        path,cached->second.modified,state.session.data_generation(),
        state.session.document().dimension_identifiers.allocation_count()};
    models().documents.push_back(std::move(state));
    // Keep the validated on-disk definition while its editable source is open.
    // Open documents remain authoritative. Discard can return to this packet
    // only after checking the file stamp and all current child inputs again.
    if(active_document_id_.empty())active_document_id_=id;
    if(displayed_document_id_.empty())displayed_document_id_=id;
    return true;
}

void Workspace::add_assembly(
    zima::assembly::AssemblyDocument document,
    std::filesystem::path path) {
    if (document.document_id.empty() || find(document.document_id) != nullptr) {
        throw std::invalid_argument("Workspace document ID must be non-empty and unique");
    }
    const std::string id = document.document_id;
    reserve_file(path);
    models().documents.push_back(AssemblyState{
        zima::assembly::AssemblySession(std::move(document)), std::move(path)});
    if (active_document_id_.empty()) active_document_id_ = id;
    if (displayed_document_id_.empty()) displayed_document_id_ = id;
}

void Workspace::add_drawing(
    zima::drawing::DrawingDocument document, std::filesystem::path path) {
    if (document.document_id.empty() || find(document.document_id) != nullptr) {
        throw std::invalid_argument("Workspace document ID must be non-empty and unique");
    }
    const std::string id = document.document_id;
    reserve_file(path);
    models().documents.push_back(DrawingState{std::move(document), std::move(path)});
    if (active_document_id_.empty()) active_document_id_ = id;
    if (displayed_document_id_.empty()) displayed_document_id_ = id;
}

bool Workspace::remove(const std::string& document_id,
        const DocumentRelease& release) {
    const auto found = std::find_if(models().documents.begin(), models().documents.end(),
        [&](const DocumentState& state) { return id_of(state) == document_id; });
    if (found == models().documents.end()) return false;
    drawing_edited_sources().erase(document_id);
    const auto index = static_cast<std::size_t>(std::distance(models().documents.begin(), found));
    const bool removed_active = active_document_id_ == document_id;
    const bool removed_displayed = displayed_document_id_ == document_id;
    if(removed_active||removed_displayed)active_occurrence_path_.clear();
    std::optional<DocumentState> retired;
    if(auto* part=std::get_if<PartState>(&*found);part&&part->native_source_checkpoint) {
        const auto checkpoint=*part->native_source_checkpoint;
        std::error_code error;
        const auto modified=std::filesystem::last_write_time(checkpoint.path,error);
        if(!error&&part->path==checkpoint.path&&modified==checkpoint.modified&&
                part->session.data_generation()==checkpoint.generation&&
                part->session.document().dimension_identifiers.allocation_count()==checkpoint.dimension_allocations&&
                !part->session.is_dirty()) {
            part->native_source_checkpoint.reset();
            models().parts.insert_or_assign(NativeSourceKey{checkpoint.path,document_id},
                NativePartCache{modified,std::nullopt,std::move(*part)});
        } else if(release)retired.emplace(std::move(*found));
    } else if(auto* assembly=std::get_if<AssemblyState>(&*found);assembly&&assembly->native_source_checkpoint) {
        const auto checkpoint=*assembly->native_source_checkpoint;
        std::error_code error;
        const auto modified=std::filesystem::last_write_time(checkpoint.path,error);
        if(!error&&assembly->path==checkpoint.path&&modified==checkpoint.modified&&
                assembly->session.data_generation()==checkpoint.generation&&
                assembly->session.document().dimension_identifiers.allocation_count()==checkpoint.dimension_allocations&&
                !assembly->session.is_dirty()) {
            models().assemblies.insert_or_assign(NativeSourceKey{checkpoint.path,document_id},
                NativeAssemblyCache{modified,std::nullopt,assembly->session.document()});
        }
        if(release)retired.emplace(std::move(*found));
    } else if (release) retired.emplace(std::move(*found));
    models().documents.erase(found);
    if (retired) release(std::move(*retired));
    if (models().documents.empty()) {
        active_document_id_.clear();
        displayed_document_id_.clear();
        return true;
    }
    // Loaded import dependencies are data sources, never replacement tabs.
    const auto visible=[](const DocumentState& state) {
        return std::visit([](const auto& value) {
            if constexpr(requires{value.background_import_source;})
                return !value.background_import_source;
            else return true;
        },state);
    };
    auto replacement_index=std::min(index,models().documents.size()-1);
    while(replacement_index<models().documents.size() && !visible(models().documents[replacement_index]))
        ++replacement_index;
    if(replacement_index==models().documents.size()) {
        const auto visible_state=std::ranges::find_if(models().documents,visible);
        if(visible_state==models().documents.end()) {
            // Closing the final document also releases its hidden import data.
            if(release)for(auto& state:models().documents)release(std::move(state));
            models().documents.clear();active_document_id_.clear();displayed_document_id_.clear();
            drawing_edited_sources().clear();return true;
        }
        replacement_index=static_cast<std::size_t>(std::distance(models().documents.begin(),visible_state));
    }
    const std::string replacement=id_of(models().documents[replacement_index]);
    if (removed_displayed) {
        const auto* active=removed_active ? nullptr : find(active_document_id_);
        if (!active || !visible(*active)) active_document_id_=replacement;
        displayed_document_id_=active_document_id_;
    }
    if (removed_active) {
        active_document_id_ = removed_displayed ? replacement
            : find(displayed_document_id_) != nullptr ? displayed_document_id_ : replacement;
    }
    return true;
}

bool Workspace::part_read_only(const std::string& id) const {
    if(!part_write_error)return false;
    const auto* state=find(id);
    if(!state||std::holds_alternative<DrawingState>(*state))return false;
    return std::visit([&](const auto& model){
        return !model.path.empty()&&!part_write_error(model.path).empty();
    },*state);
}

void Workspace::require_part_write(const std::string& id,const std::filesystem::path& target) const {
    if(!part_write_error)return;
    const auto check=[&](const auto& file) {
        if(!file.empty())if(auto reason=part_write_error(file);!reason.empty())throw std::invalid_argument(reason);
    };
    if(const auto* part=open_part(id))check(part->path);
    else if(const auto* assembly=open_assembly(id))check(assembly->path);
    check(target);
}

std::size_t Workspace::size() const { return models().documents.size(); }

DocumentState* Workspace::find(const std::string& document_id) {
    auto* found=const_cast<DocumentState*>(std::as_const(*this).find(document_id));
    if(!found)return nullptr;
    if(auto* part=std::get_if<PartState>(found)) {
        part->session.commit_interceptor=[this,id=document_id](auto& next,auto& calculated){require_part_write(id);return commit_family_part(*this,id,next,calculated);};
        part->session.metadata_commit_interceptor=[this,id=document_id](auto& next){require_part_write(id);return commit_family_part_metadata(*this,id,next);};
    }
    else if(auto* assembly=std::get_if<AssemblyState>(found))assembly->session.commit_interceptor=[this,id=document_id](auto& next){require_part_write(id);return commit_family_assembly(*this,id,next);};
    return found;
}

const DocumentState* Workspace::find(const std::string& document_id) const {
    const auto& items=models().documents;
    // Thousands of hidden STEP sources are looked up repeatedly while
    // publishing, checking dirty state and saving. Keep only a slot hint,
    // never a pointer into a session. Validate the complete ID on every hit,
    // including after close, reorder, undo or switching workspaces.
    if(items.size()>=128) {
        static thread_local std::array<std::size_t,32768> slots{};
        auto& slot=slots[std::hash<std::string>{}(document_id)%slots.size()];
        if(slot<items.size()&&id_of(items[slot])==document_id)return &items[slot];
        const auto found=std::find_if(items.begin(),items.end(),
            [&](const DocumentState& state){return id_of(state)==document_id;});
        if(found==items.end())return nullptr;
        slot=static_cast<std::size_t>(found-items.begin());
        return &*found;
    }
    const auto found=std::find_if(items.begin(),items.end(),
        [&](const DocumentState& state){return id_of(state)==document_id;});
    return found==items.end()?nullptr:&*found;
}

const std::string& Workspace::active_document_id() const {
    return active_document_id_;
}

const std::string& Workspace::displayed_document_id() const {
    return displayed_document_id_;
}

const std::string& Workspace::active_occurrence_path() const {return active_occurrence_path_;}

void Workspace::activate(const std::string& document_id) {
    if (find(document_id) == nullptr) {
        throw std::invalid_argument("Cannot activate a document outside the Workspace");
    }
    if(active_document_id_!=document_id)active_occurrence_path_.clear();
    active_document_id_ = document_id;
}

void Workspace::display_top_level(const std::string& document_id) {
    if (find(document_id) == nullptr) {
        throw std::invalid_argument("Cannot display a document outside the Workspace");
    }
    if(displayed_document_id_!=document_id||active_document_id_==document_id)active_occurrence_path_.clear();
    displayed_document_id_ = document_id;
}

PartState* Workspace::open_part(const std::string& document_id) {
    auto* state = find(document_id);
    return state == nullptr ? nullptr : std::get_if<PartState>(state);
}

const PartState* Workspace::open_part(const std::string& document_id) const {
    const auto* state = find(document_id);
    return state == nullptr ? nullptr : std::get_if<PartState>(state);
}

AssemblyState* Workspace::open_assembly(const std::string& document_id) {
    auto* state = find(document_id);
    return state == nullptr ? nullptr : std::get_if<AssemblyState>(state);
}

const AssemblyState* Workspace::open_assembly(const std::string& document_id) const {
    const auto* state = find(document_id);
    return state == nullptr ? nullptr : std::get_if<AssemblyState>(state);
}

DrawingState* Workspace::open_drawing(const std::string& document_id) {
    auto* state = find(document_id);
    return state == nullptr ? nullptr : std::get_if<DrawingState>(state);
}

const DrawingState* Workspace::open_drawing(const std::string& document_id) const {
    const auto* state = find(document_id);
    return state == nullptr ? nullptr : std::get_if<DrawingState>(state);
}

std::optional<std::string> Workspace::document_id_for_path(
    const std::filesystem::path& path) const {
    if (path.empty()) return std::nullopt;
    const auto normalized = std::filesystem::absolute(path).lexically_normal();
    for (const auto& state : models().documents) {
        const auto* candidate = std::visit([](const auto& document)
            -> const std::filesystem::path* { return &document.path; }, state);
        if (candidate->empty()) continue;
        if (std::filesystem::absolute(*candidate).lexically_normal() == normalized) return id_of(state);
        // Windows may reopen the same saved document with different letter
        // casing after configured filename normalization. Compare actual file
        // identity before trying to insert a duplicate document into Workspace.
        std::error_code error;
        if (std::filesystem::equivalent(*candidate, normalized, error) && !error) return id_of(state);
    }
    return std::nullopt;
}

void Workspace::refresh_source_geometry() {
    const bool profile=std::getenv("ZIMA_CPP_PROFILE_SOURCE_REFRESH")!=nullptr;
    const auto now=[profile]{return profile?std::chrono::steady_clock::now():std::chrono::steady_clock::time_point{};};
    const auto elapsed=[&](auto begin){return std::chrono::duration<double,std::milli>(now()-begin).count();};
    const auto started=now();
    double part_snapshot_ms=0,assembly_snapshot_ms=0;
    std::size_t part_visits=0,assembly_rebuilds=0;
    // Refresh does not add/remove open documents. Resolve each identity once,
    // including misses, while preserving find()'s session interceptor setup.
    std::unordered_map<std::string,DocumentState*> open_sources;
    const auto lookup=[&](const std::string& id) {
        auto [entry,inserted]=open_sources.try_emplace(id,nullptr);
        if(inserted)entry->second=find(id);
        return entry->second;
    };
    const auto lookup_part=[&](const std::string& id){auto* state=lookup(id);return state?std::get_if<PartState>(state):nullptr;};
    const auto lookup_assembly=[&](const std::string& id){auto* state=lookup(id);return state?std::get_if<AssemblyState>(state):nullptr;};
    std::set<std::string> visiting;
    // An open source is also a workspace root. Its completed traversal is
    // valid throughout this call, independently of tab/insertion order.
    std::set<std::string> refreshed_open_documents;
    std::map<std::string,zima::kernel::BodySnapshot> assembly_sources;
    struct RefreshedAssembly {
        zima::kernel::BodySnapshot body;
        std::vector<zima::assembly::OccurrenceSnapshot> occurrences;
        std::string name;
        std::optional<double> mass_kg;
        double mass_volume_mm3{};
    };
    // Only fully processed sources are reusable, and only within this call.
    // Keep cycle detection independent from completed-source reuse.
    std::map<NativeSourceKey,RefreshedAssembly> refreshed_assemblies;
    std::unordered_map<const PartState*,kernel::Appearance> refreshed_appearances;
    // Repeated occurrences and Family variants may share a file, but never
    // their identity or geometry. Recheck the file on every new refresh.
    struct FileState {
        bool regular{};
        std::optional<std::filesystem::file_time_type> modified;
    };
    std::unordered_map<std::filesystem::path,FileState> files;
    const auto file_state=[&](const std::filesystem::path& path)->FileState& {
        auto [it,inserted]=files.try_emplace(path);
        if(inserted)it->second.regular=!path.empty()&&std::filesystem::is_regular_file(path);
        return it->second;
    };
    const auto modified_time=[&](const std::filesystem::path& path) {
        auto& value=file_state(path).modified;
        if(!value)value=std::filesystem::last_write_time(path);
        return *value;
    };
    const auto publish_source_refresh=[](assembly::AssemblySession& session,
            assembly::AssemblyDocument document) {
        const auto& before=session.document();
        // This traversal edits only component dependency snapshots/metadata.
        // Authoring, placement, Family, Undo and other session updates keep
        // their ordinary generation invalidation. Do not compare mesh samples.
        const bool same=before.occurrence_snapshot()==document.occurrence_snapshot()&&
            std::ranges::equal(before.components,document.components,[](const auto& a,const auto& b){
                return a.occurrence_id==b.occurrence_id&&a.calculated_source.shares_with(b.calculated_source);
            });
        session.update_source_geometry(std::move(document),same);
    };
    const auto retain_matching_analysis=[](kernel::BodySnapshot source,
            const kernel::BodySnapshot& previous) {
        if(source->physical_properties_current||!previous->physical_properties_current||
                source->source_fingerprint!=previous->source_fingerprint)return source;
        auto value=source.get();
        value.volume=previous->volume;value.surface_area=previous->surface_area;
        value.volume_integrals=previous->volume_integrals;
        value.surface_centroid=previous->surface_centroid;
        value.solid_present=previous->solid_present;
        value.physical_properties_current=true;
        return kernel::BodySnapshot{std::move(value)};
    };
    const auto refresh=[&](const auto& self,zima::assembly::AssemblyDocument& document,
            const std::filesystem::path& owner_file)->bool {
        if (!visiting.insert(document.document_id).second)
            throw std::runtime_error("Cyclic Assembly source dependency");
        bool changed=false;
        for (auto& component:document.components) {
            // Assembly-owned operations keep their calculated result until the
            // user explicitly regenerates that operation.
            auto file=component.source_path;
            if(file.is_relative())file=owner_file.parent_path()/file;
            if(!file.empty())file=std::filesystem::absolute(file).lexically_normal();
            const NativeSourceKey source_key{file,component.source_document_id};
            const auto parent_id=component.source_document_id.substr(0,component.source_document_id.find(":family:"));
            if(document.owns_component_result(component.occurrence_id)) {
                const auto* source_part = lookup_part(component.source_document_id);
                const auto* source_assembly = lookup_assembly(component.source_document_id);
                const auto* name = source_part ? &source_part->session.document().name :
                    source_assembly ? &source_assembly->session.document().name : nullptr;
                if (name && component.source_name != *name) { component.source_name = *name; changed = true; }
                const bool missing=!component.derived_copy && !lookup_part(component.source_document_id) && !lookup_assembly(component.source_document_id) &&
                    !lookup_part(parent_id) && !lookup_assembly(parent_id) && !file_state(file).regular;
                if(component.source_missing!=missing){component.source_missing=missing;changed=true;}
                continue;
            }
            if (component.source_kind==zima::assembly::ComponentSourceKind::Part) {
                const auto* part=lookup_part(component.source_document_id);
                const auto* parent=parent_id==component.source_document_id?part:lookup_part(parent_id);
                if(part)models().parts.erase(source_key);
                if(!part && (parent || file_state(file).regular)) {
                    const auto generation=parent?std::optional{parent->session.data_generation()}:std::nullopt;
                    const auto modified=parent?std::filesystem::file_time_type{}:modified_time(file);
                    auto cached=models().parts.find(source_key);
                    if(cached==models().parts.end()||cached->second.modified!=modified||cached->second.source_generation!=generation) {
                        auto reads=std::make_shared<zima::document::NativeReadCapture>();
                        zima::document::NativeReadCapture::Scope capture(*reads);
                        std::vector<zima::kernel::BodyResult> boundaries;
                        auto source=read_family_part(this,file,component.source_document_id,boundaries);
                        cached=models().parts.insert_or_assign(source_key,NativePartCache{modified,generation,
                            PartState{zima::document::DocumentSession(std::move(source),std::move(boundaries)),file},std::move(reads)}).first;
                    }
                    part=&cached->second.part;
                }
                if(!part)zima::document::NativeReadCapture::observe(file);
                if(component.source_missing!=(part==nullptr)){component.source_missing=part==nullptr;changed=true;}
                if (part) {
                    if (component.source_name != part->session.document().name) {
                        component.source_name = part->session.document().name; changed = true;
                    }
                    if(part->session.document().document_id!=component.source_document_id)
                        throw std::runtime_error("Part source document identity mismatch");
                    const auto snapshot_started=now();
                    const auto source=retain_matching_analysis(
                        part_snapshot(*part),component.calculated_source);
                    part_snapshot_ms+=elapsed(snapshot_started);++part_visits;
                    const bool geometry_changed=!source.shares_with(component.calculated_source);
                    if (geometry_changed) {
                        component.calculated_source=source;
                        changed=true;
                    }
                    if(geometry_changed||component.source_appearance_generation!=part->session.data_generation()) {
                        component.body_color=part->session.document().body_color;
                        component.face_colors=part->session.document().face_colors;
                        auto [appearance,inserted]=refreshed_appearances.try_emplace(part);
                        if(inserted)appearance->second=part_appearance(part->session.document());
                        component.appearance=appearance->second;
                        assembly::capture_part_mass(component,part->session.document());
                        assembly::capture_gear_source(component,part->session.document());
                        component.source_appearance_generation=part->session.data_generation();
                        changed=true;
                    }
                }
                continue;
            }
            if (component.source_kind!=zima::assembly::ComponentSourceKind::Assembly) continue;
            if(visiting.contains(component.source_document_id))
                throw std::runtime_error("Cyclic Assembly source dependency");
            auto* open_source=lookup_assembly(component.source_document_id);
            const NativeSourceKey refreshed_key{open_source?open_source->path:file,component.source_document_id};
            if(const auto cached=refreshed_assemblies.find(refreshed_key);cached!=refreshed_assemblies.end()) {
                const auto& source=cached->second;
                if(component.source_missing){component.source_missing=false;changed=true;}
                if(component.source_name!=source.name){component.source_name=source.name;changed=true;}
                if(!component.calculated_source.shares_with(source.body)) {
                    component.calculated_source=source.body;
                    component.nested_snapshot=source.occurrences;
                    changed=true;
                }
                if(component.density_kg_mm3||component.nested_mass_kg!=source.mass_kg||component.mass_volume_mm3!=source.mass_volume_mm3) {
                    component.density_kg_mm3.reset();component.nested_mass_kg=source.mass_kg;
                    component.mass_volume_mm3=source.mass_volume_mm3;changed=true;
                }
                continue;
            }
            zima::assembly::AssemblyDocument nested;
            std::string source_stamp="assembly-display:"+component.source_document_id+":";
            if(auto* open=open_source) {
                nested=open->session.document();
                file=open->path;
                if(!refreshed_open_documents.contains(nested.document_id)) {
                    if(self(self,nested,file))publish_source_refresh(open->session,nested);
                    refreshed_open_documents.insert(nested.document_id);
                }
                // Source display/analysis refresh is deliberately not an Undo
                // revision. Include its generation after the recursive update
                // so a parent cannot reuse physical analysis from older child
                // geometry under the same authored Assembly revision.
                if(const auto& checkpoint=open->native_source_checkpoint;checkpoint &&
                        open->path==checkpoint->path && open->session.source_geometry_generation()==checkpoint->generation) {
                    // Opening a hydrated source does not change its inputs.
                    // Its initial session generation is zero. Appearance-only
                    // child metadata refresh does not change those geometry
                    // inputs; authored or descendant geometry changes do.
                    source_stamp+="file:"+std::to_string(checkpoint->modified.time_since_epoch().count());
                } else source_stamp+="open:"+std::to_string(open->session.revision())+
                    ":generation:"+std::to_string(open->session.source_geometry_generation());
            } else {
                const auto* parent=lookup_assembly(parent_id);
                if(!parent&&!file_state(file).regular) {
                    zima::document::NativeReadCapture::observe(file);
                    if(!component.source_missing){component.source_missing=true;changed=true;}
                    continue;
                }
                const auto generation=parent?std::optional{parent->session.data_generation()}:std::nullopt;
                const auto modified=parent?std::filesystem::file_time_type{}:modified_time(file);
                auto cached=models().assemblies.find(source_key);
                if(cached==models().assemblies.end()||cached->second.modified!=modified||cached->second.source_generation!=generation) {
                    auto reads=std::make_shared<zima::document::NativeReadCapture>();
                    zima::document::NativeReadCapture::Scope capture(*reads);
                    // This traversal resolves every child through the shared
                    // per-source cache below. Recursive hydration here would
                    // read the descendants once, then read them again in self().
                    auto loaded=read_family_assembly(this,file,component.source_document_id,false);
                    cached=models().assemblies.insert_or_assign(source_key,
                        NativeAssemblyCache{modified,generation,std::move(loaded),{},{},std::move(reads)}).first;
                }
                source_stamp+=generation?"parent:"+std::to_string(*generation):"file:"+std::to_string(modified.time_since_epoch().count());
                nested=cached->second.document;
                if(self(self,nested,file))cached->second.document=nested;
            }
            if(nested.document_id!=component.source_document_id)
                throw std::runtime_error("Assembly source document identity mismatch");
            if(component.source_missing){component.source_missing=false;changed=true;}
            const auto occurrences=nested.occurrence_snapshot();
            const auto matches=[&](const kernel::BodySnapshot& body,const auto& hierarchy) {
                const auto& data=body.scene_independent_data();
                if(data.source_fingerprint!=source_stamp||hierarchy!=occurrences||
                        data.body_outputs.size()!=nested.components.size())return false;
                for(const auto& child:nested.components) {
                    const auto found=data.body_outputs.find(child.occurrence_id);
                    if(found==data.body_outputs.end()||!found->second.shares_with(child.calculated_source))return false;
                }
                return true;
            };
            bool same=matches(component.calculated_source,component.nested_snapshot);
            auto closed=models().assemblies.end();
            if(!open_source)closed=models().assemblies.find(source_key);
            if(profile&&!same&&closed!=models().assemblies.end()) {
                std::size_t changed_children{};
                if(closed->second.source_geometry)for(const auto& child:nested.components) {
                    const auto& outputs=closed->second.source_geometry->scene_independent_data().body_outputs;
                    const auto old=outputs.find(child.occurrence_id);
                    if(old==outputs.end()||!old->second.shares_with(child.calculated_source))++changed_children;
                }
                std::fprintf(stderr,"Source checkpoint id=%s cached=%d stamp=%d hierarchy=%d changed_children=%zu\n",
                    component.source_document_id.c_str(),closed->second.source_geometry.has_value(),
                    closed->second.source_geometry&&closed->second.source_geometry->scene_independent_data().source_fingerprint==source_stamp,
                    closed->second.source_occurrences==occurrences,changed_children);
            }
            if(!same&&closed!=models().assemblies.end()&&closed->second.source_geometry&&
                    matches(*closed->second.source_geometry,closed->second.source_occurrences)) {
                component.calculated_source=*closed->second.source_geometry;
                component.nested_snapshot=occurrences;
                changed=true;same=true;
            }
            if (component.source_name != nested.name) { component.source_name = nested.name; changed = true; }
            const auto sharing_key=source_stamp+":"+document::path_to_utf8(file);
            if(const auto shared=assembly_sources.find(sharing_key);shared!=assembly_sources.end()) {
                if(!component.calculated_source.shares_with(shared->second)) {
                    component.calculated_source=shared->second;
                    component.nested_snapshot=nested.occurrence_snapshot();
                    changed=true;
                }
            } else {
                if(!same) {
                    const auto snapshot_started=now();
                    const auto source=zima::assembly::AssemblyDocument::create_assembly_occurrence(
                        component.name,component.source_document_id,file,nested,source_stamp,true);
                    // A closed Assembly's file stamp does not change when an
                    // open descendant Part changes. This newly built snapshot
                    // derives physical-data validity from its actual children;
                    // the old source fingerprint cannot validate their analysis.
                    component.calculated_source=source.calculated_source;
                    component.nested_snapshot=source.nested_snapshot;
                    assembly_snapshot_ms+=elapsed(snapshot_started);++assembly_rebuilds;
                    changed=true;
                }
                assembly_sources.emplace(sharing_key,component.calculated_source);
            }
            // Preserve the checkpoint through edits in an open descendant.
            // Replacing it with every temporary child publication would lose
            // the original packet that a later Discard can prove current.
            // A changed native file replaces the cache entry above; changed
            // child inputs still have to pass the complete matches() proof.
            if(closed!=models().assemblies.end()&&!closed->second.source_geometry) {
                closed->second.source_geometry=component.calculated_source;
                closed->second.source_occurrences=component.nested_snapshot;
            }
            // Current source geometry and its physical metadata form one
            // display snapshot. Updating this data is not relation evaluation
            // or regeneration of Assembly-owned operations (skipped above).
            const auto previous_density=component.density_kg_mm3,previous_mass=component.nested_mass_kg;
            const double previous_volume=component.mass_volume_mm3;
            zima::assembly::capture_nested_mass(component,nested);
            changed=changed||component.density_kg_mm3!=previous_density||component.nested_mass_kg!=previous_mass||component.mass_volume_mm3!=previous_volume;
            refreshed_assemblies.emplace(refreshed_key,RefreshedAssembly{
                component.calculated_source,component.nested_snapshot,nested.name,component.nested_mass_kg,component.mass_volume_mm3});
        }
        // A reference-only feature does not own historical Part material.
        // Its saved input boundary must share the same current source as the
        // ordinary occurrence, including after native hydration. Keep actual
        // Assembly-owned results and their calculation inputs until explicit
        // regeneration, and never insert an occurrence absent at the boundary.
        if(!document.cuts.empty())for(const auto& component:document.components) {
            if(document.owns_component_result(component.occurrence_id))continue;
            for(auto& cut:document.cuts) {
                const auto input=cut.input_component_bodies.find(component.occurrence_id);
                if(input!=cut.input_component_bodies.end()&&
                        !input->second.shares_with(component.calculated_source)) {
                    input->second=component.calculated_source;
                    changed=true;
                }
            }
        }
        visiting.erase(document.document_id);
        return changed;
    };
    for(auto& state:models().documents)if(auto* assembly=std::get_if<AssemblyState>(&state)) {
        const auto id=assembly->session.document().document_id;
        if(refreshed_open_documents.contains(id))continue;
        auto document=assembly->session.document();
        if(refresh(refresh,document,assembly->path))
            publish_source_refresh(assembly->session,std::move(document));
        refreshed_open_documents.insert(id);
    }
    if(profile)std::fprintf(stderr,
        "Source refresh total=%.3f ms Part snapshots=%.3f ms visits=%zu Assembly snapshots=%.3f ms rebuilds=%zu\n",
        elapsed(started),part_snapshot_ms,part_visits,assembly_snapshot_ms,assembly_rebuilds);
}

zima::kernel::ViewerMesh Workspace::authoritative_viewer_mesh(
    const std::string& document_id) const {
    if (const auto* part = open_part(document_id)) {
        if (part->session.calculated_boundaries().empty()) {
            if(part->session.document().kernel_operations().empty())return part_result(*part).mesh;
            throw std::runtime_error("Open Part has no calculated body");
        }
        return part_result(*part).mesh;
    }
    if (const auto* assembly = open_assembly(document_id))
        return assembly->session.document().build_scene();
    throw std::invalid_argument("Drawing source must be an open Part or Assembly");
}

const std::vector<DocumentState>& Workspace::documents() const { return models().documents; }
std::vector<DocumentState>& Workspace::documents() { return models().documents; }

std::optional<OccurrenceAddress> Workspace::resolve_occurrence(
    const std::string& top_assembly_document_id,
    const zima::assembly::InstancePath& instance_path) const {
    const auto* top = open_assembly(top_assembly_document_id);
    if (top == nullptr) return std::nullopt;
    return resolve_document_occurrence(top->session.document(), instance_path);
}

std::optional<OccurrenceAddress> resolve_document_occurrence(
    const assembly::AssemblyDocument& top, const assembly::InstancePath& instance_path,
    const assembly::AssemblyDocument* source_override) {
    const auto chain = persisted_occurrence_chain(top, instance_path, source_override);
    if (!chain) return std::nullopt;
    const auto& occurrence = chain->back();
    std::string owner_id=top.document_id;
    // A virtual Pattern instance is owned by the surrounding real Assembly.
    for(std::size_t i=chain->size()-1;i>0;--i)if((*chain)[i-1].source_kind==assembly::ComponentSourceKind::Assembly) {
        owner_id=(*chain)[i-1].source_document_id;break;
    }
    return OccurrenceAddress{owner_id, occurrence.occurrence_id,
        occurrence.source_document_id, occurrence.source_kind, instance_path,occurrence.skeleton};
}

std::optional<kernel::Appearance> Workspace::occurrence_appearance(
    const std::string& top_id, const assembly::InstancePath& path) const {
    const auto* top = open_assembly(top_id);
    if (!top || path.occurrence_ids.empty()) return std::nullopt;
    // Pattern and Mirror display paths identify virtual derived occurrences,
    // not source documents that can be traversed like nested Assemblies. Use
    // the same persisted source-path resolution as activation so every copy
    // inherits the current source Part appearance without regenerating either
    // its geometry or the owning Assembly.
    try {
        const auto source_path = derived_source_path(top_id, path);
        if (source_path != path) return occurrence_appearance(top_id, source_path);
    } catch (const std::invalid_argument&) {
        // Preserve the read-only query contract for stale/invalid scene paths.
        return std::nullopt;
    }
    const auto* source = &top->session.document();
    auto owner_file = top->path;
    for (std::size_t i = 0; i < path.occurrence_ids.size(); ++i) {
        const auto* component = source->find_occurrence(path.occurrence_ids[i]);
        if (!component) return std::nullopt;
        if (i + 1 == path.occurrence_ids.size())
            return workspace::occurrence_appearance(*this, *component);
        if (component->source_kind != assembly::ComponentSourceKind::Assembly)
            return std::nullopt;
        auto file = component->source_path;
        if (file.is_relative()) file = owner_file.parent_path() / file;
        if (!file.empty()) file = std::filesystem::absolute(file).lexically_normal();
        if (const auto* open = open_assembly(component->source_document_id)) {
            source = &open->session.document();
            owner_file = open->path.empty() ? file : open->path;
        } else {
            const auto cached = models().assemblies.find({file, component->source_document_id});
            if (cached == models().assemblies.end()) return std::nullopt;
            source = &cached->second.document;
            owner_file = file;
        }
    }
    return std::nullopt;
}

std::optional<kernel::ModelEnvelope> Workspace::occurrence_appearance_frame(
    const std::string& top_id,const assembly::InstancePath& path) const {
    const auto* top=open_assembly(top_id);
    if(!top||path.occurrence_ids.empty())return std::nullopt;
    // Structural virtual occurrences do not carry the copy transform: it is
    // baked into their material packet. Compose the persisted native Pattern
    // and Mirror definitions here, using the same exact rigid-copy equations.
    // This also supports existing saved packets without annotation frames.
    const auto resolve=[&](auto&& self,const assembly::AssemblyDocument& doc,
        const std::filesystem::path& owner_file,const std::string& id,
        std::size_t next,unsigned depth)->std::optional<kernel::ModelEnvelope> {
        if(depth>256)return std::nullopt;
        const auto* item=doc.find_occurrence(id);if(!item)return std::nullopt;
        std::optional<kernel::ModelEnvelope> frame;
        if(item->derived_copy) {
            const auto& copy=*item->derived_copy;
            std::optional<kernel::PatternRequest> pattern;
            unsigned index{};
            if(copy.pattern) {
                if(next>=path.occurrence_ids.size())return std::nullopt;
                pattern=kernel::validated_pattern(*copy.pattern);
                for(index=1;index<pattern->count;++index)
                    if(kernel::pattern_copy_id(*pattern,index)==path.occurrence_ids[next])break;
                if(index==pattern->count||!kernel::pattern_copy_enabled(*pattern,index))return std::nullopt;
                ++next;
            }
            auto source=document::primary_derived_copy_source(copy);
            if(copy.source_ids.size()>1) {
                if(next>=path.occurrence_ids.size())return std::nullopt;
                source=path.occurrence_ids[next++];
                if(std::ranges::find(copy.source_ids,source)==copy.source_ids.end())return std::nullopt;
            }
            frame=self(self,doc,owner_file,source,next,depth+1);
            if(!frame)return std::nullopt;
            if(pattern) {
                frame->origin=kernel::pattern_point(frame->origin,*pattern,index);
                for(auto& axis:frame->axes)axis=kernel::pattern_vector(axis,*pattern,index);
            } else {
                const auto plane=kernel::normalized_mirror_plane(copy.resolved_plane);
                frame->origin=kernel::mirrored_point(frame->origin,plane);
                for(auto& axis:frame->axes)axis=kernel::mirrored_vector(axis,plane);
            }
        } else if(item->source_kind==assembly::ComponentSourceKind::Assembly&&next<path.occurrence_ids.size()) {
            auto file=item->source_path;
            if(file.is_relative())file=owner_file.parent_path()/file;
            if(!file.empty())file=std::filesystem::absolute(file).lexically_normal();
            if(const auto* opened=open_assembly(item->source_document_id))
                frame=self(self,opened->session.document(),opened->path.empty()?file:opened->path,
                    path.occurrence_ids[next],next+1,depth+1);
            else if(const auto cached=models().assemblies.find({file,item->source_document_id});cached!=models().assemblies.end())
                frame=self(self,cached->second.document,file,path.occurrence_ids[next],next+1,depth+1);
        } else if(next==path.occurrence_ids.size())frame=kernel::ModelEnvelope{};
        if(!frame)return std::nullopt;
        const auto& p=item->placement;
        return kernel::composed_annotation_frame(kernel::annotation_frame(
            {p.x,p.y,p.z},{p.rotation_x,p.rotation_y,p.rotation_z}),*frame);
    };
    try {return resolve(resolve,top->session.document(),top->path,path.occurrence_ids.front(),1,0);}
    catch(const std::invalid_argument&) {return std::nullopt;}
}

std::optional<std::filesystem::path> Workspace::occurrence_source_file(
    const std::string& top_id, const zima::assembly::InstancePath& requested) const {
    const auto* top = open_assembly(top_id);
    if (!top || requested.occurrence_ids.empty()) return std::nullopt;
    const auto path = derived_source_path(top_id, requested);
    const auto* document = &top->session.document();
    auto owner_file = top->path;
    std::optional<zima::assembly::AssemblyDocument> loaded;
    for (std::size_t i = 0; i < path.occurrence_ids.size(); ++i) {
        const auto* occurrence = document->find_occurrence(path.occurrence_ids[i]);
        if (!occurrence || occurrence->source_path.empty()) return std::nullopt;
        auto source_file = occurrence->source_path;
        const auto source_id = occurrence->source_document_id;
        if (source_file.is_relative()) source_file = owner_file.parent_path() / source_file;
        source_file = source_file.lexically_normal();
        if (i + 1 == path.occurrence_ids.size()) return source_file;
        if (occurrence->source_kind != zima::assembly::ComponentSourceKind::Assembly)
            return std::nullopt;
        if (const auto* open = open_assembly(source_id)) {
            document = &open->session.document();
            owner_file = open->path.empty() ? source_file : open->path;
        } else {
            loaded = read_family_assembly(this,source_file,source_id,false);
            if (loaded->document_id != source_id) return std::nullopt;
            document = &*loaded;
            owner_file = source_file;
        }
    }
    return std::nullopt;
}

zima::assembly::InstancePath Workspace::derived_source_path(
    const std::string& top_id,const zima::assembly::InstancePath& path) const {
    const auto* top=open_assembly(top_id);if(!top)return path;
    // Read just the requested branch. Materializing occurrence_snapshot() here
    // copied every nested sibling for every appearance/reference lookup.
    // The root component already owns the same derived source and child data.
    const std::vector<assembly::OccurrenceSnapshot>* siblings=nullptr;
    auto result=path;
    for(std::size_t position=0;position<result.occurrence_ids.size();++position) {
        auto& id=result.occurrence_ids[position];
        std::unordered_set<std::string> visited;
        const std::vector<assembly::OccurrenceSnapshot>* children=nullptr;
        for(;;) {
            if(!visited.insert(id).second)throw std::invalid_argument("Cyclic derived occurrence");
            std::string source_id;
            bool pattern_group=false;
            bool multiple_sources=false;
            if(position==0) {
                const auto* component=top->session.document().find_occurrence(id);
                if(!component)throw std::invalid_argument("Derived occurrence source is missing");
                children=&component->nested_snapshot;
                if(component->derived_copy) {
                    source_id=document::primary_derived_copy_source(*component->derived_copy);
                    pattern_group=component->derived_copy->pattern.has_value();
                    multiple_sources=component->derived_copy->source_ids.size()>1;
                }
            } else {
                const auto found=std::find_if(siblings->begin(),siblings->end(),[&](const auto& c){return c.occurrence_id==id;});
                if(found==siblings->end())throw std::invalid_argument("Derived occurrence source is missing");
                children=&found->children;
                source_id=found->derived_source_id;
                pattern_group=found->pattern_group;
                // A calculated multi-source group owns its document identity;
                // a single-source copy retains the source document identity.
                multiple_sources=found->source_kind==assembly::ComponentSourceKind::Pattern&&
                    found->source_document_id==found->occurrence_id;
            }
            if(source_id.empty())break;
            auto next=position+1;
            const auto* source_children=children;
            if(pattern_group&&next<result.occurrence_ids.size()) {
                const auto copy=std::ranges::find(*children,result.occurrence_ids[next],
                    &assembly::OccurrenceSnapshot::occurrence_id);
                if(copy!=children->end()) {source_children=&copy->children;++next;}
            }
            // Multi-source copies retain an explicit source occurrence below
            // the virtual Pattern instance (or directly below a Mirror).
            // Follow that branch before removing the copy wrappers. Choosing
            // only the primary source loses both its wrapper and every other
            // source's appearance/activation identity.
            if(multiple_sources&&next<result.occurrence_ids.size()) {
                const auto selected=std::ranges::find(*source_children,result.occurrence_ids[next],
                    &assembly::OccurrenceSnapshot::occurrence_id);
                if(selected==source_children->end())
                    throw std::invalid_argument("Derived occurrence source is missing");
                source_id=selected->occurrence_id;++next;
            }
            id=std::move(source_id);
            result.occurrence_ids.erase(
                result.occurrence_ids.begin()+static_cast<std::ptrdiff_t>(position+1),
                result.occurrence_ids.begin()+static_cast<std::ptrdiff_t>(next));
        }
        siblings=children;
    }
    return result;
}

std::optional<OccurrenceAddress> Workspace::activate_occurrence(
    const std::string& top_assembly_document_id,
    const zima::assembly::InstancePath& instance_path) {
    if (open_assembly(top_assembly_document_id) == nullptr) {
        throw std::invalid_argument(
            "Occurrence activation requires an open top-level Assembly");
    }
    auto address = resolve_occurrence(top_assembly_document_id, derived_source_path(top_assembly_document_id,instance_path));
    if (!address || find(address->source_document_id) == nullptr) return std::nullopt;
    display_top_level(top_assembly_document_id);
    activate(address->source_document_id);
    active_occurrence_path_=address->instance_path.encoded();
    return address;
}

std::vector<kernel::KernelRigidPlacement> Workspace::occurrence_placements(
        const std::string& top_id,const assembly::InstancePath& path) const {
    const auto* top=open_assembly(top_id);
    const auto chain=top?persisted_occurrence_chain(top->session.document(),path):std::nullopt;
    if(!chain)throw std::invalid_argument("Occurrence point transform requires an exact path");
    std::vector<kernel::KernelRigidPlacement> result;
    for(const auto& item:*chain) {
        if(item.suppressed)throw std::invalid_argument("The original extrusion target is unavailable.");
        const auto& p=item.placement;result.push_back({{p.x,p.y,p.z},{p.rotation_x,p.rotation_y,p.rotation_z}});
    }
    return result;
}

zima::kernel::Vec3 Workspace::occurrence_point_to_scene(
    const std::string& top_assembly_document_id,
    const zima::assembly::InstancePath& instance_path,
    const zima::kernel::Vec3& local_point) const {
    const auto* top = open_assembly(top_assembly_document_id);
    const auto chain = top == nullptr ? std::nullopt
        : persisted_occurrence_chain(top->session.document(), instance_path);
    if (!chain) {
        throw std::invalid_argument("Occurrence point transform requires an exact path");
    }
    auto result = local_point;
    for (auto occurrence = chain->rbegin(); occurrence != chain->rend(); ++occurrence) {
        result = apply_placement(result, occurrence->placement, true);
    }
    return result;
}

zima::kernel::Vec3 Workspace::occurrence_point_from_scene(
    const std::string& top_assembly_document_id,
    const zima::assembly::InstancePath& instance_path,
    const zima::kernel::Vec3& scene_point) const {
    const auto* top = open_assembly(top_assembly_document_id);
    const auto chain = top == nullptr ? std::nullopt
        : persisted_occurrence_chain(top->session.document(), instance_path);
    if (!chain) {
        throw std::invalid_argument("Occurrence point transform requires an exact path");
    }
    auto result = scene_point;
    for (const auto& occurrence : *chain) {
        result = remove_placement(result, occurrence.placement, true);
    }
    return result;
}

zima::kernel::Vec3 Workspace::occurrence_direction_to_scene(
    const std::string& top_assembly_document_id,
    const zima::assembly::InstancePath& instance_path,
    const zima::kernel::Vec3& local_direction) const {
    const auto scene_origin = occurrence_point_to_scene(
        top_assembly_document_id, instance_path, {});
    const auto scene_endpoint = occurrence_point_to_scene(
        top_assembly_document_id, instance_path, local_direction);
    return {scene_endpoint.x - scene_origin.x, scene_endpoint.y - scene_origin.y,
            scene_endpoint.z - scene_origin.z};
}

zima::kernel::Vec3 Workspace::occurrence_direction_from_scene(
    const std::string& top_assembly_document_id,
    const zima::assembly::InstancePath& instance_path,
    const zima::kernel::Vec3& scene_direction) const {
    const auto local_origin = occurrence_point_from_scene(
        top_assembly_document_id, instance_path, {});
    const auto local_endpoint = occurrence_point_from_scene(
        top_assembly_document_id, instance_path, scene_direction);
    return {local_endpoint.x - local_origin.x, local_endpoint.y - local_origin.y,
            local_endpoint.z - local_origin.z};
}

zima::kernel::ViewerReferenceGeometry
Workspace::authoritative_external_reference_geometry(
    const std::string& top_assembly_document_id,
    const zima::assembly::InstancePath& dependent_instance_path,
    const std::string& source_document_id) const {
    return context_original_reference_geometry(*this,top_assembly_document_id,
        dependent_instance_path,source_document_id);
}

bool Workspace::refresh_context_external_references(
    zima::document::PartDocument& document) const {
    using Context = std::tuple<std::string, std::string, std::string>;
    std::set<Context> contexts;
    std::vector<std::pair<std::string*,zima::sketcher::Sketch>> owned;
    for(auto& container:document.history)
        zima::document::visit_feature_sketches(container,[&](auto& data,std::size_t) {
            owned.emplace_back(&data,zima::sketcher::Sketch::from_serialized(data));
        });
    std::vector<zima::sketcher::Sketch*> sketches;
    for(auto& sketch:document.sketches)sketches.push_back(&sketch);
    for(auto& entry:owned)sketches.push_back(&entry.second);
    for(auto& section:document.sections)sketches.push_back(&section.sketch);
    for (const auto* source : sketches) {
        const auto& sketch=*source;
        for (const auto& reference : sketch.external_references) {
            if (reference.context_assembly_document_id.empty()) continue;
            contexts.emplace(reference.context_assembly_document_id,
                reference.context_instance_path,
                reference.source_document_id);
        }
    }
    bool changed = false;
    std::unordered_set<zima::sketcher::Sketch*> changed_sketches;
    for (const auto& [assembly_id, dependent_path, source_document_id] : contexts) {
        zima::kernel::ViewerReferenceGeometry geometry;
        if (open_assembly(assembly_id) != nullptr) {
            geometry = authoritative_external_reference_geometry(
                assembly_id, zima::assembly::InstancePath::decode(dependent_path),
                source_document_id);
        }
        for (auto* target : sketches) {
            auto& sketch=*target;
            const bool owns_context = std::any_of(
                sketch.external_references.begin(),
                sketch.external_references.end(), [&](const auto& reference) {
                    return reference.context_assembly_document_id == assembly_id &&
                        reference.context_instance_path == dependent_path &&
                        reference.source_document_id == source_document_id;
                });
            kernel::ViewerReferenceGeometry body;
            if(owns_context&&std::ranges::any_of(sketch.external_references,[](const auto& r){return r.body_edge;})) {
                body=context_sketch_body_reference_geometry(*this,assembly_id,
                    assembly::InstancePath::decode(dependent_path),source_document_id);
                body=document.sketch_reference_geometry_for(sketch,std::move(body));
            }
            if (owns_context && sketch.refresh_external_references(
                    source_document_id, document.sketch_reference_geometry_for(sketch, geometry),false,&body)) {
                changed = true;
                changed_sketches.insert(&sketch);
            }
        }
    }
    for(auto& [data,sketch]:owned)if(changed_sketches.contains(&sketch))*data=sketch.serialized();
    return changed;
}

void Workspace::synchronize_external_sketch_dependencies() {
    reconcile_external_sketch_dependencies(*this);
}

zima::kernel::ViewerMesh Workspace::build_scene_with_part_override(
    const std::string& top_assembly_document_id,
    const zima::assembly::InstancePath& instance_path,
    zima::kernel::BodyResult calculated_source,SceneOverrideOffset* source_offset) const {
    const auto address = resolve_occurrence(top_assembly_document_id, instance_path);
    if (!address || address->source_kind != zima::assembly::ComponentSourceKind::Part) {
        throw std::invalid_argument("Part override requires an exact leaf Part occurrence");
    }
    const auto* top = open_assembly(top_assembly_document_id);
    const auto chain = top == nullptr ? std::nullopt
        : persisted_occurrence_chain(top->session.document(), instance_path);
    if (!chain) {
        throw std::runtime_error("Part override occurrence chain is unavailable");
    }
    for (auto iterator = chain->rbegin(); iterator != chain->rend(); ++iterator) {
        auto wrapper = zima::assembly::AssemblyDocument::create_default();
        auto occurrence = zima::assembly::AssemblyDocument::create_part_occurrence(
            "Part override", iterator->source_document_id, {},
            std::move(calculated_source));
        occurrence.occurrence_id = iterator->occurrence_id;
        occurrence.placement = iterator->placement;
        wrapper.components.push_back(std::move(occurrence));
        calculated_source = {};
        calculated_source.mesh = wrapper.build_scene();
    }
    const std::string target_path = instance_path.encoded();
    auto scene = open_assembly(top_assembly_document_id)->session.document().build_scene();
    std::vector<std::uint32_t> triangles;
    std::vector<zima::kernel::FaceReference> triangle_references;
    for (std::size_t triangle = 0;
         triangle < scene.triangle_references.size(); ++triangle) {
        if (scene.triangle_references[triangle].instance_path == target_path) continue;
        triangles.insert(triangles.end(), {
            scene.triangles[triangle * 3], scene.triangles[triangle * 3 + 1],
            scene.triangles[triangle * 3 + 2]});
        triangle_references.push_back(scene.triangle_references[triangle]);
    }
    scene.triangles = std::move(triangles);
    scene.triangle_references = std::move(triangle_references);
    std::erase_if(scene.edges, [&](const auto& edge) {
        return edge.reference.instance_path == target_path;
    });
    std::erase_if(scene.points, [&](const auto& point) {
        return point.reference.instance_path == target_path;
    });
    std::erase_if(scene.axes, [&](const auto& axis) {
        return axis.reference.instance_path == target_path;
    });
    std::erase_if(scene.dimensions, [&](const auto& dimension) {
        return dimension.reference.instance_path == target_path;
    });
    std::erase_if(scene.constraint_markers, [&](const auto& marker) {
        return marker.reference.instance_path == target_path;
    });
    auto& scene_references = scene.original_references;
    std::vector<std::uint32_t> reference_triangles;
    std::vector<zima::kernel::FaceReference> reference_faces;
    for (std::size_t triangle = 0;
         triangle < scene_references.triangle_references.size(); ++triangle) {
        if (scene_references.triangle_references[triangle].instance_path ==
            target_path) continue;
        reference_triangles.insert(reference_triangles.end(), {
            scene_references.triangles[triangle * 3],
            scene_references.triangles[triangle * 3 + 1],
            scene_references.triangles[triangle * 3 + 2]});
        reference_faces.push_back(scene_references.triangle_references[triangle]);
    }
    scene_references.triangles = std::move(reference_triangles);
    scene_references.triangle_references = std::move(reference_faces);
    std::erase_if(scene_references.edges, [&](const auto& edge) {
        return edge.reference.instance_path == target_path;
    });
    std::erase_if(scene_references.points, [&](const auto& point) {
        return point.reference.instance_path == target_path;
    });
    std::erase_if(scene_references.axes, [&](const auto& axis) {
        return axis.reference.instance_path == target_path;
    });
    const auto offset = static_cast<std::uint32_t>(scene.vertices.size());
    // Every wrapper appends its single Part before its own datum packet.
    // Thus the supplied mesh remains a prefix of the transformed replacement.
    const SceneOverrideOffset published_offset{scene.vertices.size(),scene.triangles.size()/3};
    scene.vertices.insert(scene.vertices.end(), calculated_source.mesh.vertices.begin(),
                          calculated_source.mesh.vertices.end());
    for (const auto index : calculated_source.mesh.triangles) {
        scene.triangles.push_back(offset + index);
    }
    scene.triangle_references.insert(scene.triangle_references.end(),
        calculated_source.mesh.triangle_references.begin(),
        calculated_source.mesh.triangle_references.end());
    scene.edges.insert(scene.edges.end(), calculated_source.mesh.edges.begin(),
                       calculated_source.mesh.edges.end());
    scene.points.insert(scene.points.end(), calculated_source.mesh.points.begin(),
                        calculated_source.mesh.points.end());
    scene.axes.insert(scene.axes.end(), calculated_source.mesh.axes.begin(),
                      calculated_source.mesh.axes.end());
    scene.dimensions.insert(scene.dimensions.end(),
        calculated_source.mesh.dimensions.begin(), calculated_source.mesh.dimensions.end());
    scene.constraint_markers.insert(scene.constraint_markers.end(),
        calculated_source.mesh.constraint_markers.begin(),
        calculated_source.mesh.constraint_markers.end());
    const auto& replacement_references = calculated_source.mesh.original_references;
    const auto reference_offset =
        static_cast<std::uint32_t>(scene_references.vertices.size());
    scene_references.vertices.insert(scene_references.vertices.end(),
        replacement_references.vertices.begin(), replacement_references.vertices.end());
    for (const auto index : replacement_references.triangles) {
        scene_references.triangles.push_back(reference_offset + index);
    }
    scene_references.triangle_references.insert(
        scene_references.triangle_references.end(),
        replacement_references.triangle_references.begin(),
        replacement_references.triangle_references.end());
    scene_references.edges.insert(scene_references.edges.end(),
        replacement_references.edges.begin(), replacement_references.edges.end());
    scene_references.points.insert(scene_references.points.end(),
        replacement_references.points.begin(), replacement_references.points.end());
    scene_references.axes.insert(scene_references.axes.end(),
        replacement_references.axes.begin(), replacement_references.axes.end());
    if(source_offset)*source_offset=published_offset;
    return scene;
}

zima::kernel::ViewerMesh build_scene_with_assembly_override(
    const Workspace& live,
    const std::string& top_assembly_document_id,
    const zima::assembly::InstancePath& instance_path,
    const zima::assembly::AssemblyDocument& calculated_source,
    const zima::kernel::ViewerMesh* display) {
    if (instance_path.occurrence_ids.empty()) {
        throw std::invalid_argument("Assembly override requires an exact instance path");
    }
    const auto rebuild = [&](const auto& self,
                             const zima::assembly::AssemblyDocument& owner,
                             std::size_t depth) -> zima::assembly::AssemblyDocument {
        auto result = owner;
        auto* occurrence = result.find_occurrence(
            instance_path.occurrence_ids[depth]);
        if (occurrence == nullptr || occurrence->source_kind !=
                zima::assembly::ComponentSourceKind::Assembly) {
            throw std::invalid_argument(
                "Assembly override path does not resolve to an Assembly occurrence");
        }
        zima::assembly::AssemblyDocument nested;
        if (depth + 1 == instance_path.occurrence_ids.size()) {
            if (occurrence->source_document_id != calculated_source.document_id) {
                throw std::invalid_argument(
                    "Assembly override source does not match the exact occurrence");
            }
            nested = calculated_source;
        } else {
            const auto* source = live.open_assembly(occurrence->source_document_id);
            if (source) nested = self(self, source->session.document(), depth + 1);
            else {
                // Activating a nested document does not open its intermediate
                // owners. Reuse their exact hydrated definitions, without
                // turning passive Assembly context into editing documents.
                auto prefix = instance_path;
                prefix.occurrence_ids.resize(depth + 1);
                const auto file = live.occurrence_source_file(top_assembly_document_id, prefix);
                if (!file || file->empty())
                    throw std::invalid_argument("The selected component has no available native source file.");
                if (const auto* cached = live.cached_assembly_source_document(
                        *file, occurrence->source_document_id))
                    nested = self(self, *cached, depth + 1);
                else {
                    const auto loaded = read_family_assembly(&live, *file, occurrence->source_document_id);
                    nested = self(self, loaded, depth + 1);
                }
            }
        }
        zima::kernel::BodyResult snapshot;
        snapshot.mesh = display && depth + 1 == instance_path.occurrence_ids.size()
            ? *display : nested.build_scene();
        for (const auto& child : nested.components)
            snapshot.body_outputs.emplace(child.occurrence_id, child.calculated_source);
        occurrence->calculated_source = std::move(snapshot);
        occurrence->nested_snapshot = nested.occurrence_snapshot();
        return result;
    };
    const auto* top = live.open_assembly(top_assembly_document_id);
    if (top == nullptr) {
        throw std::invalid_argument("Assembly override target must be open");
    }
    return rebuild(rebuild, top->session.document(), 0).build_scene();
}

zima::kernel::ViewerMesh Workspace::build_scene_with_assembly_override(
    const std::string& top, const zima::assembly::InstancePath& path,
    const zima::assembly::AssemblyDocument& source) const {
    return workspace::build_scene_with_assembly_override(*this, top, path, source);
}

std::string Workspace::insert_open_part(
    const std::string& assembly_document_id,
    const std::string& part_document_id,
    std::string occurrence_name) {
    auto* assembly = open_assembly(assembly_document_id);
    const auto* part = open_part(part_document_id);
    if (assembly == nullptr || part == nullptr) {
        throw std::invalid_argument("Insertion requires open Part and Assembly documents");
    }
    if (!part_source_is_insertable(*part)) {
        throw std::runtime_error("Open Part has no explicit calculated result");
    }
    auto next = assembly->session.document();
    auto occurrence = zima::assembly::AssemblyDocument::create_part_occurrence(
        std::move(occurrence_name), part_document_id, part->path,
        part_snapshot(*part));
    occurrence.source_name=part->session.document().name;
    assembly::capture_part_mass(occurrence,part->session.document());
    assembly::capture_gear_source(occurrence,part->session.document());
    occurrence.body_color = part->session.document().body_color;
    occurrence.appearance = part_appearance(part->session.document());
    occurrence.face_colors = part->session.document().face_colors;
    const std::string occurrence_id = occurrence.occurrence_id;
    next.insert_history_entry(assembly::AssemblyDocument::HistoryKind::Component,occurrence_id);
    if (assembly::is_skeleton(occurrence)) {
        // Keep the ordinary insertion's cursor advance, but put the new datum
        // before every authored entry. The same later rows stay deferred.
        auto& history = next.history_order;
        const auto inserted = std::ranges::find(history, occurrence_id, &assembly::AssemblyDocument::HistoryEntry::id);
        std::rotate(history.begin(), inserted, inserted + 1);
    }
    next.components.push_back(std::move(occurrence));
    zima::assembly::validate_scene_input(next);
    assembly->session.commit(std::move(next));
    return occurrence_id;
}

bool Workspace::assembly_reaches(
    const std::string& start_document_id,
    const std::string& target_document_id) const {
    std::unordered_set<std::string> visited;
    const std::function<bool(const std::string&)> reaches =
        [&](const std::string& current_id) {
            if (current_id == target_document_id) return true;
            if (!visited.insert(current_id).second) return false;
            const auto* assembly = open_assembly(current_id);
            if (assembly == nullptr) return false;
            for (const auto& occurrence : assembly->session.document().components) {
                if (occurrence.source_kind ==
                        zima::assembly::ComponentSourceKind::Assembly &&
                    reaches(occurrence.source_document_id)) {
                    return true;
                }
            }
            return false;
        };
    return reaches(start_document_id);
}

struct AssemblyState::CalculatedBranches {
    struct Result {
        std::shared_ptr<const int> identity;
        std::uint64_t generation{};
        std::optional<std::filesystem::file_time_type> modified;
        kernel::BodySnapshot body;
        std::vector<assembly::OccurrenceSnapshot> hierarchy;
    };
    std::map<std::pair<std::filesystem::path,std::string>,Result> sources;
};

// Private to one explicit dependency calculation. Repeated occurrences read
// the same closed Part once and share its exact calculated source. A later
// calculation starts empty; open, unsaved Parts always remain authoritative.
struct Workspace::AssemblyCalculationSources {
    std::map<NativeSourceKey,PartState> parts;
    const AssemblyState::CalculatedBranches* previous{};
    AssemblyState::CalculatedBranches* published{};
    // Scoped to this traversal. Native cache nodes are stable during this
    // const calculation. The next explicit update must check disk again.
    std::map<NativeSourceKey,const PartState*> validated;
    std::size_t part_hits{},branch_hits{},branch_builds{};
    std::optional<std::set<std::filesystem::file_time_type>> open_times;
    bool unknown_time{};

    // File aliases necessarily have the same timestamp. Use this only to
    // rule out impossible matches within one traversal. A collision, a missing
    // stamp or an inaccessible path still requires the normal identity check.
    bool open_alias(const Workspace& live,const std::filesystem::path& path,
                    std::filesystem::file_time_type modified) {
        if(!open_times) {
            open_times.emplace();
            for(const auto& state:live.models().documents)std::visit([&](const auto& doc) {
                if(doc.path.empty())return;
                std::error_code error;
                const auto time=std::filesystem::last_write_time(doc.path,error);
                if(error)unknown_time=true;
                else open_times->insert(time);
            },state);
        }
        return (unknown_time||open_times->contains(modified))&&live.document_id_for_path(path).has_value();
    }

    // Only composed sources are eligible. Resolve every leaf first, including
    // unsaved edits. Even unchanged Assembly revisions cannot certify children.
    void capture(const Workspace& live,assembly::PartOccurrence& occurrence,const NativeSourceKey& key,
            assembly::AssemblyDocument& nested,const AssemblyState* open,
            std::optional<std::filesystem::file_time_type> modified) {
        const bool cacheable=published&&(open||modified)&&nested.cuts.empty()&&nested.welds.empty()&&
            nested.constructions.empty()&&nested.sketches.empty()&&nested.sketch_containers.empty()&&
            nested.sections.empty()&&nested.renders.empty()&&nested.dependencies.empty()&&
            nested.symbol_annotations.empty()&&nested.mechanisms.empty()&&
            std::ranges::none_of(nested.components,[](const auto& child) {
                // refreshed_assembly already solved the current mates. The
                // source generation/stamp below covers the authored rows and
                // the hierarchy includes every solved pose and validity bit.
                return child.derived_copy||!child.placement_valid;
            });
        const auto identity=open?open->runtime_identity:nullptr;
        const auto generation=open?open->session.data_generation():0;
        const auto matching=[&]() -> const AssemblyState::CalculatedBranches::Result* {
            if(!cacheable||!previous)return nullptr;
            const auto prior=previous->sources.find(key);
            if(prior==previous->sources.end())return nullptr;
            const auto& value=prior->second;
            if(value.identity!=identity||value.generation!=generation||value.modified!=modified)return nullptr;
            const auto& outputs=value.body.scene_independent_data().body_outputs;
            if(outputs.size()!=nested.components.size())return nullptr;
            for(const auto& child:nested.components) {
                const auto input=outputs.find(child.occurrence_id);
                if(input==outputs.end()||!input->second.shares_with(child.calculated_source))return nullptr;
            }
            return value.hierarchy==nested.occurrence_snapshot()?&value:nullptr;
        };
        if(const auto* reused=matching()) {
            ++branch_hits;
            occurrence.calculated_source=reused->body;
            occurrence.nested_snapshot=reused->hierarchy;
        } else {
            ++branch_builds;
            // Only a proven unchanged composition has no dependent operations
            // to schedule. Changed or authored branches follow the full path.
            live.calculate_assembly_cuts(nested);
            auto source=assembly::AssemblyDocument::create_assembly_occurrence(
                occurrence.name,occurrence.source_document_id,key.first,nested);
            occurrence.calculated_source=std::move(source.calculated_source);
            occurrence.nested_snapshot=std::move(source.nested_snapshot);
        }
        occurrence.source_name=nested.name;
        assembly::capture_nested_mass(occurrence,nested);
        if(cacheable)published->sources.try_emplace(key,identity,generation,modified,
            occurrence.calculated_source,occurrence.nested_snapshot);
    }
};

std::string Workspace::insert_open_assembly(
    const std::string& owner_assembly_document_id,
    const std::string& source_assembly_document_id,
    std::string occurrence_name) {
    auto* owner = open_assembly(owner_assembly_document_id);
    const auto* source = open_assembly(source_assembly_document_id);
    if (owner == nullptr || source == nullptr) {
        throw std::invalid_argument("Insertion requires two open Assembly documents");
    }
    if (assembly_reaches(source_assembly_document_id, owner_assembly_document_id)) {
        throw std::invalid_argument("Assembly insertion would create a dependency cycle");
    }
    auto next = owner->session.document();
    std::vector<std::string> recursion_stack;
    AssemblyCalculationSources sources;
    auto calculated_source = refreshed_assembly(
        source_assembly_document_id, recursion_stack, sources);
    calculate_assembly_cuts(calculated_source);
    auto occurrence = zima::assembly::AssemblyDocument::create_assembly_occurrence(
        std::move(occurrence_name), source_assembly_document_id, source->path,
        calculated_source);
    zima::assembly::capture_nested_mass(occurrence,calculated_source);
    const std::string occurrence_id = occurrence.occurrence_id;
    next.insert_history_entry(assembly::AssemblyDocument::HistoryKind::Component,occurrence_id);
    next.components.push_back(std::move(occurrence));
    zima::assembly::validate_scene_input(next);
    owner->session.commit(std::move(next));
    return occurrence_id;
}

zima::assembly::AssemblyDocument Workspace::refreshed_assembly(
    const std::string& assembly_document_id,
    std::vector<std::string>& recursion_stack,
    AssemblyCalculationSources& sources,
    const std::filesystem::path& source_path) const {
    if (std::find(recursion_stack.begin(), recursion_stack.end(), assembly_document_id) !=
        recursion_stack.end()) {
        throw std::runtime_error("Open Assembly dependency chain contains a cycle");
    }
    const auto* assembly = open_assembly(assembly_document_id);
    // A cached native definition is still traversed below. Its own file stamp
    // says nothing about a saved or open descendant, or a retained cut input.
    const auto* cached=assembly?nullptr:cached_assembly_source_document(source_path,assembly_document_id);
    auto refreshed = assembly ? assembly->session.document()
        : cached && cached->cuts.empty() ? *cached
        : read_family_assembly(this,source_path,assembly_document_id);
    if (refreshed.document_id != assembly_document_id)
        throw std::runtime_error("Assembly dependency document identity mismatch");
    const auto owner_path = assembly ? assembly->path : source_path;
    recursion_stack.push_back(assembly_document_id);
    // Only completed siblings share source data. Their placement and identity
    // stay local, and each ancestor chain still performs its own cycle checks.
    std::map<NativeSourceKey,const assembly::PartOccurrence*> siblings;
    for (auto& occurrence : refreshed.components) {
        if(occurrence.derived_copy)continue;
        auto dependency_path = occurrence.source_path;
        if (dependency_path.is_relative()) dependency_path = owner_path.parent_path() / dependency_path;
        // A suppressed, absent dependency has no material to refresh. Keep
        // the authored occurrence and frame so it can be restored later.
        if(occurrence.suppressed&&!find(occurrence.source_document_id.substr(0,occurrence.source_document_id.find(":family:")))&&
                !std::filesystem::is_regular_file(dependency_path)&&
                (occurrence.source_kind!=assembly::ComponentSourceKind::Part||
                 !legacy_fasteners::recover(dependency_path,occurrence.source_document_id))) {
            occurrence.source_missing=true;
            continue;
        }
        if (occurrence.source_kind == zima::assembly::ComponentSourceKind::Assembly) {
            const auto* open=open_assembly(occurrence.source_document_id);
            const NativeSourceKey key{open?open->path:dependency_path,occurrence.source_document_id};
            if (const auto reused=siblings.find(key);reused!=siblings.end()) {
                const auto& source=*reused->second;
                occurrence.calculated_source=source.calculated_source;
                occurrence.nested_snapshot=source.nested_snapshot;
                occurrence.source_name=source.source_name;
                occurrence.density_kg_mm3=source.density_kg_mm3;
                occurrence.nested_mass_kg=source.nested_mass_kg;
                occurrence.mass_volume_mm3=source.mass_volume_mm3;
            } else {
                auto nested = refreshed_assembly(
                    occurrence.source_document_id, recursion_stack, sources, dependency_path);
                std::optional<std::filesystem::file_time_type> modified;
                if(sources.published&&!open&&cached_assembly_source_document(dependency_path,occurrence.source_document_id))
                    modified=models().assemblies.at({std::filesystem::absolute(dependency_path).lexically_normal(),
                        occurrence.source_document_id}).modified;
                sources.capture(*this,occurrence,key,nested,open,modified);
                siblings.emplace(key,&occurrence);
            }
            if(open)occurrence.source_path=open->path;
            occurrence.source_missing=false;
            continue;
        }
        const auto* part = open_part(occurrence.source_document_id);
        // Reuse a closed native source only through the existing path/identity/
        // file-time guard. Open sources and Family members keep their existing
        // authoritative resolution path. No calculated geometry is regenerated.
        if(!part && !dependency_path.empty()) {
            const NativeSourceKey key{dependency_path,occurrence.source_document_id};
            if(const auto prior=sources.validated.find(key);prior!=sources.validated.end()) {
                part=prior->second;
                ++sources.part_hits;
            } else if(!find(occurrence.source_document_id)) {
                part=checked_native_part(models().parts,dependency_path,occurrence.source_document_id,
                    [&](const auto& path,auto modified){return sources.open_alias(*this,path,modified);});
                if(part)sources.validated.emplace(key,part);
            }
        }
        if (!part) {
            // Keep the exact resolved path and Family/source identity as inputs;
            // do not alias different files merely because their IDs match.
            const NativeSourceKey key{dependency_path,occurrence.source_document_id};
            auto loaded=sources.parts.find(key);
            if(loaded==sources.parts.end()) {
                std::vector<zima::kernel::BodyResult> boundaries;
                auto source = read_family_part(this,dependency_path,occurrence.source_document_id,boundaries);
                if (source.document_id != occurrence.source_document_id)
                    throw std::runtime_error("Part dependency document identity mismatch");
                loaded=sources.parts.emplace(key,PartState{zima::document::DocumentSession(
                    std::move(source),std::move(boundaries)),dependency_path}).first;
            }
            part = &loaded->second;
        }
        if (!part_source_is_insertable(*part)) {
            throw std::runtime_error(
                "An open Assembly dependency has no calculated Part result");
        }
        occurrence.calculated_source = part_snapshot(*part);
        occurrence.source_missing=false;
        occurrence.source_name = part->session.document().name;
        assembly::capture_part_mass(occurrence,part->session.document());
        assembly::capture_gear_source(occurrence,part->session.document());
        occurrence.body_color = part->session.document().body_color;
        occurrence.appearance = part_appearance(part->session.document());
        occurrence.face_colors = part->session.document().face_colors;
        occurrence.source_path = part->path;
    }
    recursion_stack.pop_back();
    // The construction carrier owns exactly these two definition sets.
    // With neither present, preparing its complete source scene has no
    // consumer; component placement and cut/profile calculation still follow.
    if(!refreshed.constructions.empty() || !refreshed.sketch_containers.empty())
        refreshed.resolve_constructions();
    refreshed.calculate_placement_references();
    zima::kernel::OcctKernel mirror_kernel;refreshed.calculate_derived_copies(mirror_kernel);
    // Validate the same scene inputs without flattening every level into a
    // throwaway mesh. The actual view requests its own calculated scene.
    zima::assembly::validate_scene_input(refreshed);
    return refreshed;
}

void Workspace::calculate_assembly_cuts(
    zima::assembly::AssemblyDocument& document) const {
    zima::kernel::OcctKernel kernel;
    calculate_resolved_assembly_cuts(kernel,document,false,this);
    regenerate_welds(document);
}

Workspace Workspace::snapshot_drawing_sources() const {
    return snapshot_model_sources(true);
}

Workspace Workspace::snapshot_assembly_save_sources() const {
    return snapshot_model_sources(false);
}

Workspace Workspace::snapshot_model_sources(bool require_native_reads) const {
    Workspace result;
    result.part_write_error=part_write_error;
    const auto part_copy=[](const PartState& part) {
        return PartState{part.session.current_state_copy(),part.path,part.source_geometry,part.source_generation,
            part.runtime_identity,part.background_import_source,part.native_drawing_template,part.symbol_definition,
            part.native_source_checkpoint};
    };
    result.models().documents.reserve(models().documents.size());
    for(const auto& state:models().documents)std::visit([&](const auto& item) {
        using T=std::decay_t<decltype(item)>;
        if constexpr(std::is_same_v<T,PartState>)result.models().documents.emplace_back(part_copy(item));
        else if constexpr(std::is_same_v<T,AssemblyState>)result.models().documents.emplace_back(AssemblyState{
            item.session.current_state_copy(),item.path,item.runtime_identity,item.background_import_source,item.native_source_checkpoint});
    },state);
    const auto valid=[require_native_reads](const auto& cached) {
        // Assembly save runs refresh_source_geometry on the private copy.
        // Keep its ordinary modification stamps, including sources opened
        // before any Drawing captured the byte-level dependency set.
        if(!require_native_reads)return true;
        // Family members derived from an open parent are checked against that
        // parent's current generation by refresh_source_geometry as usual.
        return cached.source_generation.has_value()||(cached.native_reads&&cached.native_reads->unchanged());
    };
    for(const auto& [key,cached]:models().parts)if(valid(cached)) {
        if(require_native_reads&&cached.native_reads)document::NativeReadCapture::retain(*cached.native_reads);
        result.models().parts.emplace(key,NativePartCache{cached.modified,cached.source_generation,part_copy(cached.part),cached.native_reads});
    }
    for(const auto& [key,cached]:models().assemblies)if(valid(cached)) {
        if(require_native_reads&&cached.native_reads)document::NativeReadCapture::retain(*cached.native_reads);
        result.models().assemblies.emplace(key,cached);
    }
    return result;
}

zima::assembly::AssemblyDocument Workspace::prepare_assembly_reference_input(
    const std::string& assembly_document_id) const {
    if(!open_assembly(assembly_document_id))
        throw std::invalid_argument("Cut operations require an open Assembly.");
    Workspace sources;
    sources.part_write_error=part_write_error;
    sources.file_reservation=file_reservation;sources.family_transaction_active=family_transaction_active;
    sources.active_document_id_=active_document_id_;sources.displayed_document_id_=displayed_document_id_;
    sources.active_occurrence_path_=active_occurrence_path_;
    const auto part_copy=[](const PartState& part) {
        return PartState{part.session.current_state_copy(),part.path,part.source_geometry,part.source_generation,
            part.runtime_identity,part.background_import_source,part.native_drawing_template,part.symbol_definition,
            part.native_source_checkpoint};
    };
    sources.models().documents.reserve(models().documents.size());
    // Only Part/Assembly states participate in a native 3D source graph.
    // The existing current-state copy owns mutable document metadata while
    // retaining const calculated publication storage. It is not a transaction
    // workspace and must never be swapped over the live Undo sessions.
    for(const auto& state:models().documents)std::visit([&](const auto& item) {
        using T=std::decay_t<decltype(item)>;
        if constexpr(std::is_same_v<T,PartState>)sources.models().documents.emplace_back(part_copy(item));
        else if constexpr(std::is_same_v<T,AssemblyState>)sources.models().documents.emplace_back(AssemblyState{
            item.session.current_state_copy(),item.path,item.runtime_identity,item.background_import_source,item.native_source_checkpoint});
    },state);
    for(const auto& [key,cached]:models().parts)
        sources.models().parts.emplace(key,NativePartCache{cached.modified,cached.source_generation,part_copy(cached.part)});
    sources.models().assemblies=models().assemblies;
    sources.refresh_source_geometry();
    auto result=sources.open_assembly(assembly_document_id)->session.document();
    if(!result.constructions.empty()||!result.sketch_containers.empty())result.resolve_constructions();
    return result;
}

zima::assembly::AssemblyDocument Workspace::prepare_assembly_calculation(
    const std::string& assembly_document_id) const {
    if(!open_assembly(assembly_document_id))
        throw std::invalid_argument("Regenerate target must be an open Assembly");
    std::vector<std::string> recursion_stack;
    AssemblyCalculationSources sources;
    return refreshed_assembly(assembly_document_id,recursion_stack,sources);
}

void Workspace::regenerate_assembly_from_open_dependencies(
    const std::string& assembly_document_id) {
    auto* assembly = open_assembly(assembly_document_id);
    if (assembly == nullptr) {
        throw std::invalid_argument("Regenerate target must be an open Assembly");
    }
    auto branches=std::make_shared<AssemblyState::CalculatedBranches>();
    std::vector<std::string> recursion_stack;
    AssemblyCalculationSources sources{{},assembly->calculated_branches.get(),branches.get()};
    auto refreshed=refreshed_assembly(assembly_document_id,recursion_stack,sources);
    assembly->session.update_dependency_snapshots(std::move(refreshed));
    assembly->calculated_branches=std::move(branches);
    if(std::getenv("ZIMA_CPP_PROFILE_SOURCE_REFRESH"))
        std::fprintf(stderr,"Assembly regeneration reused %zu native Part lookups and %zu branches, rebuilt %zu branches.\n",
            sources.part_hits,sources.branch_hits,sources.branch_builds);
}

}  // namespace zima::workspace
