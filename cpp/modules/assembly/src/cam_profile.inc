// Prepared once in the construction frame. All segments of the selected
// closed profile participate, even when contact moves across a junction.
struct CamProfile {
    using Span=kernel::rational::BezierSpan;
    std::vector<Span> spans;
    Vec3 origin,normal;
    double radius{};

    CamProfile(const std::vector<kernel::BSplineGeometry>& path,double roller,const std::string& id)
        :radius(roller) {
        if(path.empty())fail(MotionPreparationIssue::InvalidFrame,id);
        origin=path.front().poles.front();
        Vec3 previous=origin,longest{};
        for(const auto& curve:path) {
            if(norm(sub(previous,curve.poles.front()))>linear_tolerance)fail(MotionPreparationIssue::InvalidFrame,id);
            previous=curve.poles.back();
            for(auto p:curve.poles) {
                const auto d=sub(p,origin);
                if(norm(d)>norm(longest))longest=d;
            }
            for(auto& span:kernel::rational::bezier_spans(curve))spans.push_back(std::move(span));
        }
        if(norm(sub(previous,origin))>linear_tolerance)fail(MotionPreparationIssue::InvalidFrame,id);
        const auto axis=unit(longest,id);
        Vec3 perpendicular{};
        for(const auto& curve:path)for(auto p:curve.poles) {
            const auto v=cross(axis,sub(p,origin));
            if(norm(v)>norm(perpendicular))perpendicular=v;
        }
        normal=unit(perpendicular,id);
        for(const auto& curve:path)for(auto p:curve.poles)
            if(std::abs(dot(normal,sub(p,origin)))>linear_tolerance)fail(MotionPreparationIssue::InvalidFrame,id);
    }

    // In the slider frame the upper support is max(y) for a flat face and
    // max(y + sqrt(r² - x²)) for an external roller centred on x = 0.
    // These are global maxima. A local nearest point on one arc can leave
    // the follower embedded in another arc.
    struct Control {double x,y,w;};
    using Polygon=std::vector<Control>;
    std::optional<double> support(Vec3 at,Vec3 direction) const {
        if(std::abs(dot(normal,direction))>angular_tolerance||
           (radius>0&&std::abs(dot(normal,sub(at,origin)))>linear_tolerance))return {};
        const auto transverse=cross(normal,direction);
        const auto height=[&](double x,double y) {
            if(!radius)return y;
            const auto u=std::abs(x);
            if(u>radius+32*std::numeric_limits<double>::epsilon()*std::max(radius,1.))
                return -std::numeric_limits<double>::infinity();
            return y+std::sqrt(std::max(0.,(radius-u)*(radius+u)));
        };
        double best=-std::numeric_limits<double>::infinity();
        auto budget=std::size_t{32768};
        const auto search=[&](auto&& self,Polygon polygon,unsigned depth)->bool {
            // Endpoints lie on the exact curve. Positive rational weights
            // keep the entire span inside the control hull. Its upper
            // envelope consists of chords between pairs of control points.
            double bound=-std::numeric_limits<double>::infinity();
            for(std::size_t i=0;i<polygon.size();++i) {
                const auto [x,y,w]=polygon[i];
                const auto h=height(x,y);
                bound=std::max(bound,h);
                if(!i||i+1==polygon.size())best=std::max(best,h);
                if(!radius)continue;
                for(std::size_t j=0;j<i;++j) {
                    const auto dx=polygon[j].x-x,dy=polygon[j].y-y;
                    if(!dx)continue;
                    // Stationary point on the chord. Clipped ends at
                    // x = ±r cannot exceed this maximum or an endpoint.
                    const auto u=std::copysign(radius,dx)*dy/std::hypot(dx,dy);
                    const auto t=(u-x)/dx;
                    if(t>0&&t<1)bound=std::max(bound,height(u,y+t*dy));
                }
            }
            if(polygon.size()==2)best=std::max(best,bound);
            if(bound<=best+linear_tolerance*.05)return true;
            if(!depth||!budget)return false; // never publish an unbounded estimate
            --budget;
            Polygon left(polygon.size()),right(polygon.size());
            for(std::size_t n=polygon.size();n;--n) {
                left[polygon.size()-n]=polygon.front();right[n-1]=polygon[n-1];
                for(std::size_t i=1;i<n;++i) {
                    const auto a=polygon[i-1],b=polygon[i];
                    const double f=b.w/(a.w+b.w);
                    polygon[i-1]={std::lerp(a.x,b.x,f),std::lerp(a.y,b.y,f),(a.w+b.w)*.5};
                }
            }
            return self(self,std::move(left),depth-1)&&self(self,std::move(right),depth-1);
        };
        for(const auto& span:spans) {
            Polygon polygon;polygon.reserve(span.poles.size());
            for(const auto& h:span.poles) {
                const auto v=sub(Vec3{h[0]/h[3],h[1]/h[3],h[2]/h[3]},at);
                polygon.push_back({dot(v,transverse),dot(v,direction),h[3]});
            }
            if(!search(search,std::move(polygon),52))return {};
        }
        if(!std::isfinite(best))return {};
        return best;
    }
};

std::optional<double> PreparedSpatialMotion::cam_travel(double side) const {
    const auto& guide=*follower_;
    const auto& slider=definition().joints[*guide.slider];
    const auto frame=guide_frame();
    const auto point=frame.inverse_point(body_poses()[guide.body].point(guide.local));
    const auto direction=frame.inverse_direction(body_poses()[slider.parent].direction(slider.direction));
    const auto distance=guide.cam->support(point,scale(direction,side));
    if(!distance)return {};
    return *distance*side;
}
