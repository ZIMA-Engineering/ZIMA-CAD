#pragma once
#include <zima/workspace/workspace.hpp>
namespace zima::workspace {
// Stage all affected cutter definitions together so several cuts in a single
// source still produce just one Part revision and one coordinated Undo step.
void commit_projected_cuts(Workspace&,const kernel::OcctKernel&,assembly::AssemblyDocument);
}
