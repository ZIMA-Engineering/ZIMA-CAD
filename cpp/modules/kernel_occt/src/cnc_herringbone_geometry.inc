namespace cnc_herringbone_surface {
namespace cnc=gearing::cnc_herringbone;
using V=cnc::Vector;
std::vector<V> derivatives(const std::vector<V>& f){
    const unsigned n=static_cast<unsigned>(f.size()-1);cnc::resolved(n>=4);
    std::vector<V> d(n+1),rhs(n+1);std::vector<double> upper(n+1);
    constexpr std::array weights{-25.,48.,-36.,16.,-3.};
    for(unsigned j=0;j<5;++j)for(unsigned k=0;k<3;++k){d[0][k]+=weights[j]*f[j][k]*n/12;d[n][k]-=weights[j]*f[n-j][k]*n/12;}
    for(unsigned i=1;i<n;++i){auto value=cnc::scale(cnc::subtract(f[i+1],f[i-1]),3*n);
        if(i==1)value=cnc::subtract(value,d[0]);if(i==n-1)value=cnc::subtract(value,d[n]);
        const double divisor=4-upper[i-1];upper[i]=i==n-1?0:1/divisor;
        rhs[i]=cnc::scale(cnc::subtract(value,rhs[i-1]),1/divisor);}
    for(unsigned i=n-1;i>0;--i)d[i]=cnc::subtract(rhs[i],cnc::scale(d[i+1],upper[i]));
    return d;
}
Handle(Geom_BSplineSurface) interpolate(const std::vector<std::vector<V>>& f){
    const unsigned n=static_cast<unsigned>(f.size()-1),m=static_cast<unsigned>(f.front().size()-1);
    auto du=f,dv=f,uv=f;
    for(unsigned j=0;j<=m;++j){std::vector<V> line(n+1);for(unsigned i=0;i<=n;++i)line[i]=f[i][j];
        const auto d=derivatives(line);for(unsigned i=0;i<=n;++i)du[i][j]=d[i];}
    for(unsigned i=0;i<=n;++i){dv[i]=derivatives(f[i]);uv[i]=derivatives(du[i]);}
    NCollection_Array2<gp_Pnt> poles(1,3*n+1,1,3*m+1);
    for(unsigned i=0;i<n;++i)for(unsigned j=0;j<m;++j)for(unsigned a=0;a<2;++a)for(unsigned b=0;b<2;++b){
        const int x=3*i+3*a+1,y=3*j+3*b+1,su=a?-1:1,sv=b?-1:1;
        const auto& q=f[i+a][j+b];const auto u=cnc::scale(du[i+a][j+b],double(su)/(3*n));
        const auto v=cnc::scale(dv[i+a][j+b],double(sv)/(3*m)),mixed=cnc::scale(uv[i+a][j+b],double(su*sv)/(9*n*m));
        const auto add=[](V x,V y){return cnc::subtract(x,cnc::scale(y,-1));};
        const auto assign=[&](int row,int col,V value){poles(row,col)=gp_Pnt(value[0],value[1],value[2]);};
        assign(x,y,q);assign(x+su,y,add(q,u));assign(x,y+sv,add(q,v));assign(x+su,y+sv,add(add(add(q,u),v),mixed));
    }
    NCollection_Array1<double> ku(1,n+1),kv(1,m+1);NCollection_Array1<int> mu(1,n+1),mv(1,m+1);
    for(unsigned i=0;i<=n;++i){ku(i+1)=double(i)/n;mu(i+1)=i==0||i==n?4:3;}
    for(unsigned i=0;i<=m;++i){kv(i+1)=double(i)/m;mv(i+1)=i==0||i==m?4:3;}
    Handle(Geom_BSplineSurface) result=new Geom_BSplineSurface(poles,ku,kv,mu,mv,3,3);
    // Remove only numerical duplicate knots. Geometric refinement is controlled
    // by the independent analytic witnesses below, not by shape simplification.
    for(int i=result->NbUKnots()-1;i>=2;--i)result->RemoveUKnot(i,1,1e-10);
    for(int i=result->NbVKnots()-1;i>=2;--i)result->RemoveVKnot(i,1,1e-10);
    for(int i=result->NbUKnots()-1;i>=2;--i)result->RemoveUKnot(i,0,1e-11);
    for(int i=result->NbVKnots()-1;i>=2;--i)result->RemoveVKnot(i,0,1e-11);
    return result;
}
struct Patch {
    std::string role;
    std::function<V(double,double)> point;
    Handle(Geom_BSplineSurface) surface;
};
bool fit(std::vector<Patch>& patches,unsigned nu,double tolerance){
    for(unsigned nv=16;nv<=256;nv*=2){
        double error=0;
        for(auto& patch:patches){
            std::vector<std::vector<V>> values(nu+1,std::vector<V>(nv+1));
            for(unsigned i=0;i<=nu;++i)for(unsigned j=0;j<=nv;++j)values[i][j]=patch.point(double(i)/nu,double(j)/nv);
            patch.surface=interpolate(values);
            for(unsigned i=0;i<nu;++i)for(unsigned j=0;j<nv;++j)
            for(double a:{.25,.5,.75})for(double b:{.25,.5,.75}){
                const double u=(i+a)/nu,v=(j+b)/nv;const auto q=patch.point(u,v);
                error=std::max(error,patch.surface->Value(u,v).Distance(gp_Pnt(q[0],q[1],q[2])));
            }
        }
        if(error<=tolerance*.2)return true;
    }
    return false;
}
}

