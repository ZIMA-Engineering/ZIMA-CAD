// Authoring wires come directly from the generating equations. No calculated
// body, tessellated reference or OCCT operation is needed for a draft/selection.
std::vector<kernel::ViewerEdge> face_milled_gear_preview_edges(const MechGearDraft& draft) {
    const auto& g=draft.parent.mech_gear;
    const auto width=[&](unsigned side){return draft.parent.feature.sides[side].operation==document::FeatureSideOperation::None?
        0.:draft.parent.feature.sides[side].length;};
    const kernel::gearing::FaceMilledGearDomain d(document::gear_geometry::face_milled_parameters(g),g.face_milled_wheel,width(1),width(0));
    const unsigned member=g.face_milled_wheel?1:0;const double top=d.envelope.pitch.addendum[member];
    const auto at=[&](unsigned branch,double t,double station,int side){return d.point(branch,t,d.theta_at(branch,t,side,station),side);};
    const auto tip=[&](double station,int side) {
        double low=0,high=1;
        for(unsigned i=0;i<42;++i){const double t=(low+high)/2;const auto q=at(2,t,station,side);
            const double h=std::hypot(q[0],q[1])*std::cos(d.delta)-q[2]*std::sin(d.delta);
            if(h<top)low=t;else high=t;}
        return (low+high)/2;
    };
    std::vector<kernel::ViewerEdge> sector;
    const auto stroke=[&](const std::string& role,auto&& position) {
        kernel::ViewerEdge edge;edge.reference={draft.parent.id,role,{}};
        constexpr unsigned samples=32;edge.points.reserve(samples+1);
        for(unsigned i=0;i<=samples;++i){const auto q=position(double(i)/samples);edge.points.push_back({q[0],q[1],q[2]-d.axis_origin});}
        sector.push_back(std::move(edge));
    };
    constexpr std::array names{"floor","root","flank"};
    for(int side:{-1,1}) {
        const std::string prefix=side<0?"left-":"right-";
        for(double station:{d.low,d.high}) {
            const double end=tip(station,side);
            for(unsigned branch=0;branch<3;++branch)stroke(prefix+names[branch]+(station==d.low?":toe":":heel"),
                [&](double t){return at(branch,t*(branch==2?end:1),station,side);});
        }
        for(unsigned junction=0;junction<4;++junction)stroke(prefix+"junction:"+std::to_string(junction),[&](double t){
            const double station=d.low+(d.high-d.low)*t;
            return junction<2?at(0,double(junction),station,side):at(2,junction==2?0:tip(station,side),station,side);
        });
    }
    for(double station:{d.low,d.high}) {
        const auto a=at(2,tip(station,-1),station,-1),b=at(2,tip(station,1),station,1);
        const double first=std::atan2(a[1],a[0]),other=first+std::remainder(std::atan2(b[1],b[0])-first,2*std::numbers::pi);
        const double start=member?std::max(first,other):std::min(first,other);
        const double end=member?std::min(first,other)+2*std::numbers::pi/g.teeth:std::max(first,other);
        const double radius=std::hypot(a[0],a[1]);
        stroke(station==d.low?"tip:toe":"tip:heel",[&](double t){const double angle=start+(end-start)*t;
            return std::array{radius*std::cos(angle),radius*std::sin(angle),a[2]};});
    }
    const auto& placement=draft.parent.placement;
    const auto frame=kernel::annotation_frame({placement.x,placement.y,placement.z},
        {placement.rotation_x,placement.rotation_y,placement.rotation_z});
    std::vector<kernel::ViewerEdge> result;result.reserve(sector.size()*g.teeth);
    for(unsigned tooth=0;tooth<g.teeth;++tooth)for(auto edge:sector) {
        const double angle=2*std::numbers::pi*tooth/g.teeth,c=std::cos(angle),s=std::sin(angle);
        edge.reference.semantic_key="face-milled:tooth:"+std::to_string(tooth)+":"+edge.reference.semantic_key;
        for(auto& q:edge.points){const double x=c*q.x-s*q.y,y=(s*q.x+c*q.y)*(g.helix_degrees<0?-1:1);
            q=kernel::dimension_add(frame.origin,kernel::dimension_add(kernel::dimension_scale(frame.axes[0],x),
                kernel::dimension_add(kernel::dimension_scale(frame.axes[1],y),kernel::dimension_scale(frame.axes[2],q.z))));}
        result.push_back(std::move(edge));
    }
    return result;
}
