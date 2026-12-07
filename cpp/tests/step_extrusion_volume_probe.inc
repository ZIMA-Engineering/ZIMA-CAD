// Read-only mathematical feasibility probe. This is not a product analysis
// path. For S(u,v)=C(u)+vD, (S-O).(Su x Sv)/3 is independent of v. Green's
// theorem reduces its face flux to -integral (v-v0)*flux(u)*du on the real
// oriented trimming loops. This removes nested prefix integration in u.
// Surface knot crossings of general curved pcurves still need certification
// before any production use; numerical agreement alone is not that proof.
auto candidate_extrusion_volume(const TopoDS_Face& face,const gp_Pnt& location,double tolerance) {
    return std::getenv("ZIMA_CPP_VERIFY_EXTRUSION_BY_PARTS")?
        kernel::detail::try_extrusion_volume_integral(face,location,tolerance):
        kernel::detail::try_cached_extrusion_volume_integral(face,location,tolerance);
}
// Test oracle: retain the original nested surface integral, but explicitly
// partition every pcurve and surface knot. Fixed Gauss rules of increasing
// order provide an independent check on the integration-by-parts reduction.
double nested_extrusion_face_oracle(const TopoDS_Face& face,const gp_Pnt& location,int order) {
    BRepGProp_Face surface(face,true);BRepGProp_Domain domain(face);
    double u0,u1,v0,v1;surface.Bounds(u0,u1,v0,v1);
    const auto knots=surface.GetUKnots(u0,u1);
    struct Inner final:math_Function {
        BRepGProp_Face& surface;const gp_Pnt& location;double v{};
        Inner(BRepGProp_Face& s,const gp_Pnt& p):surface(s),location(p){}
        bool Value(double u,double& value) override {
            gp_Pnt p;gp_Vec normal;surface.Normal(u,v,p,normal);
            value=gp_Vec(location,p).Dot(normal)/3.;return std::isfinite(value);
        }
    } inner(surface,location);
    struct Outer final:math_Function {
        BRepGProp_Face& surface;Inner& inner;std::vector<double> knots;int order;
        Outer(BRepGProp_Face& s,Inner& i,std::vector<double> k,int n):surface(s),inner(i),knots(std::move(k)),order(n){}
        bool Value(double t,double& value) override {
            gp_Pnt2d p;gp_Vec2d tangent;surface.D12d(t,p,tangent);inner.v=p.Y();
            value=0.;if(tangent.Y()==0.)return true;
            for(std::size_t i=0;i+1<knots.size()&&knots[i]<p.X();++i) {
                math_GaussSingleIntegration integral(inner,knots[i],std::min(p.X(),knots[i+1]),order);
                if(!integral.IsDone())return false;value+=integral.Value();
            }
            value*=tangent.Y();return std::isfinite(value);
        }
    } outer(surface,inner,{},order);
    for(int i=knots->Lower();i<=knots->Upper();++i)outer.knots.push_back(knots->Value(i));
    double value=0.;
    for(;domain.More();domain.Next()) {
        require(surface.Load(domain.Value()),"Nested oracle lost pcurve");
        NCollection_Array1<double> trim_knots(1,surface.LIntSubs()+1);surface.LKnots(trim_knots);
        std::vector<double> partitions{surface.FirstParameter(),surface.LastParameter()};
        for(const auto t:trim_knots)if(t>partitions[0]&&t<partitions[1])partitions.push_back(t);
        std::sort(partitions.begin(),partitions.end());
        for(std::size_t i=0;i+1<partitions.size();++i) {
            // Subdivision also isolates support-knot crossings independently
            // of the reduction helper's monotonicity/bisection implementation.
            for(int j=0;j<8;++j) {
                const auto a=std::lerp(partitions[i],partitions[i+1],j/8.);
                const auto b=std::lerp(partitions[i],partitions[i+1],(j+1)/8.);
                math_GaussSingleIntegration integral(outer,a,b,order);
                require(integral.IsDone(),"Nested oracle failed");value+=integral.Value();
            }
        }
    }
    return value;
}
double extrusion_volume_probe(const TopoDS_Shape& loaded,double expected,bool guarded=false,bool require_reduction=true,
        bool verify_nested=false) {
    require(!loaded.IsNull(),"Extrusion probe has no exact solid");
    TopoDS_Compound shape;BRep_Builder builder;builder.MakeCompound(shape);
    for(TopExp_Explorer solid(loaded,TopAbs_SOLID);solid.More();solid.Next())builder.Add(shape,solid.Current());
    gp_XYZ sum(0,0,0);std::size_t count{};
    for(TopExp_Explorer it(shape,TopAbs_VERTEX);it.More();it.Next(),++count)
        sum+=BRep_Tool::Pnt(TopoDS::Vertex(it.Current())).XYZ();
    require(count>0,"Extrusion probe lacks vertices");sum/=double(count);const gp_Pnt location(sum);
    class UFlux final : public math_Function {
        BRepGProp_Face& surface_;gp_Pnt location_;double v0_;
    public:
        UFlux(BRepGProp_Face& surface,gp_Pnt location,double v0):surface_(surface),location_(location),v0_(v0){}
        bool Value(double u,double& value) override {
            gp_Pnt point;gp_Vec normal;surface_.Normal(u,v0_,point,normal);
            value=gp_Vec(location_,point).Dot(normal)/3.;return std::isfinite(value);
        }
    };
    class Flux final : public math_Function {
        BRepGProp_Face& surface_;gp_Pnt location_;double v0_;
    public:
        Flux(BRepGProp_Face& surface,gp_Pnt location,double v0):surface_(surface),location_(location),v0_(v0){}
        bool Value(double t,double& value) override {
            gp_Pnt2d uv;gp_Vec2d tangent;surface_.D12d(t,uv,tangent);
            gp_Pnt point;gp_Vec normal;surface_.Normal(uv.X(),v0_,point,normal);
            value=-(uv.Y()-v0_)*gp_Vec(location_,point).Dot(normal)*tangent.X()/3.;
            return std::isfinite(value);
        }
    };
    const auto started=std::chrono::steady_clock::now();
    long double volume=0.,absolute_error=0.,endpoint_correction=0.;
    std::size_t extrusions=0,faces=0,spans=0,unconverged=0,unsupported_trims=0,knot_crossings=0;
    double crossing_residual=0.;
    for(TopExp_Explorer it(shape,TopAbs_FACE);it.More();it.Next()) {
        const auto face=TopoDS::Face(it.Current());
        if(face.Orientation()!=TopAbs_FORWARD&&face.Orientation()!=TopAbs_REVERSED)continue;
        ++faces;BRepGProp_Face surface(face,true);BRepGProp_Domain domain(face);
        if(guarded)if(const auto value=candidate_extrusion_volume(face,location,1e-12)) {
            if(verify_nested) {
                const auto coarse=nested_extrusion_face_oracle(face,location,24);
                const auto fine=nested_extrusion_face_oracle(face,location,48);
                const auto tolerance=std::max(1e-9,std::abs(fine)*1e-12);
                std::cout<<"Independent nested face="<<faces<<" convergence="<<fine-coarse
                    <<" reduced_difference="<<value->volume-fine<<std::endl;
                require(std::abs(fine-coarse)<=tolerance,"Independent nested oracle did not converge");
                require(std::abs(value->volume-fine)<=tolerance,"Reduction differs from independent nested integral");
            }
            if(std::getenv("ZIMA_CPP_VERIFY_EXTRUSION_FACE_REDUCTION")) {
                BRepGProp_VinertGK baseline;baseline.SetLocation(location);
                const auto reached=baseline.Perform(surface,domain,1e-14,false,false);
                double ua,ub,va,vb;surface.Bounds(ua,ub,va,vb);
                std::cout<<std::setprecision(17)<<"Reduced face="<<faces<<" old="<<baseline.Mass()
                    <<" new="<<value->volume<<" difference="<<value->volume-baseline.Mass()
                    <<" reached="<<reached<<" u0="<<ua<<" u1="<<ub<<std::endl;
                const auto gauss24=nested_extrusion_face_oracle(face,location,24);
                const auto gauss48=nested_extrusion_face_oracle(face,location,48);
                std::cout<<"Nested oracle n24="<<gauss24<<" n48="<<gauss48
                    <<" convergence="<<gauss48-gauss24<<" reduced_difference="<<value->volume-gauss48<<std::endl;
                for(domain.Init();domain.More();domain.Next())if(surface.Load(domain.Value())) {
                    const auto a=surface.Value2d(surface.FirstParameter()),b=surface.Value2d(surface.LastParameter());
                    std::cout<<"Reduced trim u-start="<<a.X()<<" u-end="<<b.X()
                        <<" v-start="<<a.Y()<<" v-end="<<b.Y()<<std::endl;
                }
            }
            volume+=value->volume;absolute_error+=value->absolute_error;++extrusions;continue;
        }
        if(guarded||BRepAdaptor_Surface(face).GetType()!=GeomAbs_SurfaceOfExtrusion||!domain.More()) {
            BRepGProp_VinertGK integral;integral.SetLocation(location);
            const auto error=face.NbChildren()==0?integral.Perform(surface,1e-12,false,false):
                integral.Perform(surface,domain,1e-12,false,false);
            require(std::isfinite(error)&&error>=0.,"Original probe integration failed");
            volume+=integral.Mass();continue;
        }
        const auto begin=std::chrono::steady_clock::now();
        double u0,u1,v0,v1;surface.Bounds(u0,u1,v0,v1);
        const auto origin_v=std::midpoint(v0,v1);
        Flux flux(surface,location,origin_v);long double face_volume=0.;
        const auto support_knots=surface.GetUKnots(u0,u1);
        std::vector<double> u_knots;
        for(int i=support_knots->Lower();i<=support_knots->Upper();++i)u_knots.push_back(support_knots->Value(i));
        std::vector<std::pair<gp_Pnt2d,gp_Pnt2d>> endpoints;
        for(;domain.More();domain.Next()) {
            require(surface.Load(domain.Value()),"Extrusion probe lost a pcurve");
            endpoints.emplace_back(surface.Value2d(surface.FirstParameter()),surface.Value2d(surface.LastParameter()));
            // OCCT GetTKnots only extracts pcurve knots for BSpline surfaces;
            // LKnots also retains them on a SurfaceOfExtrusion.
            NCollection_Array1<double> source_knots(1,surface.LIntSubs()+1);surface.LKnots(source_knots);
            std::vector<double> knots{surface.FirstParameter(),surface.LastParameter()};
            for(int i=source_knots.Lower();i<=source_knots.Upper();++i)
                if(source_knots(i)>knots[0]&&source_knots(i)<knots[1])knots.push_back(source_knots(i));
            std::sort(knots.begin(),knots.end());knots.erase(std::unique(knots.begin(),knots.end()),knots.end());
            // A line or positive-weight degree-one spline is monotone in u
            // inside each of its own spans. Locate every support-knot crossing
            // there. Higher-degree trims remain explicitly uncertified.
            BRepAdaptor_Curve2d pcurve(domain.Value(),TopoDS::Face(face.Oriented(TopAbs_FORWARD)));
            const bool monotone=pcurve.GetType()==GeomAbs_Line||
                (pcurve.GetType()==GeomAbs_BSplineCurve&&pcurve.Degree()==1);
            if(monotone) {
                auto partitions=knots;
                for(std::size_t i=0;i+1<knots.size();++i) {
                    const auto ua=surface.Value2d(knots[i]).X(),ub=surface.Value2d(knots[i+1]).X();
                    for(auto k=std::upper_bound(u_knots.begin(),u_knots.end(),std::min(ua,ub));
                            k!=u_knots.end()&&*k<std::max(ua,ub);++k) {
                        auto a=knots[i],b=knots[i+1];
                        for(int iteration=0;iteration<80;++iteration) {
                            const auto mid=std::midpoint(a,b);if(mid==a||mid==b)break;
                            const auto u=surface.Value2d(mid).X();
                            if(u==*k){a=b=mid;break;}
                            if((ua<ub&&u<*k)||(ua>ub&&u>*k))a=mid;else b=mid;
                        }
                        const auto t=std::midpoint(a,b);partitions.push_back(t);++knot_crossings;
                        crossing_residual=std::max(crossing_residual,std::abs(surface.Value2d(t).X()-*k));
                    }
                }
                std::sort(partitions.begin(),partitions.end());
                partitions.erase(std::unique(partitions.begin(),partitions.end()),partitions.end());
                knots=std::move(partitions);
            } else ++unsupported_trims;
            for(std::size_t i=0;i+1<knots.size();++i) {
                const double a=knots[i],b=knots[i+1];if(!(a<b))continue;
                math_KronrodSingleIntegration integral(flux,a,b,31,1e-13,1000);
                require(integral.IsDone(),"Extrusion boundary quadrature failed");
                face_volume+=integral.Value();absolute_error+=integral.AbsolutError();++spans;
                if(integral.ErrorReached()>1e-13)++unconverged;
            }
        }
        // Integration by parts has endpoint terms. They cancel only for
        // exactly closed UV loops; imported trimming endpoints may differ.
        // Keep the terms instead of silently assuming exact closure.
        auto prefix_knots=u_knots;
        for(const auto& [a,b]:endpoints){prefix_knots.push_back(a.X());prefix_knots.push_back(b.X());}
        std::sort(prefix_knots.begin(),prefix_knots.end());
        prefix_knots.erase(std::unique(prefix_knots.begin(),prefix_knots.end()),prefix_knots.end());
        std::vector<long double> prefixes(prefix_knots.size());UFlux u_flux(surface,location,origin_v);
        for(std::size_t i=0;i+1<prefix_knots.size();++i) {
            math_KronrodSingleIntegration integral(u_flux,prefix_knots[i],prefix_knots[i+1],31,1e-13,1000);
            require(integral.IsDone(),"Extrusion prefix quadrature failed");
            prefixes[i+1]=prefixes[i]+integral.Value();
            if(integral.ErrorReached()>1e-13)++unconverged;
        }
        const auto prefix=[&](double u){return prefixes[std::lower_bound(prefix_knots.begin(),prefix_knots.end(),u)-prefix_knots.begin()];};
        long double correction=0.;
        for(const auto& [a,b]:endpoints)
            correction+=(b.Y()-origin_v)*prefix(b.X())-(a.Y()-origin_v)*prefix(a.X());
        endpoint_correction+=correction;face_volume+=correction;
        volume+=face_volume;++extrusions;
        std::cout<<"Extrusion face="<<faces<<" volume="<<std::setprecision(17)<<double(face_volume)
            <<" endpoint_correction="<<double(correction)
            <<" ms="<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count()<<std::endl;
    }
    std::cout<<std::setprecision(17)<<"Extrusion probe faces="<<faces<<" extrusions="<<extrusions
        <<" spans="<<spans<<" expected="<<expected<<" measured="<<double(volume)
        <<" difference="<<double(volume-expected)<<" relative="<<double((volume-expected)/expected)
        <<" reported_absolute_error="<<double(absolute_error)<<" unconverged="<<unconverged
        <<" endpoint_correction="<<double(endpoint_correction)<<" knot_crossings="<<knot_crossings
        <<" crossing_residual="<<crossing_residual<<" unsupported_trims="<<unsupported_trims
        <<" ms="<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count()<<std::endl;
    std::cout<<"Diagnostic only: curved trim/support knot crossings, tensor, error bounds and lifecycle are not certified\n";
    if(guarded&&require_reduction)require(extrusions>0,"Analytic probe did not exercise the guarded extrusion reduction");
    return double(volume);
}

