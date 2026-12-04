// Bounded tensor-Hermite surfaces of the exact ZA generating envelope. The
// subdivision changes approximation density, never the six semantic branches.
PrimitiveData make_worm_wheel_data(const Sweep3DRequest& request,const std::string& owner) {
    validate_sweep3d(request);
    const auto& law=*request.worm_wheel;
    const gearing::WormSurfaceGrid grid(law.parameters,law.low,law.high,law.surface_tolerance);
    const gp_Vec x(law.x_axis.x,law.x_axis.y,law.x_axis.z),z(law.normal.x,law.normal.y,law.normal.z),y=z.Crossed(x);
    const gp_Pnt origin(law.origin.x,law.origin.y,law.origin.z);
    const auto placed=[&](const std::array<double,3>& p){return origin.Translated(x*p[0]+y*p[1]+z*p[2]);};
    const auto surface=[&](unsigned branch,int side) {
        const auto& u=grid.u[branch];const auto& v=grid.v;const int n=int(u.size()),m=int(v.size());
        NCollection_Array2<gp_Pnt> poles(1,3*(n-1)+1,1,3*(m-1)+1);
        NCollection_Array1<double> ku(1,n),kv(1,m);NCollection_Array1<int> mu(1,n),mv(1,m);
        for(int i=0;i<n;++i){ku(i+1)=u[i];mu(i+1)=i==0||i==n-1?4:3;}
        for(int j=0;j<m;++j){kv(j+1)=v[j];mv(j+1)=j==0||j==m-1?4:3;}
        for(int i=1;i<n;++i)for(int j=1;j<m;++j) {
            const auto patch=grid.patch(branch,u[i-1],u[i],v[j-1],v[j],side);
            for(int a=0;a<4;++a)for(int b=0;b<4;++b)poles(3*(i-1)+a+1,3*(j-1)+b+1)=placed(patch.poles[a][b]);
        }
        Handle(Geom_BSplineSurface) result=new Geom_BSplineSurface(poles,ku,kv,mu,mv,3,3);
        // Adjacent Hermite patches share positions and first derivatives.
        for(int i=result->NbUKnots()-1;i>=2;--i)result->RemoveUKnot(i,2,1e-10);
        for(int i=result->NbVKnots()-1;i>=2;--i)result->RemoveVKnot(i,2,1e-10);
        return result;
    };
    std::array<std::array<Handle(Geom_BSplineSurface),3>,2> surfaces;
    PrimitiveData data;BRepBuilderAPI_Sewing sewing(1e-7);
    const auto add=[&](const TopoDS_Face& face,const std::string& role) {
        sewing.Add(face);data.faces.push_back({face,{owner,"generated:"+law.profile_id+":"+role}});
    };
    constexpr std::array names{"floor","root","flank"};
    for(unsigned side=0;side<2;++side)for(unsigned branch=0;branch<3;++branch) {
        surfaces[side][branch]=surface(branch,side?1:-1);
        BRepBuilderAPI_MakeFace face(surfaces[side][branch],1e-8);
        if(!face.IsDone())throw std::runtime_error("Invalid worm or generating cutter parameters");
        add(face.Face(),std::string(side?"right-":"left-")+names[branch]);
    }
    // Close the overshooting cutter mouth with the exact two flank boundaries.
    const auto left=Handle(Geom_BSplineCurve)::DownCast(surfaces[0][2]->UIso(1));
    const auto right=Handle(Geom_BSplineCurve)::DownCast(surfaces[1][2]->UIso(1));
    if(left.IsNull()||right.IsNull()||left->NbPoles()!=right->NbPoles()||left->NbKnots()!=right->NbKnots())
        throw std::runtime_error("Invalid worm or generating cutter parameters");
    NCollection_Array2<gp_Pnt> poles(1,2,1,left->NbPoles());
    for(int i=1;i<=left->NbPoles();++i){poles(1,i)=left->Pole(i);poles(2,i)=right->Pole(i);}
    NCollection_Array1<double> ku(1,2);ku(1)=0;ku(2)=1;
    NCollection_Array1<int> mu(1,2);mu(1)=mu(2)=2;
    Handle(Geom_BSplineSurface) mouth=new Geom_BSplineSurface(poles,ku,left->Knots(),mu,left->Multiplicities(),1,left->Degree());
    BRepBuilderAPI_MakeFace mouth_face(mouth,1e-8);
    if(!mouth_face.IsDone())throw std::runtime_error("Invalid worm or generating cutter parameters");
    add(mouth_face.Face(),"mouth");
    for(unsigned end=0;end<2;++end) {
        const double w=end?grid.v.back():grid.v.front();BRepBuilderAPI_MakeWire wire;
        for(unsigned b=0;b<3;++b)wire.Add(BRepBuilderAPI_MakeEdge(surfaces[0][b]->VIso(w)).Edge());
        wire.Add(BRepBuilderAPI_MakeEdge(mouth->VIso(w)).Edge());
        for(int b=2;b>=0;--b){auto edge=BRepBuilderAPI_MakeEdge(surfaces[1][b]->VIso(w)).Edge();edge.Reverse();wire.Add(edge);}
        if(!wire.IsDone())throw std::runtime_error("Invalid worm or generating cutter parameters");
        BRepBuilderAPI_MakeFace cap(wire.Wire(),true);
        if(!cap.IsDone())throw std::runtime_error("Invalid worm or generating cutter parameters");
        add(cap.Face(),end?"end":"start");
    }
    sewing.Perform();
    if(sewing.NbFreeEdges()!=0||sewing.NbMultipleEdges()!=0||sewing.SewedShape().ShapeType()!=TopAbs_SHELL)
        throw std::runtime_error("Invalid worm or generating cutter parameters");
    auto solid=BRepBuilderAPI_MakeSolid(TopoDS::Shell(sewing.SewedShape())).Solid();
    BRepLib::SameParameter(solid,1e-8,true);
    if(!BRepLib::OrientClosedSolid(solid)||!BRepCheck_Analyzer(solid).IsValid())
        throw std::runtime_error("Invalid worm or generating cutter parameters");
    for(auto& face:data.faces)if(sewing.IsModifiedSubShape(face.shape))face.shape=sewing.ModifiedSubShape(face.shape);
    data.shape=solid;
    data.edges=complete_boolean_edges(data.shape,data.faces,{},owner,"worm-wheel");
    data.vertices=complete_boolean_vertices(data.shape,data.faces,data.edges,{},owner,"worm-wheel");
    return data;
}
