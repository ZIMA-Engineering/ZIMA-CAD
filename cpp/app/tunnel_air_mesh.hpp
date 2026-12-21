#pragma once
#include <zima/flow/volume_flow.hpp>
#include "fem_progress.hpp"
namespace zima::app {
[[nodiscard]] flow::AirMesh mesh_tunnel(const flow::TunnelDomain&,const flow::TunnelSettings&,
    double surface_mm,double outer_mm,const FemProgressCallback& progress={});
}
