// Session-only, in physical world coordinates. Air properties scale a unit-speed
// solution and never change the mesh or linear system.
struct TunnelSolution {
    flow::AirMesh mesh;
    flow::VolumeFlow field;
    double near_mm{},far_mm{},peak{};
    // Only read on the UI thread after publication. Reused across speed and threshold changes.
    mutable std::optional<flow::RotationField> rotation;
    const flow::RotationField& diagnostics() const {
        if(!rotation)rotation=flow::rotation_field(mesh,field);
        return *rotation;
    }
};
enum class AirDisplay { None, Speed, Pressure, Grid, Surface, Downwash, StreamSpeed, Vorticity, QSurface };
struct TunnelDisplay {
    AirDisplay field=AirDisplay::Speed;
    double across=50.;
    bool show_paths{};
    unsigned seeds=7;
    double q_threshold=1.;
};

void publish_air(viewer::MeshView& view,const TunnelSolution& solution,const flow::TunnelBox& box,
                 const flow::TunnelDomain& domain,
                 const kernel::ViewerMesh& body,double mm,TunnelDisplay choice,double speed,double density,bool new_solution,bool keep_view=false) {
    const bool surface=choice.field==AirDisplay::Surface;
    const bool vort=choice.field==AirDisplay::Vorticity,iso=choice.field==AirDisplay::QSurface;
    const auto* rotation=vort||iso?&solution.diagnostics():nullptr;
    const bool colored_paths=choice.field==AirDisplay::StreamSpeed;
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
    } else if(iso)cut=flow::isosurface(mesh,rotation->node_q,choice.q_threshold/(speed*speed));
    else if(!colored_paths)cut=flow::cut_air(mesh,box.z,position);
    if(rotation) {
        // Drop triangles without an identifiable local gradient.
        std::size_t kept=0;
        for(std::size_t j=0;j<cut.owners.size();++j) {
            const auto v=rotation->curl_s[cut.owners[j]];
            if(!std::isfinite(v.x+v.y+v.z))continue;
            for(int k=0;k<3;++k)cut.triangles[3*kept+k]=cut.triangles[3*j+k];
            cut.owners[kept++]=cut.owners[j];
        }
        cut.owners.resize(kept);cut.triangles.resize(3*kept);
    }
    std::vector<kernel::ViewerEdge> paths;
    if(colored_paths||(surface&&choice.show_paths)) {
        const auto lines=flow::streamlines(mesh,field,box,choice.seeds);
        const auto subtract=[](auto a,auto b){return kernel::Vec3{a.x-b.x,a.y-b.y,a.z-b.z};};
        const auto move=[](auto a,auto b,double t){return kernel::Vec3{a.x+b.x*t,a.y+b.y*t,a.z+b.z*t};};
        const auto cross=[](auto a,auto b){return kernel::Vec3{a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};};
        const auto norm=[](auto a){return std::hypot(a.x,a.y,a.z);};
        const auto radius=.0011*norm(subtract(box.high,box.low));
        const auto tube=[&](auto a,auto b,double width,std::uint32_t owner,bool arrow) {
            const auto dir=subtract(b,a);
            auto u=cross(dir,box.y);
            if(norm(u)<.1*norm(dir))u=cross(dir,box.z);
            const auto v=cross(dir,u);
            const auto i=std::uint32_t(cut.vertices.size());
            for(int j=0;j<4;++j) {
                const auto t=j%2?v:u;
                const auto r=(j<2?width:-width)/norm(t);
                cut.vertices.push_back(move(a,t,r));
                cut.vertices.push_back(move(b,t,arrow?0.:r));
            }
            for(unsigned j=0;j<4;++j) {
                const auto p=i+2*j,q=i+(2*j+2)%8;
                cut.triangles.insert(cut.triangles.end(),{p,q,p+1});
                cut.owners.push_back(owner);
                if(!arrow) {
                    cut.triangles.insert(cut.triangles.end(),{p+1,q,q+1});
                    cut.owners.push_back(owner);
                }
            }
        };
        for(const auto& line:lines) {
            kernel::ViewerEdge e;
            e.color="#28B9D5";
            const auto unit=[mm](auto q){return kernel::Vec3{q.x/mm,q.y/mm,q.z/mm};};
            if(!colored_paths)e.points.push_back(unit(line.points_mm.front()));
            bool arrow=false;
            for(std::size_t j=0;j<line.cells.size();++j) {
                auto a=line.points_mm[j],b=line.points_mm[j+1];
                auto d=subtract(b,a);
                if(colored_paths)tube(a,b,radius,line.cells[j],false);
                else e.points.push_back(unit(b));
                if(!arrow&&norm(d)>radius*9.&&box.local(b).x>std::lerp(box.low.x,box.high.x,.38)) {
                    const auto tail=move(b,d,-8.*radius/norm(d));
                    if(colored_paths)tube(tail,b,3.*radius,line.cells[j],true);
                    else {
                        auto side=cross(d,box.z);
                        if(norm(side)<.1*norm(d))side=cross(d,box.y);
                        kernel::ViewerEdge head;head.color=e.color;
                        head.points={unit(move(tail,side,3.*radius/norm(side))),unit(b),unit(move(tail,side,-3.*radius/norm(side)))};
                        paths.push_back(std::move(head));
                    }
                    arrow=true;
                }
            }
            if(!colored_paths)paths.push_back(std::move(e));
        }
    }
    if(cut.owners.empty()) {
        view.set_analysis_mesh_edges(false);view.set_mesh(body,false);
        view.set_transient_edges({});
        view.set_result_caption(QObject::tr("No surface or field at this setting."));
        return;
    }
    std::vector<double> values;
    values.reserve(cut.owners.size());
    for(const auto cell:cut.owners) {
        const auto v=rotation?rotation->curl_s[cell]:field.velocity[cell];
        values.push_back(downwash?-speed*(v.x*box.y.x+v.y*box.y.y+v.z*box.y.z):
                         pressure?flow::relative_pressure(v,speed,density):speed*std::hypot(v.x,v.y,v.z));
    }
    const auto [low,high]=std::minmax_element(values.begin(),values.end());
    const double vmin=*low,vmax=*high;
    kernel::ViewerMesh packet;
    if(colored_paths&&box.clipped) {
        // Keep the neutral background body inside the same lateral limits as
        // the pressure field. The cut ends are not wetted surfaces.
        for(const auto& face:field.skin)for(int j:{0,2,1}) {
            const auto v=mesh.nodes_mm[face.nodes[j]];
            packet.triangles.push_back(std::uint32_t(packet.vertices.size()));
            packet.vertices.push_back({v.x/mm,v.y/mm,v.z/mm});
        }
    } else if(!surface)packet=body;
    const viewer::MeshView::ResultMeshRange range{packet.triangles.size()/3,values.size(),
                                                 packet.vertices.size(),cut.vertices.size()};
    for(auto v:cut.vertices)packet.vertices.push_back({v.x/mm,v.y/mm,v.z/mm});
    for(auto i:cut.triangles)packet.triangles.push_back(std::uint32_t(range.first_vertex+i));

    packet.triangle_references.resize(packet.triangles.size()/3);
    const bool first=!view.property("tunnelDisplayMode").isValid();
    if(first)view.setProperty("tunnelDisplayMode",int(view.display_mode()));
    const bool orient=!keep_view&&(first||new_solution||(surface||iso)!=view.property("tunnelSurface").toBool());
    view.setProperty("tunnelSurface",surface||iso);
    view.set_display_mode(viewer::DisplayMode::Shaded);
    view.set_analysis_mesh_edges(grid);
    view.set_mesh(std::move(packet),orient);
    view.set_transient_edges(std::move(paths));
    view.set_result_mesh_range(range);
    view.set_triangle_scalar_field(std::move(values),rotation?QStringLiteral("|ω|   [s⁻¹]"):downwash?QStringLiteral("−vᵧ   [m/s]"):pressure?QStringLiteral("Δp   [Pa]"):QStringLiteral("|v|   [m/s]"),vmin,vmax);
    const auto label=iso?QObject::tr("Q isosurface")+QStringLiteral("  %1 s⁻²").arg(view.locale().toString(choice.q_threshold)):
        vort?QObject::tr("Vorticity section"):colored_paths?QObject::tr("Streamline speed"):downwash?QObject::tr("Downwash section"):surface?QObject::tr("Surface pressure"):grid?QObject::tr("Mesh section"):
        pressure?QObject::tr("Pressure section"):QObject::tr("Speed section");
    view.set_result_caption(QStringLiteral("CFD   ·   %1   ·   %2 m/s   ·   %3 T4")
        .arg(label,view.locale().toString(speed),view.locale().toString(qulonglong(mesh.cells.size()))));
    if(orient) {
        // Start near the object, with the stream going left to right. Keep
        // the full packet and depth range available for orbiting and Fit All.
        const auto axis=[](kernel::Vec3 p){return QVector3D(float(p.x),float(p.y),float(p.z));};
        const auto local=QQuaternion::fromAxes(axis(box.x),axis(box.y),axis(box.z)).conjugated();
        // A face-on section exposes the flow on both sides of the profile.
        const auto rotation=(surface||colored_paths||iso)?QQuaternion::fromAxisAndAngle(0,0,1,-63.f)*
            QQuaternion::fromAxisAndAngle(1,0,0,-58.f)*local:local;
        if(!surface&&!colored_paths&&!iso) {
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
