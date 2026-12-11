// The same analytic cutter envelope owns creation, editing and selection wires.
// Surface fitting and Boolean material calculations run only after confirmation.
std::vector<kernel::ViewerEdge> cnc_herringbone_preview_edges(const MechGearDraft& draft) {
    namespace cnc=kernel::gearing::cnc_herringbone;
    const auto& g=draft.parent.mech_gear;
    const cnc::Envelope envelope(document::gear_geometry::cnc_herringbone_parameters(g));
    cnc::ThreePassFloor floor(envelope);
    const double half=draft.parent.feature.sides[0].length,tip=envelope.tool.profile.ra;
    const double pitch=2*std::numbers::pi/g.teeth;
    std::vector<kernel::ViewerEdge> sector;
    const auto stroke=[&](const std::string& role,auto&& position) {
        kernel::ViewerEdge edge;edge.reference={draft.parent.id,role,{}};
        constexpr unsigned samples=32;edge.points.reserve(samples+1);
        for(unsigned i=0;i<=samples;++i){const auto q=position(double(i)/samples);edge.points.push_back({q[0],q[1],q[2]});}
        sector.push_back(std::move(edge));
    };
    constexpr std::array names{"nose","land","flank","extension"};
    for(int side:{-1,1}) {
        const std::string prefix=side<0?"left:":"right:";
        for(double z:{-half,half})for(unsigned role=0;role<4;++role) {
            const auto first=envelope.at(role,0,z,side,side).point;
            if(std::hypot(first[0],first[1])>=tip)continue;
            double end=1;const auto last=envelope.at(role,1,z,side,side).point;
            if(std::hypot(last[0],last[1])>tip) {
                double lo=0,hi=1;
                for(unsigned i=0;i<42;++i){const double u=(lo+hi)*.5;const auto q=envelope.at(role,u,z,side,side).point;
                    if(std::hypot(q[0],q[1])<tip)lo=u;else hi=u;}
                end=(lo+hi)*.5;
            }
            stroke(prefix+names[role]+(z<0?":lower":":upper"),[&](double u){return envelope.at(role,u*end,z,side,side).point;});
        }
        for(unsigned junction=0;junction<3;++junction)stroke(prefix+"junction:"+std::to_string(junction),[&](double t){
            const double z=-half+2*half*t;return envelope.at(junction,0,z,side,side).point;});
        stroke(prefix+"tip",[&](double t){return envelope.at_radius(tip,-half+2*half*t,side,side).point;});
    }
    for(double z:{-half,half}) {
        const auto a=envelope.at_radius(tip,z,-1,-1).point,b=envelope.at_radius(tip,z,1,1).point;
        const double first=std::atan2(b[1],b[0]),last=std::atan2(a[1],a[0])+pitch;
        stroke(z<0?"tip:lower":"tip:upper",[&](double t){const double angle=first+(last-first)*t;
            return cnc::Vector{tip*std::cos(angle),tip*std::sin(angle),z};});
    }
    if(g.herringbone_flank_relief>0)for(int lower:{-1,0}) {
        const double extent=std::min(half,envelope.tool.profile.parameters.finishing_half_width);
        stroke("floor:ridge:"+std::to_string(lower),[&](double t){return floor.join(lower,-extent+2*extent*t).point;});
        if(half<extent+1e-12)for(double z:{-half,half})for(bool second:{false,true})
            stroke("floor:"+std::to_string(lower)+(second?":next:":":previous:")+(z<0?"lower":"upper"),
                [&](double u){return floor.at(lower,second,u,z);});
    }
    const auto& placement=draft.parent.placement;
    const auto frame=kernel::annotation_frame({placement.x,placement.y,placement.z},
        {placement.rotation_x,placement.rotation_y,placement.rotation_z});
    std::vector<kernel::ViewerEdge> result;result.reserve(sector.size()*g.teeth);
    for(unsigned tooth=0;tooth<g.teeth;++tooth)for(auto edge:sector) {
        const double angle=pitch*tooth,c=std::cos(angle),s=std::sin(angle);
        edge.reference.semantic_key="cnc-herringbone:tooth:"+std::to_string(tooth)+":"+edge.reference.semantic_key;
        for(auto& q:edge.points){const double x=c*q.x-s*q.y,y=s*q.x+c*q.y;
            q=kernel::dimension_add(frame.origin,kernel::dimension_add(kernel::dimension_scale(frame.axes[0],x),
                kernel::dimension_add(kernel::dimension_scale(frame.axes[1],y),kernel::dimension_scale(frame.axes[2],q.z))));}
        result.push_back(std::move(edge));
    }
    return result;
}
