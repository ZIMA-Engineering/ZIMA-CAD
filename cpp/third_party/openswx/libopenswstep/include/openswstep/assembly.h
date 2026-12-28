// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors
#ifndef OPENSWSTEP_ASSEMBLY_H_
#define OPENSWSTEP_ASSEMBLY_H_
/// @file
/// @brief Exports complete SolidWorks parts and assemblies as one STEP file.
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "openswstep/export.h"
#include "openswx/types.h"

namespace openswstep {
/// @brief Returns settings for SolidWorks files, which store metres: a
/// tolerance of one micrometre, enabled intersection solving and larger read
/// limits.
[[nodiscard]] ExportOptions SolidWorksExportOptions();

/// @brief Finds the file of a component.
///
/// Called with the component and the path of the assembly file that contains
/// it. Returns nothing if the file is unknown.
using ComponentResolver = std::function<std::optional<std::filesystem::path>(
    const openswx::Component& component,
    const std::filesystem::path& assembly)>;

/// @brief Settings of ExportModel().
struct ModelExportOptions {
  /// Settings of the body geometry. `product_name` is not used.
  /// `max_entities` and `max_output_bytes` limit each body.
  ExportOptions body = SolidWorksExportOptions();
  /// Tolerance in metres of a second attempt for bodies that cannot be exported
  /// with `body.tolerance`. Zero, or a value that is not smaller, disables it.
  ///
  /// If that fails too, a third attempt uses the greatest tolerance that the
  /// part stores with an edge of the body, up to ten times `body.tolerance`.
  /// ExportStatistics::length_uncertainty reports it. It is skipped without
  /// `body.use_source_edge_tolerances`.
  double fallback_tolerance = 1e-7;
  /// Configuration of the exported document. Empty: the configuration that was
  /// active when the file was saved, otherwise the first one.
  std::string configuration;
  /// Exports hidden components as well. Suppressed ones are never exported.
  bool include_hidden = true;
  /// Exports hidden bodies of a part as well. By default they are left out, as
  /// SolidWorks does, and reported with ModelExportIssueKind::kHiddenBodies.
  /// They can be recognized only in the configuration that was active when the
  /// part was saved.
  bool include_hidden_bodies = false;
  /// Exports a part without the bodies that cannot be exported. By default,
  /// such a part is left out completely.
  bool allow_incomplete_parts = false;
  /// Further folders with component files, searched without subfolders.
  std::vector<std::filesystem::path> search_directories;
  /// Replaces the search for component files. The default looks in the folder
  /// of the containing assembly, then of the exported document, and then in
  /// `search_directories`. In each folder, it tries the end of the stored path
  /// with as many folders as possible, ignoring upper and lower case.
  ComponentResolver resolver;
  /// Limits of the complete document.
  uint64_t max_entities = 100000000;
  uint64_t max_output_bytes = uint64_t{2} << 30;
  uint64_t max_documents = 100000;
  uint64_t max_occurrences = 1000000;
  uint32_t max_depth = 64;
};

/// @brief Why something is missing in the exported document.
enum class ModelExportIssueKind {
  kFileNotFound,           ///< The file of a component was not found.
  kUnreadableFile,         ///< A file could not be read.
  kConfigurationNotFound,  ///< The file has no such configuration.
  kNoStoredBodies,         ///< No bodies are stored for the configuration.
  kUnsupportedBody,        ///< A body cannot be exported.
  kUnsupportedPlacement,   ///< The placement is no rigid motion.
  kCyclicReference,        ///< An assembly contains itself.
  kLimitExceeded,          ///< A limit of ModelExportOptions was reached.
  kOutdatedBodies,         ///< Exported, but marked as needing a rebuild.
  /// Exported without a change that the assembly makes to the part, for example
  /// a hole through several parts.
  kUnsupportedAssemblyFeature,
  /// Hidden bodies of a part were left out. The document is still complete.
  kHiddenBodies
};

/// @brief One missing or doubtful document or component.
struct ModelExportIssue {
  ModelExportIssueKind kind = ModelExportIssueKind::kFileNotFound;
  /// Names of the components on the way from the exported document, separated
  /// by '/'. Empty for the exported document itself. A document that is used
  /// several times is reported for its first use.
  std::string component;
  /// File, or the stored path if the file was not found.
  std::string file;
  std::string configuration;
  std::string message;
  /// Number of components in the stored assemblies that refer to this document.
  uint64_t references = 0;
  /// False if the exported geometry is not affected.
  bool omitted = true;
};

/// @brief Counts of an exported document.
struct ModelExportStatistics {
  /// Parts, separate for each used configuration and each change by a feature
  /// of an assembly.
  uint64_t parts = 0;
  uint64_t assemblies = 0;   ///< Assemblies, separated in the same way.
  uint64_t bodies = 0;       ///< Bodies in these parts.
  uint64_t occurrences = 0;  ///< Placed components in these assemblies.
  uint64_t entities = 0;     ///< STEP entities.
  double length_uncertainty = 0;
};

/// @brief STEP file of a document with a report of everything that is missing.
struct ModelDocument {
  /// Complete STEP text. Empty if nothing could be exported.
  std::string text;
  ModelExportStatistics statistics;
  std::vector<ModelExportIssue> issues;
  /// Returns whether no component or body is missing. This does not certify
  /// that the stored bodies are the final state of the parts.
  [[nodiscard]] bool complete() const;
};

/// @brief Exports a part or an assembly with its product structure.
///
/// Every part is written once for each used configuration and placed by the
/// assemblies that contain it. Subassemblies keep their structure. Virtual
/// components are read from the assembly file. A part that a feature of an
/// assembly has changed there, for example with a hole, is written once more
/// with the bodies that the assembly stores. The solid and sheet bodies are
/// those of SavedGeometryResolution::body_source; wire bodies are ignored.
///
/// Components that cannot be exported are left out and listed in
/// ModelDocument::issues. Check ModelDocument::complete() before using the
/// document as a replacement for the original.
///
/// @param input SLDPRT or SLDASM file.
/// @param options Settings and limits.
/// @return The document with its report, or an error if the options are invalid
/// or the exported document itself cannot be read.
[[nodiscard]] openparasolid::Result<ModelDocument> ExportModel(
    const std::filesystem::path& input, const ModelExportOptions& options = {});

/// @brief Writes a nonempty document, see WriteStepFile() for bodies.
[[nodiscard]] openparasolid::Result<uint64_t> WriteStepFile(
    const ModelDocument& document, const std::filesystem::path& output);

[[nodiscard]] const char* ToString(ModelExportIssueKind kind) noexcept;
}  // namespace openswstep
#endif  // OPENSWSTEP_ASSEMBLY_H_
