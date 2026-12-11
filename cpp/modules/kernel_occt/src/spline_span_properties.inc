// OCCT's GK span option splits U, but its outer integral follows the knots of
// the trimming pcurve. A straight isoparametric trim has no internal knots and
// can alias alternating straight/curved V spans (rounded-base helical tubes).
// Subdivide only certified rectangular domains for analysis, on their exact
// surface. These temporary faces never enter the Body or reference topology.
std::vector<TopoDS_Face> rectangular_spline_spans(const TopoDS_Face& face) {
    BRepAdaptor_Surface surface(face);
    if(surface.GetType()!=GeomAbs_BSplineSurface)return {};
    const auto spline=surface.BSpline();
    if(spline->NbVKnots()<3)return {};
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
        if(curve.GetType()!=GeomAbs_Line)return {};
        const auto a=curve.Value(curve.FirstParameter()),b=curve.Value(curve.LastParameter());
        unsigned side=0;
        if(near(a.X(),b.X())&&near(std::min(a.Y(),b.Y()),v0)&&near(std::max(a.Y(),b.Y()),v1))
            side=near(a.X(),u0)?1:near(a.X(),u1)?2:0;
        else if(near(a.Y(),b.Y())&&near(std::min(a.X(),b.X()),u0)&&near(std::max(a.X(),b.X()),u1))
            side=near(a.Y(),v0)?4:near(a.Y(),v1)?8:0;
        if(!side||(sides&side))return {};
        sides|=side;++edges;
    }
    if(edges!=4||sides!=15)return {};
    std::vector<double> bounds{v0};
    for(int i=1;i<=spline->NbVKnots();++i) {
        const double v=spline->VKnot(i);
        if(v>v0+eps&&v<v1-eps)bounds.push_back(v);
    }
    if(bounds.size()==1)return {};
    bounds.push_back(v1);
    std::vector<TopoDS_Face> result;result.reserve(bounds.size()-1);
    for(std::size_t i=1;i<bounds.size();++i) {
        auto patch=BRepBuilderAPI_MakeFace(spline,u0,u1,bounds[i-1],bounds[i],Precision::Confusion()).Face();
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
    std::vector<TopoDS_Face> domains;bool split=false;
    for(TopExp_Explorer it(shape,TopAbs_FACE);it.More();it.Next()) {
        const auto face=TopoDS::Face(it.Current());
        if(face.Orientation()!=TopAbs_FORWARD&&face.Orientation()!=TopAbs_REVERSED)continue;
        auto spans=rectangular_spline_spans(face);
        if(spans.empty())domains.push_back(face);
        else {split=true;domains.insert(domains.end(),spans.begin(),spans.end());}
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
        BRepGProp_Face face(domain);BRepGProp_Domain trim(domain);
        BRepGProp_Vinert contribution;contribution.SetLocation(location);
        const auto error=contribution.Perform(face,trim,1e-12);
        BRepGProp_Face gk_face(domain,true);BRepGProp_Domain gk_trim(domain);
        BRepGProp_VinertGK gk;gk.SetLocation(location);
        const auto gk_error=gk.Perform(gk_face,gk_trim,1e-12,false,false);
        if(!std::isfinite(error)||error<0||!std::isfinite(gk_error)||gk_error<0)
            throw std::runtime_error("OCCT rational volume integration failed");
        tensors[index]=contribution;masses[index]=gk;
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
