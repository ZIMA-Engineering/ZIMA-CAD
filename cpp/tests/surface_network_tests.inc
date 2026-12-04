// Analytic guide equations and final native BRep checks, independent of display.
void surface_network_persistence(unsigned perimeter_kind=0) {
    kernel::OcctKernel engine;workspace::Workspace live;
    auto part=document::PartDocument::create_default();
    document::BodyHistoryGraph graph;static_cast<void>(graph.create_body("Curve network"));part.set_body_history(graph);
    live.add_part(part);live.activate(part.document_id);
    auto feature=document::create_general_surface();
    const unsigned perimeter_count=perimeter_kind?1:4;
    if(perimeter_kind)feature.general_surface.boundaries.resize(1);
    const std::array<kernel::Vec3,4> corners{{{-50,-40,0},{50,-40,0},{50,40,0},{-50,40,0}}};
    for(unsigned i=0;i<perimeter_count;++i) {
        auto& definition=feature.general_surface.boundaries[i];
        auto sketch=sketcher::Sketch::from_serialized(definition.sketch_serialized);
        if(perimeter_kind==1)static_cast<void>(sketch.add_ellipse(0,0,50,0,0,40));
        else if(perimeter_kind==2)static_cast<void>(sketch.add_circle(0,0,50));
        else if(perimeter_kind==3) {
            static_cast<void>(sketch.add_bspline({{50,0},{50,40},{0,40},{-50,40},{-50,0},{-50,-40},{0,-40},{50,-40},{50,0}},2));
            auto& spline=sketch.bsplines.front();spline.knots={0,0,0,.25,.25,.5,.5,.75,.75,1,1,1};
            spline.weights={1,std::sqrt(.5),1,std::sqrt(.5),1,std::sqrt(.5),1,std::sqrt(.5),1};
        }
        else static_cast<void>(sketch.add_segment(corners[i].x,corners[i].y,corners[(i+1)%4].x,corners[(i+1)%4].y));
        definition.sketch_serialized=sketch.serialized();
    }
    auto guide=document::create_general_surface_sketch(feature);guide.guide=true;
    auto sketch=sketcher::Sketch::from_serialized(guide.sketch_serialized);
    static_cast<void>(sketch.add_bspline({{-50,0},{0,-16},{50,0}},2));
    guide.sketch_serialized=sketch.serialized();
    guide.sketch_feature->placement.rotation_x=guide.sketch_feature->placement.absolute_rotation_x=90;
    feature.general_surface.boundaries.push_back(guide);
    guide=document::create_general_surface_curve(feature);guide.guide=true;
    guide.curve->curve_type=document::Curve3DType::InterpolatingSpline;
    const double b=perimeter_kind==2?50:40;
    for(auto p:{kernel::Vec3{0,-b,0},kernel::Vec3{0,0,-8},kernel::Vec3{0,b,0}}) {
        auto point=document::create_owned_point(guide.curve->id);point.origin=p;guide.curve->curve_points.push_back(point);
    }
    feature.general_surface.boundaries.push_back(guide);
    require(workspace::commit_general_surface(live,engine,part.document_id,feature),"Native curve network did not commit");
    auto* state=live.open_part(part.document_id);
    const auto identities=document::general_surface_request(state->session.document(),*state->session.document().find_container(feature.id)).source_owners;
    const auto verify=[&](const document::PartDocument& doc,const auto& cache,double depth) {
        const auto& stored=*doc.find_container(feature.id);
        const auto request=document::general_surface_request(doc,stored);
        auto roles=std::vector<bool>(perimeter_count,false);roles.insert(roles.end(),{true,true});
        require(request.interior==roles&&request.source_owners==identities,
            "Native guide roles or source identities were lost");
        require(!cache.empty()&&cache.back().calculation_errors.empty(),"Native guide network failed regeneration");
        const auto& result=cache.back().body_boundaries.begin()->second.back();
        TopoDS_Shape shape;BRep_Builder builder;std::istringstream input(result.kernel_shape);BRepTools::Read(shape,input,builder);
        require(BRepCheck_Analyzer(shape,true,false,true).IsValid(),"Reopened guide surface is invalid");
        TopExp_Explorer face(shape,TopAbs_FACE);require(face.More(),"Reopened guide surface is empty");
        GeomAPI_ProjectPointOnSurf projection(gp_Pnt(0,0,-depth),BRep_Tool::Surface(TopoDS::Face(face.Current())),1e-10);
        require(projection.NbPoints()>0&&projection.LowerDistance()<=.001,"Network depth did not follow edited guides");
        require(app::hidden_surface_wires(doc).size()==perimeter_count+2,"Committed guide visibility differs from owned boundaries");
    };
    verify(state->session.document(),state->session.calculated_boundaries(),8);
    double previous_depth=8;
    for(double depth:{12.,6.,10.}) {
        auto changed=*state->session.document().find_container(feature.id);
        auto& definition=changed.general_surface.boundaries[perimeter_count];auto edited=sketcher::Sketch::from_serialized(definition.sketch_serialized);
        const auto center=edited.bsplines.front().control_point_ids[1];
        for(auto& point:edited.points)if(point.id==center)point.y=-2*depth;
        definition.sketch_serialized=edited.serialized();changed.general_surface.boundaries[perimeter_count+1].curve->curve_points[1].origin.z=-depth;
        require(workspace::commit_general_surface(live,engine,part.document_id,changed),"Guide edit did not commit");
        verify(state->session.document(),state->session.calculated_boundaries(),depth);
        require(state->session.undo(),"Guide edit has no Undo");verify(state->session.document(),state->session.calculated_boundaries(),previous_depth);
        require(state->session.redo(),"Guide edit has no Redo");verify(state->session.document(),state->session.calculated_boundaries(),depth);
        const auto before=state->session.document().serialized();
        require(!workspace::commit_general_surface(live,engine,part.document_id,*state->session.document().find_container(feature.id))&&
            state->session.document().serialized()==before,"Unchanged network confirmation changed history");
        const auto file=std::filesystem::temp_directory_path()/(feature.id+"-network.prtz");
        state->session.document().save(file,state->session.calculated_boundaries());
        std::vector<kernel::BodyResult> cached;auto loaded=document::PartDocument::load(file,&cached);std::filesystem::remove(file);
        verify(loaded,cached,depth);
        const auto fresh=workspace::calculate_part_with_resolved_references(engine,loaded);verify(loaded,fresh,depth);
        previous_depth=depth;
    }
    std::cout<<"PASS native Sketch/3D Curve network, perimeter="<<perimeter_kind<<": roles, source identity, 3 depth edits, unchanged OK, Undo/Redo, save/reopen, cold regeneration.\n"<<std::flush;
}
void surface_network_matrix() {
    using E=kernel::ExtrusionRequest;
    kernel::OcctKernel engine;
    for(unsigned perimeter_kind=0;perimeter_kind<4;++perimeter_kind)for(double slope:{0.,.4})for(double depth:{5.,15.}) {
        const bool ellipse=perimeter_kind!=0;
        kernel::BoundarySurfaceRequest request;request.region_id="network-bowl";
        request.boundaries.resize(6);request.source_owners.resize(6);
        request.interior={false,false,false,false,true,true};
        const double a=50,b=perimeter_kind==3?50:40;
        const std::array<kernel::Vec3,4> corners=ellipse
            ? std::array<kernel::Vec3,4>{{{a,0,0},{0,b,0},{-a,0,0},{0,-b,0}}}
            : std::array<kernel::Vec3,4>{{{-a,-b,0},{a,-b,0},{a,b,0},{-a,b,0}}};
        for(unsigned i=0;i<6;++i) {
            auto& profile=request.boundaries[i];request.source_owners[i]="source-"+std::to_string(i);
            profile.outer_edge_source_ids={"curve"};profile.outer_vertex_source_ids={"start"};profile.open_profile_end_id="end";
            profile.direction={0,0,1};
            if(i<4) {
                if(ellipse) {
                    E::BSplineCurve c;c.start=corners[i];c.end=corners[(i+1)%4];c.degree=2;
                    c.control_points={c.start,{c.start.x+c.end.x,c.start.y+c.end.y,0},c.end};
                    c.weights={1,std::sqrt(.5),1};c.knots={0,0,0,1,1,1};
                    profile.outer_profile=E::CurvedProfile{{c}};
                }else profile.outer_profile=E::CurvedProfile{{E::LineCurve{corners[i],corners[(i+1)%4]}}};
            }else {
                const double factor=ellipse?1/std::sqrt(1+slope*slope):1;
                const kernel::Vec3 end=i==4?kernel::Vec3{a*factor,b*slope*factor,0}:kernel::Vec3{0,b,0};
                E::BSplineCurve c;c.degree=2;c.start={-end.x,-end.y,0};c.end=end;
                c.control_points={c.start,{0,0,-2*depth},c.end};c.knots={0,0,0,1,1,1};c.weights={1,1,1};
                profile.outer_profile=E::CurvedProfile{{c}};
            }
        }
        if(perimeter_kind>=2) {
            E closed;closed.direction={0,0,1};closed.outer_edge_source_ids={"closed-curve"};
            if(perimeter_kind==2)closed.outer_profile=E::EllipseProfile{{0,0,0},{1,0,0},a,b};
            else closed.outer_profile=E::CircleProfile{{0,0,0},a};
            request.boundaries={closed,request.boundaries[4],request.boundaries[5]};
            request.source_owners={"perimeter","guide-one","guide-two"};request.interior={false,true,true};
        }
        const auto start=std::chrono::steady_clock::now();
        const auto results=engine.evaluate_history({{"network",request}});
        const auto& result=results.back();
        if(!result.calculation_errors.empty())for(const auto& [id,error]:result.calculation_errors)std::cerr<<id<<": "<<error<<'\n';
        require(result.calculation_errors.empty(),"Crossing guide surface failed");
        TopoDS_Shape shape;BRep_Builder builder;std::istringstream stream(result.kernel_shape);BRepTools::Read(shape,stream,builder);
        require(BRepCheck_Analyzer(shape,true,false,true).IsValid(),"Network native surface is invalid");
        unsigned faces=0;TopoDS_Face face;
        for(TopExp_Explorer it(shape,TopAbs_FACE);it.More();it.Next()){++faces;face=TopoDS::Face(it.Current());}
        require(faces==1&&result.mesh.original_references.edges.size()==(perimeter_kind>=2?1:4),"Interior guides created seams or extra boundary edges");
        const auto surface=BRep_Tool::Surface(face);double maximum=0,normal_error=0;
        require(surface->IsCNu(1)&&surface->IsCNv(1),"Curve network introduced an internal tangent discontinuity");
        for(std::size_t i=request.boundaries.size()-2;i<request.boundaries.size();++i) {
            const auto& curve=std::get<E::BSplineCurve>(std::get<E::CurvedProfile>(request.boundaries[i].outer_profile).curves.front());
            for(unsigned j=0;j<=64;++j) {
                const double t=double(j)/64,s=1-t;const auto& p=curve.control_points;
                const gp_Pnt point(s*s*p[0].x+2*s*t*p[1].x+t*t*p[2].x,s*s*p[0].y+2*s*t*p[1].y+t*t*p[2].y,s*s*p[0].z+2*s*t*p[1].z+t*t*p[2].z);
                GeomAPI_ProjectPointOnSurf projection(point,surface,1e-10);
                require(projection.NbPoints()>0,"Network guide has no surface contact");maximum=std::max(maximum,projection.LowerDistance());
                double u,v;projection.LowerDistanceParameters(u,v);GeomLProp_SLProps properties(surface,u,v,2,1e-10);
                require(properties.IsNormalDefined(),"Network has a singular guide crossing");
                const gp_Vec tangent(2*s*(p[1].x-p[0].x)+2*t*(p[2].x-p[1].x),2*s*(p[1].y-p[0].y)+2*t*(p[2].y-p[1].y),2*s*(p[1].z-p[0].z)+2*t*(p[2].z-p[1].z));
                normal_error=std::max(normal_error,std::abs(tangent.Normalized().Dot(gp_Vec(properties.Normal()))));
                if(j==32)require(std::abs(properties.Normal().Z())>1-1e-6,"Crossing guide tangent plane is not smooth");
            }
        }
        std::cout<<"Network candidate perimeter="<<perimeter_kind<<",slope="<<slope<<",depth="<<depth<<",position_error="<<maximum<<",normal_error="<<normal_error<<'\n'<<std::flush;
        require(maximum<=request.tolerance&&normal_error<.001,"Surface does not follow exact guide position/tangent");
        auto incompatible=request;auto& wrong=std::get<E::BSplineCurve>(std::get<E::CurvedProfile>(incompatible.boundaries.back().outer_profile).curves.front());
        wrong.control_points[1].z-=depth;
        bool rejected=false;try{rejected=!engine.evaluate_history({{"bad-network",incompatible}}).back().calculation_errors.empty();}catch(const std::exception&){rejected=true;}
        require(rejected,"Incompatible crossing guides were silently relaxed");
        if(perimeter_kind==2&&slope==0&&depth==5) {
            auto outside=request;auto& wrong=std::get<E::BSplineCurve>(std::get<E::CurvedProfile>(outside.boundaries.back().outer_profile).curves.front());
            for(auto& point:wrong.control_points)point.x+=100;
            wrong.start=wrong.control_points.front();wrong.end=wrong.control_points.back();
            bool rejected=false;try{rejected=!engine.evaluate_history({{"outside-guide",outside}}).back().calculation_errors.empty();}catch(const std::exception&){rejected=true;}
            require(rejected,"Guide outside the exact trimmed domain was accepted");
        }
        std::cout<<"PASS network,perimeter="<<perimeter_kind<<",slope="<<slope<<",depth="<<depth<<",max_error="<<maximum<<",normal_error="<<normal_error
            <<",ms="<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()<<'\n'<<std::flush;
    }
    for(unsigned kind=0;kind<4;++kind)surface_network_persistence(kind);
}
