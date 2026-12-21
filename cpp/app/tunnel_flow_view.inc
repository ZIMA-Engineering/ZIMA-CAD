// Session-only, in physical world coordinates. Air properties scale a unit-speed
// solution and never change the mesh or linear system.
struct TunnelSolution {
    flow::AirMesh mesh;
    flow::VolumeFlow field;
    double near_mm{},far_mm{},peak{};
};
enum class AirDisplay { None, Speed, Pressure, Grid, Surface, Downwash };
struct TunnelDisplay {
    AirDisplay field=AirDisplay::Speed;
    double across=50.;
};

void publish_air(viewer::MeshView& view,const TunnelSolution& solution,const flow::TunnelBox& box,
                 const flow::TunnelDomain& domain,
                 const kernel::ViewerMesh& body,double mm,TunnelDisplay choice,double speed,double density,bool new_solution) {
    const bool surface=choice.field==AirDisplay::Surface;
    const bool downwash=choice.field==AirDisplay::Downwash;
    const bool grid=choice.field==AirDisplay::Grid;
    const bool pressure=choice.field==AirDisplay::Pressure||surface;
    const auto& mesh=solution.mesh;
    const auto& field=solution.field;
    const double position=std::lerp(box.low.z,box.high.z,choice.across/100.);
    flow::AirSlice cut;
    if(surface) {
        // Only reference boundary nodes. Reverse the air normals to face the fluid.
        for(const auto& face:field.skin) {
            for(int j:{0,2,1}) {
                cut.triangles.push_back(std::uint32_t(cut.vertices.size()));
                cut.vertices.push_back(mesh.nodes_mm[face.nodes[j]]);
            }
            cut.owners.push_back(face.cell);
        }
    } else cut=flow::cut_air(mesh,box.z,position);
    if(cut.owners.empty())return;
    std::vector<double> values;
    values.reserve(cut.owners.size());
    for(const auto cell:cut.owners) {
        const auto v=field.velocity[cell];
        values.push_back(downwash?-speed*(-v.x*box.x.y+v.y*box.x.x):
                         pressure?flow::relative_pressure(v,speed,density):speed*std::hypot(v.x,v.y,v.z));
    }
    const auto [low,high]=std::minmax_element(values.begin(),values.end());
    const double vmin=*low,vmax=*high;
    kernel::ViewerMesh packet;
    if(!surface)packet=body;
    const viewer::MeshView::ResultMeshRange range{packet.triangles.size()/3,values.size(),
                                                 packet.vertices.size(),cut.vertices.size()};
    for(auto v:cut.vertices)packet.vertices.push_back({v.x/mm,v.y/mm,v.z/mm});
    for(auto i:cut.triangles)packet.triangles.push_back(std::uint32_t(range.first_vertex+i));
    packet.triangle_references.resize(packet.triangles.size()/3);
    const bool first=!view.property("tunnelDisplayMode").isValid();
    if(first)view.setProperty("tunnelDisplayMode",int(view.display_mode()));
    const bool orient=first||new_solution||surface!=view.property("tunnelSurface").toBool();
    view.setProperty("tunnelSurface",surface);
    view.set_display_mode(viewer::DisplayMode::Shaded);
    view.set_analysis_mesh_edges(grid);
    view.set_mesh(std::move(packet),orient);
    view.set_result_mesh_range(range);
    view.set_triangle_scalar_field(std::move(values),downwash?QStringLiteral("−vᵧ   [m/s]"):pressure?QStringLiteral("Δp   [Pa]"):QStringLiteral("|v|   [m/s]"),vmin,vmax);
    const auto label=downwash?QObject::tr("Downwash section"):surface?QObject::tr("Surface pressure"):grid?QObject::tr("Mesh section"):
        pressure?QObject::tr("Pressure section"):QObject::tr("Speed section");
    view.set_result_caption(QStringLiteral("CFD   ·   %1   ·   %2 m/s   ·   %3 T4")
        .arg(label,view.locale().toString(speed),view.locale().toString(qulonglong(mesh.cells.size()))));
    if(orient) {
        // Start near the object, with the stream going left to right. Keep
        // the full packet and depth range available for orbiting and Fit All.
        const auto axis=[](kernel::Vec3 p){return QVector3D(float(p.x),float(p.y),float(p.z));};
        const auto local=QQuaternion::fromAxes(axis(box.x),axis(box.y),axis(box.z)).conjugated();
        // A face-on section exposes the flow on both sides of the profile.
        const auto rotation=surface?QQuaternion::fromAxisAndAngle(0,0,1,-63.f)*
            QQuaternion::fromAxisAndAngle(1,0,0,-58.f)*local:local;
        if(!surface) {
            const auto lo=domain.obstacle_low,hi=domain.obstacle_high;
            const double x=hi.x-lo.x,y=hi.y-lo.y,z=hi.z-lo.z;
            const auto centre=box.world({(lo.x+hi.x)/2.,(lo.y+hi.y)/2.,position});
            const double half=std::max({1.15*x,y,.14*z});
            view.fit_points({{(centre.x-half)/mm,centre.y/mm,centre.z/mm},
                             {(centre.x+half)/mm,centre.y/mm,centre.z/mm}},true);
        }
        auto camera=view.camera_state();
        camera[0]=rotation.scalar();camera[1]=rotation.x();camera[2]=rotation.y();camera[3]=rotation.z();
        view.set_camera_state(camera);
    }
}
