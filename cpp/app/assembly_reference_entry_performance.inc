// Included in the navigation verification's anonymous namespace.
class ReferenceCellPaintProbe final : public QAbstractItemDelegate {
public:
    QAbstractItemDelegate* original{};
    std::function<void(const QModelIndex&)> painted;
    void paint(QPainter* painter,const QStyleOptionViewItem& option,const QModelIndex& index) const override {
        original->paint(painter,option,index);
        if(painted)painted(index);
    }
    QSize sizeHint(const QStyleOptionViewItem& option,const QModelIndex& index) const override {
        return original->sizeHint(option,index);
    }
};

template<class RenderFrame> void verify_assembly_reference_entry(QApplication& application,
        AssemblyWorkspaceWindow& window,viewer::MeshView& view,const RenderFrame& render_frame) {
    const auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_UNPRESENTED_RENDER"))
        std::cout<<"UNPRESENTED CORRECTNESS DIAGNOSTIC: timings do not establish interactive presentation latency\n";
    check(QDir::fromNativeSeparators(QFileInfo(qEnvironmentVariable(
        "ZIMA_VERIFY_ASSEMBLY_NAVIGATION_FILE")).canonicalFilePath()).contains(
            "/build/verification/",Qt::CaseInsensitive),"Reference timing requires a private fixture");
    auto* progress=window.findChild<QProgressBar*>("fileOperationProgress");
    check(progress&&QRegularExpression(QString::fromUtf8(" — [0-9]+ [sс]$")).match(progress->format()).hasMatch(),
        "Completed loading did not show elapsed seconds in the status progress bar");
    std::cout<<"Operation progress completed format="<<progress->format().toStdString()<<std::endl;
    const auto flush=[&] {
        QElapsedTimer elapsed;elapsed.start();
        application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
        const auto first=elapsed.nsecsElapsed();
        application.processEvents();
        const auto second=elapsed.nsecsElapsed();
        static_cast<void>(render_frame());
        if(qEnvironmentVariableIsSet("ZIMA_CPP_PROFILE_COMMAND"))std::cout<<"Reference flush events_ms="<<first/1e6
            <<" deferred_ms="<<(second-first)/1e6<<" frame_ms="<<(elapsed.nsecsElapsed()-second)/1e6<<std::endl;
    };
    // Exercise the real nested occurrence path in the user's Assembly. Do not
    // replace it with an immediate insertion that would bypass nested entry.
    const bool sketch_entry=qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_SKETCH_REFERENCE_ENTRY");
    const bool feature_sketch_entry=qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_FEATURE_SKETCH_REFERENCE");
    const bool face_entry=sketch_entry||feature_sketch_entry||qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_REFERENCE_FACE");
    std::map<std::string,std::size_t> occurrence_faces;
    for(const auto& face:view.mesh().triangle_references)
        if(!face.instance_path.empty() && (!face_entry ||
                (face.surface && face.surface->kind==kernel::SurfaceGeometry::Kind::Plane)))
            ++occurrence_faces[face.instance_path];
    const auto occurrence_scope=qEnvironmentVariable("ZIMA_VERIFY_ASSEMBLY_PART_SCOPE");
    if(!occurrence_scope.isEmpty()) {
        check(occurrence_scope=="immediate"||occurrence_scope=="nested","Unknown Part timing scope");
        std::erase_if(occurrence_faces,[&](const auto& item) {
            const auto depth=assembly::InstancePath::decode(item.first).occurrence_ids.size();
            return occurrence_scope=="immediate"?depth!=1:depth<2;
        });
    }
    const auto requested_occurrence=qEnvironmentVariable("ZIMA_VERIFY_REFERENCE_OCCURRENCE").toStdString();
    if(!requested_occurrence.empty())
        std::erase_if(occurrence_faces,[&](const auto& item){return item.first!=requested_occurrence;});
    check(!occurrence_faces.empty(),"Reference timing has no Part source");
    const auto source_path=std::ranges::max_element(occurrence_faces,{},[](const auto& item){return item.second;})->first;
    std::cout<<"Reference timing active Part path="<<source_path<<" scope="<<occurrence_scope.toStdString()<<std::endl;
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_ACTIVATION")) {
        const auto calculations=kernel::body_calculation_count.load();
        const auto triangles=view.mesh().triangles.size();
        const auto root_context=window.execute_console_command("context").data;
        auto* tabs=window.findChild<QTabBar*>("documentTabs");
        check(tabs,"Assembly activation needs document tabs");
        const int initial_tabs=tabs->count();
        const auto sample=[&](const std::string& name,auto operation) {
            QThreadPool::globalInstance()->waitForDone();
            const auto publications=view.base_mesh_revision();
            QElapsedTimer timer;timer.start();operation();flush();
            std::cout<<"Assembly activation "<<name<<" ms="<<timer.nsecsElapsed()/1e6
                <<" publications="<<view.base_mesh_revision()-publications<<std::endl;
            check(kernel::body_calculation_count.load()==calculations,"Activation calculated material");
            check(view.mesh().triangles.size()==triangles,"Activation changed material triangle count");
            check(tabs->count()==initial_tabs,"Activation or deactivation created a source tab");
            check(window.execute_console_command("context").data.at("displayed_document")==root_context.at("displayed_document"),
                "Activation replaced the displayed top Assembly");
        };
        for(int repeat=0;repeat<2;++repeat)for(const bool part:{true,false}) {
            auto path=assembly::InstancePath::decode(source_path);
            if(!part) {check(path.occurrence_ids.size()>1,"Activation fixture has no nested Assembly");path.occurrence_ids.pop_back();}
            sample(part?"part":"assembly",[&]{check(window.activate_occurrence_for_test(path.encoded()),"Cannot activate representative occurrence");});
            check(window.active_occurrence_path_for_test()==path.encoded(),"Activation selected the wrong occurrence");
            if(part&&qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_ORDINARY_SELECTION")) {
                verify_active_part_selection(application,window,view,render_frame);return;
            }
            if(part) {
                auto* filter_combo=window.findChild<QComboBox*>("selectionFilterCombo");
                check(filter_combo,"Activation selection filter missing");
                const int initial=filter_combo->currentIndex();
                for(const auto filter:{viewer::SelectionFilter::Faces,viewer::SelectionFilter::Curves,viewer::SelectionFilter::Points}) {
                    filter_combo->setCurrentIndex(static_cast<int>(filter));flush();
                    const auto predicate=view.candidate_filter();check(bool(predicate),"Active Part lost its occurrence filter");
                    for(const auto kind:{viewer::CandidateKind::Face,viewer::CandidateKind::Edge,viewer::CandidateKind::Vertex}) {
                        viewer::ViewerCandidate own;own.kind=kind;own.instance_path=path.encoded();
                        check(predicate(own),"Ordinary Part filter rejected its active occurrence");
                        auto foreign=own;foreign.instance_path.clear();check(!predicate(foreign),"Ordinary Part filter admitted root geometry");
                        for(const auto& [other,count]:occurrence_faces)if(other!=path.encoded()) {
                            foreign.instance_path=other;check(!predicate(foreign),"Ordinary Part filter admitted another occurrence");
                        }
                    }
                }
                filter_combo->setCurrentIndex(initial);flush();
            }
            sample("deactivate",[&]{window.deactivate_active_occurrence_for_test();});
            check(window.active_occurrence_path_for_test().empty(),"Deactivation retained an active occurrence");
        }
        const auto top_id=root_context.at("displayed_document").template get<std::string>();
        check(window.open_component_source(source_path),"Explicit Open after background activation failed");
        flush();
        check(tabs->count()==initial_tabs+1,"Explicit Open did not promote the hidden source");
        const int opened=tabs->currentIndex();
        int top_index=-1;
        for(int i=0;i<tabs->count();++i)if(tabs->tabData(i).toString().toStdString()==top_id)top_index=i;
        check(top_index>=0&&top_index!=opened,"Opening the source replaced the root tab");
        tabs->setCurrentIndex(top_index);flush();
        check(window.activate_occurrence_for_test(source_path),"Cannot activate the open source");
        flush();
        check(tabs->count()==initial_tabs+1 && tabs->currentIndex()==top_index,
            "In-place activation lost, selected or duplicated an existing source tab");
        window.deactivate_active_occurrence_for_test();flush();
        check(tabs->count()==initial_tabs+1,"Deactivation hid an explicitly opened source tab");
        std::cout<<"Assembly activation: repeated Part/Assembly activation, explicit Open and existing tab retained; private fixture not saved\n";
        return;
    }
    std::string target_occurrence=source_path;
    const auto active_context=qEnvironmentVariable("ZIMA_VERIFY_ASSEMBLY_REFERENCE_CONTEXT").toStdString();
    const bool standalone=active_context=="standalone";
    const auto displayed=window.execute_console_command("context");
    check(displayed.ok,"Cannot read the displayed reference fixture document");
    const auto hierarchy=window.execute_console_command(QString::fromStdString(commands::Json{
        {"command","component.list"},{"arguments",{{"document",displayed.data.at("displayed_document")},
            {"recursive",true},{"limit",10000}}}}.dump()));
    check(hierarchy.ok,"Cannot read persisted reference occurrence frames");
    std::map<std::string,commands::Json> occurrence_placements;
    for(const auto& row:hierarchy.data.at("items"))occurrence_placements.emplace(row.at("instance_path").template get<std::string>(),row.at("placement"));
    if(standalone) {
        check(window.open_component_source(source_path),"Cannot open standalone reference timing source");flush();
        target_occurrence.clear();
    }else if(!active_context.empty()) {
        auto path=assembly::InstancePath::decode(source_path);
        if(active_context=="assembly") {
            check(path.occurrence_ids.size()>1,"Reference fixture has no nested Assembly");
            path.occurrence_ids.pop_back();
        }else check(active_context=="part","Unknown reference timing context");
        QElapsedTimer activation;activation.start();
        check(window.activate_occurrence_for_test(path.encoded()),"Cannot activate reference timing context");flush();
        std::cout<<"Assembly reference activate-"<<active_context<<" ms="<<activation.nsecsElapsed()/1e6<<std::endl;
    }
    view.set_selection_filter(viewer::SelectionFilter::All);view.fit_all();flush();
    if(face_entry) {
        // Aim at a visible planar triangle of the inserted source. A coarse
        // whole-Assembly screen grid can miss a small face, while the largest
        // triangle may be covered by another Part. Establish visibility with
        // the independent ordinary ray oracle before timing command picking.
        const auto& occurrence=target_occurrence;
        const auto& mesh=view.mesh();
        struct Target {double area;kernel::Vec3 center,normal,up;};
        std::vector<Target> targets;
        for(std::size_t i=0;i<mesh.triangle_references.size();++i) {
            const auto& face=mesh.triangle_references[i];
            if(face.instance_path!=occurrence || !face.surface ||
                    face.surface->kind!=kernel::SurfaceGeometry::Kind::Plane)continue;
            const auto a=mesh.vertices.at(mesh.triangles.at(3*i));
            const auto b=mesh.vertices.at(mesh.triangles.at(3*i+1));
            const auto c=mesh.vertices.at(mesh.triangles.at(3*i+2));
            const kernel::Vec3 u{b.x-a.x,b.y-a.y,b.z-a.z},v{c.x-a.x,c.y-a.y,c.z-a.z};
            const kernel::Vec3 n{u.y*v.z-u.z*v.y,u.z*v.x-u.x*v.z,u.x*v.y-u.y*v.x};
            const double area=std::hypot(n.x,n.y,n.z);if(area<=0)continue;
            targets.push_back({area,{(a.x+b.x+c.x)/3.,(a.y+b.y+c.y)/3.,(a.z+b.z+c.z)/3.},
                {n.x/area,n.y/area,n.z/area},u});
        }
        std::stable_sort(targets.begin(),targets.end(),[](const auto& a,const auto& b){return a.area>b.area;});
        const viewer::PickingIndex oracle(mesh);
        std::optional<Target> target;std::size_t covered{};
        for(const auto& candidate:targets) {
            const auto& [area,center,normal,up]=candidate;
            const double distance=std::max(100.,std::sqrt(area)*3.);
            view.set_camera_frame({center.x+normal.x*distance,center.y+normal.y*distance,center.z+normal.z*distance},
                {-normal.x,-normal.y,-normal.z},up,viewer::ProjectionMode::Orthographic,distance,45.);
            // Orthographic clipping can start before the nominal eye. Use
            // the actual screen ray so foreground material is not omitted.
            const auto ray=view.ray_at(QPointF(view.rect().center()));
            check(ray.has_value(),"Reference timing camera has no screen ray");
            const auto hits=viewer::ordered_ray_candidates(mesh,ray->first,ray->second,false,&oracle);
            const auto material=std::ranges::find_if(hits,[](const auto& hit) {
                const auto& key=hit.reference.semantic_key;
                return key!="plane"&&key!="plane:end"&&!key.starts_with("origin:plane:");
            });
            if(material!=hits.end()&&material->reference.instance_path==occurrence&&
                    material->reference.surface&&material->reference.surface->kind==kernel::SurfaceGeometry::Kind::Plane) {
                target=candidate;break;
            }
            ++covered;
        }
        check(target.has_value(),"Reference timing source has no unobstructed planar target");
        const auto& [best,center,normal,up]=*target;
        std::cout<<"Reference fixture visible target covered_candidates="<<covered<<std::endl;
        const double distance=std::max(100.,std::sqrt(best)*3.);
        view.set_camera_frame({center.x+normal.x*distance,center.y+normal.y*distance,center.z+normal.z*distance},
            {-normal.x,-normal.y,-normal.z},up,viewer::ProjectionMode::Orthographic,distance,45.);
        flush();
    }
    const auto before=window.execute_console_command("documents").data;
    const auto camera=view.camera_state();
    const auto triangles=view.mesh().triangles.size();
    const auto vertices=view.mesh().vertices.size();
    const auto source_dimensions=view.mesh().dimensions;
    const auto mouse=[&](QWidget* target,QPointF pixel,Qt::MouseButton button) {
        for(const auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
            QElapsedTimer elapsed;elapsed.start();
            QMouseEvent event(type,pixel,QPointF(target->mapToGlobal(pixel.toPoint())),button,
                type==QEvent::MouseButtonPress?button:Qt::NoButton,Qt::NoModifier);
            QApplication::sendEvent(target,&event);
            if(target==&view&&button==Qt::LeftButton)std::cerr<<"Reference mouse "<<(type==QEvent::MouseButtonPress?"press":"release")<<" dispatch ms="<<elapsed.nsecsElapsed()/1e6<<'\n';
            elapsed.restart();application.processEvents();
            if(target==&view&&button==Qt::LeftButton)std::cerr<<"Reference mouse event flush ms="<<elapsed.nsecsElapsed()/1e6<<'\n';
        }
    };
    // The usual end-to-end gate also requests a second frame after draining
    // events. Record the first swap showing both the View and returned
    // Properties separately, without removing that conservative gate.
    struct ReturnPresentation final : QObject {
        viewer::MeshView& view;
        QElapsedTimer timer;
        bool view_painted{},dialog_painted{};
        double first_ms{};
        explicit ReturnPresentation(viewer::MeshView& widget):view(widget) {
            QObject::connect(&view,&QOpenGLWidget::frameSwapped,this,[this] {
                if(view_painted&&dialog_painted&&!first_ms)first_ms=timer.nsecsElapsed()/1e6;
            });
            qApp->installEventFilter(this);
            timer.start();
        }
        bool eventFilter(QObject* object,QEvent* event) override {
            if(!first_ms&&event->type()==QEvent::Paint) {
                if(object==&view)view_painted=true;
                if(auto* dialog=dynamic_cast<PrimitivePropertiesDialog*>(object);dialog&&dialog->isVisible())
                    dialog_painted=true;
            }
            return false;
        }
    };
    const auto measure=[&](const std::string& label,auto operation,bool part_reference_commit=false,bool view_frame=true) {
        QThreadPool::globalInstance()->waitForDone();
        const auto calculations=kernel::body_calculation_count.load();
        const auto publications=view.base_mesh_revision();
        const auto uploads=view.property("gpuMeshUploadCount").toULongLong();
        const auto refreshes=view.property("sourceRefreshCount").toULongLong();
        const auto reference_builds=view.reference_mesh_build_count();
        std::cout<<"Assembly reference beginning "<<label<<std::endl;
        std::optional<ReturnPresentation> presentation;
        if(label=="finish-feature-sketch")presentation.emplace(view);
        QElapsedTimer timer;timer.start();operation();
        const auto operation_ms=timer.nsecsElapsed()/1e6;
        if(view_frame)flush();
        else {application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);window.repaint();}
        std::cout<<"Assembly reference "<<label<<" ms="<<timer.nsecsElapsed()/1e6
            <<" operation_ms="<<operation_ms
            <<" publications="<<view.base_mesh_revision()-publications
            <<" uploads="<<view.property("gpuMeshUploadCount").toULongLong()-uploads
            <<" source_refreshes="<<view.property("sourceRefreshCount").toULongLong()-refreshes<<std::endl;
        if(presentation)std::cout<<"Feature Properties first swap ms="<<presentation->first_ms<<std::endl;
        std::cout<<"Assembly reference "<<label<<" reference_builds="<<view.reference_mesh_build_count()-reference_builds<<std::endl;
        const auto evaluations=kernel::body_calculation_count.load()-calculations;
        std::cout<<"Assembly reference "<<label<<" history_evaluations="<<evaluations<<std::endl;
        // Explicit changed Part OK appends a reference-only history boundary.
        // The native datum contract verifies retained exact material and the
        // checks below independently compare displayed material and ancestry.
        // Drafts, Cancel, Undo/Redo and Assembly OK still permit no evaluation.
        check(part_reference_commit?evaluations<=2:evaluations==0,
            "Reference interaction performed unexpected history evaluation");
        check(!view.property("curveDraftOracleFailure").toBool(),"Curve reference oracle reported a caught preview failure");
        check(!view.property("featureWorkPlaneOracleFailure").toBool(),"Feature work-plane oracle reported a caught preview failure");
    };
    const bool all_commands=qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_REFERENCE_COMMANDS");
    const bool material_commands=qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_MATERIAL_REFERENCES");
    const bool automatic_profiles=qEnvironmentVariableIsSet("ZIMA_VERIFY_PROFILE_AUTOMATIC_REFERENCES");
    check(!automatic_profiles||material_commands,"Automatic profile entry requires material reference verification");
    const bool curve_draft=qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_CURVE_DRAFT_ONLY");
    const bool all_datums=all_commands||material_commands||qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_REFERENCE_DATUMS");
    std::optional<QPointF> previous_pixel;
    const std::array material_names{"extrusion","revolution","sweep2d","helical-curve","helical-sweep","loft","hole","sweep3d","holes"};
    const std::array material_actions{"extrusionAction","revolutionAction","sweep2dAction","helicalCurveAction","helicalSweepAction","loftAction","threadAction","sweep3DAction","holesAction"};
    for(int datum=material_commands?7:feature_sketch_entry?6:curve_draft?3:sketch_entry?5:all_datums?0:2;datum<(automatic_profiles?9:material_commands?16:feature_sketch_entry?7:curve_draft?4:sketch_entry?6:all_commands?5:3);++datum)for(int repeat=0;repeat<(curve_draft?1:2);++repeat) {
        const bool primitive_entry=datum<3||datum==6||datum==7||datum==8||datum==13;
        const bool sweep_entry=datum>=9&&datum<=12;
        const bool curve_entry=datum==3||datum==14;
        const bool modeling=datum==6 && qEnvironmentVariableIsSet("ZIMA_VERIFY_FEATURE_MODELING_RETURN");
        const auto expected=modeling?document::FeatureType::Modeling:datum==6?document::FeatureType::Sketch:datum==0?document::FeatureType::Point:datum==1?document::FeatureType::Axis:document::FeatureType::Plane;
        const std::string name=material_commands?material_names.at(datum-7):datum==6?"feature-sketch":datum==0?"point":datum==1?"axis":datum==2?"plane":datum==3?"curve3d":datum==4?"pattern":"sketch";
        const bool prototype=qEnvironmentVariableIsSet("ZIMA_VERIFY_FEATURE_PROTOTYPE");
        const std::string action_name=prototype?"featurePrototypeAction":material_commands?material_actions.at(datum-7):primitive_entry?"featureShortcut"+std::to_string(modeling?4+repeat:datum==6?3:datum)+"Action":datum==3?"curve3DAction":datum==4?"patternAction":"sketchAction";
        auto* action=window.findChild<QAction*>(action_name.c_str());
        check(action&&action->isEnabled(),"Assembly reference command unavailable");
        measure("open-"+name,[&]{action->trigger();});
        QDialog* dialog=nullptr;
        PlacementReferenceDialog* placement_dialog=nullptr;
        for(auto* candidate:window.findChildren<QDialog*>())if(candidate->isVisible())
            if(auto* placement=dynamic_cast<PlacementReferenceDialog*>(candidate)) {
                check(!dialog,"Multiple placement editors visible");dialog=candidate;placement_dialog=placement;
            }
        check(dialog&&placement_dialog,"Reference timing placement editor missing");
        QPointer<QDialog> dialog_guard=dialog;
        const auto close_failed_draft=qScopeGuard([&] {
            if(dialog_guard) {
                for(auto* child:window.findChildren<QDialog*>())
                    if(child!=dialog_guard&&child->isVisible())child->reject();
                dialog_guard->reject();flush();
            }
        });
        auto* primitive=dynamic_cast<PrimitivePropertiesDialog*>(dialog);
        if(primitive_entry)check(primitive&&(material_commands||primitive->pending_value().feature.type==(prototype?document::FeatureType::Point:expected)),
            "Reference timing opened a different datum feature");
        else if(curve_entry)check(dialog->findChild<QTableWidget*>("curve3DPoints"),"Reference timing did not open 3D Curve");
        else if(sweep_entry)check(dynamic_cast<SweepPlacementDialog*>(dialog),"Reference timing did not open Sweep/Loft");
        else if(datum==4)check(dialog->objectName()=="patternDialog","Reference timing did not open Pattern");
        else check(dynamic_cast<SketchPropertiesDialog*>(dialog),"Reference timing did not open Sketch");
        auto* table=dialog->findChild<QTableWidget*>(primitive_entry?"primitiveReferenceTable":curve_entry?"constructionReferenceTable":datum==4||sweep_entry?"sweepPlacementReferences":"sketchReferenceTable");
        check(table&&table->rowCount()>0&&table->item(0,1),"Container placement field missing");
        table->scrollToItem(table->item(0,1));flush();
        // Creation arms its first field automatically and keeps inspection /
        // automatic advancement enabled. Clicking the field first switches to
        // one-shot replacement, so cover the untouched creation interaction too.
        if(!automatic_profiles)
            measure("arm-reference",[&]{mouse(table->viewport(),table->visualItemRect(table->item(0,1)).center(),Qt::LeftButton);});
        if(face_entry&&qEnvironmentVariableIsSet("ZIMA_VERIFY_FIRST_REFERENCE_HOVER")) {
            // Exercise a real first move before any explicit candidate query
            // has warmed picking or the boundary presentation for this command.
            for(const auto offset:{QPointF(0,0),QPointF(-8,0),QPointF(8,0),QPointF(0,8)}) {
                const auto at=QPointF(view.rect().center())+offset;
                QMouseEvent move(QEvent::MouseMove,at,QPointF(view.mapToGlobal(at.toPoint())),
                    Qt::NoButton,Qt::NoButton,Qt::NoModifier);
                measure("first-mouse-hover",[&]{QApplication::sendEvent(&view,&move);});
                const auto offered=view.hovered_candidate();
                std::cout<<"First hover offered="<<bool(offered);
                if(offered)std::cout<<" kind="<<static_cast<int>(offered->kind)<<" key="<<offered->semantic_key;
                std::cout<<std::endl;
                if(qEnvironmentVariableIsSet("ZIMA_VERIFY_FIRST_OFFER_ORACLE")) {
                    const auto complete=view.selection_candidates_at(at);
                    check(offered==(complete.empty()?std::nullopt:std::optional{complete.front()}),
                        "First mouse offer differs from the complete eligible candidate order");
                }
            }
        }
        std::optional<QPointF> pixel;
        std::optional<viewer::ViewerCandidate> selected;
        kernel::Vec3 anchor{},normal{};
        std::map<int,std::size_t> offered_kinds;
        std::size_t offered_planes=0;
        // Use an actual persisted point accepted by the ordinary command
        // picker. The draft must reach that exact source position.
        std::vector<QPointF> probes;
        if(previous_pixel)probes.push_back(*previous_pixel);
        if(face_entry)probes.emplace_back(view.rect().center());
        if(face_entry) {
            for(const auto offset:{QPointF(-8,0),QPointF(8,0),QPointF(0,-8),QPointF(0,8)})
                probes.push_back(QPointF(view.rect().center())+offset);
        }else for(int y=30;y<view.height();y+=45)for(int x=30;x<view.width();x+=45)probes.emplace_back(x,y);
        for(const auto& at:probes) {
            if(selected)break;
            // Grip hits own the click even when source geometry can
            // also be hovered there. Exercise an unobstructed reference pick.
            if(const auto grip=view.placement_origin_handle_position();grip&&
                    QLineF(*grip,at).length()<=15.*view.devicePixelRatioF())continue;
            const auto ray=view.ray_at(at);
            bool on_extent=false;
            if(ray)for(const auto& handle:view.extent_manipulators()) {
                const double length=std::hypot(handle.direction.x,handle.direction.y,handle.direction.z);
                if(length<=1e-12)continue;
                const double tolerance=view.world_tolerance_for_pixels(18.*view.devicePixelRatioF());
                for(int end=0;end<(handle.point_only?1:2);++end) {
                    const kernel::Vec3 p{handle.origin.x+end*handle.length*handle.direction.x/length-ray->first.x,
                        handle.origin.y+end*handle.length*handle.direction.y/length-ray->first.y,
                        handle.origin.z+end*handle.length*handle.direction.z/length-ray->first.z};
                    const auto& d=ray->second;const double t=(p.x*d.x+p.y*d.y+p.z*d.z)/(d.x*d.x+d.y*d.y+d.z*d.z);
                    if(std::hypot(p.x-t*d.x,p.y-t*d.y,p.z-t*d.z)<=tolerance)on_extent=true;
                }
            }
            if(on_extent)continue;
            QElapsedTimer pick_timer;pick_timer.start();
            const auto offered=view.selection_candidates_at(at);
            std::cout<<"Assembly reference candidate-query ms="<<pick_timer.nsecsElapsed()/1e6
                <<" count="<<offered.size()<<std::endl;
            for(const auto& candidate:offered) {
                ++offered_kinds[static_cast<int>(candidate.kind)];
                if(candidate.kind!=(face_entry?viewer::CandidateKind::Face:viewer::CandidateKind::Vertex)||(!standalone&&candidate.instance_path.empty())||
                    candidate.semantic_key.starts_with("origin:"))continue;
                if(face_entry) {
                    // Verify the exact authored support, independently of
                    // the float display triangles used to find the click.
                    const auto& faces=candidate.geometry==viewer::CandidateGeometry::OriginalReference
                        ?view.mesh().original_references.triangle_references:view.mesh().triangle_references;
                    const auto face=std::ranges::find_if(faces,[&](const auto& reference) {
                        return reference.owner_id==candidate.owner_id && reference.semantic_key==candidate.semantic_key &&
                            reference.instance_path==candidate.instance_path;
                    });
                    if(face==faces.end() || !face->surface || face->surface->kind!=kernel::SurfaceGeometry::Kind::Plane)continue;
                    ++offered_planes;
                    anchor=face->surface->origin;normal=face->surface->axis;
                    // Analytic tags remain leaf-local while screen triangles
                    // include all occurrence frames. Independently compose the
                    // persisted Euler equations up to the active document.
                    auto path=assembly::InstancePath::decode(candidate.instance_path);
                    const auto active=assembly::InstancePath::decode(window.active_occurrence_path_for_test());
                    while(path.occurrence_ids.size()>active.occurrence_ids.size()) {
                        const auto& p=occurrence_placements.at(path.encoded());
                        const double unit=std::acos(-1.)/180.;
                        const double x=p.at("rotation_x_deg").template get<double>()*unit,y=p.at("rotation_y_deg").template get<double>()*unit,z=p.at("rotation_z_deg").template get<double>()*unit;
                        const double cx=std::cos(x),sx=std::sin(x),cy=std::cos(y),sy=std::sin(y),cz=std::cos(z),sz=std::sin(z);
                        const auto rotate=[&](kernel::Vec3 v) {
                            return kernel::Vec3{cz*cy*v.x+(cz*sy*sx-sz*cx)*v.y+(cz*sy*cx+sz*sx)*v.z,
                                sz*cy*v.x+(sz*sy*sx+cz*cx)*v.y+(sz*sy*cx-cz*sx)*v.z,
                                -sy*v.x+cy*sx*v.y+cy*cx*v.z};
                        };
                        anchor=rotate(anchor);normal=rotate(normal);
                        anchor.x+=p.at("x_mm").template get<double>();anchor.y+=p.at("y_mm").template get<double>();anchor.z+=p.at("z_mm").template get<double>();
                        path.occurrence_ids.pop_back();
                    }
                } else {
                    const auto point=view.candidate_point(candidate);if(!point)continue;
                    anchor=point->position;
                }
                selected=candidate;pixel=at;break;
            }
        }
        if(!selected) {
            std::cerr<<"Reference timing offered exact planes="<<offered_planes;
            for(const auto& [kind,count]:offered_kinds)std::cerr<<" kind="<<kind<<" count="<<count;
            std::cerr<<'\n';
            const auto filter=view.candidate_filter();view.set_candidate_filter({},false);
            std::map<std::string,std::size_t> raw_faces;
            for(const auto& at:probes)
                for(const auto& candidate:view.selection_candidates_at(at))
                    if(candidate.kind==viewer::CandidateKind::Face)++raw_faces[candidate.instance_path];
            view.set_candidate_filter(filter,false);
            for(const auto& [path,count]:raw_faces)std::cerr<<"Reference timing raw face path="<<path<<" count="<<count<<'\n';
        }
        check(selected.has_value(),"No offered component point/planar face for reference timing");
        if(selected->kind==viewer::CandidateKind::Face) {
            const auto collect=[&](const auto& packet) {
                std::vector<kernel::Vec3> expected;
                for(std::size_t i=0;i<packet.triangle_references.size();++i) {
                    const auto& face=packet.triangle_references[i];
                    if(face.owner_id!=selected->owner_id||face.semantic_key!=selected->semantic_key||
                            face.instance_path!=selected->instance_path||i*3+2>=packet.triangles.size())continue;
                    for(int corner=0;corner<3;++corner)expected.push_back(packet.vertices.at(packet.triangles.at(i*3+corner)));
                }
                return expected;
            };
            const auto expected=selected->geometry==viewer::CandidateGeometry::OriginalReference
                ?collect(view.mesh().original_references):collect(view.mesh());
            check(view.candidate_face_triangles(*selected)==expected,
                "Confirmed face membership differs from the full current packet");
        }
        QMouseEvent move(QEvent::MouseMove,*pixel,QPointF(view.mapToGlobal(pixel->toPoint())),Qt::NoButton,Qt::NoButton,Qt::NoModifier);
        measure("hover-reference",[&]{QApplication::sendEvent(&view,&move);});
        const auto candidates=view.selection_candidates_at(*pixel);
        std::size_t cycle_count=0;double maximum_cycle_ms=0;
        for(;cycle_count<candidates.size()&&view.hovered_candidate()!=selected;++cycle_count) {
            QElapsedTimer cycle;cycle.start();mouse(&view,*pixel,Qt::RightButton);flush();
            maximum_cycle_ms=std::max(maximum_cycle_ms,cycle.nsecsElapsed()/1e6);
        }
        std::cout<<"Assembly reference cycle count="<<cycle_count<<" candidates="<<candidates.size()
            <<" maximum_ms="<<maximum_cycle_ms<<std::endl;
        check(view.hovered_candidate()==selected,"Reference cycling did not offer the selected exact point");
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_REFERENCE_PAINT_ORACLE")) {
            view.setProperty("verifyFullEdgeClassification",true);
            static_cast<void>(view.grabFramebuffer());
            const auto full=view.grabFramebuffer();
            const auto full_repeat=view.grabFramebuffer();
            view.setProperty("verifyFullEdgeClassification",false);
            static_cast<void>(view.grabFramebuffer());
            const auto reused=view.grabFramebuffer();
            // The Windows GPU can round an antialiased edge by one channel
            // unit on a repeated identical draw (up to eight of 9,450,000
            // baseline pixels in the recorded runs). Bound this noise separately;
            // missing wires, altered colors or changed boundaries still fail.
            const auto rounding_pixels=[&](const QImage& expected,const QImage& other)->std::optional<std::size_t> {
                if(expected.isNull()||expected.size()!=other.size()||expected.format()!=other.format())return {};
                std::size_t changed=0;
                for(int y=0;y<expected.height();++y) {
                    const auto* a=reinterpret_cast<const QRgb*>(expected.constScanLine(y));
                    const auto* b=reinterpret_cast<const QRgb*>(other.constScanLine(y));
                    for(int x=0;x<expected.width();++x)if(a[x]!=b[x]) {
                        if(qAlpha(a[x])!=qAlpha(b[x])||std::abs(qRed(a[x])-qRed(b[x]))>1||
                                std::abs(qGreen(a[x])-qGreen(b[x]))>1||std::abs(qBlue(a[x])-qBlue(b[x]))>1)return {};
                        ++changed;
                    }
                }
                std::cout<<"Face paint oracle one-unit rounding pixels="<<changed<<std::endl;
                return changed;
            };
            // Compare against the immediately preceding baseline. Otherwise
            // the two comparisons accumulate independent GPU rounding noise.
            const auto baseline_noise=rounding_pixels(full,full_repeat),candidate_noise=rounding_pixels(full_repeat,reused);
            const auto limit=std::max<std::size_t>(8,std::size_t(full.width())*full.height()/1000000);
            const bool stable=baseline_noise&&*baseline_noise<=std::max<std::size_t>(32,limit);
            const bool same=stable&&candidate_noise&&*candidate_noise<=std::max(limit,2 * *baseline_noise);
            if(!stable||!same) {
                const auto directory=QDir::currentPath()+"/build/verification/sketch-hover-20261205/paint-oracle";
                QDir().mkpath(directory);full.save(directory+"/full.png");
                full_repeat.save(directory+"/full-repeat.png");reused.save(directory+"/reused.png");
                std::cout<<"Face paint oracle baseline_repeat_equal="<<(full==full_repeat)
                    <<" full_format="<<full.format()<<" reused_format="<<reused.format()<<std::endl;
            }
            check(stable,"Full edge-classification framebuffer was not stable");
            check(same,"Face hover changed base edge colors or boundary feedback");
            std::cout<<"Face hover full/reused edge classification framebuffer comparison passed\n";
        }
        std::cout<<"Reference timing click "<<name<<" x="<<pixel->x()<<" y="<<pixel->y()
            <<" key="<<selected->semantic_key<<std::endl;
        const auto confirm_row=[&](int row,QPointF at,const std::string& label) {
            const auto publication=view.base_mesh_revision(),reference_builds=view.reference_mesh_build_count();
            // Observe the existing delegate after it has drawn the actual text.
            // The probe forwards painting and sizing unchanged, and exists only
            // for this click; it neither forces a repaint nor pumps extra events.
            ReferenceCellPaintProbe probe;
            auto* previous_delegate=table->itemDelegateForColumn(1);
            probe.original=previous_delegate?previous_delegate:table->itemDelegate();
            QElapsedTimer latency;
            const auto empty_text=table->item(row,1)->text();
            double written_ms=-1.,painted_ms=-1.;
            const auto filled=[&] {
                // Refresh rebuilds preceding rows first; dataChanged can arrive
                // while this row has not yet been reinserted.
                const auto* item=table->item(row,1);
                return latency.isValid()&&item&&item->text()!=empty_text;
            };
            QObject::connect(table->model(),&QAbstractItemModel::dataChanged,&probe,[&] {
                if(written_ms<0&&filled())written_ms=latency.nsecsElapsed()/1e6;
            });
            probe.painted=[&](const QModelIndex& index) {
                if(index.row()==row&&index.column()==1&&painted_ms<0&&filled())painted_ms=latency.nsecsElapsed()/1e6;
            };
            table->setItemDelegateForColumn(1,&probe);
            const auto restore_delegate=qScopeGuard([&]{table->setItemDelegateForColumn(1,previous_delegate);});
            measure(label,[&]{latency.start();mouse(&view,at,Qt::LeftButton);});
            std::cout<<"Reference row="<<row+1<<' '<<name<<" automatic="<<automatic_profiles
                <<" write_ms="<<written_ms<<" paint_complete_ms="<<painted_ms<<std::endl;
            check(written_ms>=0&&painted_ms>=written_ms,"Reference row was not written and painted during confirmation");
            if(qEnvironmentVariableIsSet("ZIMA_VERIFY_RETAINED_PROFILE_INPUT")) {
                check(view.base_mesh_revision()==publication&&view.reference_mesh_build_count()==reference_builds,
                    "Private profile reference republished unchanged material");
                check(view.mesh().dimensions==source_dimensions,"Private profile changed persisted source dimensions");
            }
        };
        confirm_row(0,*pixel,all_datums?name+"-confirm-reference":"confirm-reference");
        const auto placement=primitive?primitive->pending_value().placement:placement_dialog->placement_seed();
        const auto references=placement_dialog->references_without(std::numeric_limits<std::size_t>::max());
        auto local_selected=assembly::InstancePath::decode(selected->instance_path);
        const auto active_prefix=assembly::InstancePath::decode(window.active_occurrence_path_for_test());
        local_selected.occurrence_ids.erase(local_selected.occurrence_ids.begin(),
            local_selected.occurrence_ids.begin()+static_cast<std::ptrdiff_t>(active_prefix.occurrence_ids.size()));
        check(std::ranges::any_of(references,[&](const auto& reference){
            return reference.owner_id==selected->owner_id&&reference.semantic_key==selected->semantic_key&&
                reference.instance_path==local_selected.encoded();}),"Container lost the confirmed occurrence/reference identity");
        if(primitive)check(placement.reference_valid,"Confirmed datum placement is unresolved");
        if(face_entry)
            check(std::abs((placement.x-anchor.x)*normal.x+(placement.y-anchor.y)*normal.y+
                (placement.z-anchor.z)*normal.z)<1e-6,"Container Origin is outside the selected plane");
        else check(std::abs(placement.x-anchor.x)<1e-6&&std::abs(placement.y-anchor.y)<1e-6&&
            std::abs(placement.z-anchor.z)<1e-6,"Container Origin differs from the selected exact point");
        check(window.execute_console_command("documents").data==before,"Reference draft changed the document");
        if(automatic_profiles&&qEnvironmentVariableIsSet("ZIMA_VERIFY_PROFILE_SECOND_REFERENCE")) {
            check(placement_dialog->first_empty_position_index()==1,"Automatic first pick did not leave the second row available");
            const auto first_camera=view.camera_state();
            const auto& mesh=view.mesh();
            struct SecondTarget {double area;std::size_t triangle;kernel::Vec3 center,normal,up;};
            std::vector<SecondTarget> targets;
            for(std::size_t i=0;i<mesh.triangle_references.size();++i) {
                const auto& face=mesh.triangle_references[i];
                if(face.instance_path!=target_occurrence||!face.surface||face.surface->kind!=kernel::SurfaceGeometry::Kind::Plane||
                    (face.owner_id==selected->owner_id&&face.semantic_key==selected->semantic_key))continue;
                const auto a=mesh.vertices.at(mesh.triangles.at(3*i)),b=mesh.vertices.at(mesh.triangles.at(3*i+1)),c=mesh.vertices.at(mesh.triangles.at(3*i+2));
                const kernel::Vec3 u{b.x-a.x,b.y-a.y,b.z-a.z},v{c.x-a.x,c.y-a.y,c.z-a.z};
                const kernel::Vec3 n{u.y*v.z-u.z*v.y,u.z*v.x-u.x*v.z,u.x*v.y-u.y*v.x};
                const auto area=std::hypot(n.x,n.y,n.z);if(area<=0)continue;
                targets.push_back({area,i,{(a.x+b.x+c.x)/3.,(a.y+b.y+c.y)/3.,(a.z+b.z+c.z)/3.},
                    {n.x/area,n.y/area,n.z/area},u});
            }
            std::ranges::sort(targets,[](const auto& a,const auto& b){return a.area>b.area;});
            std::set<std::pair<std::string,std::string>> tried;
            std::optional<viewer::ViewerCandidate> second;
            QPointF second_pixel;
            for(const auto& target:targets) {
                const auto& face=mesh.triangle_references[target.triangle];
                if(!tried.emplace(face.owner_id,face.semantic_key).second)continue;
                const auto& [area,index,center,n,up]=target;
                const double distance=std::max(100.,std::sqrt(area)*3.);
                view.set_camera_frame({center.x+n.x*distance,center.y+n.y*distance,center.z+n.z*distance},
                    {-n.x,-n.y,-n.z},up,viewer::ProjectionMode::Orthographic,distance,45.);
                flush();
                const QPointF at(view.rect().center());
                QMouseEvent move(QEvent::MouseMove,at,QPointF(view.mapToGlobal(at.toPoint())),Qt::NoButton,Qt::NoButton,Qt::NoModifier);
                QApplication::sendEvent(&view,&move);flush();
                const auto offered=view.hovered_candidate();
                if(offered&&offered->kind==viewer::CandidateKind::Face&&offered->instance_path==target_occurrence&&
                    offered->owner_id==face.owner_id&&offered->semantic_key==face.semantic_key) {
                    second=offered;second_pixel=at;break;
                }
            }
            check(second.has_value(),"Fixture has no visible independently constraining second face");
            confirm_row(1,second_pixel,name+"-confirm-second-reference");
            const auto second_refs=placement_dialog->references_without(std::numeric_limits<std::size_t>::max());
            // Combined references include the FRONT/TOP rows derived by normal
            // automatic entry. Compare exact support identities, not row count.
            std::set<std::tuple<std::string,std::string,std::string>> supports;
            for(const auto& reference:second_refs)
                supports.emplace(reference.owner_id,reference.semantic_key,reference.instance_path);
            check(supports==std::set<std::tuple<std::string,std::string,std::string>>{
                {selected->owner_id,selected->semantic_key,local_selected.encoded()},
                {second->owner_id,second->semantic_key,local_selected.encoded()}},
                "Second face lost its reference identity");
            check(primitive&&primitive->pending_value().placement.reference_valid,"Second face made placement unresolved");
            check(window.execute_console_command("documents").data==before,"Second reference draft changed the document");
            view.set_camera_state(first_camera);flush();
        }
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_REFERENCE_FILTERS_CLEAR")) {
            auto* filter=window.findChild<QComboBox*>("selectionFilterCombo");
            check(filter,"Reference filter control is missing");
            const int initial=filter->currentIndex();
            measure("arm-reference-for-filter",[&]{table->cellClicked(0,1);});
            filter->setCurrentIndex(static_cast<int>(viewer::SelectionFilter::All));flush();
            const auto all=view.selection_candidates_at(*pixel);
            for(const auto kind:{viewer::SelectionFilter::Faces,viewer::SelectionFilter::Points,
                    viewer::SelectionFilter::Curves,viewer::SelectionFilter::Axes,viewer::SelectionFilter::Planes,
                    viewer::SelectionFilter::Origins,viewer::SelectionFilter::All}) {
                const auto filter_revision=view.base_mesh_revision();
                const auto filter_builds=view.reference_mesh_build_count();
                const auto filter_contract=view.selection_contract();
                measure("change-reference-filter-"+std::to_string(static_cast<int>(kind)),[&]{
                    filter->setCurrentIndex(static_cast<int>(kind));
                });
                check(view.base_mesh_revision()==filter_revision&&view.reference_mesh_build_count()==filter_builds,
                    "Reference filter rebuilt unchanged geometry");
                check(view.selection_contract()==filter_contract,"Reference filter replaced the active command contract");
                auto expected=all;
                std::erase_if(expected,[&](const auto& candidate){return !viewer::matches_selection_filter(candidate,kind);});
                QElapsedTimer query;query.start();const auto filtered=view.selection_candidates_at(*pixel);
                std::cout<<"Reference filter="<<static_cast<int>(kind)<<" query_ms="<<query.nsecsElapsed()/1e6
                    <<" candidates="<<filtered.size()<<std::endl;
                check(std::is_permutation(filtered.begin(),filtered.end(),expected.begin(),expected.end()),
                    "Reference filter changed eligible identities");
                measure("filtered-hover-"+std::to_string(static_cast<int>(kind)),[&]{QApplication::sendEvent(&view,&move);});
            }
            filter->setCurrentIndex(initial);flush();
            for(int repeat=0;repeat<2;++repeat) {
                auto* cell=table->cellWidget(0,0);
                auto* remove=cell?cell->findChild<QPushButton*>():nullptr;
                check(remove&&remove->isVisible()&&remove->isEnabled(),"Reference clear button missing");
                measure("clear-reference",[&]{remove->click();});
                check(placement_dialog->references_without(std::numeric_limits<std::size_t>::max()).empty(),
                    "Clearing the only source retained a reference");
                check(table->item(0,1),
                    "Reference entry row disappeared after clearing");
                measure("hover-after-clear",[&]{QApplication::sendEvent(&view,&move);});
                const auto offered=view.selection_candidates_at(*pixel);
                for(std::size_t cycle=0;cycle<offered.size()&&view.hovered_candidate()!=selected;++cycle)
                    mouse(&view,*pixel,Qt::RightButton);
                check(view.hovered_candidate()==selected,"Cleared reference did not rearm the same source");
                measure("replace-cleared-reference",[&]{mouse(&view,*pixel,Qt::LeftButton);});
                const auto restored=placement_dialog->references_without(std::numeric_limits<std::size_t>::max());
                check(std::ranges::any_of(restored,[&](const auto& reference){return reference.owner_id==selected->owner_id&&
                    reference.semantic_key==selected->semantic_key&&reference.instance_path==local_selected.encoded();}),
                    "Replacing a cleared reference lost the exact source identity");
                check(window.execute_console_command("documents").data==before,"Reference clear/replacement changed the document");
            }
        }
        if((sketch_entry||feature_sketch_entry)&&qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_SKETCH_REFERENCE_COMMIT")&&
                !qEnvironmentVariableIsSet("ZIMA_VERIFY_REFERENCE_CANCEL")) {
            sketcher::Sketch pending;
            if(active_context=="part"||standalone) {
                const auto bodies=window.execute_console_command("body.list");
                check(bodies.ok,"Cannot verify the Feature Sketch fixture Body frame");
                const auto& rows=bodies.data.at("items");
                const auto body=std::ranges::find_if(rows,[&](const auto& value) {
                    return value.at("body")==bodies.data.at("active_body");
                });
                check(body!=rows.end(),"Feature Sketch fixture has no active Body");
                for(const auto* key:{"x","y","z","rotation_x","rotation_y","rotation_z"})
                    check(std::abs(body->at("placement").at(key).template get<double>())<1e-12,
                        "Feature Sketch wire oracle requires this fixture's identity Body placement");
            }
            const auto edited_path=window.active_occurrence_path_for_test();
            const auto scene_point=[&](kernel::Vec3 point) {
                auto path=assembly::InstancePath::decode(edited_path);
                while(!path.occurrence_ids.empty()) {
                    const auto& p=occurrence_placements.at(path.encoded());const double unit=std::acos(-1.)/180.;
                    const double x=p.at("rotation_x_deg").template get<double>()*unit,
                        y=p.at("rotation_y_deg").template get<double>()*unit,z=p.at("rotation_z_deg").template get<double>()*unit;
                    point={point.x,std::cos(x)*point.y-std::sin(x)*point.z,std::sin(x)*point.y+std::cos(x)*point.z};
                    point={std::cos(y)*point.x+std::sin(y)*point.z,point.y,-std::sin(y)*point.x+std::cos(y)*point.z};
                    point={std::cos(z)*point.x-std::sin(z)*point.y,std::sin(z)*point.x+std::cos(z)*point.y,point.z};
                    point.x+=p.at("x_mm").template get<double>();point.y+=p.at("y_mm").template get<double>();point.z+=p.at("z_mm").template get<double>();
                    path.occurrence_ids.pop_back();
                }
                return point;
            };
            if(feature_sketch_entry) {
                auto* open=dialog->findChild<QPushButton*>("featureSketchButton");
                check(open&&open->isEnabled(),"Feature Sketch entry button missing");
                auto* model_tree=window.findChild<QTreeWidget*>("documentTree");
                check(model_tree && model_tree->topLevelItemCount()>0,"Feature Sketch model Tree missing");
                const auto tree_root=zima::app::model_tree_root(model_tree);
                const auto tree_label=tree_root->text(0);
                const int child_count=tree_root->childCount();
                const bool expanded=tree_root->isExpanded();
                measure("enter-feature-sketch",[&] {
                    open->click();application.processEvents();
                    QElapsedTimer settle;settle.start();
                    const auto running=[&] {
                        const auto animations=view.findChildren<QVariantAnimation*>();
                        return std::ranges::any_of(animations,[](const auto* animation) {
                            return animation->state()==QAbstractAnimation::Running;
                        });
                    };
                    while(running()&&settle.elapsed()<5000) {
                        QEventLoop loop;QTimer::singleShot(16,&loop,&QEventLoop::quit);loop.exec();
                    }
                    check(!running(),"Feature Sketch camera did not settle");
                });
                auto* rectangle=window.findChild<QAction*>("sketchRectangleAction");
                check(rectangle&&rectangle->isEnabled(),"Feature Sketch rectangle tool unavailable");
                measure("draw-feature-sketch",[&] {
                    rectangle->trigger();
                    mouse(&view,QPointF(view.rect().center())+QPointF(-90,-70),Qt::LeftButton);
                    mouse(&view,QPointF(view.rect().center())+QPointF(90,70),Qt::LeftButton);
                });
                const auto* draft=window.active_sketch_for_test();
                check(draft&&draft->segments.size()==4,"Feature Sketch has no authored rectangle");
                pending=*draft;
                for(const auto& segment:pending.segments) {
                    const auto* a=pending.find_point(segment.first_point_id);
                    const auto* b=pending.find_point(segment.second_point_id);
                    check(a&&b&&((std::abs(a->x-b->x)<1e-8)!=(std::abs(a->y-b->y)<1e-8)),
                        "Feature Sketch rectangle equations changed");
                }
                if(modeling && repeat) {
                    auto* axis=window.findChild<QAction*>("sketchConstructionAction");
                    check(axis&&axis->isEnabled(),"Feature Revolution axis tool unavailable");
                    measure("draw-feature-axis",[&] {
                        axis->trigger();
                        const auto center=QPointF(view.rect().center());
                        mouse(&view,center+QPointF(-145,-110),Qt::LeftButton);
                        mouse(&view,center+QPointF(-145,110),Qt::LeftButton);
                    });
                    pending=*window.active_sketch_for_test();
                    check(std::ranges::any_of(pending.segments,[](const auto& segment) {
                        return segment.construction&&segment.centerline;
                    }),"Missing Revolution axis");
                }
                auto* finish=window.findChild<QAction*>("finishSketchAction");
                check(finish&&finish->isEnabled(),"Feature Sketch finish action unavailable");
                const auto return_refreshes=view.property("sourceRefreshCount").toULongLong();
                const auto return_publication=view.base_mesh_revision();
                const auto restores=view.property("ownedProfileTreeRestores").toULongLong();
                const bool cold=qEnvironmentVariableIsSet("ZIMA_VERIFY_COLD_PROFILE_TREE");
                if(cold)model_tree->setProperty("ownedProfileTree",{});
                measure("finish-feature-sketch",[&]{finish->trigger();});
                if(active_context=="part") {
                    const auto* restored=zima::app::model_tree_root(model_tree);
                    if(restored)std::cout<<"Returned Tree same_root="<<(restored==tree_root)
                        <<" same_label="<<(restored->text(0)==tree_label)<<" child_count="<<child_count<<"/"<<restored->childCount()
                        <<" expanded="<<expanded<<"/"<<restored->isExpanded()<<std::endl;
                    check(view.base_mesh_revision()==return_publication &&
                        view.property("sourceRefreshCount").toULongLong()==return_refreshes+(cold?1:0) &&
                        view.property("ownedProfileTreeRestores").toULongLong()==restores+(cold?0:1),
                        "Private Feature Sketch return failed the retained or cold input contract");
                    check(restored && (cold||restored==tree_root) && restored->text(0)==tree_label &&
                        restored->childCount()==child_count && restored->isExpanded()==expanded,
                        "Private Feature Sketch return changed its model Tree");
                }
                // The existing Feature lifecycle recreates its Properties
                // window after retiring the Sketch editor. Follow the same
                // owning feature rather than dereferencing the retired dialog.
                dialog=nullptr;
                for(auto* candidate:window.findChildren<QDialog*>())if(candidate->isVisible())
                    if(auto* feature=dynamic_cast<PrimitivePropertiesDialog*>(candidate);
                            feature&&feature->pending_value().id==pending.owner_container_id) {
                        check(!dialog,"Feature Sketch returned multiple Properties windows");
                        dialog=candidate;primitive=feature;placement_dialog=feature;
                    }
                dialog_guard=dialog;
                check(dialog_guard&&!window.active_sketch_for_test(),
                    "Feature Sketch did not return to Properties");
                check(window.execute_console_command("documents").data==before,"Feature Sketch draft committed before OK");
                if(modeling) {
                    const auto value=primitive->pending_value();
                    const auto operation=repeat?document::FeatureSideOperation::Revolution:document::FeatureSideOperation::Extrusion;
                    check(value.feature.type==document::FeatureType::Modeling &&
                        std::ranges::any_of(value.feature.sides,[&](const auto& side){return side.operation==operation;}),
                        "Sketch return changed the requested modeling operation");
                    check(!view.transient_edges().empty(),"Modeling Sketch returned no operation preview");
                    auto* scroll=dialog->findChild<QScrollArea*>("featureParametersScroll");
                    check(scroll&&scroll->isVisible(),"Missing profile parameters after Sketch return");
                    std::cout<<"Returned profile window height="<<window.height()<<" dialog="<<dialog->height()
                        <<" viewport="<<scroll->viewport()->height()<<" content="<<scroll->widget()->height()
                        <<" scroll="<<scroll->verticalScrollBar()->maximum()<<std::endl;
                    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_TALL_FEATURE_WINDOW")) {
                        check(window.height()>=1200,"Expected a tall workspace for profile layout verification");
                        check(!scroll->verticalScrollBar()->maximum()&&window.rect().contains(dialog->geometry()),
                            "Returned profile cut off the side controls despite available workspace height");
                    }
                    measure(repeat?"cancel-revolution":"cancel-extrusion",[&]{dialog_guard->reject();});
                    check(window.execute_console_command("documents").data==before,"Cancel committed private profile");
                    view.set_camera_state(camera);
                    flush();
                    continue;
                }
                // Compare the retained context's authored wire with the native
                // Sketch frame, not just its edge count or rendered pixels.
                // Preserve the established depth/overlay behavior of each edge.
                const auto expected_mesh=pending.viewer_mesh();
                std::size_t compared_edges{};
                for(const auto& edge:expected_mesh.edges)if(edge.reference.owner_id==pending.id&&
                        edge.reference.semantic_key.starts_with("segment:")) {
                    // Standalone Part creation publishes its private profile
                    // in the base input; retained Assembly creation uses the
                    // transient context. Compare the same native wire in its
                    // owning presentation layer in each case.
                    const auto& context=standalone?view.mesh():view.transient_context_mesh();
                    const auto shown=std::ranges::find_if(context.edges,[&](const auto& candidate) {
                        return candidate.reference==edge.reference;
                    });
                    check(shown!=context.edges.end()&&shown->points.size()==edge.points.size()&&
                        shown->display_owner_id==pending.owner_container_id&&shown->overlay==edge.overlay,
                        "Feature Sketch preview changed its native wire, ownership or depth behavior");
                    for(std::size_t i=0;i<edge.points.size();++i) {
                        const auto expected=scene_point(edge.points[i]),actual=shown->points[i];
                        check(std::hypot(actual.x-expected.x,actual.y-expected.y,actual.z-expected.z)<1e-7,
                            "Feature Sketch preview changed its occurrence frame");
                    }
                    ++compared_edges;
                }
                check(compared_edges==pending.segments.size(),"Feature Sketch wire comparison omitted native segments");
            } else pending=dynamic_cast<SketchPropertiesDialog*>(dialog)->pending_value().first;
            const auto material_vertices=view.mesh().vertices;
            const auto material_triangles=view.mesh().triangles;
            const auto material_faces=view.mesh().triangle_references;
            measure("commit-referenced-sketch",[&]{dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();},
                feature_sketch_entry&&(standalone||active_context=="part"));
            if(dialog_guard&&dialog_guard->isVisible()) {
                std::cerr<<"Referenced Sketch confirmation enabled="<<dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->isEnabled()<<std::endl;
                for(auto* label:dialog->findChildren<QLabel*>())if(label->isVisible()&&!label->text().isEmpty())
                    std::cerr<<"Confirmation label: "<<label->text().left(220).toStdString()<<std::endl;
            }
            check(!dialog_guard||!dialog_guard->isVisible(),"Referenced Sketch OK did not close Properties");
            const auto query=[&] {
                return window.execute_console_command(QString::fromStdString(commands::Json{
                    {"command","sketch.get"},{"arguments",{{"sketch",pending.id}}}}.dump()));
            };
            auto saved=query();check(saved.ok,"Referenced Sketch OK did not commit");
                const auto verify_wire=[&] {
                    std::size_t count{};
                    for(const auto& edge:pending.viewer_mesh().edges)if(edge.reference.owner_id==pending.id&&
                            edge.reference.semantic_key.starts_with("segment:")) {
                        const auto found=std::ranges::find_if(view.mesh().edges,[&](const auto& shown) {
                            return shown.reference.owner_id==pending.id&&shown.reference.semantic_key==edge.reference.semantic_key&&
                                shown.reference.instance_path==edited_path;
                        });
                        if(found==view.mesh().edges.end() || found->display_owner_id!=pending.owner_container_id) {
                            std::cerr<<"Passive Sketch segments="<<std::ranges::count_if(view.mesh().edges,[&](const auto& candidate) {
                                return candidate.reference.owner_id==pending.id;
                            })<<" matched="<<(found!=view.mesh().edges.end())<<" active="<<window.active_occurrence_path_for_test()
                                <<" expected="<<edited_path<<std::endl;
                        }
                        check(found!=view.mesh().edges.end()&&found->points.size()==edge.points.size()&&
                            found->display_owner_id==pending.owner_container_id,"Committed Feature Sketch lost its visible native wire");
                        for(std::size_t i=0;i<edge.points.size();++i) {
                            const auto expected=scene_point(edge.points[i]),actual=found->points[i];
                            check(std::hypot(actual.x-expected.x,actual.y-expected.y,actual.z-expected.z)<1e-7,
                                "Committed Feature Sketch wire changed its occurrence frame");
                        }
                        ++count;
                    }
                    check(count==pending.segments.size(),"Committed Feature Sketch wire comparison omitted a segment");
                };
            const auto intact=[&] {
                if(view.mesh().vertices!=material_vertices||view.mesh().triangles!=material_triangles||
                        view.mesh().triangle_references!=material_faces) {
                    std::cerr<<"Reference material sizes vertices="<<view.mesh().vertices.size()<<'/'<<material_vertices.size()
                        <<" triangles="<<view.mesh().triangles.size()<<'/'<<material_triangles.size()
                        <<" faces="<<view.mesh().triangle_references.size()<<'/'<<material_faces.size()<<std::endl;
                    for(std::size_t i=0;i<std::min(view.mesh().vertices.size(),material_vertices.size());++i)
                        if(view.mesh().vertices[i]!=material_vertices[i]) {
                            const auto& a=material_vertices[i];const auto& b=view.mesh().vertices[i];
                            std::cerr<<"First changed vertex "<<i<<" before="<<a.x<<','<<a.y<<','<<a.z
                                <<" after="<<b.x<<','<<b.y<<','<<b.z<<std::endl;break;
                        }
                    for(std::size_t i=0;i<std::min(view.mesh().triangle_references.size(),material_faces.size());++i)
                        if(view.mesh().triangle_references[i]!=material_faces[i]) {
                            std::cerr<<"First changed face "<<i<<" before="<<material_faces[i].owner_id<<':'<<material_faces[i].semantic_key
                                <<" after="<<view.mesh().triangle_references[i].owner_id<<':'<<view.mesh().triangle_references[i].semantic_key<<std::endl;break;
                        }
                }
                check(view.mesh().vertices==material_vertices&&view.mesh().triangles==material_triangles&&
                    view.mesh().triangle_references==material_faces,"Referenced Sketch changed component material or identity");
                if(feature_sketch_entry&&query().ok)verify_wire();
            };
            intact();
            const auto undo=window.findChild<QAction*>("undoAction"),redo=window.findChild<QAction*>("redoAction");
            check(undo&&redo,"Referenced Sketch Undo/Redo actions missing");
            measure("undo-referenced-sketch",[&]{undo->trigger();});check(!query().ok,"Undo retained referenced Sketch");intact();
            measure("redo-referenced-sketch",[&]{redo->trigger();});
            check(query().ok&&query().data==saved.data,"Redo changed referenced Sketch metadata");intact();
            if(feature_sketch_entry && active_context=="part" && !edited_path.empty()) {
                auto parent=assembly::InstancePath::decode(edited_path);
                parent.occurrence_ids.pop_back();
                if(!parent.occurrence_ids.empty()) {
                    measure("activate-sketch-parent",[&]{
                        check(window.activate_occurrence_for_test(parent.encoded()),"Cannot activate Sketch parent");
                    });
                    verify_wire();
                }
                measure("deactivate-sketch-source",[&]{window.deactivate_active_occurrence_for_test();});
                check(window.active_occurrence_path_for_test().empty(),"Assembly did not resume editing");
                verify_wire();
                measure("reactivate-sketch-source",[&]{
                    check(window.activate_occurrence_for_test(edited_path),"Cannot reactivate Sketch source");
                });
                check(query().ok&&query().data==saved.data,"Activation changed the saved Sketch");
                intact();
            }
            std::string inspection_dimension;
            if(qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_SKETCH_SELECTION")) {
                const auto added=window.execute_console_command(QString::fromStdString(commands::Json{
                    {"command","sketch.dimension.create"},{"arguments",{{"sketch",pending.id},
                        {"kind","distance"},{"geometry",{pending.segments.front().id}},{"driving",false}}}}.dump()));
                check(added.ok,"Cannot prepare native reference dimension for Sketch inspection");
                inspection_dimension=added.data.at("dimension").template get<std::string>();
                saved=query();flush();intact();
            }
            const auto select_saved_sketch=[&] {
                if(!qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_SKETCH_SELECTION"))return;
                const auto initial_camera=view.camera_state();
                const auto document_state=window.execute_console_command("documents").data;
                auto* filters=window.findChild<QComboBox*>("selectionFilterCombo");
                auto* tree=window.findChild<QTreeWidget*>("documentTree");
                check(filters&&tree,"Sketch selection controls missing");
                const int initial_filter=filters->currentIndex();
                filters->setCurrentIndex(static_cast<int>(viewer::SelectionFilter::All));
                view.clear_selection();
                const auto edge=std::ranges::find_if(view.mesh().edges,[&](const auto& item) {
                    return item.reference.owner_id==pending.id&&item.reference.semantic_key.starts_with("segment:")&&
                        item.reference.instance_path==window.active_occurrence_path_for_test()&&item.points.size()>1;
                });
                check(edge!=view.mesh().edges.end(),"Committed Sketch selection has no native stroke");
                const auto a=edge->points.front(),b=edge->points.back();
                const kernel::Vec3 centre{(a.x+b.x)*.5,(a.y+b.y)*.5,(a.z+b.z)*.5};
                const auto origin=scene_point(pending.world_point(0,0));
                const auto x=scene_point(pending.world_point(1,0)),y=scene_point(pending.world_point(0,1));
                const kernel::Vec3 u{x.x-origin.x,x.y-origin.y,x.z-origin.z},v{y.x-origin.x,y.y-origin.y,y.z-origin.z};
                kernel::Vec3 normal{u.y*v.z-u.z*v.y,u.z*v.x-u.x*v.z,u.x*v.y-u.y*v.x};
                const auto length=std::hypot(normal.x,normal.y,normal.z);
                normal={normal.x/length,normal.y/length,normal.z/length};
                const double distance=std::max(100.,std::hypot(a.x-b.x,a.y-b.y,a.z-b.z)*5.);
                view.set_camera_frame({centre.x+normal.x*distance,centre.y+normal.y*distance,centre.z+normal.z*distance},
                    {-normal.x,-normal.y,-normal.z},v,viewer::ProjectionMode::Orthographic,distance,45.);flush();
                const QPointF at(view.width()*.5,view.height()*.5);
                const auto is_owner=[&](const auto& candidate) {
                    return candidate.kind==viewer::CandidateKind::Container&&candidate.owner_id==pending.owner_container_id&&
                        candidate.instance_path==window.active_occurrence_path_for_test();
                };
                const auto hover=[&] {
                    QMouseEvent move(QEvent::MouseMove,at,QPointF(view.mapToGlobal(at.toPoint())),Qt::NoButton,Qt::NoButton,Qt::NoModifier);
                    QApplication::sendEvent(&view,&move);
                };
                std::vector<QPoint> corners;
                const auto verify_points=[&] {
                    if(!feature_sketch_entry)return;
                    const auto image=view.grabFramebuffer();
                    const auto ray=view.ray_at(at),horizontal=view.ray_at(at+QPointF(100,0)),vertical=view.ray_at(at+QPointF(0,100));
                    check(ray&&horizontal&&vertical,"Sketch marker projection is unavailable");
                    const auto component=[&](kernel::Vec3 p,kernel::Vec3 other) {
                        auto r=ray->first;
                        const double x=other.x-r.x,y=other.y-r.y,z=other.z-r.z;
                        return 100*((p.x-r.x)*x+(p.y-r.y)*y+(p.z-r.z)*z)/(x*x+y*y+z*z);
                    };
                    std::set<std::string> seen;
                    for(const auto& segment:pending.segments)for(const auto& key:{segment.first_point_id,segment.second_point_id}) {
                        if(!seen.insert(key).second)continue;
                        const auto* point=pending.find_point(key);
                        auto p=scene_point(pending.world_point(point->x,point->y));
                        const auto center=((at+QPointF(component(p,horizontal->first),component(p,vertical->first)))*view.devicePixelRatioF()).toPoint();
                        if(corners.size()<4)corners.push_back(center);
                        int azure=0,white=0;
                        for(int i=-2;i<=2;++i)for(int j=-2;j<=2;++j) {
                            const auto pixel=center+QPoint(i,j);
                            if(!image.rect().contains(pixel))continue;
                            const auto color=image.pixelColor(pixel);
                            if(color.green()>170&&color.blue()>220&&color.red()<50)++azure;
                            if(color.red()>230&&color.green()>230&&color.blue()>230)++white;
                        }
                        if(azure<10||white)std::cerr<<"Sketch marker x="<<center.x()<<" y="<<center.y()<<" azure="<<azure<<" white="<<white<<std::endl;
                        check(azure>=10&&!white,"Whole Sketch left an unhighlighted point");
                    }
                    check(seen.size()==4,"Incomplete Sketch corner verification");
                };
                measure("saved-sketch-hover",hover);
                check(view.hovered_candidate()&&is_owner(*view.hovered_candidate()),"Visible Sketch did not receive the first hover offer");
                verify_points();
                measure("saved-sketch-select",[&]{mouse(&view,at,Qt::LeftButton);});
                verify_points();
                check(view.confirmed_candidate()&&is_owner(*view.confirmed_candidate()),"Sketch click selected another object");
                check(std::ranges::any_of(tree->selectedItems(),[&](const auto* item) {
                    return item->data(0,Qt::UserRole).toString().toStdString()==pending.owner_container_id;
                }),"Sketch View click did not synchronize the owning feature in Tree");
                check(!window.finish_parameter_dimensions(false),"Single Sketch click opened dimension inspection");
                const auto inspection_publications=view.base_mesh_revision();
                measure("saved-sketch-inspect",[&] {
                    QMouseEvent event(QEvent::MouseButtonDblClick,at,QPointF(view.mapToGlobal(at.toPoint())),Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
                    QApplication::sendEvent(&view,&event);
                });
                check(view.base_mesh_revision()==inspection_publications,"Sketch inspection rebuilt unchanged material");
                const auto dimension=view.dimension_source({viewer::CandidateKind::Dimension,0,view.mesh().dimensions.size(),
                    pending.id,"dimension:"+inspection_dimension,window.active_occurrence_path_for_test(),viewer::CandidateGeometry::Display});
                check(dimension&&dimension->reference.owner_id==pending.id&&
                    dimension->reference.semantic_key=="dimension:"+inspection_dimension&&
                    dimension->reference.instance_path==window.active_occurrence_path_for_test()&&!dimension->driving,
                    "Sketch inspection lost its native reference dimension");
                const auto& segment=pending.segments.front();
                const auto* first=pending.find_point(segment.first_point_id);
                const auto* second=pending.find_point(segment.second_point_id);
                check(std::abs(dimension->value-std::hypot(second->x-first->x,second->y-first->y))<1e-7,
                    "Sketch inspection changed the exact measured length");
                check(window.finish_parameter_dimensions(),"Sketch double-click did not enter dimension inspection");flush();
                check(view.base_mesh_revision()==inspection_publications,"Ending Sketch inspection rebuilt unchanged material");
                if(!corners.empty()) {
                    view.clear_selection();
                    filters->setCurrentIndex(static_cast<int>(viewer::SelectionFilter::Points));flush();
                    const auto pos=QPointF(corners.front())/view.devicePixelRatioF();
                    QMouseEvent move(QEvent::MouseMove,pos,QPointF(view.mapToGlobal(pos.toPoint())),Qt::NoButton,Qt::NoButton,Qt::NoModifier);
                    QApplication::sendEvent(&view,&move);flush();
                    if(auto hit=view.hovered_candidate();hit&&hit->owner_id==pending.id&&hit->semantic_key.starts_with("point:")) {
                        const auto image=view.grabFramebuffer();
                        for(std::size_t i=1;i<corners.size();++i) {
                            const auto color=image.pixelColor(corners[i]);
                            check(color.red()>230&&color.green()>230&&color.blue()>230,"Point hover selected other Sketch markers");
                        }
                        std::cout<<"Individual Sketch point hover preserved other markers"<<std::endl;
                    }
                    filters->setCurrentIndex(static_cast<int>(viewer::SelectionFilter::All));view.clear_selection();
                }
                const bool shown=view.reference_visible(viewer::ReferenceVisibility::Sketches);
                view.set_reference_visibility(viewer::ReferenceVisibility::Sketches,false);flush();
                check(std::ranges::none_of(view.selection_candidates_at(at),is_owner),"Hidden Sketch remained selectable");
                view.set_reference_visibility(viewer::ReferenceVisibility::Sketches,shown);
                filters->setCurrentIndex(static_cast<int>(viewer::SelectionFilter::Faces));
                filters->setCurrentIndex(static_cast<int>(viewer::SelectionFilter::All));view.clear_selection();
                measure("saved-sketch-hover-after-filter",hover);
                check(view.hovered_candidate()&&is_owner(*view.hovered_candidate()),"Filter change lost direct Sketch selection");
                view.clear_selection();filters->setCurrentIndex(initial_filter);view.set_camera_state(initial_camera);flush();
                check(window.execute_console_command("documents").data==document_state,"Sketch inspection modified document or Undo state");
                intact();
                std::cout<<"Saved Sketch hover, click, Tree, double-click, visibility and filter checks passed\n";
            };
            select_saved_sketch();
            if(qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_SKETCH_SAVE")) {
                check(active_context.empty(),"Sketch Save measurement requires the root Assembly");
                const auto file=qEnvironmentVariable("ZIMA_VERIFY_ASSEMBLY_NAVIGATION_FILE");
                check(file.contains("SKETCH-SAVE",Qt::CaseSensitive),"Save measurement requires its own disposable root file");
                const auto original_bytes=QFileInfo(file).size();
                const auto final_camera=view.camera_state();
                auto* save_action=window.findChild<QAction*>("saveDocumentAction");
                check(save_action&&save_action->isEnabled(),"Sketch Save action is unavailable");
                for(const auto* label:{"save-referenced-sketch","save-unchanged-sketch"}) {
                    measure(label,[&]{save_action->trigger();});
                    const auto bytes=QFileInfo(file).size();
                    std::cout<<"Assembly Sketch Save bytes="<<bytes<<" before="<<original_bytes<<std::endl;
                    check(bytes>0&&bytes<original_bytes+250000,"Reference-only Sketch duplicated source material in the native file");
                    check(query().ok&&query().data==saved.data,"Save changed the authored Sketch or reference");
                    check(view.camera_state()==final_camera,"Sketch Save changed the camera");intact();
                }
                auto* close=window.findChild<QAction*>("closeDocumentAction");
                check(close&&close->isEnabled(),"Saved Sketch cannot close");
                // The last document closes its View; only the empty application
                // remains to present. Waiting for that hidden GL widget is invalid.
                measure("close-saved-sketch-assembly",[&]{close->trigger();},false,false);
                measure("reopen-saved-sketch-assembly",[&]{check(window.open_document_path(file),"Saved Sketch Assembly cannot reopen");});
                check(query().ok&&query().data==saved.data,"Cold native reopen changed the authored Sketch or reference");intact();
                select_saved_sketch();
                std::cout<<"Referenced Sketch actual GUI Save, unchanged Save and native reopen passed\n";
                return;
            }
            std::cout<<"Referenced Sketch actual face pick, OK, Undo/Redo and unchanged material passed; fixture was not saved\n";
            return;
        }
        if(curve_draft) {
            auto* curve=dynamic_cast<ConstructionPropertiesDialog*>(dialog);
            check(curve,"Curve draft editor missing");
            const auto edit_point=[&](int row,kernel::Vec3 position) {
                auto* points=curve->findChild<QTableWidget*>("curve3DPoints");
                check(points&&points->item(row,0),"Curve point input row missing");
                points->scrollToItem(points->item(row,0));flush();
                measure("curve-open-point-"+std::to_string(row),[&] {
                    mouse(points->viewport(),points->visualItemRect(points->item(row,0)).center(),Qt::LeftButton);
                });
                ConstructionPropertiesDialog* child{};
                for(auto* candidate:window.findChildren<QDialog*>())if(candidate->isVisible())
                    if(auto* point=dynamic_cast<ConstructionPropertiesDialog*>(candidate);point&&point!=curve) {
                        check(!child,"Multiple Curve point editors visible");child=point;
                    }
                check(child,"Curve point click did not open its editor");
                int axis=0;
                for(const auto* name:{"constructionX","constructionY","constructionZ"}) {
                    auto* field=child->findChild<QDoubleSpinBox*>(name);
                    check(field&&field->isEnabled(),"Curve point coordinate unavailable");
                    const double value=axis==0?position.x:axis==1?position.y:position.z;
                    if(field->value()!=value)measure("curve-point-coordinate",[&]{field->setValue(value);});
                    ++axis;
                }
                measure("curve-confirm-point-"+std::to_string(row),[&] {
                    child->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
                });
                check(curve->isVisible(),"Point OK did not return to the private Curve");
                const auto* point=curve->curve_point(static_cast<std::size_t>(row));
                check(point&&std::hypot(point->origin.x-position.x,point->origin.y-position.y,
                    point->origin.z-position.z)<1e-8,"Curve point editor changed authored coordinates");
                check(window.execute_console_command("documents").data==before,
                    "Private Curve point OK committed the document");
            };
            edit_point(0,{0,0,0});edit_point(1,{20,10,5});edit_point(2,{40,0,0});
            const auto point_id=curve->curve_point(1)->id;
            edit_point(1,{20,15,5});edit_point(1,{20,5,5});
            check(curve->curve_point(1)->id==point_id,"Repeated Curve point edits lost identity");
            if(qEnvironmentVariableIsSet("ZIMA_VERIFY_CURVE_PARENT_TANGENTS")) {
                const auto initial=curve->pending_value();
                auto* type=curve->findChild<QComboBox*>("curve3DType");
                check(type,"Curve type input missing");
                measure("curve-parent-spline",[&]{type->setCurrentIndex(type->findData(
                    static_cast<int>(document::Curve3DType::InterpolatingSpline)));});
                const auto direction=[&] {
                    auto* control=curve->findChild<QCheckBox*>("curve3DDirectionEnabled1");
                    check(control&&control->isEnabled(),"Curve parent tangent checkbox missing");return control;
                };
                measure("curve-parent-enable-tangent",[&]{direction()->click();});
                const auto equations=[&](kernel::Vec3 expected) {
                    const auto value=curve->pending_value();
                    check(value.curve_points.size()==initial.curve_points.size(),"Tangent edit changed point count");
                    for(std::size_t i=0;i<value.curve_points.size();++i)
                        check(value.curve_points[i].id==initial.curve_points[i].id&&
                            value.curve_points[i].origin==initial.curve_points[i].origin,"Tangent edit moved/replaced an authored point");
                    check(value.curve_points[1].rotation==kernel::Vec3{},"Tangent equation fixture requires an unrotated local Point");
                    const auto route=document::curve3d_route(value);
                    check(route.segments.size()==2,"Tangent edit changed segment topology");
                    for(int i=0;i<2;++i) {
                        const auto& controls=route.segments[i].bezier_control_points;
                        check(controls.size()==4,"Spline segment has no native cubic controls");
                        const auto a=i==0?controls[2]:controls[0],b=i==0?controls[3]:controls[1];
                        const auto length=std::hypot(b.x-a.x,b.y-a.y,b.z-a.z);
                        check(length>1e-10&&std::hypot((b.x-a.x)/length-expected.x,
                            (b.y-a.y)/length-expected.y,(b.z-a.z)/length-expected.z)<1e-10,
                            "Native incoming/outgoing cubic derivatives lost the chosen tangent direction");
                    }
                    check(window.execute_console_command("documents").data==before,"Private tangent edit committed the document");
                };
                equations({1,0,0});
                for(int axis:{1,2,0}) {
                    auto* choice=curve->findChild<QComboBox*>("curve3DAxis1");
                    check(choice&&choice->isEnabled(),"Curve parent axis selector missing");
                    measure("curve-parent-tangent-axis",[&]{choice->setCurrentIndex(axis);});
                    const kernel::Vec3 positive=axis==0?kernel::Vec3{1,0,0}:axis==1?kernel::Vec3{0,1,0}:kernel::Vec3{0,0,1};
                    equations(positive);
                    for(int sign:{-1,1}) {
                        auto* flip=curve->findChild<QCheckBox*>("curve3DFlip1");
                        check(flip&&flip->isEnabled(),"Curve parent tangent flip missing");
                        measure("curve-parent-tangent-flip",[&]{flip->click();});
                        equations({sign*positive.x,sign*positive.y,sign*positive.z});
                    }
                }
                measure("curve-parent-disable-tangent",[&]{direction()->click();});
                measure("curve-parent-polyline",[&]{type->setCurrentIndex(type->findData(static_cast<int>(initial.curve_type)));});
                check(!curve->curve_point(1)->curve_tangent_enabled,"Tangent disable was not retained");
            }
            if(qEnvironmentVariableIsSet("ZIMA_VERIFY_CURVE_DRAFT_ORACLE")&&!standalone&&active_context!="part")
                check(view.property("curveDraftOracleComparisonCount").toULongLong()>0,"Curve reference oracle did not compare any inputs");
            const auto draft=curve->pending_value();
            check(draft.curve_points.size()==3,"Curve draft lost authored points");
            const auto curve_endpoints=[&](const auto& mesh) {
                std::array<const kernel::ViewerEdge*,2> segments{};
                for(int i=0;i<2;++i) {
                    const auto key="curve:segment:"+draft.curve_points[i].id+":"+draft.curve_points[i+1].id;
                    const auto edge=std::ranges::find_if(mesh.edges,[&](const auto& edge) {
                        return edge.reference.owner_id==draft.entity_id&&edge.reference.semantic_key==key&&edge.points.size()>1;
                    });
                    if(edge==mesh.edges.end())return false;
                    segments[i]=&*edge;
                }
                const auto distance=[](auto a,auto b){return std::hypot(a.x-b.x,a.y-b.y,a.z-b.z);};
                return distance(segments[0]->points.back(),segments[1]->points.front())<1e-8&&
                    std::abs(distance(segments[0]->points.front(),segments[1]->points.back())-40.)<1e-7&&
                    std::abs(distance(segments[0]->points.front(),segments[0]->points.back())-std::sqrt(450.))<1e-7&&
                    std::abs(distance(segments[1]->points.front(),segments[1]->points.back())-std::sqrt(450.))<1e-7;
            };
            check(curve_endpoints(view.transient_context_mesh())||curve_endpoints(view.mesh()),
                "Curve preview lost its exact endpoint distance");
            if(qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_CURVE_REFERENCE_COMMIT")) {
                const auto material_vertices=view.mesh().vertices;
                const auto material_triangles=view.mesh().triangles;
                const auto material_faces=view.mesh().triangle_references;
                const auto query=[&] {
                    return window.execute_console_command(QString::fromStdString(commands::Json{
                        {"command","construction.get"},{"arguments",{{"construction",draft.id}}}}.dump()));
                };
                const auto intact=[&] {
                    check(view.mesh().vertices==material_vertices&&view.mesh().triangles==material_triangles&&
                        view.mesh().triangle_references==material_faces,"Referenced Curve changed component material or identity");
                };
                measure("commit-referenced-curve",[&]{dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();});
                check(!dialog_guard||!dialog_guard->isVisible(),"Referenced Curve OK did not close Properties");
                const auto saved=query();check(saved.ok&&curve_endpoints(view.mesh()),"Curve OK lost native definition or exact endpoints");intact();
                const auto undo=window.findChild<QAction*>("undoAction"),redo=window.findChild<QAction*>("redoAction");
                check(undo&&redo,"Referenced Curve Undo/Redo actions missing");
                measure("undo-referenced-curve",[&]{undo->trigger();});check(!query().ok,"Undo retained referenced Curve");intact();
                measure("redo-referenced-curve",[&]{redo->trigger();});
                check(query().ok&&query().data==saved.data&&curve_endpoints(view.mesh()),"Redo changed Curve data or exact endpoints");intact();
                std::cout<<"Referenced Curve actual face pick, repeated child edits, OK, Undo/Redo and unchanged material passed; fixture was not saved\n";
                return;
            }
        }
        previous_pixel=pixel;
        measure("cancel-entered-"+name,[&]{dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();});
        check(window.execute_console_command("documents").data==before,"Reference Cancel changed the document");
        std::cout<<"Reference Cancel camera_equal="<<(view.camera_state()==camera)
            <<" triangles="<<triangles<<"/"<<view.mesh().triangles.size()
            <<" vertices="<<vertices<<"/"<<view.mesh().vertices.size()<<std::endl;
        check(view.camera_state()==camera&&view.mesh().triangles.size()==triangles&&view.mesh().vertices.size()==vertices,
            "Reference Cancel changed Assembly camera or geometry counts");
        check(view.mesh().dimensions==source_dimensions,"Reference Cancel changed persisted source dimensions");
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_WHOLE_COMPONENT_PRIORITY")&&active_context.empty()&&!standalone) {
            const auto offered=view.selection_candidates_at(*pixel);
            const auto first=std::ranges::find_if(offered,[](const auto& candidate){
                return candidate.kind==viewer::CandidateKind::Occurrence&&
                    candidate.geometry==viewer::CandidateGeometry::Display;
            });
            check(first!=offered.end(),"Ordinary Assembly has no visible component candidate");
            const auto nearest=*first;
            check(std::ranges::none_of(offered,[&](const auto& candidate){
                return candidate.kind==viewer::CandidateKind::Occurrence&&
                    candidate.geometry==viewer::CandidateGeometry::Display&&candidate.distance<nearest.distance-1e-9;
            }),"Ordinary Assembly priority did not retain nearest visible component");
            check(offered.front()==nearest||offered.front().kind==viewer::CandidateKind::Dimension||
                offered.front().kind==viewer::CandidateKind::Symbol,"Hidden source preempted the visible component");
            check(window.execute_console_command("documents").data==before,"Whole-component query changed the document");
        }
    }
    std::cout<<"Assembly reference: "<<(curve_draft?"nonempty Curve child editor, repeated coordinates, endpoint equations and one ":"two actual ")
        <<(automatic_profiles?"Extrusion/Revolution automatic entry":material_commands?"Extrusion/Revolution/Sweep2D/HelicalCurve/HelicalSweep/Loft/Hole/Sweep3D/Holes":curve_draft?"Curve3D":sketch_entry?"Sketch":all_commands?"Point/Axis/Plane/Curve3D/Pattern":all_datums?"Point/Axis/Plane":"Plane")<<' '
        <<(face_entry?"face":"point")<<" picks per command and unchanged Cancels passed; fixture was not saved\n";
}
