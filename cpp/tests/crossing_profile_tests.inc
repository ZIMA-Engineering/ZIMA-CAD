// A 20 x 20 section between z = 2 - x and z = x - 2 has area
// 12^2 in XZ. A 2 mm tube loses the analogous 10^2 x 16 core.
void crossing_limits() {
    using namespace kernel;
    OcctKernel engine;
    auto fixture=[]<class R>(R& r,double x){
        r.profile_region_id="region";r.outer_boundary_id="profile";
        r.outer_edge_source_ids={"bottom","right","top","left"};r.outer_vertex_source_ids={"p1","p2","p3","p4"};
        r.outer_profile=ExtrusionRequest::PolygonProfile{{{x-10,-10,0},{x+10,-10,0},{x+10,10,0},{x-10,10,0}}};
    };
    for(bool reverse:{false,true})for(int kind:{0,1,2}){
        FeatureGroupRequest group;
        for(int i:{0,1}){
            ExtrusionRequest r;fixture(r,0.);
            const double sign=reverse==(i==0)?-1.:1.;
            r.direction={0,0,sign*10};r.first_cap_is_start=sign>0;
            r.extent=ExtrusionRequest::Extent::UpToPlane;
            r.target_face={i?"low":"high","plane",{}};r.target_is_datum=true;
            r.target_plane_origin={0,0,2.*sign};r.target_plane_normal={1.,0,sign};
            if(kind==1){
                r.inner_boundary_ids={"inner"};
                r.inner_edge_source_ids={{"ib","ir","it","il"}};r.inner_vertex_source_ids={{"i1","i2","i3","i4"}};
                r.inner_profiles.push_back(ExtrusionRequest::PolygonProfile{{{-8,-8,0},{8,-8,0},{8,8,0},{-8,8,0}}});
            }
            if(kind==2)r.wall=ProfileWall{-1.,1.,{}};
            group.children.emplace_back(feature_side_request(r,"feature",i?FeatureSide::Start:FeatureSide::End));
        }
        const auto result=engine.evaluate_history({{"brace",group}}).back();
        check(result.calculation_errors.empty(),"Crossing extrusion failed");
        near(result.volume,kind==0?2880.:kind==1?1280.:13.*13.*22.-11.*11.*18.);
        for(const auto& v:result.mesh.vertices)check(v.x+std::abs(v.z)<2.00001,"Overrun vertex");
        std::set<std::string> keys;
        for(const auto& e:result.mesh.edges)if(e.points.size()>=2&&std::ranges::all_of(e.points,[](const auto& v){
                return std::abs(v.x-2.)<1.e-6&&std::abs(v.z)<1.e-6;})){
            check(e.reference.valid(),"Unnamed intersection edge");keys.insert(e.reference.semantic_key);
        }
        check(keys.size()==(kind?2u:1u),"Intersection edge identities are not distinct");
    }
    // Rotate the radial interval [20,40] about Y. Both limits cut through
    // the neutral profile at x=32. Only radii below 32 survive.
    FeatureGroupRequest group;
    for(int i:{0,1}){
        RevolutionRequest r;fixture(r,30.);
        r.axis_direction={0,1,0};
        r.end_limit=ExtrusionLimit{true,{i?"back":"front","plane",{}},true,{32.,0,0},{1.,0,i?-2.:2.}};
        group.children.emplace_back(feature_side_request(r,"turn",i?FeatureSide::Start:FeatureSide::End));
    }
    auto rotary=engine.evaluate_history({{"elbow",group}}).back();
    check(rotary.calculation_errors.empty(),"Crossing revolution failed");
    // Integrate over radius. Each retained angle solves r(cos t+2 sin t)=32.
    double area=0.;
    for(int i=0;i<100000;++i){
        const auto r=20.+12.*(i+.5)/100000;
        area+=2.*r*(std::asin(32./(std::sqrt(5.)*r))-std::atan(.5))*12./100000;
    }
    check(std::abs(rotary.volume-20.*area)<1.e-4,"Wrong clipped angular volume");
    std::cout<<"Crossing extrusion, wall intersections and angular limits passed\n";
}