void verify_extrusion_volume_reduction(const char* path) {
    std::vector<kernel::BodyResult> bodies;
    static_cast<void>(document::PartDocument::load(std::filesystem::u8path(path),&bodies));
    require(!bodies.empty()&&bodies.back().physical_properties_current,
        "Extrusion probe needs independently completed physical analysis");
    static_cast<void>(extrusion_volume_probe(kernel::read_calculated_body_shape(bodies.back()),bodies.back().volume));
}

void inspect_extrusion_trim_bounds(const char* path) {
    std::vector<kernel::BodyResult> bodies;
    static_cast<void>(document::PartDocument::load(std::filesystem::u8path(path),&bodies));
    require(!bodies.empty(),"Trim inspection lacks geometry");
    const auto shape=kernel::read_calculated_body_shape(bodies.back());
    std::size_t index{};
    for(TopExp_Explorer it(shape,TopAbs_FACE);it.More();it.Next()) {
        ++index;const auto face=TopoDS::Face(it.Current());
        if(BRepAdaptor_Surface(face).GetType()!=GeomAbs_SurfaceOfExtrusion)continue;
        BRepGProp_Face surface(face,true);BRepGProp_Domain domain(face);
        double u0,u1,v0,v1;surface.Bounds(u0,u1,v0,v1);
        double lowest=u0,highest=u1;std::size_t spans{};
        for(;domain.More();domain.Next())if(surface.Load(domain.Value())) {
            NCollection_Array1<double> knots(1,surface.LIntSubs()+1);surface.LKnots(knots);
            const auto consider=[&](double t) {
                const auto u=surface.Value2d(t).X();lowest=std::min(lowest,u);highest=std::max(highest,u);
            };
            consider(surface.FirstParameter());consider(surface.LastParameter());
            for(const auto t:knots)if(t>surface.FirstParameter()&&t<surface.LastParameter()){consider(t);++spans;}
        }
        std::cout<<std::setprecision(17)<<"Trim bounds face="<<index<<" u0="<<u0<<" u1="<<u1
            <<" below="<<u0-lowest<<" above="<<highest-u1<<" spans="<<spans<<std::endl;
    }
}

