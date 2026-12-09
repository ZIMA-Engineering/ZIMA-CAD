// A through-slot with semicircular ends intersects both walls of a tube.
// Its end sections have two mathematically valid support intersections: the
// Fillet must retain the local branch, including when the route is reversed.
void verify_cylindrical_slot_fillet() {
    using namespace zima::kernel;
    // Adaptive integration is required when the same curved trim is split
    // differently by the reversed route. The default fixed quadrature can
    // disagree even for equivalent cylindrical/BSpline domains.
    const auto volume=[](const TopoDS_Shape& shape) {
        GProp_GProps properties;
        BRepGProp::VolumeProperties(shape,properties,1.e-10);
        return properties.Mass();
    };
    const auto tube=BRepAlgoAPI_Cut(BRepPrimAPI_MakeCylinder(80.,110.).Shape(),
        BRepPrimAPI_MakeCylinder(60.,110.).Shape()).Shape();
    BRepBuilderAPI_MakeWire outline;
    outline.Add(BRepBuilderAPI_MakeEdge(gp_Pnt(-30,-100,43),gp_Pnt(30,-100,43)).Edge());
    outline.Add(BRepBuilderAPI_MakeEdge(GC_MakeArcOfCircle(
        gp_Pnt(30,-100,43),gp_Pnt(42,-100,55),gp_Pnt(30,-100,67)).Value()).Edge());
    outline.Add(BRepBuilderAPI_MakeEdge(gp_Pnt(30,-100,67),gp_Pnt(-30,-100,67)).Edge());
    outline.Add(BRepBuilderAPI_MakeEdge(GC_MakeArcOfCircle(
        gp_Pnt(-30,-100,67),gp_Pnt(-42,-100,55),gp_Pnt(-30,-100,43)).Value()).Edge());
    const auto tool=BRepPrimAPI_MakePrism(BRepBuilderAPI_MakeFace(outline.Wire()).Face(),gp_Vec(0,200,0)).Shape();
    const auto input=BRepAlgoAPI_Cut(tube,tool).Shape();
    require(BRepCheck_Analyzer(input,true,false,true).IsValid(),"Cylindrical slot fixture is invalid");
    NCollection_IndexedDataMap<TopoDS_Shape,NCollection_List<TopoDS_Shape>,TopTools_ShapeMapHasher> adjacency;
    TopExp::MapShapesAndAncestors(input,TopAbs_EDGE,TopAbs_FACE,adjacency);
    std::vector<TopoDS_Edge> route;
    for(int i=1;i<=adjacency.Extent();++i) {
        const auto edge=TopoDS::Edge(adjacency.FindKey(i));
        const BRepAdaptor_Curve curve(edge);
        const auto middle=curve.Value(.5*(curve.FirstParameter()+curve.LastParameter()));
        if(middle.Y()>-50.||middle.Z()<42.||middle.Z()>68.)continue;
        bool outer=false,slot=false;
        for(const auto& face:adjacency.FindFromIndex(i)) {
            const BRepAdaptor_Surface surface(TopoDS::Face(face));
            if(surface.GetType()==GeomAbs_Cylinder) {
                outer=outer||std::abs(surface.Cylinder().Radius()-80.)<1.e-7;
                slot=slot||std::abs(surface.Cylinder().Radius()-12.)<1.e-7;
            }else if(surface.GetType()==GeomAbs_Plane)slot=true;
        }
        if(outer&&slot)route.push_back(edge);
    }
    require(route.size()==4,"Cylindrical slot lost its four-edge closed route");
    const double input_volume=volume(input);
    unsigned failures{};
    for(double radius:{.2,1.,3.}) {
        std::optional<double> expected;
        for(double tolerance:{1.e-7,1.e-6})for(bool reversed:{false,true}) {
          try {
            auto selected=route;
            if(reversed){std::ranges::reverse(selected);for(auto& edge:selected)edge.Reverse();}
            const std::array counts{selected.size()};
            const auto result=occt_planar_edge_fillet(input,selected,radius,tolerance,{},
                OcctPlanarEdgeFilletEndMode::Perpendicular,counts);
            BRepCheck_Analyzer exact_check(result.shape,true,false,true);
            if(!exact_check.IsValid()) {
                std::cerr<<"Slot volume="<<volume(result.shape)<<" input="<<input_volume<<'\n';
                for(TopExp_Explorer it(result.shape,TopAbs_EDGE);it.More();it.Next()) {
                    const auto checked=exact_check.Result(it.Current());if(checked.IsNull())continue;
                    for(checked->InitContextIterator();checked->MoreShapeInContext();checked->NextShapeInContext())
                        for(auto status:checked->StatusOnShape())if(status!=BRepCheck_NoError&&checked->ContextualShape().ShapeType()==TopAbs_FACE) {
                            const auto edge=TopoDS::Edge(it.Current());const auto face=TopoDS::Face(checked->ContextualShape());
                            BRepLib_CheckCurveOnSurface error(edge,face);error.Perform();
                            BRepAdaptor_Curve curve(edge);const auto a=curve.Value(curve.FirstParameter()),b=curve.Value(curve.LastParameter());
                            std::cerr<<"Slot status="<<int(status)<<" surface="<<int(BRepAdaptor_Surface(face).GetType())
                                <<" tolerance="<<BRep_Tool::Tolerance(edge)<<" residual="<<(error.IsDone()?error.MaxDistance():-1.)
                                <<" from="<<a.X()<<','<<a.Y()<<','<<a.Z()<<" to="<<b.X()<<','<<b.Y()<<','<<b.Z()<<'\n';
                        }
                }
            }
            require(exact_check.IsValid(),"Cylindrical slot Fillet has invalid topology or pcurves");
            NCollection_IndexedMap<TopoDS_Shape,TopTools_ShapeMapHasher> solids,rounded;
            TopExp::MapShapes(result.shape,TopAbs_SOLID,solids);
            if(solids.Extent()!=1)for(const auto& solid:solids) {
                Bnd_Box bounds;BRepBndLib::Add(solid,bounds);double x0,y0,z0,x1,y1,z1;bounds.Get(x0,y0,z0,x1,y1,z1);
                std::cerr<<"Slot component volume="<<volume(solid)<<" bounds="<<x0<<','<<y0<<','<<z0<<" / "<<x1<<','<<y1<<','<<z1<<'\n';
            }
            require(solids.Extent()==1,"Cylindrical slot Fillet is not one solid");
            require(result.fillet_faces.size()==route.size(),"Cylindrical slot Fillet lost source-edge ancestry");
            for(const auto& faces:result.fillet_faces) {
                require(!faces.empty(),"Cylindrical slot Fillet omitted a route member");
                for(const auto& face:faces)rounded.Add(face);
            }
            NCollection_IndexedDataMap<TopoDS_Shape,NCollection_List<TopoDS_Shape>,TopTools_ShapeMapHasher> contacts;
            TopExp::MapShapesAndAncestors(result.shape,TopAbs_EDGE,TopAbs_FACE,contacts);
            unsigned support_seams{};double max_angle{};
            for(int i=1;i<=contacts.Extent();++i) {
                const auto& faces=contacts.FindFromIndex(i);
                require(faces.Size()==2,"Cylindrical slot Fillet has an open or non-manifold edge");
                auto it=faces.begin();const auto a=TopoDS::Face(*it++),b=TopoDS::Face(*it);
                if(rounded.Contains(a)==rounded.Contains(b))continue;
                ++support_seams;
                const auto edge=TopoDS::Edge(contacts.FindKey(i));
                for(double fraction:{.05,.1,.25,.5,.75,.9,.95}) {
                    const auto normal=[&](const TopoDS_Face& face) {
                        double lo,hi;const auto pc=BRep_Tool::CurveOnSurface(edge,face,lo,hi);
                        require(!pc.IsNull(),"Cylindrical slot contact has no pcurve");
                        const auto uv=pc->Value(lo+fraction*(hi-lo));gp_Pnt p;gp_Vec du,dv;
                        BRepAdaptor_Surface(face).D1(uv.X(),uv.Y(),p,du,dv);
                        return gp_Dir(du.Crossed(dv));
                    };
                    const double dot=std::clamp(std::abs(normal(a).Dot(normal(b))),0.,1.);
                    max_angle=std::max(max_angle,std::acos(dot));
                }
            }
            require(support_seams>=8,"Cylindrical slot Fillet lost a tangent contact");
            require(max_angle<1.e-4,"Cylindrical slot Fillet is not tangent to its supports");
            const double actual=volume(result.shape);
            if(expected)std::cout<<"Slot volume difference="<<std::setprecision(15)<<actual-*expected<<std::endl;
            require(actual<input_volume&&actual>input_volume-1000.,"Cylindrical slot Fillet changed the wrong material region");
            if(expected)require(std::abs(actual-*expected)<1.e-4,"Cylindrical slot Fillet depends on selection order or merge tolerance");
            else expected=actual;
            const auto outside=BRepAlgoAPI_Cut(result.shape,input).Shape();
            require(volume(outside)<1.e-5,"Convex slot Fillet added material outside the input");
            std::cout<<"Cylindrical slot R="<<radius<<" tolerance="<<tolerance<<" reverse="<<reversed
                <<" max_contact_radians="<<max_angle<<" ms="<<result.metrics.preparation_ms+result.metrics.boolean_ms+result.metrics.validation_ms<<std::endl;
          } catch(const std::exception& error) {
            ++failures;std::cerr<<"Cylindrical slot FAIL R="<<radius<<" tolerance="<<tolerance<<" reverse="<<reversed<<": "<<error.what()<<std::endl;
          }
        }
    }
    near(volume(input),input_volume,"Cylindrical slot Fillet mutated its source");
    require(failures==0,"Cylindrical slot Fillet regression matrix failed");
}
