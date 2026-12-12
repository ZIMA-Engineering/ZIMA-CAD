#include "rectangular_surface_integrals.hpp"

// OCCT's GK span option splits U, but its outer integral follows the knots of
// the trimming pcurve. A straight isoparametric trim has no internal knots and
// can alias alternating straight/curved V spans (rounded-base helical tubes).
// Subdivide only certified rectangular domains for analysis, on their exact
// surface. These temporary faces never enter the Body or reference topology.
std::vector<TopoDS_Face> rectangular_spline_spans(const TopoDS_Face& face) {
    BRepAdaptor_Surface surface(face);
    // An offset retains its basis parameters and knot breaks. Use those
    // breaks for integration, while evaluating the actual offset surface.
    const auto authored=BRep_Tool::Surface(face);
    auto basis=authored;
    while(const auto offset=occ::down_cast<Geom_OffsetSurface>(basis))basis=offset->BasisSurface();
    const auto spline=occ::down_cast<Geom_BSplineSurface>(basis);
    if(spline.IsNull())return {};
    const bool offset_basis=authored!=basis;
    if(spline->NbVKnots()<3&&(!offset_basis||spline->NbUKnots()<3))return {};
    const double u0=surface.FirstUParameter(),u1=surface.LastUParameter();
    const double v0=surface.FirstVParameter(),v1=surface.LastVParameter();
    const double eps=1e-10*std::max({1.,std::abs(u0),std::abs(u1),std::abs(v0),std::abs(v1)});
    if(!std::isfinite(eps)||u1-u0<=eps||v1-v0<=eps)return {};
    unsigned wires=0,edges=0,sides=0;
    for(TopExp_Explorer it(face,TopAbs_WIRE);it.More();it.Next())++wires;
    if(wires!=1)return {};
    const auto near=[&](double a,double b){return std::abs(a-b)<=eps;};
    for(TopExp_Explorer it(face,TopAbs_EDGE);it.More();it.Next()) {
        BRepAdaptor_Curve2d curve(TopoDS::Edge(it.Current()),face);
        const auto a=curve.Value(curve.FirstParameter()),b=curve.Value(curve.LastParameter());
        if(curve.GetType()==GeomAbs_BSplineCurve) {
            // Boolean trimming can store a straight side as a spline. Certify
            // its entire trimmed control polygon, not sampled display points.
            // Positive weights and ordered collinear poles keep the boundary
            // on this segment without introducing a reversed traversal.
            auto spline=occ::down_cast<Geom2d_BSplineCurve>(curve.BSpline()->Copy());
            spline->Segment(curve.FirstParameter(),curve.LastParameter(),eps);
            const gp_Vec2d direction(a,b);
            const double length=direction.Magnitude();
            if(length<=eps)return {};
            double previous=-eps;
            for(int pole=1;pole<=spline->NbPoles();++pole) {
                const gp_Vec2d delta(a,spline->Pole(pole));
                const double distance=delta.Dot(direction)/length;
                if(spline->Weight(pole)<=0.||std::abs(delta.Crossed(direction))>eps*length||
                        distance<previous-eps||distance>length+eps)return {};
                previous=distance;
            }
        } else if(curve.GetType()!=GeomAbs_Line)return {};
        unsigned side=0;
        if(near(a.X(),b.X())&&near(std::min(a.Y(),b.Y()),v0)&&near(std::max(a.Y(),b.Y()),v1))
            side=near(a.X(),u0)?1:near(a.X(),u1)?2:0;
        else if(near(a.Y(),b.Y())&&near(std::min(a.X(),b.X()),u0)&&near(std::max(a.X(),b.X()),u1))
            side=near(a.Y(),v0)?4:near(a.Y(),v1)?8:0;
        if(!side||(sides&side))return {};
        sides|=side;++edges;
    }
    if(edges!=4||sides!=15)return {};
    std::vector<double> u_bounds{u0},v_bounds{v0};
    // OCCT sees an offset rather than its spline basis, so its GK evaluator
    // cannot discover the basis U breaks either. Retain both knot directions
    // explicitly for offsets; ordinary splines already expose their U spans.
    if(offset_basis)for(int i=1;i<=spline->NbUKnots();++i) {
        const double u=spline->UKnot(i);
        if(u>u0+eps&&u<u1-eps)u_bounds.push_back(u);
    }
    for(int i=1;i<=spline->NbVKnots();++i) {
        const double v=spline->VKnot(i);
        if(v>v0+eps&&v<v1-eps)v_bounds.push_back(v);
    }
    if(u_bounds.size()==1&&v_bounds.size()==1)return {};
    u_bounds.push_back(u1);v_bounds.push_back(v1);
    std::vector<TopoDS_Face> result;result.reserve((u_bounds.size()-1)*(v_bounds.size()-1));
    for(std::size_t v=1;v<v_bounds.size();++v)for(std::size_t u=1;u<u_bounds.size();++u) {
        auto patch=BRepBuilderAPI_MakeFace(authored,u_bounds[u-1],u_bounds[u],
            v_bounds[v-1],v_bounds[v],Precision::Confusion()).Face();
        patch.Orientation(face.Orientation());result.push_back(patch);
    }
    return result;
}

