// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors

#pragma once

// internal/oleps_reader.h — OLE Property Set reader for legacy documents.
//
// SolidWorks files before 2015 store in binary property sets what modern files
// store in docProps/*.xml:
//
//   DocumentSummaryInformation  file-level custom properties
//   Config-N-Properties         configuration-level custom properties
//   ISolidWorksInformation      SW system properties and cached mass properties
//   SummaryInformation          author, title, dates, ...
//
// See Microsoft [MS-OLEPS] for the format. Text without a code page property is
// Windows-1252, as is text in code pages other than UTF-8 and UTF-16.

#include <cstdint>
#include <map>
#include <span>
#include <string>
#include <vector>

#include "openswx/types.h"

namespace openswx::internal {

// Returns the named properties of the UserDefinedProperties section in file
// order, with type and formula. The text of unsupported value types is empty.
// Returns an empty vector if the section is absent or malformed.
[[nodiscard]] std::vector<TypedProperty> ParseTypedOlepsUserDefined(
    std::span<const uint8_t> data);

// Returns the text of the same properties by name.
[[nodiscard]] std::map<std::string, std::string> ParseOlepsUserDefined(
    std::span<const uint8_t> data);

// Returns the non-empty SummaryInformation properties under the same names as
// ParseCoreXml: Author, LastSavedBy, Title, Subject, Keywords, Comments,
// CreateDateTime, LastSaveDateTime (dates in ISO 8601 / UTC).
[[nodiscard]] std::map<std::string, std::string> ParseOlepsSummaryInformation(
    std::span<const uint8_t> data);

}  // namespace openswx::internal
