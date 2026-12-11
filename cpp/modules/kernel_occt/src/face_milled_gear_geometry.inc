// Trim the bounded common-cutter envelope by exact normal-section boundaries.
// In particular, do not connect equal cutter azimuths with ruled end caps: on
// the pinion these caps can self-intersect even when ordinary BRep checks pass.
PrimitiveData make_face_milled_gear_data(const Sweep3DRequest& request,const std::string& owner) {
    validate_sweep3d(request);
    const auto& law=*request.face_milled_gear;const auto& p=law.parameters;
    const gearing::FaceMilledGearDomain domain(p,law.member,law.negative_width,law.positive_width);
    const auto& pitch=domain.envelope.pitch;
    const double d=domain.delta,R=domain.radius,low=R-law.negative_width,high=R+law.positive_width;
    const auto check=[](bool yes){if(!yes)throw std::runtime_error("Invalid face-milled gear geometry");};
    const auto point=[&](double s,double h){return gp_Pnt(s*std::sin(d)+h*std::cos(d),0,s*std::cos(d)-h*std::sin(d));};
    const auto tip0=point(low,pitch.addendum[law.member]),tip1=point(high,pitch.addendum[law.member]);
    const auto root0=point(low,-pitch.dedendum[law.member]),root1=point(high,-pitch.dedendum[law.member]);
    const auto revolved=[&](const std::vector<gp_Pnt>& points,const std::vector<std::string>& roles){
        BRepBuilderAPI_MakeWire wire;std::vector<TopoDS_Edge> edges;
        for(std::size_t i=0;i<points.size();++i){
            BRepBuilderAPI_MakeEdge edge(points[i],points[(i+1)%points.size()]);check(edge.IsDone());
            edges.push_back(edge.Edge());wire.Add(edge.Edge());
        }
        check(wire.IsDone());BRepBuilderAPI_MakeFace face(wire.Wire());check(face.IsDone());
        BRepPrimAPI_MakeRevol revolve(face.Face(),gp_Ax1(gp_Pnt(0,0,0),gp_Dir(0,0,1)));check(revolve.IsDone());
        PrimitiveData result;result.shape=revolve.Shape();
        for(std::size_t i=0;i<edges.size();++i)for(const auto& generated:revolve.Generated(edges[i]))
            if(generated.ShapeType()==TopAbs_FACE)result.faces.push_back({generated,{owner,"face-milled:"+roles[i]}});
        check(BRepCheck_Analyzer(result.shape).IsValid());return result;
    };
    // Keep the mathematical root envelope inside the partitioning operand.
    // A coincident approximate root surface on the operand boundary creates
    // ambiguous Boolean cells. This temporary margin never enters the result.
    const double margin=std::min(p.module,.5*root0.X()/std::cos(d));
    auto ring=revolved({tip0,tip1,point(high,-pitch.dedendum[law.member]-margin),point(low,-pitch.dedendum[law.member]-margin)},
        {"tip","heel","partition-interior","toe"});
    const gearing::HypoidSurfaceGrid grid(p,law.member,domain.theta_low,domain.theta_high,law.surface_tolerance);
    NCollection_List<TopoDS_Shape> objects,surfaces;objects.Append(ring.shape);
    std::vector<OwnedFace> authored;
    constexpr std::array names{"floor","root","flank"};
    for(unsigned side=0;side<2;++side)for(unsigned branch=0;branch<3;++branch) {
        const auto& u=grid.u[branch];const auto& v=grid.v;const int n=int(u.size()),m=int(v.size());
        NCollection_Array2<gp_Pnt> poles(1,3*(n-1)+1,1,3*(m-1)+1);
        NCollection_Array1<double> ku(1,n),kv(1,m);NCollection_Array1<int> mu(1,n),mv(1,m);
        for(int i=0;i<n;++i){ku(i+1)=u[i];mu(i+1)=i==0||i==n-1?4:3;}
        for(int j=0;j<m;++j){kv(j+1)=v[j];mv(j+1)=j==0||j==m-1?4:3;}
        for(int i=1;i<n;++i)for(int j=1;j<m;++j){
            const auto patch=grid.patch(branch,u[i-1],u[i],v[j-1],v[j],side?1:-1);
            for(int a=0;a<4;++a)for(int b=0;b<4;++b){const auto& q=patch.poles[a][b];poles(3*(i-1)+a+1,3*(j-1)+b+1)=gp_Pnt(q[0],q[1],q[2]);}
        }
        Handle(Geom_BSplineSurface) surface=new Geom_BSplineSurface(poles,ku,kv,mu,mv,3,3);
        for(int i=surface->NbUKnots()-1;i>=2;--i)surface->RemoveUKnot(i,2,1e-10);
        for(int i=surface->NbVKnots()-1;i>=2;--i)surface->RemoveVKnot(i,2,1e-10);
        BRepBuilderAPI_MakeFace face(surface,1e-8);check(face.IsDone());surfaces.Append(face.Face());
        authored.push_back({face.Face(),{owner,std::string(side?"right-":"left-")+names[branch]}});
    }
    BRepAlgoAPI_Splitter split;split.SetArguments(objects);split.SetTools(surfaces);
    split.SetNonDestructive(true);split.SetFuzzyValue(1e-7);split.Build();check(split.IsDone()&&!split.HasErrors());
    // Select the tooth (pinion) or tooth space (wheel) at the middle of the
    // actual width, including one-sided widths whose reference plane is an end.
    const double station=(domain.low+domain.high)*.5;
    const double t=-domain.envelope.join_height/(domain.envelope.outer_height-domain.envelope.join_height);
    std::array<double,2> angles{};
    for(unsigned i=0;i<2;++i){const int side=i?1:-1;
        const auto q=domain.point(2,t,domain.theta_at(2,t,side,station),side);angles[i]=std::atan2(q[1],q[0]);}
    const double angle=angles[0]+.5*std::remainder(angles[1]-angles[0],2*std::numbers::pi);
    const auto base=point(R+station,0);
    const gp_Pnt seed(base.X()*std::cos(angle),base.X()*std::sin(angle),base.Z());
    PrimitiveData cell;unsigned count=0;
    for(TopExp_Explorer it(split.Shape(),TopAbs_SOLID);it.More();it.Next()){
        ++count;BRepClass3d_SolidClassifier classifier(it.Current(),seed,1e-7);
        if(classifier.State()==TopAbs_IN){check(cell.shape.IsNull());cell.shape=it.Current();}
    }
    check(count==2&&!cell.shape.IsNull()&&BRepCheck_Analyzer(cell.shape).IsValid());
    cell.faces=propagate_topology(split,ring.faces,authored);
    NCollection_IndexedMap<TopoDS_Shape,TopTools_ShapeMapHasher> actual;
    TopExp::MapShapes(cell.shape,TopAbs_FACE,actual);
    std::erase_if(cell.faces,[&](const auto& f){return !actual.Contains(f.shape);});
    check(std::ranges::none_of(cell.faces,[](const auto& f){return f.reference.semantic_key=="face-milled:partition-interior";}));
    PrimitiveData copies;BRep_Builder builder;TopoDS_Compound compound;builder.MakeCompound(compound);
    const unsigned teeth=law.member?p.wheel_teeth:p.pinion_teeth;
    for(unsigned i=0;i<teeth;++i){
        gp_Trsf turn;turn.SetRotation(gp_Ax1(gp_Pnt(0,0,0),gp_Dir(0,0,1)),2*std::numbers::pi*i/teeth);
        BRepBuilderAPI_Transform rotated(cell.shape,turn,true);builder.Add(compound,rotated.Shape());
        for(const auto& f:cell.faces){auto ref=f.reference;ref.semantic_key="face-milled:tooth:"+std::to_string(i)+":"+ref.semantic_key;
            copies.faces.push_back({rotated.ModifiedShape(f.shape),std::move(ref)});}
    }
    copies.shape=compound;
    PrimitiveData result=law.member?
        revolved({tip0,tip1,root1,gp_Pnt(0,0,root1.Z()),gp_Pnt(0,0,root0.Z()),root0},{"tip","heel","heel-core","axis","toe-core","toe"}):
        revolved({root0,root1,gp_Pnt(0,0,root1.Z()),gp_Pnt(0,0,root0.Z())},{"root","heel-core","axis","toe-core"});
    const auto combine=[&](auto& operation){
        NCollection_List<TopoDS_Shape> a,b;a.Append(result.shape);b.Append(copies.shape);
        operation.SetArguments(a);operation.SetTools(b);operation.SetNonDestructive(true);operation.SetFuzzyValue(1e-7);
        operation.Build();check(operation.IsDone()&&!operation.HasErrors());
        result.faces=propagate_topology(operation,result.faces,copies.faces);result.shape=operation.Shape();
    };
    if(law.member){BRepAlgoAPI_Cut cut;combine(cut);}else{BRepAlgoAPI_Fuse fuse;combine(fuse);}
    check(BRepAlgoAPI_Check(result.shape,false,true).IsValid());count=0;
    for(TopExp_Explorer it(result.shape,TopAbs_SOLID);it.More();it.Next())++count;check(count==1);
    actual.Clear();TopExp::MapShapes(result.shape,TopAbs_FACE,actual);
    std::erase_if(result.faces,[&](const auto& f){return !actual.Contains(f.shape);});
    gp_Trsf frame;frame.SetDisplacement(gp_Ax3{},gp_Ax3(gp_Pnt(law.origin.x,law.origin.y,law.origin.z),
        gp_Dir(law.normal.x,law.normal.y,law.normal.z),gp_Dir(law.x_axis.x,law.x_axis.y,law.x_axis.z)));
    gp_Trsf center;center.SetTranslation(gp_Vec(0,0,-domain.axis_origin));
    gp_Trsf mirror;if(law.left_hand)mirror.SetMirror(gp_Ax2(gp_Pnt(0,0,0),gp_Dir(0,1,0)));
    BRepBuilderAPI_Transform placed(result.shape,frame*mirror*center,true);
    for(auto& f:result.faces)f.shape=placed.ModifiedShape(f.shape);result.shape=placed.Shape();
    result.faces=complete_boolean_faces(result.shape,result.faces,{}, {},owner,"face-milled",{});
    result.edges=complete_boolean_edges(result.shape,result.faces,{},owner,"face-milled");
    result.vertices=complete_boolean_vertices(result.shape,result.faces,result.edges,{},owner,"face-milled");
    return result;
}
