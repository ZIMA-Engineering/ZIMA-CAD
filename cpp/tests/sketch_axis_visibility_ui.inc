#include <zima/document/component_source.hpp>
#include <zima/assembly/assembly_document.hpp>
#include <QTemporaryDir>
#include <zima/sketcher/three_point_arc.hpp>

static void verify_sketch_axis_visibility(QApplication& application,QWidget& parent) {
    using namespace zima;
    auto source=sketcher::Sketch::create_default();
    const auto axis=source.add_segment(-20,12,20,12);source.set_segment_centerline(axis,true);
    require(!source.geometry_visible_in_3d(axis),"An unused construction axis was not hidden by default");
    auto hidden_default=source.viewer_mesh();source.filter_hidden_3d_geometry(hidden_default);
    require(hidden_default.edges.empty(),"A default hidden construction axis leaked into the model");
    // The category matrix below exercises the explicit manual Show in 3D choice.
    source.set_geometry_visible_in_3d(axis,true);
    const auto profile=source.add_segment(-25,-18,25,-18);
    const auto axis_start=source.segments.front().first_point_id;
    const auto axis_end=source.segments.front().second_point_id;
    const auto serialized=source.serialized();
    viewer::MeshView view(&parent);view.setGeometry(0,0,600,500);view.show();view.raise();
    const auto original_palette=view.palette();
    auto camera=view.camera_state();camera[0]=1;camera[1]=camera[2]=camera[3]=0;
    view.set_camera_state(camera);
    view.set_reference_visibility(viewer::ReferenceVisibility::Origins,false);
    const auto project=[&](double x,double y){const double unit=view.world_tolerance_for_pixels(1);
        return QPointF(view.width()/2.+x/unit,view.height()/2.-y/unit);};
    unsigned cases=0;
    for(bool dark:{false,true})for(bool reopened:{false,true}) {
        auto palette=original_palette;palette.setColor(QPalette::Window,dark?QColor("#202020"):QColor("#FFFFFF"));
        palette.setColor(QPalette::WindowText,dark?QColor("#EEEEEE"):QColor("#202020"));view.setPalette(palette);
        const auto sketch=reopened?sketcher::Sketch::from_serialized(serialized):source;
        for(bool editing:{false,true}) {
            auto packet=sketch.viewer_mesh();if(!editing)sketch.filter_hidden_3d_geometry(packet);
            packet.axes.clear();packet.vertices={{-50,-50,0},{50,50,0}};
            auto without_axis_points=packet;
            std::erase_if(without_axis_points.points,[](const auto& point) {
                return point.reference.semantic_key.starts_with("point:")&&
                    point.construction;
            });
            view.set_active_sketch_owner(editing?sketch.id:"");
            view.set_geometry_editing_presentation(editing,editing?sketch.id:"");
            view.set_mesh(packet);view.clear_selection();
            view.set_selection_contract({});
            for(const auto mode:{viewer::DisplayMode::Wire,viewer::DisplayMode::ShadedWithEdges,viewer::DisplayMode::Shaded})
            for(bool sketches:{true,false})for(bool axes:{true,false})for(bool points:{true,false}) {
                view.set_display_mode(mode);view.set_reference_visibility(viewer::ReferenceVisibility::Sketches,sketches);
                view.set_reference_visibility(viewer::ReferenceVisibility::Axes,axes);
                view.set_reference_visibility(viewer::ReferenceVisibility::Points,points);application.processEvents();
                const auto frame=view.grabFramebuffer();const bool line_shown=editing?sketches:axes;
                const auto wire_color=editing?QColor("#4DD811"):QColor(173,110,46);
                // The centre of a dash-dot wire may lie in a transparent gap.
                // Sample one complete middle pattern, away from its endpoints.
                bool wire_visible=false;
                for(double x:{-10.,-5.,0.,5.,10.})
                    wire_visible|=framebuffer_contains_color_near(frame,view.size(),project(x,12),wire_color,3);
                if(wire_visible!=line_shown) {
                    std::cerr<<"Axis visibility dark="<<dark<<" reopened="<<reopened<<" editing="<<editing
                        <<" mode="<<static_cast<int>(mode)<<" sketches="<<sketches<<" axes="<<axes<<" points="<<points
                        <<" expected="<<line_shown<<" actual="<<wire_visible<<std::endl;
                    frame.save("build/sketch-axis-visibility-failure.png");
                }
                require(wire_visible==line_shown,"Sketch rotation axis uses the wrong visibility category");
                // A real profile and its native points keep their own role.
                require(framebuffer_contains_color_near(frame,view.size(),project(0,-18),viewer::view_theme(palette).foreground,2)==sketches,
                    "Axis visibility changed the ordinary Sketch profile");
                view.set_mesh(without_axis_points,false);application.processEvents();
                require((view.grabFramebuffer()!=frame)==editing,
                    "Sketch rotation axis endpoint has the wrong ordinary/editing visibility");
                view.set_mesh(packet,false);application.processEvents();
                ++cases;
            }
            if(!editing) {
                view.set_reference_visibility(viewer::ReferenceVisibility::Sketches,false);
                for(bool sketches:{false,true,false}) {
                    view.set_reference_visibility(viewer::ReferenceVisibility::Sketches,sketches);
                    view.set_selection_contract({viewer::CandidateKind::Container,viewer::CandidateKind::SketchSegment});
                    const auto hits=view.selection_candidates_at(project(0,-18));
                    require(std::ranges::any_of(hits,[&](const auto& hit){return hit.owner_id==sketch.id;})==sketches,
                        "Hidden Sketch profile still offers its edge or owning Container");
                }
                for(bool axes:{true,false,true}) {
                    view.set_reference_visibility(viewer::ReferenceVisibility::Axes,axes);
                    view.set_selection_contract({viewer::CandidateKind::Container,viewer::CandidateKind::SketchSegment});
                    const auto hits=view.selection_candidates_at(project(0,12));
                    require(std::ranges::any_of(hits,[&](const auto& hit){return hit.owner_id==sketch.id;})==axes,
                        "Hidden Sketch axis still offers its edge or owning Container");
                }
                view.set_selection_contract({});view.set_reference_visibility(viewer::ReferenceVisibility::Axes,false);
                view.confirm_reference(sketch.id,"point:"+axis_start,{},viewer::CandidateKind::SketchPoint);application.processEvents();
                require(!framebuffer_contains_color_near(view.grabFramebuffer(),view.size(),project(-20,12),QColor("#00D1FF"),3),
                    "A previously confirmed endpoint is repainted after its Sketch axis is hidden");
                view.clear_selection();
                require(view.grabFramebuffer().save(dark?"build/sketch-axis-hidden-dark.png":"build/sketch-axis-hidden-light.png"),
                    "Cannot save hidden-axis GUI evidence");
                view.set_reference_visibility(viewer::ReferenceVisibility::Axes,true);
                require(view.grabFramebuffer().save(dark?"build/sketch-axis-shown-dark.png":"build/sketch-axis-shown-light.png"),
                    "Cannot save shown-axis GUI evidence");
            }
        }
        require(sketch.serialized()==serialized,"Axis display toggles changed native Sketch data");
    }
    // An inserted standalone Sketch must retain the real axis endpoints too.
    auto part=document::PartDocument::create_default();auto owner=document::PartDocument::create_sketch_container();
    source.owner_container_id=owner.id;part.history={owner};part.sketches={source};
    const auto component=document::component_source(part,{});
    for(const auto& point:{axis_start,axis_end}) {
        require(std::ranges::any_of(component.mesh.points,[&](const auto& value){return value.reference.owner_id==source.id&&
            value.reference.semantic_key=="point:"+point&&value.construction;}),"Component source dropped a visible Sketch axis endpoint");
    }
    // BodyResult's solid-vertex packet intentionally omits Sketch presentation.
    // Exercise the production native source path: Part/Assembly loading rebuilds
    // the displayed Sketch from its persisted native incidence, without OCCT.
    document::BodyHistoryGraph graph;static_cast<void>(graph.create_body("Axis source"));
    graph.insert({document::PartHistoryKind::Feature,owner.id});part.set_body_history(graph);part.resolve_constructions();
    QTemporaryDir files;require(files.isValid(),"Cannot create native axis fixture directory");
    const auto part_path=std::filesystem::path(files.filePath("axis-source.prtz").toStdWString());
    part.save(part_path);const auto reopened_part=document::PartDocument::load(part_path);
    const auto reopened_source=document::component_source(reopened_part,{});
    auto assembly=assembly::AssemblyDocument::create_default();
    for(int index=0;index<2;++index) {
        auto occurrence=assembly::AssemblyDocument::create_part_occurrence("Axis source",part.document_id,part_path,reopened_source);
        assembly.insert_history_entry(assembly::AssemblyDocument::HistoryKind::Component,occurrence.occurrence_id);
        assembly.components.push_back(std::move(occurrence));
    }
    const auto assembly_path=std::filesystem::path(files.filePath("axes.asmz").toStdWString());
    assembly.save(assembly_path);const auto reopened_assembly=assembly::AssemblyDocument::load(assembly_path);
    for(const auto& occurrence:reopened_assembly.components) {
        require(!occurrence.source_missing,"Reopened Assembly failed to hydrate its native axis source");
        for(const auto& point:{axis_start,axis_end})
            require(std::ranges::any_of(occurrence.calculated_source->mesh.points,[&](const auto& value){
                return value.reference.owner_id==source.id&&value.reference.semantic_key=="point:"+point&&value.construction;}),
                "Native Part/Assembly source hydration lost a Sketch axis endpoint role");
    }
    // A shared profile/axis junction remains an ordinary profile point.
    auto shared=sketcher::Sketch::from_serialized(serialized);
    const auto shared_axis=shared.add_segment(-25,-18,-25,5);shared.set_segment_centerline(shared_axis,true);
    auto shared_packet=shared.viewer_mesh();shared.filter_hidden_3d_geometry(shared_packet);
    shared_packet.axes.clear();shared_packet.vertices={{-50,-50,0},{50,50,0}};
    view.set_active_sketch_owner({});view.set_mesh(shared_packet);view.clear_selection();view.set_selection_contract({});
    view.set_reference_visibility(viewer::ReferenceVisibility::Sketches,true);
    view.set_reference_visibility(viewer::ReferenceVisibility::Axes,false);application.processEvents();
    require(framebuffer_contains_color_near(view.grabFramebuffer(),view.size(),project(-25,-18),viewer::view_theme(view.palette()).foreground,2),
        "Hiding a Sketch axis removed its shared ordinary profile point");
    // The shared centerline category also includes the existing curved kinds.
    for(int kind=0;kind<6;++kind) {
        auto curve=sketcher::Sketch::create_default();std::string id;
        if(kind==0)id=curve.add_circle(0,0,10);
        if(kind==1)id=curve.add_arc(0,0,10,0,0,10);
        if(kind==2)id=curve.add_ellipse(0,0,20,0,0,10);
        if(kind==3)id=curve.add_elliptical_arc(0,0,20,0,0,10,20,0,0,10);
        if(kind==4)id=curve.add_bspline({{{-20,-10}},{{-10,15}},{{10,-15}},{{20,10}}});
        if(kind==5)id=sketcher::add_three_point_arc(curve,{-20,0},{20,0},{0,12}).arc_id;
        curve.set_geometry_centerline(id,true);curve.set_geometry_visible_in_3d(id,true);
        if(kind==2) {
            // A full ellipse has only its center as a public point by default.
            // Check this separately, then give both solver points explicit roles
            // so the mouse and visibility checks below exercise all three.
            const auto& ellipse=curve.ellipses.front();
            auto plain=curve.viewer_mesh();curve.filter_hidden_3d_geometry(plain);
            require(std::ranges::count_if(plain.points,[](const auto& point){
                return point.reference.semantic_key.starts_with("point:");
            })==1 && std::ranges::any_of(plain.points,[&](const auto& point){
                return point.construction&&point.reference.semantic_key=="point:"+ellipse.center_point_id;
            }),"A centerline ellipse lost its center or exposed a private solver point");
            curve.find_point(ellipse.major_point_id)->fixed=true;
            curve.find_point(ellipse.minor_point_id)->fixed=true;
        }
        auto packet=curve.viewer_mesh();curve.filter_hidden_3d_geometry(packet);packet.axes.clear();
        packet.vertices={{-50,-50,0},{50,50,0}};view.set_mesh(packet);view.clear_selection();
        auto without_axis_points=packet;
        std::erase_if(without_axis_points.points,[](const auto& point) {
            return point.reference.semantic_key.starts_with("point:")&&
                point.construction;
        });
        view.set_reference_visibility(viewer::ReferenceVisibility::Sketches,false);
        for(bool axes:{true,false,true}) {
            view.set_reference_visibility(viewer::ReferenceVisibility::Axes,axes);application.processEvents();
            const auto frame=view.grabFramebuffer();
            view.set_mesh(without_axis_points,false);application.processEvents();
            require(view.grabFramebuffer()==frame,
                "A curved Sketch centerline exposed a permanent endpoint marker");
            view.set_mesh(packet,false);application.processEvents();
        }
        require(std::ranges::count_if(packet.points,[](const auto& point) {
            return point.reference.semantic_key.starts_with("point:")&&point.construction;
        })==curve.points.size(),"A centerline lost a native endpoint/center/contact role");
        view.set_selection_contract({viewer::CandidateKind::SketchPoint});
        view.set_reference_visibility(viewer::ReferenceVisibility::Axes,true);
        for(auto endpoint=packet.points.begin();endpoint!=packet.points.end();++endpoint) {
        if(!endpoint->reference.semantic_key.starts_with("point:")||!endpoint->construction)continue;
        const auto endpoint_position=project(endpoint->position.x,
            endpoint->position.y);
        QMouseEvent near_endpoint(QEvent::MouseMove,endpoint_position,
            QPointF(view.mapToGlobal(endpoint_position.toPoint())),
            Qt::NoButton,Qt::NoButton,Qt::NoModifier);
        QApplication::sendEvent(&view,&near_endpoint);application.processEvents();
        require(std::ranges::any_of(view.selection_candidates_at(endpoint_position),
                [&](const auto& candidate) {
                    return candidate.kind==viewer::CandidateKind::SketchPoint&&
                        candidate.owner_id==endpoint->reference.owner_id&&
                        candidate.semantic_key==endpoint->reference.semantic_key;
                }),"Curved Sketch centerline endpoint is not offered near the pointer");
        const auto reference_entry=view.grabFramebuffer();
        view.set_mesh(without_axis_points,false);
        QApplication::sendEvent(&view,&near_endpoint);application.processEvents();
        require(view.grabFramebuffer()!=reference_entry,
            "Curved Sketch centerline endpoint is not revealed near the pointer");
        view.set_mesh(packet,false);
        }
        QMouseEvent away(QEvent::MouseMove,QPointF(20,20),
            QPointF(view.mapToGlobal(QPoint(20,20))),Qt::NoButton,
            Qt::NoButton,Qt::NoModifier);
        QApplication::sendEvent(&view,&away);application.processEvents();
        const auto away_frame=view.grabFramebuffer();
        view.set_mesh(without_axis_points,false);application.processEvents();
        require(view.grabFramebuffer()==away_frame,
            "Curved Sketch centerline endpoint remains visible away from the pointer");
        view.set_mesh(packet,false);
        view.set_selection_contract({});
    }
    view.set_active_sketch_owner({});view.setPalette(original_palette);
    std::cout<<"Sketch rotation axis: "<<cases<<" native round-trip/theme/display/editing/visibility cases, hidden picking and component endpoints passed\n";
}
