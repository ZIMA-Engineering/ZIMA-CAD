// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors
// Exports a SolidWorks part or assembly as a STEP file.
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

#include "openswstep/assembly.h"

namespace {
constexpr int kError = 1, kUsage = 2, kIncomplete = 3;
void PrintUsage() {
  std::cerr
      << "Usage: swx2step [options] <input.SLDPRT|input.SLDASM> <output.step>\n"
         "  --configuration <name>  Configuration to export (default: the one\n"
         "                          that was active when the file was saved)\n"
         "  --search-dir <folder>   Another folder with component files; can "
         "be\n"
         "                          repeated\n"
         "  --no-hidden             Leave out hidden components\n"
         "  --hidden-bodies         Export hidden bodies of parts, too\n"
         "  --incomplete-parts      Export parts without their unsupported\n"
         "                          bodies instead of leaving them out\n"
         "Exit status: 0 complete, 1 error, 2 wrong usage, 3 something is\n"
         "missing in the STEP file (see the report)\n";
}
}  // namespace

int main(int argc, char* argv[]) {
  openswstep::ModelExportOptions options;
  std::vector<std::string> files;
  for (int i = 1; i < argc; ++i) {
    const std::string_view argument = argv[i];
    const bool has_value = i + 1 < argc;
    if (argument == "--configuration" && has_value) {
      options.configuration = argv[++i];
    } else if (argument == "--search-dir" && has_value) {
      options.search_directories.emplace_back(argv[++i]);
    } else if (argument == "--no-hidden") {
      options.include_hidden = false;
    } else if (argument == "--hidden-bodies") {
      options.include_hidden_bodies = true;
    } else if (argument == "--incomplete-parts") {
      options.allow_incomplete_parts = true;
    } else if (argument == "--help" || argument == "-h") {
      PrintUsage();
      return 0;
    } else if (argument.starts_with("--")) {
      PrintUsage();
      return kUsage;
    } else {
      files.emplace_back(argument);
    }
  }
  if (files.size() != 2) {
    PrintUsage();
    return kUsage;
  }
  const auto document = openswstep::ExportModel(files[0], options);
  if (!document.ok()) {
    std::cerr << "Error: " << document.error().message << "\n";
    return kError;
  }
  const auto& result = document.value();
  const auto& s = result.statistics;
  std::cout << "Parts: " << s.parts << ", bodies: " << s.bodies
            << ", assemblies: " << s.assemblies
            << ", placed components: " << s.occurrences << "\n";
  for (const auto& issue : result.issues) {
    std::cout << (issue.omitted ? "Missing: " : "Note: ")
              << openswstep::ToString(issue.kind) << ": " << issue.file;
    if (!issue.configuration.empty())
      std::cout << " [" << issue.configuration << "]";
    std::cout << ": " << issue.message;
    if (!issue.component.empty())
      std::cout << " (" << issue.component << ", used " << issue.references
                << (issue.references == 1 ? " time)" : " times)");
    std::cout << "\n";
  }
  if (result.text.empty()) {
    std::cerr << "Error: nothing could be exported\n";
    return kError;
  }
  const auto written = openswstep::WriteStepFile(result, files[1]);
  if (!written.ok()) {
    std::cerr << "Error: " << written.error().message << "\n";
    return kError;
  }
  return result.complete() ? 0 : kIncomplete;
}
