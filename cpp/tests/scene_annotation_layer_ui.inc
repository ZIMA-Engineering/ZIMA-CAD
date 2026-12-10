// Native annotation packets must have the same pixels and reference choices
// whether published with the material or replaced over its retained prefix.
void scene_annotation_layer(QApplication& application) {
    viewer::MeshView view;view.resize(640,480);view.show();
    view.set_editing_origin_visible(true);
    view.set_selection_contract({viewer::CandidateKind::Container,viewer::CandidateKind::Face,
        viewer::CandidateKind::Vertex,viewer::CandidateKind::Axis,viewer::CandidateKind::Edge,
        viewer::CandidateKind::Plane,viewer::CandidateKind::SketchSegment,viewer::CandidateKind::SketchCurve,
        viewer::CandidateKind::SketchPoint,viewer::CandidateKind::SketchAxis,viewer::CandidateKind::Dimension});
    kernel::ViewerMesh base;
    base.vertices={{-60,-40,-3},{60,-40,-3},{60,40,-3},{-60,40,-3}};
    base.triangles={0,1,2,0,2,3};base.triangle_references={{"body","face","passive"},{"body","face","passive"}};
    base.original_references.vertices=base.vertices;base.original_references.triangles=base.triangles;
    base.original_references.triangle_references=base.triangle_references;
    base.annotation_frames[{"material-frame","passive"}]=kernel::annotation_frame({1,2,3},{10,20,30});
    auto sketch=sketcher::Sketch::create_default();
    const auto circle=sketch.add_circle(20,10,9);
    static_cast<void>(sketch.add_segment(-25,-15,25,-15));
    const auto radius=sketch.create_circle_radius_dimension(circle);sketch.apply_dimension(radius);
    const auto append=[](kernel::ViewerMesh& target,const kernel::ViewerMesh& source) {
        const auto join=[](auto& target,const auto& source) {
            const auto offset=static_cast<std::uint32_t>(target.vertices.size());
            target.vertices.insert(target.vertices.end(),source.vertices.begin(),source.vertices.end());
            for(auto index:source.triangles)target.triangles.push_back(offset+index);
            target.triangle_references.insert(target.triangle_references.end(),source.triangle_references.begin(),source.triangle_references.end());
            target.edges.insert(target.edges.end(),source.edges.begin(),source.edges.end());
            target.points.insert(target.points.end(),source.points.begin(),source.points.end());
            target.axes.insert(target.axes.end(),source.axes.begin(),source.axes.end());
        };
        join(target,source);join(target.original_references,source.original_references);
        target.dimensions.insert(target.dimensions.end(),source.dimensions.begin(),source.dimensions.end());
        target.constraint_markers.insert(target.constraint_markers.end(),source.constraint_markers.begin(),source.constraint_markers.end());
        target.images.insert(target.images.end(),source.images.begin(),source.images.end());
        for(const auto& [key,frame]:source.annotation_frames)target.annotation_frames[key]=frame;
    };
    auto passive=sketch.viewer_mesh();passive.original_references={};
    for(auto& edge:passive.edges){edge.reference.instance_path="other";for(auto& p:edge.points)p.x-=75;}
    for(auto& p:passive.points){p.reference.instance_path="other";p.position.x-=75;}
    for(auto& axis:passive.axes){axis.reference.instance_path="other";axis.point.x-=75;}
    passive.dimensions.clear();passive.constraint_markers.clear();append(base,passive);
    base.original_references.triangle_references.compact();
    const auto original_records=base.original_references.triangle_references.record_count();
    view.set_mesh(base);
    auto camera=view.camera_state();
    camera[0]=1;camera[1]=camera[2]=camera[3]=0;view.set_camera_state(camera);
    using Identity=std::tuple<viewer::CandidateKind,std::string,std::string,std::string>;
    const auto choices=[&] {
        std::vector<std::vector<Identity>> result;
        for(int y=8;y<480;y+=24)for(int x=8;x<640;x+=24) {
            std::vector<Identity> row;
            for(const auto& hit:view.selection_candidates_at(QPointF(x,y))) {
                Identity id{hit.kind,hit.owner_id,hit.semantic_key,hit.instance_path};
                if(std::ranges::find(row,id)==row.end())row.push_back(std::move(id));
            }
            result.push_back(std::move(row));
        }
        return result;
    };
    const auto frame=[&]{application.processEvents();view.clear_selection();view.repaint();return view.grabFramebuffer();};
    std::size_t cases{};
    for(const auto mode:{viewer::DisplayMode::Wire,viewer::DisplayMode::Shaded,viewer::DisplayMode::ShadedWithEdges}) {
        view.set_display_mode(mode);
        for(int edit=0;edit<3;++edit) {
            require(sketch.set_dimension_value(radius.id,9.+edit),"Annotation radius edit failed");
            require(std::abs(sketch.circles.front().radius-(9.+edit))<1e-8,"Annotation radius equation changed");
            auto packet=sketch.viewer_mesh();packet.original_references={};
            document::PartDocument carrier;
            auto owner=document::PartDocument::create_sketch_container();
            owner.id="annotation-owner";owner.container_origin=document::create_container_origin(owner.id);
            owner.placement.x=15;owner.placement.y=25;
            carrier.history.push_back(owner);
            packet.original_references=carrier.history_origin_reference_geometry_before({});
            for(auto& edge:packet.edges)edge.display_owner_id=owner.id;
            auto point=document::PartDocument::create_construction(document::ConstructionKind::Point);
            point.origin={-20.+edit,12,4};
            auto axis=document::PartDocument::create_construction(document::ConstructionKind::Axis);
            axis.origin={-30,10.+edit,5};axis.direction={1,0,0};axis.display_size=30;
            carrier.constructions={point,axis};
            double height=20.;
            for(const auto type:{document::Curve3DType::Polyline,document::Curve3DType::InterpolatingSpline,document::Curve3DType::Arc}) {
                auto curve=document::PartDocument::create_construction(document::ConstructionKind::Curve3D);curve.curve_type=type;
                curve.curve_points={document::create_owned_point(curve.id),document::create_owned_point(curve.id),document::create_owned_point(curve.id)};
                curve.curve_points[0].origin={-35,height,8};curve.curve_points[1].origin={0,height+10.+edit,8};curve.curve_points[2].origin={35,height,8};
                carrier.constructions.push_back(std::move(curve));height-=30.;
            }
            carrier.resolve_constructions();
            append(packet,carrier.construction_viewer_mesh());
            packet.annotation_frames=document::part_annotation_envelopes(carrier,packet);
            packet.annotation_frames.erase(kernel::ObjectEnvelopeKey{});
            packet.annotation_frames[{"material-frame","passive"}]=kernel::annotation_frame({4.+edit,5,6},{30,20,10});
            // A closed Feature Sketch also retains authored face supports.
            // They are references, never displayed material. Exercise both a
            // local Part and an occurrence whose visible material already
            // supplies the normal face picker.
            for(const auto path:{std::string{},std::string{"passive"}}) {
                kernel::ViewerMesh support;
                auto& r=support.original_references;
                const double x=path.empty()?-35.:15.;
                r.vertices={{x,-20,2},{x+15,-20,2},{x+15,0,2},{x,0,2}};
                r.triangles={0,1,2,0,2,3};
                auto surface=std::make_shared<kernel::SurfaceGeometry>();
                surface->kind=kernel::SurfaceGeometry::Kind::Plane;
                r.triangle_references={{"closed-sketch","profile-face",path,surface},{"closed-sketch","profile-face",path,surface}};
                append(packet,support);
            }
            view.set_original_face_selection(edit==1);
            view.set_original_container_selection(edit==2);
            auto whole=base;append(whole,packet);
            view.set_mesh(whole,false);view.set_camera_state(camera);
            const auto expected=frame();const auto expected_choices=choices();
            view.set_mesh(base,false);view.set_camera_state(camera);const auto background=frame();
            const auto publication=view.base_mesh_revision(),references=view.reference_mesh_build_count();
            require(view.set_scene_annotation_mesh(packet),"Native scene annotation rejected");
            require(view.mesh().original_references.triangle_references.indexed(),
                "Scene annotation expanded unchanged material face records");
            require(base.original_references.triangle_references.indexed()&&
                base.original_references.triangle_references.record_count()==original_records,
                "Scene annotation changed its retained input storage");
            require(view.mesh().annotation_frames==whole.annotation_frames,"Scene annotation lost authored frames");
            const auto actual=frame();
            if(actual!=expected) {
                expected.save("scene-annotation-expected.png");actual.save("scene-annotation-actual.png");
                std::cerr<<"Scene annotation pixels differ in mode "<<static_cast<int>(mode)<<" edit "<<edit<<'\n';
            }
            require(actual==expected,"Scene annotation framebuffer differs from full publication");
            require(choices()==expected_choices,"Scene annotation choices differ from full publication");
            for(int y=8;y<480;y+=24)for(int x=8;x<640;x+=24)
                for(const auto& hit:view.selection_candidates_at(QPointF(x,y)))
                    if(hit.kind==viewer::CandidateKind::Face&&hit.owner_id=="closed-sketch") {
                        require(hit.geometry==viewer::CandidateGeometry::OriginalReference,
                            "Annotation face became displayed material");
                        const auto& ref=view.mesh().original_references.triangle_references.at(hit.geometry_index);
                        require(ref.owner_id==hit.owner_id&&ref.semantic_key==hit.semantic_key&&ref.instance_path==hit.instance_path,
                            "Annotation face index lost its exact source identity");
                    }
            require(view.base_mesh_revision()==publication&&view.reference_mesh_build_count()==references,
                "Scene annotation rebuilt material/reference publication");
            auto invalid=packet;invalid.vertices.push_back({1,2,3});
            require(!view.set_scene_annotation_mesh(std::move(invalid)),"Scene annotation accepted material");
            require(frame()==expected,"Rejected scene annotation changed the display");
            require(view.set_scene_annotation_mesh(packet),"Repeated scene annotation failed");
            require(view.mesh().annotation_frames==whole.annotation_frames,"Repeated annotation lost authored frames");
            auto replacement=packet;
            replacement.annotation_frames.erase({point.id,{}});
            replacement.annotation_frames.at({axis.id,{}}).origin.x+=3;
            require(view.set_scene_annotation_mesh(replacement),"Annotation frame replacement failed");
            auto replaced=base;append(replaced,replacement);
            require(view.mesh().annotation_frames==replaced.annotation_frames,"Annotation frame replacement retained stale frames");
            require(view.set_scene_annotation_mesh(packet),"Annotation frame restoration failed");
            require(frame()==expected,"Repeated scene annotation changed display");
            auto draft=sketcher::Sketch::create_default();static_cast<void>(draft.add_segment(-40,25,40,25));
            auto draft_mesh=draft.viewer_mesh();draft_mesh.original_references={};
            require(view.set_editing_sketch_mesh(draft.id,draft_mesh),"Private editor above scene annotations failed");
            require(!view.set_scene_annotation_mesh(packet),"Scene annotation replaced an active private editor");
            view.clear_editing_sketch_mesh();
            require(frame()==expected&&choices()==expected_choices,"Private editor retirement changed committed annotations");
            require(view.set_scene_annotation_mesh({}),"Scene annotation removal failed");
            require(view.mesh().original_references.triangle_references.indexed()&&
                view.mesh().original_references.triangle_references.record_count()==original_records,
                "Scene annotation retirement changed packed material storage");
            require(view.mesh().annotation_frames==base.annotation_frames,"Annotation retirement lost material frames");
            require(frame()==background,"Scene annotation removal changed material/persistent context");
            require(view.mesh().vertices==base.vertices&&view.mesh().triangles==base.triangles&&
                view.mesh().triangle_references==base.triangle_references,"Scene annotation changed exact material identity");
            ++cases;
        }
    }
    std::cout<<"Scene annotation layer: "<<cases<<" repeated edits, exact frames/choices, private editors and retirement passed\n";
}
