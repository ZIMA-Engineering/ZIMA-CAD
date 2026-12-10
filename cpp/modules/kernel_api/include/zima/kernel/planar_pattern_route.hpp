#pragma once
#include <zima/kernel/placement_route.hpp>

namespace zima::kernel {

// Command-local preparation. Edges remain owned by the exact authored reference
// packet; the caller must keep it alive. Display samples never define a spline.
// Knot integration and topology are shared with placement routes, while prefix
// lengths are calculated once for the complete batch of Pattern stations.
class PlanarPatternRoute {
public:
    PlanarPatternRoute(std::vector<PlacementRoutePiece> pieces,Vec3 normal,bool reverse=false)
        : pieces_(std::move(pieces)) {
        const auto magnitude=std::hypot(normal.x,normal.y,normal.z);
        if(!std::isfinite(magnitude)||magnitude<1e-12||pieces_.empty())
            throw std::invalid_argument("Select a connected planar Sketch path.");
        normal_={normal.x/magnitude,normal.y/magnitude,normal.z/magnitude};
        if(reverse) {
            std::ranges::reverse(pieces_);
            for(auto& piece:pieces_)piece.reversed=!piece.reversed;
        }
        if(std::ranges::any_of(pieces_,[](const auto& piece){return !piece.edge||!has_exact_placement_route_geometry(*piece.edge);}))
            throw std::invalid_argument("Select a connected planar Sketch path.");
        for(const auto& piece:pieces_)if(piece.edge->exact_spline)piece.edge->exact_spline->validate();
        const auto origin=pieces_.front().point(0);
        for(std::size_t i=0;i<pieces_.size();++i) {
            const auto& piece=pieces_[i];
            if(!piece.edge||!has_exact_placement_route_geometry(*piece.edge)||
                    (i&&!same_route_point(pieces_[i-1].point(1),piece.point(0))))
                throw std::invalid_argument("Select a connected planar Sketch path.");
            const auto& points=piece.edge->exact_spline?piece.edge->exact_spline->poles:piece.edge->points;
            for(const auto point:points) {
                const double distance=(point.x-origin.x)*normal_.x+(point.y-origin.y)*normal_.y+(point.z-origin.z)*normal_.z;
                if(!std::isfinite(distance)||std::abs(distance)>1e-7)
                    throw std::invalid_argument("The Pattern path must lie in its Sketch plane.");
            }
            const auto length=piece.length();
            if(!std::isfinite(length)||length<=1e-10)
                throw std::invalid_argument("The Pattern path contains a degenerate curve.");
            lengths_.push_back(length);prefix_.push_back(prefix_.back()+length);
            if(!std::isfinite(prefix_.back()))
                throw std::invalid_argument("Invalid Pattern path distribution.");
        }
        closed_=same_route_point(pieces_.front().point(0),pieces_.back().point(1));
    }

    [[nodiscard]] double length() const {return prefix_.back();}
    [[nodiscard]] bool closed() const {return closed_;}
    [[nodiscard]] Vec3 normal() const {return normal_;}

    [[nodiscard]] PatternPathStation station(double distance) const {
        if(!std::isfinite(distance)||distance<0||(!closed_&&distance>length()+1e-9+1e-11*length()))
            throw std::invalid_argument("Pattern stations exceed the available path length.");
        if(closed_)distance=std::fmod(distance,length());
        else distance=std::min(distance,length());
        const auto next=std::upper_bound(prefix_.begin(),prefix_.end(),distance);
        const auto index=std::min<std::size_t>(pieces_.size()-1,next-prefix_.begin()-1);
        const auto& piece=pieces_[index];
        const double target=distance-prefix_[index],extent=lengths_[index];
        double parameter=std::clamp(target/extent,0.,1.);
        if(piece.edge->exact_spline&&target>0&&target<extent) {
            double lower=0,upper=1;
            const double tolerance=1e-9+1e-11*extent;
            bool converged=false;
            for(unsigned iteration=0;iteration<64;++iteration) {
                const double residual=piece.length(parameter)-target;
                if(std::abs(residual)<=tolerance){converged=true;break;}
                if(residual<0)lower=parameter;else upper=parameter;
                const auto derivative=bspline_derivative(*piece.edge->exact_spline,piece.reversed?1-parameter:parameter);
                const double speed=std::hypot(derivative.x,derivative.y,derivative.z);
                const double corrected=parameter-residual/speed;
                parameter=std::isfinite(corrected)&&corrected>lower&&corrected<upper?corrected:(lower+upper)*.5;
            }
            if(!converged)
                throw std::invalid_argument("The exact Pattern path station did not converge.");
        }
        Vec3 tangent;
        if(piece.edge->exact_spline) {
            tangent=bspline_derivative(*piece.edge->exact_spline,piece.reversed?1-parameter:parameter);
            if(piece.reversed)tangent={-tangent.x,-tangent.y,-tangent.z};
        }else {
            const auto a=piece.point(0),b=piece.point(1);
            tangent={b.x-a.x,b.y-a.y,b.z-a.z};
        }
        auto magnitude=std::hypot(tangent.x,tangent.y,tangent.z);
        // A clamped rational endpoint may have repeated poles and a zero first
        // parameter derivative while its geometric one-sided tangent is unique.
        // Positive weights make the first distinct endpoint pole define that
        // exact limiting direction; no finite-difference probe is necessary.
        if(magnitude==0&&piece.edge->exact_spline&&(parameter==0||parameter==1)) {
            const auto& poles=piece.edge->exact_spline->poles;
            const bool last=piece.reversed?(parameter==0):(parameter==1);
            const auto end=last?poles.back():poles.front();
            for(std::size_t offset=1;offset<poles.size();++offset) {
                const auto pole=poles[last?poles.size()-1-offset:offset];
                const double sign=(last?-1.:1.)*(piece.reversed?-1.:1.);
                tangent={(pole.x-end.x)*sign,(pole.y-end.y)*sign,(pole.z-end.z)*sign};
                magnitude=std::hypot(tangent.x,tangent.y,tangent.z);
                if(magnitude>0)break;
            }
        }
        if(!std::isfinite(magnitude)||magnitude==0)
            throw std::invalid_argument("A Pattern station has no defined path tangent.");
        return {piece.point(parameter),{tangent.x/magnitude,tangent.y/magnitude,tangent.z/magnitude}};
    }

    // Count includes the source. Full-path distribution omits the duplicate
    // seam on a closed path and includes the final endpoint on an open path.
    [[nodiscard]] std::vector<PatternPathStation> stations(unsigned count,double start,
            bool full_path,double spacing) const {
        if(count<2||count>1000||!std::isfinite(start)||start<0||start>=length()||
                (!full_path&&(!std::isfinite(spacing)||spacing<=0)))
            throw std::invalid_argument("Invalid Pattern path distribution.");
        const double available=closed_?length():length()-start;
        const double step=full_path?available/(closed_?count:count-1):spacing;
        const double occupied=step*(count-1);
        if((closed_&&occupied>=available)||(!closed_&&occupied>available+1e-9))
            throw std::invalid_argument("Pattern stations exceed the available path length.");
        std::vector<PatternPathStation> result;result.reserve(count);
        for(unsigned i=0;i<count;++i) {
            const auto distance=start+step*i;
            result.push_back(station(closed_?distance:std::min(length(),distance)));
        }
        return result;
    }

private:
    std::vector<PlacementRoutePiece> pieces_;
    std::vector<double> lengths_,prefix_{0.};
    Vec3 normal_;
    bool closed_{};
};
} // namespace zima::kernel
