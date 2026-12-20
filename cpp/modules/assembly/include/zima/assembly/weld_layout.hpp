#pragma once
#include <zima/kernel/stable_id.hpp>
#include <zima/sketcher/sketch.hpp>
#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

namespace zima::assembly {

// The first centre or start is the insertion point in the owning Sketch plane.
// Dimensions are in model mm. A spot represents joined material, with no
// filler volume. Do not copy the paper symbol's circle or its display scale.
struct WeldSketchRow {
    enum class Kind { Spots, Segments };
    double x{},y{},angle_degrees{},size{},pitch{}; // diameter or deposited length
    unsigned count{1};
    Kind kind{Kind::Spots};

    [[nodiscard]] bool valid() const {
        // Bound interactive generation, including the private preview.
        return count>=1&&count<=1000&&std::isfinite(x)&&std::isfinite(y)&&
            std::isfinite(angle_degrees)&&std::isfinite(size)&&size>2e-12&&
            std::isfinite(pitch)&&pitch>=0&&
            (count==1||(kind==Kind::Spots?pitch>=size:pitch>size))&&
            std::isfinite(std::max(std::abs(x),std::abs(y))+(count-1)*pitch+size);
    }

    // Use ordinary editable Sketch points, circles and segments, as for
    // an exploded symbol. The caller owns a draft or an atomic transaction.
    [[nodiscard]] bool append_to(zima::sketcher::Sketch& draft) const {
        if(!valid())return false;
        const double angle=std::remainder(angle_degrees,360.)*std::numbers::pi/180.;
        const double dx=std::cos(angle),dy=std::sin(angle);
        const bool spots=kind==Kind::Spots;
        draft.points.reserve(draft.points.size()+(spots?1:2)*count);
        if(spots)draft.circles.reserve(draft.circles.size()+count);
        else draft.segments.reserve(draft.segments.size()+count);
        for(unsigned i=0;i<count;++i) {
            const double distance=i*pitch;
            auto point=sketcher::Sketch::create_point(x+distance*dx,y+distance*dy);
            draft.points.push_back(std::move(point));
            if(spots)draft.circles.push_back({kernel::make_stable_id(),draft.points.back().id,size/2,false});
            else {
                auto end=sketcher::Sketch::create_point(x+(distance+size)*dx,y+(distance+size)*dy);
                draft.segments.push_back({kernel::make_stable_id(),draft.points.back().id,end.id,false});
                draft.points.push_back(std::move(end));
            }
        }
        return true;
    }
};
}
