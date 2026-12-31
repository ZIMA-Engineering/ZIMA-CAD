// A convex, straight-sided core with caps normal to the tool direction
// admits a 2D clip. Prove convexity from the supporting planes and the
// vertices before taking this path. Curved and re-entrant solids use columns.
struct InfillPrism {
    struct Plane {double a,b,c;std::string key;};
    struct Point {double x,y;std::string incoming;};
    double low{},high{};
    std::string bottom,top;
    std::vector<Plane> planes;

    static std::optional<InfillPrism> detect(const TopoDS_Shape& core,
            const std::vector<OwnedFace>& faces,const gp_Pnt& origin,
            const gp_Vec& u,const gp_Vec& v,const gp_Vec& w){
        if(faces.size()<5||faces.size()>64)return {};
        for(TopExp_Explorer it(core,TopAbs_EDGE);it.More();it.Next())
            if(BRepAdaptor_Curve(TopoDS::Edge(it.Current())).GetType()!=GeomAbs_Line)return {};
        InfillPrism result;
        for(TopExp_Explorer fi(core,TopAbs_FACE);fi.More();fi.Next()){
            const auto face=std::ranges::find_if(faces,[&](const auto& f){return f.shape.IsSame(fi.Current());});
            if(face==faces.end())return {};
            const BRepAdaptor_Surface surface(TopoDS::Face(fi.Current()));
            if(surface.GetType()!=GeomAbs_Plane)return {};
            const auto plane=surface.Plane();
            gp_Vec normal(plane.Axis().Direction());
            double lo=0.,hi=0.;
            for(TopExp_Explorer it(core,TopAbs_VERTEX);it.More();it.Next()){
                const auto p=BRep_Tool::Pnt(TopoDS::Vertex(it.Current()));
                const double distance=gp_Vec(plane.Location(),p).Dot(normal);
                lo=std::min(lo,distance);hi=std::max(hi,distance);
            }
            if((lo < -1.e-7)==(hi > 1.e-7))return {};
            if(hi>1.e-7)normal.Reverse();
            const auto key="clip:"+encoded_topology_reference(face->reference);
            const auto d=gp_Vec(origin,plane.Location()).Dot(normal);
            if(normal.Crossed(w).Magnitude()<1.e-12){
                if(normal.Dot(w)>0.){
                    if(!result.top.empty())return {};
                    result.high=d;result.top=key;
                }else{
                    if(!result.bottom.empty())return {};
                    result.low=-d;result.bottom=key;
                }
            }else if(std::abs(normal.Dot(w))<1.e-12)
                result.planes.push_back({normal.Dot(u),normal.Dot(v),d,key});
            else return {};
        }
        if(result.top.empty()||result.bottom.empty()||result.low>=result.high)return {};
        return result;
    }

    std::vector<Point> clip(const std::vector<Vec3>& cell)const{
        std::vector<Point> points,next;
        for(std::size_t k=0;k<cell.size();++k)
            points.push_back({cell[k].x,cell[k].y,"side:"+std::to_string((k+cell.size()-1)%cell.size())});
        for(const auto& plane:planes){
            if(points.size()<3)return {};
            next.clear();
            const auto distance=[&](const Point& p){
                const auto d=plane.a*p.x+plane.b*p.y-plane.c;
                return std::abs(d)<1.e-8?0.:d;
            };
            const Point* prev=&points.back();
            double a=distance(*prev);
            for(const auto& p:points){
                const double b=distance(p);
                if((a<0.&&b>0.)||(a>0.&&b<0.)){
                    const double t=a/(a-b);
                    next.push_back({prev->x+t*(p.x-prev->x),prev->y+t*(p.y-prev->y),a<0.?p.incoming:plane.key});
                }
                if(b<=0.){
                    next.push_back(p);
                    if(a>0.&&b==0.)next.back().incoming=plane.key;
                }
                prev=&p;a=b;
            }
            points.swap(next);
        }
        if(points.size()<3)return {};
        for(std::size_t k=0;k<points.size();++k){
            const auto& a=points[k];const auto& b=points[(k+1)%points.size()];
            if(std::hypot(a.x-b.x,a.y-b.y)<1.e-6)return {};
        }
        return points;
    }
};