bool spline_span_volume_properties(const TopoDS_Shape& shape,GProp_GProps& tensor,double& volume,
        bool parallel=true) {
    // Keep OCCT's established shared-solid accounting in the uncommon case
    // where the same solid TShape occurs more than once in an aggregate.
    std::unordered_set<const TopoDS_TShape*> solids;
    for(TopExp_Explorer it(shape,TopAbs_SOLID);it.More();it.Next())
        if(!solids.insert(it.Current().TShape().get()).second)return false;
    std::vector<TopoDS_Face> domains;std::vector<bool> offset_spans;bool split=false;
    for(TopExp_Explorer it(shape,TopAbs_FACE);it.More();it.Next()) {
        const auto face=TopoDS::Face(it.Current());
        if(face.Orientation()!=TopAbs_FORWARD&&face.Orientation()!=TopAbs_REVERSED)continue;
        auto spans=rectangular_spline_spans(face);
        if(spans.empty()){domains.push_back(face);offset_spans.push_back(false);}
        else {
            split=true;domains.insert(domains.end(),spans.begin(),spans.end());
            offset_spans.insert(offset_spans.end(),spans.size(),BRepAdaptor_Surface(face).GetType()==GeomAbs_OffsetSurface);
        }
    }
    if(!split)return false;
    gp_XYZ sum(0,0,0);std::size_t count=0;
    for(TopExp_Explorer it(shape,TopAbs_VERTEX);it.More();it.Next(),++count)
        sum+=BRep_Tool::Pnt(TopoDS::Vertex(it.Current())).XYZ();
    if(!count)throw std::runtime_error("OCCT rational volume integration failed");
    const gp_Pnt location(sum/static_cast<double>(count));
    std::vector<GProp_GProps> tensors(domains.size()),masses(domains.size());
    const auto integrate=[&](std::size_t index) {
        const auto& domain=domains[index];
        if(offset_spans[index])if(auto properties=rectangular_surface_integrals::calculate(domain,location)) {
            tensors[index]=*properties;masses[index]=*properties;return;
        }
        BRepGProp_Face face(domain);BRepGProp_Domain trim(domain);
        BRepGProp_Vinert contribution;contribution.SetLocation(location);
        const auto error=offset_spans[index]?0.:contribution.Perform(face,trim,1e-12);
        BRepGProp_Face gk_face(domain,true);BRepGProp_Domain gk_trim(domain);
        BRepGProp_VinertGK gk;gk.SetLocation(location);
        const auto gk_error=gk.Perform(gk_face,gk_trim,1e-12,offset_spans[index],offset_spans[index]);
        if(!std::isfinite(error)||error<0||!std::isfinite(gk_error)||gk_error<0)
            throw std::runtime_error("OCCT rational volume integration failed");
        tensors[index]=offset_spans[index]?GProp_GProps(gk):GProp_GProps(contribution);masses[index]=gk;
    };
    // Independent domains use the same integrators and tolerance. Accumulate in
    // the original order after joining, preserving deterministic cancellation
    // and moment origins. Small inputs retain the ordinary serial path.
    const auto workers=parallel&&domains.size()>=16?
        std::min<std::size_t>(4,std::max(1u,std::thread::hardware_concurrency())):1;
    if(workers==1)for(std::size_t i=0;i<domains.size();++i)integrate(i);
    else {
        std::atomic_size_t cursor{0};std::vector<std::future<void>> jobs;
        for(std::size_t worker=0;worker<workers;++worker)jobs.push_back(std::async(std::launch::async,[&] {
            for(auto i=cursor.fetch_add(1);i<domains.size();i=cursor.fetch_add(1))integrate(i);
        }));
        for(auto& job:jobs)job.get();
    }
    tensor=GProp_GProps(location);GProp_GProps mass(location);
    for(std::size_t i=0;i<domains.size();++i){tensor.Add(tensors[i]);mass.Add(masses[i]);}
    volume=mass.Mass();return true;
}
