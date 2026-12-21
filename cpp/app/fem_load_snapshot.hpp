#pragma once
#include <zima/mechanisms/load_history.hpp>
#include <QVariant>
#include <QWidget>
#include <memory>

namespace zima::app {
// Explicit, immutable handoff within one main window. Neither the solver
// nor another document retains a pointer to a player or to live geometry.
struct FemLoadSnapshot {
    analysis::LoadHistory history;
    double coordinate;
    static constexpr auto key="mechanismFemLoad";
    using Snapshot=std::shared_ptr<const FemLoadSnapshot>;
    void publish(QWidget* owner) const {
        owner->window()->setProperty(key,QVariant::fromValue(std::make_shared<const FemLoadSnapshot>(*this)));
    }
    static Snapshot current(QWidget* owner) {
        return owner?owner->window()->property(key).value<Snapshot>():nullptr;
    }
};
}