void verify_extrusion_volume_analytic_cases() {
    std::size_t cases{};
    const auto check=[&](const char* name,const TopoDS_Shape& shape,double expected,bool require_reduction=true) {
        require(BRepCheck_Analyzer(shape).IsValid(),"Analytic extrusion fixture is invalid");
        std::cout<<"Analytic extrusion case="<<name<<std::endl;
        const auto actual=extrusion_volume_probe(shape,expected,true,require_reduction,!require_reduction);
        if(!require_reduction) {
            GProp_GProps baseline;const auto error=BRepGProp::VolumePropertiesGK(shape,baseline,1e-12,false,true);
            std::cout<<std::setprecision(17)<<"Analytic trimmed baseline="<<baseline.Mass()
                <<" expected="<<expected<<" baseline_difference="<<baseline.Mass()-expected
                <<" reduced_difference="<<actual-baseline.Mass()<<" reported_error="<<error<<std::endl;
            GProp_GProps fine;const auto fine_error=BRepGProp::VolumePropertiesGK(shape,fine,1e-14,false,true);
            std::cout<<"Analytic trimmed fine="<<fine.Mass()<<" reduced_difference="<<actual-fine.Mass()
                <<" reported_error="<<fine_error<<std::endl;
        }
        // A Boolean's approximated intersection pcurves are not the ideal
        // analytic solid. Verify the reduction against an independent nested
        // integral of those actual curves above, at the same strict accuracy.
        // Exact authored fixtures retain the independent analytic volume gate.
        if(require_reduction)require(std::abs(actual-expected)<=std::max(1e-9,std::abs(expected)*1e-12),
            "Reduced extrusion volume violates the independent analytic equation");
        ++cases;
    };
    // Disable prism canonization so even straight generators exercise the
    // extrusion reduction rather than an analytical plane/cylinder shortcut.
    const auto prism=[](const TopoDS_Face& face,double length) {
        return BRepPrimAPI_MakePrism(face,gp_Vec(0,0,length),false,false).Shape();
    };
    BRepBuilderAPI_MakePolygon rectangle;
    for(const auto p:{gp_Pnt(0,0,0),gp_Pnt(12,0,0),gp_Pnt(12,7,0),gp_Pnt(0,7,0)})rectangle.Add(p);
    rectangle.Close();const auto box=prism(BRepBuilderAPI_MakeFace(rectangle.Wire(),true),23);
    check("rectangular prism",box,12*7*23);
    const auto circle=[](double radius) {
        const auto curve=GeomConvert::CurveToBSplineCurve(new Geom_Circle(gp_Ax2(gp_Pnt(0,0,0),gp_Dir(0,0,1)),radius));
        return BRepBuilderAPI_MakeWire(BRepBuilderAPI_MakeEdge(curve)).Wire();
    };
    const auto outer=circle(11),inner=circle(4);
    BRepBuilderAPI_MakeFace annulus(outer,true);annulus.Add(TopoDS::Wire(inner.Reversed()));
    const double annular_volume=std::acos(-1.)*(11*11-4*4)*17;
    const auto tube=prism(annulus.Face(),17);
    check("rational annulus with hole",tube,annular_volume);
    check("reversed rational annulus",tube.Reversed(),-annular_volume);
    gp_Trsf rigid;rigid.SetRotation(gp_Ax1(gp_Pnt(0,0,0),gp_Dir(1,2,3)),.37);
    rigid.SetTranslationPart(gp_Vec(10000,-20000,30000));
    check("rotated translated rational annulus",BRepBuilderAPI_Transform(tube,rigid,true).Shape(),annular_volume);
    gp_Trsf scale;scale.SetScale(gp_Pnt(0,0,0),.125);
    check("scaled rational annulus",BRepBuilderAPI_Transform(tube,scale,true).Shape(),annular_volume*.125*.125*.125);
    gp_Trsf reflection;reflection.SetMirror(gp_Ax2(gp_Pnt(0,0,0),gp_Dir(1,0,0)));
    check("mirrored rational annulus",BRepBuilderAPI_Transform(tube,reflection,true).Shape(),annular_volume);
    const auto wedge=[](double height,double slope) {
        BRepBuilderAPI_MakePolygon outline;
        for(const auto p:{gp_Pnt(-25,-25,-20),gp_Pnt(25,-25,-20),
                gp_Pnt(25,-25,height+25*slope),gp_Pnt(-25,-25,height-25*slope)})outline.Add(p);
        outline.Close();return BRepPrimAPI_MakePrism(BRepBuilderAPI_MakeFace(outline.Wire(),true),gp_Vec(0,50,0)).Shape();
    };
    const auto oblique_tube=BRepAlgoAPI_Common(prism(annulus.Face(),34),wedge(17,.5)).Shape();
    // z=17+x/2; the annular section's first moment in x is zero.
    // Curved pcurves may decline reduction and must preserve the baseline.
    check("obliquely trimmed rational annulus",oblique_tube,annular_volume,false);
    // x=w*t, y=2*h*t*(1-t): the area under this polynomial
    // is w*h/3, independently of numerical boundary integration.
    NCollection_Array1<gp_Pnt> poles(1,3);poles(1)={0,0,0};poles(2)={9,15,0};poles(3)={18,0,0};
    const auto generator=GeomConvert::CurveToBSplineCurve(new Geom_BezierCurve(poles));
    const auto polynomial_prism=[&] {
        const auto arc=BRepBuilderAPI_MakeEdge(generator).Edge();
        const auto bottom=BRepBuilderAPI_MakeEdge(poles(1),poles(3)).Edge();
        BRepBuilderAPI_MakeWire loop;loop.Add(bottom);loop.Add(TopoDS::Edge(arc.Reversed()));
        return prism(BRepBuilderAPI_MakeFace(loop.Wire(),true),9);
    };
    const double polynomial_volume=18.*15./3.*9.;
    check("polynomial generator",polynomial_prism(),polynomial_volume);
    for(int i=1;i<40;++i)generator->InsertKnot(i/40.,1,1e-12);
    const auto dense=polynomial_prism();
    check("same polynomial with dense knots",dense,polynomial_volume);
    // Exactly authored UV trims avoid Boolean intersection approximation.
    // C=(18u,30u(1-u),0), D=(0,0,1), O=0 gives flux -180u^2.
    // Integrate over 0<=v<=4+3.6u+b*2u(1-u), 0<=u<=1.
    for(const bool curved:{false,true}) {
        Handle(Geom_SurfaceOfLinearExtrusion) support=new Geom_SurfaceOfLinearExtrusion(generator,gp_Dir(0,0,1));
        const auto line=[&](gp_Pnt2d a,gp_Pnt2d b) {
            return BRepBuilderAPI_MakeEdge(GCE2d_MakeSegment(a,b).Value(),support).Edge();
        };
        BRepBuilderAPI_MakeWire loop;
        loop.Add(line({0,0},{1,0}));loop.Add(line({1,0},{1,7.6}));
        if(curved) {
            NCollection_Array1<gp_Pnt2d> trim(1,3);trim(1)={0,4};trim(2)={.5,6.8};trim(3)={1,7.6};
            loop.Add(TopoDS::Edge(BRepBuilderAPI_MakeEdge(new Geom2d_BezierCurve(trim),support).Edge().Reversed()));
        } else loop.Add(line({1,7.6},{0,4}));
        loop.Add(line({0,4},{0,0}));
        const auto face=BRepBuilderAPI_MakeFace(support,loop.Wire(),true).Face();
        const double expected=curved?-420.:-402.;
        for(const bool reversed:{false,true}) {
            auto oriented=face;if(reversed)oriented.Reverse();
            const auto actual=candidate_extrusion_volume(oriented,gp_Pnt(0,0,0),1e-12);
            require(actual.has_value(),"Exact trimmed polynomial declined reduction");
            require(std::abs(actual->volume-(reversed?-expected:expected))<1e-9,
                "Exact trimmed polynomial violates analytic integral");
            ++cases;
        }
    }
    // A non-monotone U trim: u(t)=3.9t-8.7t^2+5.8t^3,
    // v(t)=4+3.6t. Its V is monotone, so the boundary has no crossing.
    // Exact integration of -60*u(t)^3*dv, including the right side, gives
    // -456+216*integral_0^1 u(t)^3 dt = -735603/1750.
    {
        Handle(Geom_SurfaceOfLinearExtrusion) support=new Geom_SurfaceOfLinearExtrusion(generator,gp_Dir(0,0,1));
        const auto line=[&](gp_Pnt2d a,gp_Pnt2d b) {
            return BRepBuilderAPI_MakeEdge(GCE2d_MakeSegment(a,b).Value(),support).Edge();
        };
        NCollection_Array1<gp_Pnt2d> trim(1,4);
        trim(1)={0,4};trim(2)={1.3,5.2};trim(3)={-.3,6.4};trim(4)={1,7.6};
        BRepBuilderAPI_MakeWire loop;loop.Add(line({0,0},{1,0}));loop.Add(line({1,0},{1,7.6}));
        loop.Add(TopoDS::Edge(BRepBuilderAPI_MakeEdge(new Geom2d_BezierCurve(trim),support).Edge().Reversed()));
        loop.Add(line({0,4},{0,0}));const auto face=BRepBuilderAPI_MakeFace(support,loop.Wire(),true).Face();
        const auto actual=kernel::detail::try_cached_extrusion_volume_integral(face,gp_Pnt(0,0,0),1e-12);
        require(actual.has_value(),"Cached prefix declined non-monotone polynomial trim");
        require(std::abs(actual->volume+735603./1750.)<1e-9,"Non-monotone polynomial violates analytic integral");
        require(!kernel::detail::try_extrusion_volume_integral(face,gp_Pnt(0,0,0),1e-12),
            "Monotone-only reduction accepted a non-monotone trim");
        ++cases;
    }
    const auto oblique_polynomial=BRepAlgoAPI_Common(dense,wedge(4,.2)).Shape();
    // The profile is symmetric about x=9. Its mean height is 4+.2*9.
    check("obliquely trimmed dense polynomial",oblique_polynomial,18.*15./3.*5.8,false);
    TopoDS_Compound repeated;BRep_Builder builder;builder.MakeCompound(repeated);
    builder.Add(repeated,dense);gp_Trsf shift;shift.SetTranslation(gp_Vec(30,0,0));
    builder.Add(repeated,dense.Moved(TopLoc_Location(shift)));
    check("repeated located solid",repeated,2*polynomial_volume);
    std::cout<<"Analytic extrusion cases passed="<<cases<<std::endl;
}
