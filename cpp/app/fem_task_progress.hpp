#pragma once
#include "fem_progress.hpp"
#include <QTimer>
#include <mutex>
#include <optional>

namespace zima::app {
// The calculation thread publishes only plain values. A UI-thread timer
// consumes the latest snapshot without queueing one event per element.
class FemTaskProgress final {
public:
    explicit FemTaskProgress(std::function<void(const FemProgress&)> update)
        : update_(std::move(update)) {
        QObject::connect(&timer_,&QTimer::timeout,&timer_,[this]{flush();});
        timer_.start(80);
    }
    FemProgressCallback callback() {
        return [this](const FemProgress& value) {
            const std::lock_guard lock(mutex_);
            pending_=value;
        };
    }
    void flush() {
        std::optional<FemProgress> value;
        {const std::lock_guard lock(mutex_);value.swap(pending_);}
        if(value)update_(*value);
    }
    static QString message(const FemProgress& value) {
        switch(value.phase) {
        case FemProgressPhase::PreparingGeometry:return QObject::tr("FEM: preparing geometry…");
        case FemProgressPhase::GeneratingMesh:return QObject::tr("FEM: generating the volume mesh…");
        case FemProgressPhase::CheckingMesh:return QObject::tr("FEM: checking mesh quality…");
        case FemProgressPhase::OptimizingMesh:return QObject::tr("FEM: optimizing the quadratic mesh…");
        case FemProgressPhase::ReadingMesh:return QObject::tr("FEM: preparing mesh data…");
        case FemProgressPhase::AssemblingSystem:return QObject::tr("FEM: assembling the system…");
        case FemProgressPhase::ApplyingConditions:return QObject::tr("FEM: applying loads and restraints…");
        case FemProgressPhase::SolvingSystem:return QObject::tr("FEM: solving the system (iteration %1)…")
            .arg(static_cast<qulonglong>(value.completed));
        case FemProgressPhase::ComputingResults:return QObject::tr("FEM: calculating displacement and stress…");
        case FemProgressPhase::ComputingTemperature:return QObject::tr("FEM: checking temperatures and power balance…");
        case FemProgressPhase::PreparingDisplay:return QObject::tr("FEM: preparing result display…");
        }
        return {};
    }
    static int percent(const FemProgress& value) {
        return value.total?static_cast<int>(std::min(100.,100.*value.completed/value.total)):-1;
    }
private:
    std::function<void(const FemProgress&)> update_;
    std::mutex mutex_;
    std::optional<FemProgress> pending_;
    QTimer timer_;
};
} // namespace zima::app
