#include <zima/sketcher/sketch_check.hpp>
#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace zima::sketcher;

namespace {
void require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

void check_anchor(bool reverse, bool locked) {
    auto s = Sketch::create_default();
    const auto line = s.add_segment(3, 5, 23, 5);
    const auto a = s.points.front().id, b = s.points.back().id;
    SketchExternalReference ref;
    ref.id = "anchor";
    ref.kind = ExternalReferenceKind::Point;
    ref.source_document_id = "source";
    ref.source_owner_id = "source-feature";
    ref.source_semantic_key = ref.id;
    ref.cached_points = {{3, 5}};
    s.add_external_reference(ref);
    static_cast<void>(s.add_point_reference_constraint(a, ref.id));
    const auto h = s.add_segment_constraint(line, ConstraintKind::Horizontal);
    auto length = s.create_point_dimension(reverse ? b : a, reverse ? a : b, DimensionKind::Distance);
    length.locked = locked;
    s.apply_dimension(length);
    const auto initial = s.serialized();
    SketchCheck manual(s);
    require(manual.solution && manual.status.remaining_degrees_of_freedom == 0, "Anchored segment has free variables");
    SketchCheck pending(s, [line](auto& trial) {
        static_cast<void>(trial.add_segment_constraint(line, ConstraintKind::Horizontal));
    });
    require(!pending.solution && pending.conflict == std::set<std::string>{"constraint:" + h}, "Wrong duplicate constraint");
    for (auto& row : pending.rows)
        if (row.key == "constraint:" + h) row.action = SketchCheck::Action::Remove;
    pending.evaluate();
    require(pending.solution && pending.status.remaining_degrees_of_freedom == 0, "New constraint was lost");
    auto repaired = Sketch::from_serialized(pending.solution->serialized());
    for (int i = 1; i <= 3; ++i) {
        const auto old = repaired.serialized();
        const auto moved = repaired.move_point(b, 27 + i, 9 + i);
        if (locked) {
            require(!moved && repaired.serialized() == old, "A fully constrained segment escaped");
        } else {
            // An unlocked driver follows direct manipulation along the allowed direction.
            require(moved && std::abs(repaired.find_point(b)->x - (27 + i)) < 1e-6 &&
                    std::abs(repaired.find_point(b)->y - 5) < 1e-6 &&
                    std::abs(repaired.dimensions.front().value - (24 + i)) < 1e-6,
                    "Unlocked segment did not follow constrained drag");
        }
        require(repaired.set_dimension_value(length.id, 20 + i), "Anchored edit failed");
        const auto* p = repaired.find_point(a);
        const auto* q = repaired.find_point(b);
        require(std::hypot(p->x - 3, p->y - 5) < 1e-6 && std::abs(q->x - (23 + i)) < 1e-6 &&
                std::abs(q->y - 5) < 1e-6 && repaired.external_references == s.external_references,
                "External anchor or segment moved off its branch");
    }
    require(s.serialized() == initial, "Checking the pending edit changed the source");
}

void check_circle(bool diameter) {
    auto s = Sketch::create_default();
    const auto circle = s.add_circle(6, 8, 10);
    auto old = diameter ? s.create_circle_diameter_dimension(circle) : s.create_circle_radius_dimension(circle);
    s.apply_dimension(old);
    auto added = diameter ? s.create_circle_radius_dimension(circle) : s.create_circle_diameter_dimension(circle);
    SketchCheck trial(s, [added](auto& draft) { draft.apply_dimension(added); }, added.id);
    require(!trial.solution && trial.conflict.contains("dimension:" + old.id), "Circle conflict missing");
    trial.rows.front().action = SketchCheck::Action::Reference;
    trial.evaluate();
    require(trial.solution && trial.solution->dimensions.size() == 2, "Lost circle annotation");
    auto r = Sketch::from_serialized(trial.solution->serialized());
    for (int step = 1; step <= 3; ++step) {
        const double radius = step + 10;
        require(r.set_dimension_value(added.id, diameter ? radius : 2 * radius), "Circle edit failed");
        require(std::abs(r.circles.front().radius - radius) < 1e-6 && !r.dimensions.front().driving &&
                std::abs(r.dimensions.front().value - (diameter ? 2 * radius : radius)) < 1e-6,
                "Reference dimension no longer measures the circle");
    }
}
} // namespace

int main() try {
    for (bool reverse : {false, true}) {
        check_anchor(reverse, true);
        check_anchor(reverse, false);
        check_circle(reverse);
    }
    auto s = Sketch::create_default();
    const auto line = s.add_segment(0, 0, 20, 6);
    s.set_point_fixed(s.points.front().id, true);
    s.set_point_fixed(s.points.back().id, true);
    SketchCheck blocked(s, [line](auto& d) {
        static_cast<void>(d.add_segment_constraint(line, ConstraintKind::Horizontal));
    });
    require(!blocked.solution && blocked.conflict.size() == 2, "Both fixed points must be reported");
    blocked.rows.back().action = SketchCheck::Action::Remove;
    blocked.evaluate();
    require(blocked.solution && std::abs(blocked.solution->points.back().y) < 1e-6 &&
            blocked.solution->points.front().fixed && s.points.back().fixed, "Released the wrong fixed point");
    SketchCheck bad(s, [](auto& d) {
        static_cast<void>(d.add_segment_constraint("missing", ConstraintKind::Horizontal));
    });
    require(!bad.solution && bad.conflict.empty(), "Missing input was diagnosed as redundant");
    std::cout << "Sketch check anchor, circle, fixed points and invalid selection passed\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
