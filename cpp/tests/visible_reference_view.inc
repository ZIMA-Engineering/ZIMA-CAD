static void verify_visible_reference_view() {
    using namespace zima;using namespace viewer;
    const auto check=[](bool value,const char* message){if(!value)throw std::runtime_error(message);};
    kernel::ViewerMesh scene;
    for(int layer=0;layer<64;++layer) {
        const auto first=static_cast<std::uint32_t>(scene.vertices.size());const double z=-double(layer);
        scene.vertices.insert(scene.vertices.end(),{{-30,-30,z},{30,-30,z},{30,30,z},{-30,30,z}});
        scene.triangles.insert(scene.triangles.end(),{first,first+1,first+2,first,first+2,first+3});
        const auto path="assembly/part-"+std::to_string(layer);
        for(int i=0;i<2;++i)scene.triangle_references.push_back({"solid","face",path});
        scene.edges.push_back({{{-30,0,z},{30,0,z}},{"solid","step:edge:1",path}});
    }
    MeshView view;view.resize(900,700);view.set_mesh(scene);view.show();QApplication::processEvents();
    const auto kinds=std::vector{CandidateKind::Face,CandidateKind::Edge,CandidateKind::Plane,CandidateKind::Vertex};
    for(const auto projection:{ProjectionMode::Orthographic,ProjectionMode::Perspective}) {
        view.set_camera_frame({0,0,100},{0,0,-1},{0,1,0},projection,100,45);
        const QPointF pixel(view.rect().center());
        const auto send=[&](QEvent::Type type,Qt::MouseButton button,Qt::MouseButtons buttons) {
            QMouseEvent event(type,pixel,QPointF(view.mapToGlobal(pixel.toPoint())),button,buttons,Qt::NoModifier);
            QApplication::sendEvent(&view,&event);
        };
        view.set_selection_contract(kinds);view.set_visible_reference_selection(true);
        view.set_selection_filter(SelectionFilter::Faces);
        for(const auto mode:{DisplayMode::Shaded,DisplayMode::ShadedWithEdges,DisplayMode::NoHiddenEdges,DisplayMode::HiddenEdges}) {
            view.set_display_mode(mode);
            int validations=0;view.set_candidate_filter([&](const auto&){++validations;return true;});
            const auto hits=view.selection_candidates_at(pixel);
            check(hits.size()==64&&hits.front().instance_path=="assembly/part-0"&&
                hits.back().instance_path=="assembly/part-63","View reference cycle lost covered displayed faces");
            validations=0;send(QEvent::MouseMove,Qt::NoButton,Qt::NoButton);
            check(validations==1&&view.hovered_candidate()==std::optional{hits.front()},"Hover performed hidden reference validation");
            send(QEvent::MouseButtonPress,Qt::RightButton,Qt::RightButton);
            send(QEvent::MouseButtonRelease,Qt::RightButton,Qt::NoButton);
            check(view.hovered_candidate()==std::optional{hits[1]},"RMB did not reach a covered placement reference");
            send(QEvent::MouseButtonPress,Qt::LeftButton,Qt::LeftButton);
            send(QEvent::MouseButtonRelease,Qt::LeftButton,Qt::NoButton);
            check(view.confirmed_candidate()==std::optional{hits[1]},"LMB changed the covered hovered reference");
            view.set_candidate_filter([](const auto& candidate){return candidate.instance_path=="assembly/part-31";});
            send(QEvent::MouseMove,Qt::NoButton,Qt::NoButton);
            check(view.hovered_candidate()==std::optional{hits[31]},"Foreground context blocked the active occurrence's face");
            view.set_candidate_filter([](const auto&){return false;});
            check(view.selection_candidates_at(pixel).empty(),"Ineligible foreground made the assembly transparent");
        }
        view.set_candidate_filter({});view.set_display_mode(DisplayMode::Wire);
        check(view.selection_candidates_at(pixel).empty(),"Wire mode retained filled face targets");
        view.set_selection_filter(SelectionFilter::Curves);
        check(view.selection_candidates_at(pixel).size()==64,"Wire mode lost its visible rear curves");
        view.set_display_mode(DisplayMode::ShadedWithEdges);
        check(view.selection_candidates_at(pixel).size()==1,"Curves filter made material transparent");
        view.set_display_mode(DisplayMode::Shaded);
        check(view.selection_candidates_at(pixel).empty(),"Shaded mode offered undrawn material wires");
        view.set_display_mode(DisplayMode::ShadedWithEdges);view.set_selection_filter(SelectionFilter::All);
        view.set_visible_reference_selection(true,true);
        int nonface_priorities=0;
        view.set_candidate_priority([&](const auto& candidate) {
            if(candidate.kind!=CandidateKind::Face)++nonface_priorities;
            return candidate.kind==CandidateKind::Face?-1:0;
        });
        const auto all=view.selection_candidates_at(pixel);
        check(all.size()==65&&all.front().kind==CandidateKind::Face&&all[63].kind==CandidateKind::Face&&
            all.back().kind==CandidateKind::Edge,"Reference cycle lost rear faces or its visible edge");
        nonface_priorities=0;
        send(QEvent::MouseMove,Qt::NoButton,Qt::NoButton);
        check(view.hovered_candidate()==std::optional{all.front()}&&nonface_priorities==0,
            "First placement hover constructed unused edge alternatives");
        send(QEvent::MouseButtonPress,Qt::RightButton,Qt::RightButton);
        send(QEvent::MouseButtonRelease,Qt::RightButton,Qt::NoButton);
        check(view.hovered_candidate()==std::optional{all[1]},"Deferred RMB cycle lost the rear face");
        send(QEvent::MouseButtonPress,Qt::LeftButton,Qt::LeftButton);
        send(QEvent::MouseButtonRelease,Qt::LeftButton,Qt::NoButton);
        check(view.confirmed_candidate()==std::optional{all[1]},"Confirmation replaced the covered face");
        view.set_candidate_filter([](const auto& candidate){return candidate.kind!=CandidateKind::Face;});
        send(QEvent::MouseMove,Qt::NoButton,Qt::NoButton);
        check(view.hovered_candidate()==std::optional{all.back()},"Rejected faces suppressed the visible edge alternative");
        view.set_candidate_filter({});
        // Closing/changing a command resets its visibility policy. Ordinary
        // whole-component selection must still reach rear components.
        view.set_selection_contract({CandidateKind::Occurrence});view.set_selection_filter(SelectionFilter::All);
        check(view.selection_candidates_at(pixel).size()==64,"Command exit changed ordinary component selection");
    }
    view.set_camera_frame({0,0,100},{0,0,-1},{0,1,0},ProjectionMode::Orthographic,100,45);
    view.set_selection_contract(kinds);view.set_visible_reference_selection(true);view.set_selection_filter(SelectionFilter::Faces);
    const QPointF pixel(view.rect().center());
    scene.triangles.erase(scene.triangles.begin(),scene.triangles.begin()+6);
    scene.triangle_references.erase(scene.triangle_references.begin(),scene.triangle_references.begin()+2);
    scene.edges.erase(scene.edges.begin());view.set_mesh(scene,false);
    const auto revealed=view.selection_candidates_at(pixel);
    check(revealed.size()==63&&revealed.front().instance_path=="assembly/part-1","Scene replacement retained stale foreground visibility");
    // Part bodies use an empty occurrence path. Their authored owners remain
    // distinct, and retained source skins must not reintroduce a hidden Body.
    auto part_scene=scene;
    for(std::size_t i=0;i<part_scene.triangle_references.size();++i) {
        auto& ref=part_scene.triangle_references[i];ref.owner_id="body-"+std::to_string(i/2+1);ref.instance_path.clear();
    }
    part_scene.original_references.vertices=part_scene.vertices;
    part_scene.original_references.triangles=part_scene.triangles;
    part_scene.original_references.triangle_references=part_scene.triangle_references;
    part_scene.triangles.erase(part_scene.triangles.begin()+12,part_scene.triangles.begin()+18);
    part_scene.triangle_references.erase(part_scene.triangle_references.begin()+4,part_scene.triangle_references.begin()+6);
    view.set_mesh(part_scene,false);
    const auto part_hits=view.selection_candidates_at(pixel);
    check(part_hits.size()==62&&part_hits[1].owner_id=="body-2"&&
        std::ranges::none_of(part_hits,[](const auto& hit){return hit.owner_id=="body-3";}),
        "Part reference cycle lost covered bodies or exposed the hidden Body");
    // Distinct coincident occurrences stay available through the normal RMB
    // cycle. Confirmation stores the offered occurrence, not an arbitrary
    // shared-source face. Hiding either one reveals the other immediately.
    {
        kernel::ViewerMesh overlap;
        overlap.vertices={{-30,-30,0},{30,-30,0},{30,30,0},{-30,30,0}};
        overlap.triangles={0,1,2,0,2,3,0,1,3,1,2,3};
        for(const auto path:{"overlap/first","overlap/second"})for(int i=0;i<2;++i)
            overlap.triangle_references.push_back({"same-source","same-face",path});
        for(const auto projection:{ProjectionMode::Orthographic,ProjectionMode::Perspective}) {
            view.set_mesh(overlap,false);
            view.set_camera_frame({0,0,100},{0,0,-1},{0,1,0},projection,100,45);
            view.set_selection_contract({CandidateKind::Face});
            view.set_visible_reference_selection(true,true);view.set_selection_filter(SelectionFilter::Faces);
            view.set_candidate_priority([](const auto&){return -1;});
            const auto hits=view.selection_candidates_at(pixel);
            check(hits.size()==2&&hits[0].instance_path!=hits[1].instance_path,
                "Coincident visible occurrences were merged");
            const auto send=[&](QEvent::Type type,Qt::MouseButton button,Qt::MouseButtons buttons) {
                QMouseEvent event(type,pixel,QPointF(view.mapToGlobal(pixel.toPoint())),button,buttons,Qt::NoModifier);
                QApplication::sendEvent(&view,&event);
            };
            send(QEvent::MouseMove,Qt::NoButton,Qt::NoButton);
            check(view.hovered_candidate()==std::optional{hits[0]},"Coincident first hover changed identity");
            send(QEvent::MouseButtonPress,Qt::RightButton,Qt::RightButton);
            send(QEvent::MouseButtonRelease,Qt::RightButton,Qt::NoButton);
            check(view.hovered_candidate()==std::optional{hits[1]},"RMB did not cycle the coincident face");
            send(QEvent::MouseButtonPress,Qt::LeftButton,Qt::LeftButton);
            send(QEvent::MouseButtonRelease,Qt::LeftButton,Qt::NoButton);
            check(view.confirmed_candidate()==std::optional{hits[1]},"Coincident confirmation selected the wrong occurrence");
            auto hidden=overlap;hidden.triangles.erase(hidden.triangles.begin(),hidden.triangles.begin()+6);
            hidden.triangle_references.erase(hidden.triangle_references.begin(),hidden.triangle_references.begin()+2);
            view.set_mesh(std::move(hidden),false);
            const auto remaining=view.selection_candidates_at(pixel);
            check(remaining.size()==1&&remaining.front().instance_path=="overlap/second",
                "Hiding a coincident occurrence retained or substituted its identity");
        }
    }
    // The placement policy changes only the head of the visible cycle.
    // Use real mouse events with a material edge, datum axis and vertex.
    scene.axes.push_back({{0,0,-10},{0,1,0},40.,{"solid","axis:primary","assembly/part-0"}});
    const double diagonal=std::sqrt(.5);
    scene.original_references.axes.push_back({{0,0,-10},{diagonal,diagonal,0},40.,{"solid","axis","assembly/part-0"}});
    scene.points.push_back({{0,0,-10},{"solid","axis:start","assembly/part-0"},{},false});
    scene.points.push_back({{0,0,-5},{"solid","hidden-vertex","assembly/part-0"},{},false});
    view.set_mesh(scene,false);
    for(const auto projection:{ProjectionMode::Orthographic,ProjectionMode::Perspective}) {
        view.set_camera_frame({0,0,100},{0,0,-1},{0,1,0},projection,100,45);
        view.set_selection_contract({CandidateKind::Axis,CandidateKind::Vertex,CandidateKind::Edge,CandidateKind::Face});
        view.set_selection_filter(SelectionFilter::All);
        view.set_display_mode(DisplayMode::ShadedWithEdges);
        view.set_placement_reference_selection();
        view.set_reference_visibility(ReferenceVisibility::Axes,false);
        view.set_reference_visibility(ReferenceVisibility::AxisPoints,false);
        view.set_candidate_priority([](const auto& c){return c.kind==CandidateKind::Face?-1:0;});
        const auto at=[&](QPointF p,QEvent::Type type,Qt::MouseButton button) {
            QMouseEvent event(type,p,QPointF(view.mapToGlobal(p.toPoint())),button,
                type==QEvent::MouseButtonPress?button:Qt::NoButton,Qt::NoModifier);
            QApplication::sendEvent(&view,&event);
        };
        const auto verify=[&](QPointF p,CandidateKind kind) {
            const auto hits=view.selection_candidates_at(p);
            check(!hits.empty()&&hits.front().kind==kind,"Nearest displayed placement detail lost priority");
            at(p,QEvent::MouseMove,Qt::NoButton);
            check(view.hovered_candidate()==std::optional{hits.front()},"Placement hover and complete cycle disagree");
            return hits;
        };
        check(verify({450,350},CandidateKind::Vertex).front().semantic_key=="axis:start",
            "The axis point must be offered through material while the ordinary vertex stays hidden");
        verify({480,350},CandidateKind::Edge);
        // A body in rollback may offer the authored axis only from the
        // original reference packet. Check it without a coincident edge.
        check(verify({480,320},CandidateKind::Axis).front().geometry==CandidateGeometry::OriginalReference,
            "An original axis behind material required cycling");
        verify({456,320},CandidateKind::Face);
        const auto hits=verify({450,320},CandidateKind::Axis);
        check(hits.size()==revealed.size()+1&&hits[1].kind==CandidateKind::Face&&
            hits[1].instance_path==revealed.front().instance_path,"Axis hid the underlying face cycle");
        at({450,320},QEvent::MouseButtonPress,Qt::RightButton);
        at({450,320},QEvent::MouseButtonRelease,Qt::RightButton);
        check(view.hovered_candidate()==std::optional{hits[1]},"RMB skipped the support under an axis");
        at({450,320},QEvent::MouseButtonPress,Qt::LeftButton);
        at({450,320},QEvent::MouseButtonRelease,Qt::LeftButton);
        check(view.confirmed_candidate()==std::optional{hits[1]},"LMB replaced the cycled placement reference");
        view.set_selection_filter(SelectionFilter::Faces);
        verify({450,320},CandidateKind::Face);
    }
    kernel::ViewerMesh blocks;
    for(int i=0;i<513;++i)blocks.points.push_back({{double(i),1,0},{"body","vertex"+std::to_string(i),"assembly"}});
    const PickingIndex point_index(blocks);
    for(int i:{0,63,64,127,256,512,513}) {
        const auto ranges=point_index.point_ranges({double(i),1,5},{0,0,-1},.01,514);
        check(std::ranges::any_of(ranges,[&](auto r){return r.first<=i&&i<r.second;}),
            "Point picking lost a boundary hit or appended annotation");
    }
    kernel::ViewerMesh coincident;
    for(int i=0;i<4096;++i)coincident.points.push_back({{0,0,1},{"point-"+std::to_string(i),"point","repeat"},{},true});
    coincident.original_references.points=coincident.points;
    view.set_mesh(coincident,false);view.set_selection_contract({CandidateKind::Vertex});
    view.set_selection_filter(SelectionFilter::Points);
    view.set_container_selection_parent_provider([](const auto&)->std::optional<ContainerSelectionGroup>{return {};});
    const auto unique=view.selection_candidates_at(pixel);
    check(unique.size()==coincident.points.size(),"Coincident native identities were merged or display/original duplicates retained");
    for(std::size_t i=0;i<unique.size();++i)check(unique[i].owner_id==coincident.points[i].reference.owner_id&&
        unique[i].geometry==CandidateGeometry::Display,"Candidate deduplication changed first-occurrence order or identity");
    std::cout<<"Visible reference View: projection/display/filter matrix, mouse hover/RMB/LMB, rejected foreground, command exit and hide passed\n";
}
