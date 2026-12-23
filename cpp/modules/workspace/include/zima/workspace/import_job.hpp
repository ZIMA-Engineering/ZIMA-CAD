// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <zima/workspace/assembly_import_operations.hpp>

namespace zima::workspace {
// Run calculate and (for assemblies) write on a worker, in order. Only
// prepare_write and commit access the current Workspace, on its owning thread.
// Destroying an unfinished job releases its private data and staged files.
template<class Report>
struct ImportJob {
    std::function<void()> calculate;
    std::function<void(Workspace&)> prepare_write;
    std::function<void()> write;
    std::function<Report(Workspace&)> commit;
};
ImportJob<PartImportReport> prepare_part_import(const Workspace&,std::string,
    const std::filesystem::path&,const PartImportOptions&);
ImportJob<AssemblyImportReport> prepare_assembly_import(const Workspace&,std::string,
    const std::filesystem::path&,const AssemblyImportOptions&);
}
