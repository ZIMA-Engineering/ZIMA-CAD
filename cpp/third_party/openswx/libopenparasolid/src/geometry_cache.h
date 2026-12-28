// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors
#ifndef OPENPARASOLID_SRC_GEOMETRY_CACHE_H_
#define OPENPARASOLID_SRC_GEOMETRY_CACHE_H_

#include <cstdint>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <utility>

#include "openparasolid/evaluate.h"

namespace openparasolid::internal {
struct Blend;
// Prepared geometry of one immutable model. Copies of a model share it.
class GeometryCache {
 public:
  using BlendPointer = std::shared_ptr<const Blend>;
  using ChartPointer = std::shared_ptr<const IntersectionChartEvaluation>;

  BlendPointer FindBlend(uint32_t id) const {
    const std::lock_guard lock(mutex_);
    const auto found = blends_.find(id);
    return found == blends_.end() ? nullptr : found->second;
  }
  void InsertBlend(uint32_t id, BlendPointer blend) {
    const std::lock_guard lock(mutex_);
    blends_.emplace(id, std::move(blend));
  }
  ChartPointer FindChart(uint32_t curve, double tolerance,
                         double solve_tolerance) const {
    const std::lock_guard lock(mutex_);
    const auto found = charts_.find(curve);
    if (found == charts_.end() || found->second.tolerance != tolerance ||
        found->second.solve_tolerance != solve_tolerance)
      return nullptr;
    return found->second.chart;
  }
  // Keeps only the last tolerances of a curve, which bounds the memory.
  void InsertChart(uint32_t curve, double tolerance, double solve_tolerance,
                   ChartPointer chart) {
    const std::lock_guard lock(mutex_);
    charts_.insert_or_assign(
        curve, Chart{tolerance, solve_tolerance, std::move(chart)});
  }

 private:
  struct Chart {
    double tolerance, solve_tolerance;
    ChartPointer chart;
  };
  mutable std::mutex mutex_;
  std::unordered_map<uint32_t, BlendPointer> blends_;
  std::unordered_map<uint32_t, Chart> charts_;
};
struct GeometryCacheAccess {
  static GeometryCache* Of(const Model& model) { return model.cache_.get(); }
};
}  // namespace openparasolid::internal

#endif  // OPENPARASOLID_SRC_GEOMETRY_CACHE_H_
