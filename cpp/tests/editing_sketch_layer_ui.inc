// Included by appearance_contract_tests.cpp. Compare the incremental editor
// packet with ordinary complete publication in the same camera and GL context.
void editing_sketch_layer(QApplication& application) {
    viewer::MeshView view;view.resize(640,480);view.show();
    auto top=view.camera_state();top[0]=1;top[1]=top[2]=top[3]=0;view.set_camera_state(top);
    kernel::ViewerMesh base;
    base.vertices={{-60,-40,-3},{60,-40,-3},{60,40,-3},{-60,40,-3}};
    base.triangles={0,1,2,0,2,3};base.triangle_references={{"body","face",{}},{"body","face",{}}};
    base.original_references.vertices=base.vertices;base.original_references.triangles=base.triangles;
    base.original_references.triangle_references=base.triangle_references;
    view.set_mesh(base);application.processEvents();
    const auto camera=view.camera_state();
    const std::vector<viewer::CandidateKind> general_kinds{viewer::CandidateKind::Container,viewer::CandidateKind::Face,
        viewer::CandidateKind::Edge,viewer::CandidateKind::Vertex,viewer::CandidateKind::Axis,
        viewer::CandidateKind::SketchPoint,viewer::CandidateKind::SketchSegment,viewer::CandidateKind::SketchCurve,
        viewer::CandidateKind::SketchAxis,viewer::CandidateKind::Dimension,viewer::CandidateKind::SketchConstraint,
        viewer::CandidateKind::Symbol,viewer::CandidateKind::TemplateImage,viewer::CandidateKind::TemplateRegion,
        viewer::CandidateKind::SketchExternalReference};
    const std::vector<viewer::CandidateKind> sketch_kinds{viewer::CandidateKind::SketchPoint,viewer::CandidateKind::SketchSegment,
        viewer::CandidateKind::SketchCurve,viewer::CandidateKind::SketchAxis,viewer::CandidateKind::Dimension,
        viewer::CandidateKind::SketchConstraint,viewer::CandidateKind::SketchExternalReference,
        viewer::CandidateKind::Symbol,viewer::CandidateKind::TemplateImage,viewer::CandidateKind::TemplateRegion};
    view.set_selection_contract(general_kinds);
    auto sketch=sketcher::Sketch::create_default();
    const auto line=sketch.add_segment(-25,-15,25,-15);
    const auto circle=sketch.add_circle(0,10,9);
    static_cast<void>(sketch.add_arc(-30,20,-30,25,-25,20));
    auto length=sketch.create_segment_dimension(line);sketch.apply_dimension(length);
    auto radius=sketch.create_circle_radius_dimension(circle);sketch.apply_dimension(radius);
    view.set_active_sketch_owner(sketch.id);view.set_geometry_editing_presentation(true);
    const auto render=[&]{application.processEvents();view.clear_selection();view.repaint();return view.grabFramebuffer();};
    const auto candidates=[&] {
        std::vector<std::vector<viewer::ViewerCandidate>> hits;
        for(int y=40;y<view.height();y+=40)for(int x=40;x<view.width();x+=40)
            hits.push_back(view.selection_candidates_at(QPointF(x,y)));
        return hits;
    };
    std::size_t cases{};
    for(int command_context:{0,1,2,3})for(bool passive_annotation:{false,true})for(bool reopened:{false,true})for(bool locked:{false,true})for(bool driving:{false,true})
        for(const auto mode:{viewer::DisplayMode::Wire,viewer::DisplayMode::HiddenEdges,viewer::DisplayMode::NoHiddenEdges,
                viewer::DisplayMode::Shaded,viewer::DisplayMode::ShadedWithEdges}) {
        const std::string path=passive_annotation?"outer/active":"";
        view.set_geometry_editing_presentation(true,{},path);
        auto context=sketch.viewer_mesh();
        for(auto& edge:context.edges) {
            edge.reference.instance_path="outer/other";
            for(auto& point:edge.points){point.x+=45;point.y-=15;}
        }
        for(auto& point:context.points){point.reference.instance_path="outer/other";point.position.x+=45;point.position.y-=15;}
        for(auto& axis:context.axes){axis.reference.instance_path="outer/other";axis.point.x+=45;axis.point.y-=15;}
        base.edges=std::move(context.edges);base.points=std::move(context.points);base.axes=std::move(context.axes);
        base.original_references.edges.clear();base.original_references.axes=base.axes;
        if(passive_annotation) {
            auto edge=sketch.viewer_mesh().edges.front();edge.reference.owner_id="passive-symbol";edge.reference.semantic_key="symbol:passive";
            base.edges.push_back(edge);base.original_references.edges.push_back(edge);
        }
        auto current=reopened?sketcher::Sketch::from_serialized(sketch.serialized()):sketch;
        for(int edit=0;edit<3;++edit) {
            require(current.set_dimension_value(radius.id,9.+edit),"Sketch radius edit failed");
            require(std::abs(current.circles.front().radius-(9.+edit))<1e-8,"Sketch radius equation changed");
            auto packet=current.viewer_mesh();
            const auto identify=[&](auto& items){for(auto& item:items)item.reference.instance_path=path;};
            identify(packet.edges);identify(packet.points);identify(packet.axes);identify(packet.dimensions);
            identify(packet.constraint_markers);identify(packet.images);
            const std::vector<std::string> context_owners=command_context?std::vector<std::string>{"private-context"}:std::vector<std::string>{};
            if(command_context) {
                auto guide=packet.edges.front();guide.reference={"private-context","segment:context",path};
                guide.points={{-35,3,-6},{35.+edit,3,4}};guide.overlay=command_context==1;
                if(command_context==2)guide.reference.semantic_key="helical:sketch:radial:segment:context";
                packet.edges.push_back(guide);
                kernel::ViewerPoint point;point.position={-35,3,0};
                point.reference={"private-context","helical:axis-point:start:from:base",path};packet.points.push_back(point);
                packet.axes.push_back({{0,3,0},{0,1,0},30,{"private-context","helical:rotation-axis:from:base",path}});
                if(command_context==3) {
                    packet.original_references.edges.push_back(guide);
                    packet.original_references.points.push_back(point);
                    packet.original_references.axes.push_back(packet.axes.back());
                }
            }
            for(const auto* semantic:{"symbol:test","repeat_region:test","template_image:test"}) {
                auto edge=packet.edges.front();edge.reference.semantic_key=semantic;
                packet.edges.push_back(std::move(edge));
            }
            for(auto& dimension:packet.dimensions){dimension.driving=driving;dimension.locked=locked;}
            view.set_display_mode(mode);view.set_mesh(base,false);view.set_camera_state(camera);
            const auto background=render();const auto publication=view.base_mesh_revision();
            const auto references=view.reference_mesh_build_count();
            require(view.set_editing_sketch_mesh(sketch.id,packet,path,context_owners),"Native Sketch layer rejected");
            require(view.base_mesh_revision()==publication&&view.reference_mesh_build_count()==references,
                "Sketch layer rebuilt the solid/reference publication");
            const auto layered=render();
            view.set_selection_contract(sketch_kinds);
            const auto local_hits=candidates();view.set_selection_contract(general_kinds);const auto all_hits=candidates();
            const auto context_feedback=[&] {
                std::vector<QImage> frames;
                if(command_context!=2||!locked||!driving||!reopened||edit!=0)return frames;
                for(const auto& [key,kind]:std::vector<std::pair<std::string,viewer::CandidateKind>>{
                        {"helical:sketch:radial:segment:context",viewer::CandidateKind::Edge},
                        {"helical:rotation-axis:from:base",viewer::CandidateKind::Axis},
                        {"helical:axis-point:start:from:base",viewer::CandidateKind::Vertex}}) {
                    if(kind==viewer::CandidateKind::Edge) {
                        // Edge confirmation belongs to the actual picker;
                        // confirm_reference intentionally has no Edge branch.
                        view.set_selection_contract({viewer::CandidateKind::Edge});
                        std::optional<QPointF> pixel;
                        for(int y=0;y<view.height()&&!pixel;++y) {
                            const QPointF at(view.width()/2.+30,y);
                            const auto offers=view.selection_candidates_at(at);
                            if(!offers.empty()&&offers.front().owner_id=="private-context"&&offers.front().semantic_key==key)
                                pixel=at;
                        }
                        require(pixel.has_value(),"Private context edge is absent from the mouse picker");
                        for(const auto type:{QEvent::MouseMove,QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                            QMouseEvent event(type,*pixel,QPointF(view.mapToGlobal(pixel->toPoint())),
                                type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,
                                type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
                            QApplication::sendEvent(&view,&event);
                        }
                    } else view.confirm_reference("private-context",key,path,kind);
                    const auto selected=view.confirmed_candidate();
                    require(selected&&selected->owner_id=="private-context"&&selected->semantic_key==key&&selected->instance_path==path,
                        "Private context confirmation lost its identity");
                    application.processEvents();view.repaint();frames.push_back(view.grabFramebuffer());
                    view.set_selection_contract(general_kinds);
                }
                view.clear_selection();return frames;
            };
            const auto feedback=context_feedback();
            if(command_context==3) {
                require(view.mesh().original_references.points.back().reference==packet.original_references.points.back().reference&&
                    view.mesh().original_references.points.back().position==packet.original_references.points.back().position,
                    "Private Sketch context lost its exact point reference");
            }
            auto filtered=all_hits;
            for(auto& hits:filtered)std::erase_if(hits,[&](const auto& hit) {
                return std::ranges::find(sketch_kinds,hit.kind)==sketch_kinds.end();
            });
            require(filtered==local_hits,"Small Sketch picker differs from full scene picker");
            // Replacement, removal and invalid packet rejection are independent
            // of a later full set_mesh; they must restore the exact base packet.
            auto invalid=packet;invalid.vertices.push_back({1,2,3});
            require(!view.set_editing_sketch_mesh(sketch.id,std::move(invalid),path,context_owners),"Solid accepted as Sketch layer");
            require(render()==layered,"Rejected layer changed the scene");
            auto foreign=packet;foreign.points.front().reference.owner_id="unrequested-owner";
            require(!view.set_editing_sketch_mesh(sketch.id,std::move(foreign),path,context_owners),"Unrequested context owner entered the Sketch layer");
            if(command_context) {
                auto wrong_path=packet;wrong_path.axes.back().reference.instance_path="another-occurrence";
                require(!view.set_editing_sketch_mesh(sketch.id,std::move(wrong_path),path,context_owners),"Context escaped its exact occurrence");
                auto unsupported=packet;
                unsupported.edges.front().overlay=false;
                require(!view.set_editing_sketch_mesh(sketch.id,std::move(unsupported),path,context_owners),"Active Sketch wire bypassed its native overlay contract");
                require(!view.set_editing_sketch_mesh(sketch.id,packet,path,{"private-context","body"}),"A live layer changed its context owner set");
                require(render()==layered,"Rejected private context changed the scene");
            }
            const auto context_uploads=view.property("gpuEditingSketchWireUploadCount").toULongLong();
            require(view.set_editing_sketch_mesh(sketch.id,packet,path,context_owners),"Repeated Sketch layer failed");
            require(render()==layered,"Repeated Sketch layer changed presentation");
            require(view.property("gpuEditingSketchWireUploadCount").toULongLong()==context_uploads,"Unchanged private wire uploaded twice");
            view.clear_editing_sketch_mesh();require(render()==background,"Removing Sketch layer changed its base");
            require(view.mesh().original_references.edges.size()==base.original_references.edges.size()&&
                view.mesh().original_references.points.size()==base.original_references.points.size()&&
                view.mesh().original_references.axes.size()==base.original_references.axes.size(),
                "Removing Sketch layer retained private reference supports");
            auto full=base;
            full.edges.insert(full.edges.end(),packet.edges.begin(),packet.edges.end());
            full.points.insert(full.points.end(),packet.points.begin(),packet.points.end());
            full.axes.insert(full.axes.end(),packet.axes.begin(),packet.axes.end());full.dimensions=packet.dimensions;
            full.constraint_markers=packet.constraint_markers;full.images=packet.images;
            full.original_references.edges.insert(full.original_references.edges.end(),packet.original_references.edges.begin(),packet.original_references.edges.end());
            full.original_references.points.insert(full.original_references.points.end(),packet.original_references.points.begin(),packet.original_references.points.end());
            full.original_references.axes.insert(full.original_references.axes.end(),packet.original_references.axes.begin(),packet.original_references.axes.end());
            view.set_mesh(std::move(full),false);view.set_camera_state(camera);
            require(render()==layered,"Sketch layer differs from full publication");
            view.set_selection_contract(sketch_kinds);
            require(candidates()==local_hits,"Sketch layer changed local picking identities/order");
            view.set_selection_contract(general_kinds);
            auto native_hits=candidates();auto layer_hits=all_hits;
            if(command_context==3) {
                // Ordinary publication offers duplicate Display/Reference
                // copies. Compare distinct authored choices in first-offer
                // order; storage slots are private to each publication.
                const auto distinct=[](auto& samples) {
                    for(auto& hits:samples) {
                        std::set<std::tuple<viewer::CandidateKind,std::string,std::string,std::string>> seen;
                        std::erase_if(hits,[&](const auto& hit) {
                            return !seen.emplace(hit.kind,hit.owner_id,hit.semantic_key,hit.instance_path).second;
                        });
                        for(auto& hit:hits){hit.geometry=viewer::CandidateGeometry::Display;hit.geometry_index=0;}
                    }
                };
                distinct(native_hits);distinct(layer_hits);
            }
            if(native_hits!=layer_hits) {
                std::cerr<<"Sketch reference comparison context="<<command_context<<" path="<<path<<" mode="<<static_cast<int>(mode)<<'\n';
                for(std::size_t sample=0;sample<native_hits.size();++sample)if(native_hits[sample]!=layer_hits[sample]) {
                    std::cerr<<"sample="<<sample<<'\n';
                    for(const auto& item:all_hits[sample])std::cerr<<"layer "<<static_cast<int>(item.kind)<<' '<<item.owner_id<<' '<<item.semantic_key<<' '<<static_cast<int>(item.geometry)<<' '<<item.geometry_index<<' '<<item.distance<<'\n';
                    for(const auto& item:native_hits[sample])std::cerr<<"native "<<static_cast<int>(item.kind)<<' '<<item.owner_id<<' '<<item.semantic_key<<' '<<static_cast<int>(item.geometry)<<' '<<item.geometry_index<<' '<<item.distance<<'\n';
                    break;
                }
            }
            require(native_hits==layer_hits,"Sketch layer changed general picking identities/order");
            require(context_feedback()==feedback,"Private context confirmation differs from the ordinary scene");
            if(command_context==2&&locked&&driving&&reopened&&edit==0) {
                view.set_mesh(base,false);view.set_camera_state(camera);
                require(view.set_editing_sketch_mesh(sketch.id,packet,path,context_owners),"Private wire before the first base paint was rejected");
                require(render()==layered,"Private wire before the first base paint changed presentation");
                view.setProperty("forceMeshUpload",true);
                require(render()==layered,"Rebuilding the base GPU buffer changed private wires");
                view.clear_editing_sketch_mesh();
                require(render()==background,"GPU rebuild retained retired private wires");
            }
            ++cases;
        }
    }
    view.set_geometry_editing_presentation(true);
    view.set_mesh(base,false);
    const auto unchanged=render();
    auto collision=sketch.viewer_mesh();auto existing=collision.points.front();
    existing.reference.owner_id="body";collision.points.push_back(existing);
    require(!view.set_editing_sketch_mesh(sketch.id,std::move(collision),{}, {"body"})&&render()==unchanged,
        "Private context replaced an existing material owner");
    view.set_mesh(base,false);require(view.set_editing_sketch_mesh(sketch.id,sketch.viewer_mesh()),"Invalidation fixture layer missing");
    auto replacement=base;for(auto& point:replacement.vertices)point.z-=1;
    view.set_mesh(replacement,false);const auto replaced=render();const auto publication=view.base_mesh_revision();
    view.clear_editing_sketch_mesh();require(view.base_mesh_revision()==publication&&render()==replaced,"Retired layer restored stale source geometry");
    std::cout<<"Editing Sketch layer: "<<cases<<" repeated radius edits, persisted round trips, display states, exact framebuffers and picking orders passed\n";
}