PrimitiveData make_cnc_herringbone_data(const Sweep3DRequest& request,const std::string& owner){
    validate_sweep3d(request);
    const bool profiling=std::getenv("ZIMA_CPP_PROFILE_COMMAND")!=nullptr;
    auto stamp=profiling?std::chrono::steady_clock::now():std::chrono::steady_clock::time_point{};
    const auto phase=[&](const char* name){if(!profiling)return;const auto now=std::chrono::steady_clock::now();
        std::fprintf(stderr,"CNC herringbone %s %.6f s\n",name,std::chrono::duration<double>(now-stamp).count());stamp=now;};
    namespace cnc=gearing::cnc_herringbone;using cnc_herringbone_surface::Patch;
    const auto& law=*request.cnc_herringbone;const auto& p=law.parameters;
    const cnc::Envelope envelope(p);cnc::ThreePassFloor floor(envelope);
    const double half=law.width*.5,L=p.finishing_half_width,turn=2*gearing::pi/p.teeth;
    std::vector<double> stations{-half};if(half>L){stations.push_back(-L);stations.push_back(L);}stations.push_back(half);
    std::vector<std::vector<Patch>> strips;
    const bool has_floor=p.finishing_arc>0;
    std::size_t floor_strip=0;
    for(std::size_t interval=0;interval+1<stations.size();++interval){
        const double low=stations[interval],high=stations[interval+1];std::vector<Patch> patches;
        const std::string station_role=high<=-L?"lower":low>=L?"upper":"transition";
        constexpr std::array names{"nose","land","flank","extension"};
        for(unsigned side=0;side<2;++side)for(unsigned role=0;role<4;++role){const int sign=side?1:-1;
            patches.push_back({station_role+":"+(side?"right:":"left:")+names[role],
                [&,low,high,role,sign](double u,double v){return envelope.at(role,u,low+(high-low)*v,sign,sign).point;},{}});}
        if(has_floor&&station_role=="transition"){
            floor_strip=interval;
            for(int lower:{-1,0})for(bool second:{false,true})patches.push_back({
                "floor:"+std::to_string(lower)+(second?":next":":previous"),
                [&,low,high,lower,second](double u,double v){return floor.at(lower,second,u,low+(high-low)*v);},{}});
        }
        strips.push_back(std::move(patches));
    }
    bool fitted=false;
    // All strips share the same U grid: their boundary curves must be identical
    // before sewing, even when axial refinement differs between strips.
    for(unsigned nu=16;nu<=64&&!fitted;nu*=2){fitted=true;
        for(auto& strip:strips)if(!cnc_herringbone_surface::fit(strip,nu,law.surface_tolerance)){fitted=false;break;}}
    cnc::resolved(fitted);
    phase("analytic fitting");
    BRepBuilderAPI_Sewing space_sew(1e-7);std::vector<OwnedFace> space_faces;
    const auto add_space=[&](const TopoDS_Face& face,const std::string& role){space_sew.Add(face);space_faces.push_back({face,{owner,"cnc-herringbone:"+role}});};
    for(const auto& strip:strips){
        for(const auto& patch:strip){BRepBuilderAPI_MakeFace face(patch.surface,1e-8);cnc::resolved(face.IsDone());add_space(face.Face(),patch.role);}
        const auto a=BRepBuilderAPI_MakeEdge(strip[3].surface->UIso(1)).Edge(),b=BRepBuilderAPI_MakeEdge(strip[7].surface->UIso(1)).Edge();
        add_space(BRepFill::Face(a,b),"outside-blank");
    }
    for(unsigned end:{0u,1u}){
        const auto& strip=end?strips.back():strips.front();const double v=end;BRepBuilderAPI_MakeWire wire;
        for(unsigned role=0;role<4;++role)wire.Add(BRepBuilderAPI_MakeEdge(strip[role].surface->VIso(v)).Edge());
        wire.Add(BRepBuilderAPI_MakeEdge(strip[3].surface->Value(1,v),strip[7].surface->Value(1,v)).Edge());
        for(int role=7;role>=4;--role)wire.Add(TopoDS::Edge(BRepBuilderAPI_MakeEdge(strip[role].surface->VIso(v)).Edge().Reversed()));
        if(has_floor&&half<L){const auto& middle=strips[floor_strip];
            for(int role=11;role>=8;--role){auto edge=BRepBuilderAPI_MakeEdge(middle[role].surface->VIso(v)).Edge();
                if(role%2==0)edge=TopoDS::Edge(edge.Reversed());wire.Add(edge);}}
        cnc::resolved(wire.IsDone());BRepBuilderAPI_MakeFace cap(gp_Pln(gp_Pnt(0,0,end?half:-half),gp_Dir(0,0,1)),wire.Wire());
        cnc::resolved(cap.IsDone());add_space(cap.Face(),end?"tool-upper":"tool-lower");
    }
    space_sew.Perform();cnc::resolved(space_sew.NbFreeEdges()==0&&space_sew.NbMultipleEdges()==0&&space_sew.SewedShape().ShapeType()==TopAbs_SHELL);
    auto space=BRepBuilderAPI_MakeSolid(TopoDS::Shell(space_sew.SewedShape())).Solid();
    cnc::resolved(BRepLib::OrientClosedSolid(space)&&BRepCheck_Analyzer(space).IsValid());
    for(auto& f:space_faces)if(space_sew.IsModified(f.shape))f.shape=space_sew.Modified(f.shape);
    phase("cutter-space sewing");

    // Calculate one exact angular sector, then replicate its exterior faces.
    // The wedge's two radial interfaces are internal to the resulting Body.
    const double start=gearing::pi/2-turn/2;
    const gp_Ax2 axis(gp_Pnt(0,0,-half),gp_Dir(0,0,1),gp_Dir(std::cos(start),std::sin(start),0));
    PrimitiveData sector;sector.shape=BRepPrimAPI_MakeCylinder(axis,envelope.tool.profile.ra,law.width,turn).Shape();
    for(TopExp_Explorer it(sector.shape,TopAbs_FACE);it.More();it.Next()){
        const auto face=TopoDS::Face(it.Current());BRepAdaptor_Surface surface(face);std::string role;
        if(surface.GetType()==GeomAbs_Cylinder)role="tip";
        else if(surface.GetType()==GeomAbs_Plane){const auto plane=surface.Plane();
            role=std::abs(plane.Axis().Direction().Z())>.9?(plane.Location().Z()<0?"lower":"upper"):"radial-interface";}
        cnc::resolved(!role.empty());sector.faces.push_back({face,{owner,"cnc-herringbone:"+role}});
    }
    NCollection_List<TopoDS_Shape> objects,tools;objects.Append(sector.shape);std::vector<OwnedFace> cutters;
    for(unsigned tooth=0;tooth<p.teeth;++tooth){gp_Trsf t;t.SetRotation(gp_Ax1(gp_Pnt(0,0,0),gp_Dir(0,0,1)),turn*tooth);
        BRepBuilderAPI_Transform copy(space,t,true);tools.Append(copy.Shape());
        for(const auto& f:space_faces){auto ref=f.reference;ref.semantic_key+="/space:"+std::to_string(tooth);cutters.push_back({copy.ModifiedShape(f.shape),std::move(ref)});}}
    BRepAlgoAPI_Cut cut;cut.SetArguments(objects);cut.SetTools(tools);cut.SetNonDestructive(true);cut.SetFuzzyValue(1e-7);cut.SetRunParallel(true);cut.Build();
    cnc::resolved(cut.IsDone()&&!cut.HasErrors()&&BRepCheck_Analyzer(cut.Shape()).IsValid());
    sector.faces=propagate_topology(cut,sector.faces,cutters);sector.shape=cut.Shape();
    phase("sector cutting");
    BRepBuilderAPI_Sewing gear_sew(1e-7);PrimitiveData result;
    for(TopExp_Explorer it(sector.shape,TopAbs_FACE);it.More();it.Next()){
        const auto face=TopoDS::Face(it.Current());BRepAdaptor_Surface surface(face);
        if(surface.GetType()==GeomAbs_Plane){const auto plane=surface.Plane();
            if(std::abs(plane.Axis().Direction().Z())<1e-10&&plane.Distance(gp_Pnt(0,0,0))<1e-7)continue;}
        const auto owned=std::ranges::find_if(sector.faces,[&](const auto& f){return f.shape.IsSame(face);});
        cnc::resolved(owned!=sector.faces.end());
        for(unsigned tooth=0;tooth<p.teeth;++tooth){gp_Trsf t;t.SetRotation(gp_Ax1(gp_Pnt(0,0,0),gp_Dir(0,0,1)),turn*tooth);
            BRepBuilderAPI_Transform copy(face,t,true);gear_sew.Add(copy.Shape());auto ref=owned->reference;
            ref.semantic_key+="/sector:"+std::to_string(tooth);result.faces.push_back({copy.Shape(),std::move(ref)});}
    }
    gear_sew.Perform();cnc::resolved(gear_sew.NbFreeEdges()==0&&gear_sew.NbMultipleEdges()==0&&gear_sew.SewedShape().ShapeType()==TopAbs_SHELL);
    auto solid=BRepBuilderAPI_MakeSolid(TopoDS::Shell(gear_sew.SewedShape())).Solid();
    cnc::resolved(BRepLib::OrientClosedSolid(solid)&&BRepCheck_Analyzer(solid).IsValid());result.shape=solid;
    for(auto& f:result.faces)if(gear_sew.IsModified(f.shape))f.shape=gear_sew.Modified(f.shape);
    phase("gear replication and sewing");
    gp_Trsf frame;frame.SetDisplacement(gp_Ax3{},gp_Ax3(gp_Pnt(law.origin.x,law.origin.y,law.origin.z),
        gp_Dir(law.normal.x,law.normal.y,law.normal.z),gp_Dir(law.x_axis.x,law.x_axis.y,law.x_axis.z)));
    BRepBuilderAPI_Transform placed(result.shape,frame,true);for(auto& f:result.faces)f.shape=placed.ModifiedShape(f.shape);result.shape=placed.Shape();
    result.faces=complete_boolean_faces(result.shape,result.faces,{}, {},owner,"cnc-herringbone",{});
    result.edges=complete_boolean_edges(result.shape,result.faces,{},owner,"cnc-herringbone");
    result.vertices=complete_boolean_vertices(result.shape,result.faces,result.edges,{},owner,"cnc-herringbone");
    phase("placement and reference identities");
    return result;
}
