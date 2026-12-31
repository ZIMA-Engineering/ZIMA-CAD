#include "mech_spline_history_ui_verification.inc"

int verify_mech_spline_workspace_ui(QApplication& application,AssemblyWorkspaceWindow& window,const std::filesystem::path& directory) {
    if(const auto* fixture=std::getenv("ZIMA_VERIFY_SPLINE_HISTORY_FILE"))
        return verify_mech_spline_history_ui(application,window,directory,std::filesystem::u8path(fixture));
    const auto check=[](bool okay,const char* message){if(!okay)throw std::runtime_error(message);};
    const auto same_placement=[](const document::Placement& a,const document::Placement& b) {
        const auto same_rotation=[](kernel::Vec3 first,kernel::Vec3 second) {
            const auto x=kernel::annotation_frame({},first),y=kernel::annotation_frame({},second);
            for(std::size_t i=0;i<3;++i)if(std::hypot(x.axes[i].x-y.axes[i].x,x.axes[i].y-y.axes[i].y,x.axes[i].z-y.axes[i].z)>1.e-9)return false;
            return true;
        };
        if(!same_rotation({a.rotation_x,a.rotation_y,a.rotation_z},{b.rotation_x,b.rotation_y,b.rotation_z})||
           !same_rotation({a.absolute_rotation_x,a.absolute_rotation_y,a.absolute_rotation_z},{b.absolute_rotation_x,b.absolute_rotation_y,b.absolute_rotation_z}))return false;
        // Equivalent Euler representations (+180/-180) and transient pick data
        // are not authored changes. Every other persisted placement field is.
        auto first=commands::Json(a),second=commands::Json(b);
        for(const char* key:{"rotation_x","rotation_y","rotation_z","absolute_rotation_x","absolute_rotation_y","absolute_rotation_z"}){first.erase(key);second.erase(key);}
        return first==second;
    };
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    const auto click=[&](QWidget* widget,QPointF p,Qt::MouseButton button=Qt::LeftButton) {
        for(auto type:{QEvent::MouseMove,QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
            QMouseEvent event(type,p,QPointF(widget->mapToGlobal(p.toPoint())),type==QEvent::MouseMove?Qt::NoButton:button,type==QEvent::MouseButtonPress?button:Qt::NoButton,Qt::NoModifier);
            QApplication::sendEvent(widget,&event);flush();
        }
    };
    try {
        {
            document::MechSplineParameters parameters;parameters.catalogue="light";parameters.row="6x26x30x6";
            MechSplineParameterPanel choices(parameters,&window);
            choices.set_support("shaft",40.,false);
            check(choices.parameters().major_diameter==40.&&!choices.parameters().row.empty(),
                "Spline catalogue did not follow the exact shaft diameter");
            choices.set_support("hub",36.,true);
            check(choices.parameters().minor_diameter==36.&&choices.parameters().internal&&!choices.parameters().row.empty(),
                "Spline catalogue did not follow the exact hub bore");
            choices.set_support("nonstandard",40.123,false);
            check(choices.parameters().row.empty()&&choices.findChild<QComboBox*>("mechSplineSize")->count()==0,
                "Spline catalogue silently selected a nonmatching cylinder size");
            check(choices.unmatched_support(),"Nonstandard cylinder has no explicit unmatched-size state");
            choices.clear_support();
            check(!choices.unmatched_support()&&choices.findChild<QComboBox*>("mechSplineSize")->count()>0,
                "Removing the cylinder retained its catalogue filter");
            MechSplineParameterPanel existing(parameters,&window,true);
            existing.set_support("larger-shoulder",40.,false);
            check(existing.parameters()==parameters,"Opening spline Properties silently changed an authored size");
            parameters.catalogue="medium";parameters.row="8x62x72x2";
            document::select_spline_size(parameters);
            MechSplineParameterPanel legacy(parameters,&window,true);
            legacy.set_support("saved-shaft",72.,false);
            auto* sizes=legacy.findChild<QComboBox*>("mechSplineSize");
            check(legacy.parameters()==parameters&&sizes->currentData().toString()=="8x62x72x2",
                "Existing medium spline lost the authored 2 mm width");
            sizes->setCurrentIndex(sizes->findData("8x62x72x12"));
            check(legacy.parameters().tooth_width==12.,"Cannot select the corrected medium size");
            MechSplineParameterPanel corrected(legacy.parameters(),&window);
            corrected.set_support("shaft",72.,false);
            check(corrected.parameters().tooth_width==12.&&corrected.findChild<QComboBox*>("mechSplineSize")->count()==1,
                "Retired width is available for new splines");
        }
        for(const auto* catalogue:{"fine","fine-involute","involute","involute-major"}) {
            document::MechSplineParameters p;p.catalogue=catalogue;
            p.row=p.catalogue=="fine"?"30x35":p.catalogue=="fine-involute"?"65x41":"30x2x13";
            for(bool hub:{false,true}) {
                p.internal=hub;document::select_spline_size(p);
                MechSplineParameterPanel panel(p,&window);
                const auto family=document::spline_family(p.catalogue);
                auto* series=panel.findChild<QComboBox*>("mechSplineCatalogue");
                auto* sizes=panel.findChild<QComboBox*>("mechSplineSize");
                check(series&&sizes&&series->count()==3,"Missing spline family series");
                const auto diameter=hub?p.minor_diameter:p.major_diameter;
                panel.set_support("cylinder",diameter,hub);
                check(panel.parameters()==p,"Cylinder lost selected module or profile");
                const auto section=document::spline_tool_section("custom-test",p).serialized();
                series->setCurrentIndex(0);
                check(document::custom_spline(panel.parameters().catalogue)&&
                    document::spline_family(panel.parameters().catalogue)==family&&
                    document::spline_tool_section("custom-test",panel.parameters()).serialized()==section,
                    "Custom spline changed geometry or switched family");
                series->setCurrentIndex(series->findData(QString::fromStdString(p.catalogue)));
                panel.set_support("odd",40.123,hub);
                check(panel.unmatched_support()&&sizes->count()==0&&
                    document::spline_family(panel.parameters().catalogue)==family,
                    "Nonstandard spline silently switched profile");
            }
        }
        workspace::Workspace live;kernel::OcctKernel engine;
        auto part=document::PartDocument::create_default();const auto id=part.document_id;
        document::BodyHistoryGraph graph;const auto body=graph.create_body("Spline shaft");part.set_body_history(std::move(graph));
        auto sloped=document::PartDocument::create_construction(document::ConstructionKind::Plane);
        sloped.name="Sloped spline limit";sloped.rotation=sloped.absolute_rotation={0,15,0};sloped.origin={12,0,0};
        part.constructions.push_back(sloped);part.insert_history_entry(document::PartHistoryKind::Construction,sloped.id);
        live.add_part(part);live.activate(id);
        auto sketch=sketcher::Sketch::create_default();sketch.plane_auto=false;static_cast<void>(sketch.add_circle(0,0,15));
        auto shaft=document::PartDocument::create_feature_container(sketch.id);shaft.feature.sides[0].length=120;
        workspace::commit_profile(live,engine,id,shaft,workspace::ProfileEditMode::Create,sketch);
        auto* native=live.open_part(id);const auto file=directory/"mech-spline-gui.prtz";
        native->session.document().save(file,native->session.calculated_boundaries());
        window.resize(1500,1100);window.show();check(window.open_document_path(QString::fromStdWString(file.wstring())),"Spline GUI fixture did not open");flush();
        check(window.execute_console_command(QString::fromStdString(commands::Json{{"command","body.activate"},{"arguments",{{"body",body}}}}.dump())).ok,"Spline Body activation failed");flush();
        auto* mode=window.findChild<QAction*>("applicationModeAction9");check(mode&&mode->isEnabled(),"Mechanics unavailable");mode->trigger();flush();
        if(qEnvironmentVariableIsSet("ZIMA_CAPTURE_GUIDE_DIALOGS")) {
            const auto original=ApplicationSettings::load();
            const auto restore=qScopeGuard([&]{apply_application_translations(application,original);});
            for(const auto* language:{"cs","en","de","fr","ru","pl","it","es","pt","zh","ja","ar","fa","he","tr","hi"}) {
                QTemporaryDir config;
                check(config.isValid(),"Cannot isolate Mechanics guide settings");
                QSettings ini(config.filePath("config.ini"),QSettings::IniFormat);
                ini.setValue("Application/Language",language);
                ini.setValue("Paths/Localization",QDir::current().absoluteFilePath("config/localization"));
                ini.sync();
                const auto settings=ApplicationSettings::load(config.path());
                apply_application_translations(application,settings);
                AssemblyWorkspaceWindow guide(QString::fromStdWString(directory.wstring()),config.path());
                guide.setAttribute(Qt::WA_DontShowOnScreen);
                guide.resize(1500,1100);guide.show();
                check(guide.open_document_path(QString::fromStdWString(file.wstring())),"Cannot open Mechanics guide Part");
                flush();
                check(guide.execute_console_command(QString::fromStdString(commands::Json{{"command","body.activate"},{"arguments",{{"body",body}}}}.dump())).ok,"Cannot activate guide Body");
                guide.findChild<QAction*>("applicationModeAction9")->trigger();flush();
                auto* toolbar=guide.findChild<QToolBar*>("toolsToolbar");
                for(auto* action:toolbar->actions()) {
                    if(!action->objectName().startsWith("mech"))continue;
                    auto* control=toolbar->widgetForAction(action);
                    check(control&&control->isVisible()&&action->isEnabled(),"Missing Mechanics guide button");
                    tests::save_guide_snapshot(*control,language,action->objectName(),"commands");
                }
            }
        }
        const auto requested=qEnvironmentVariable("ZIMA_VERIFY_SPLINE_PROFILE");
        const auto family=requested=="fine"?document::SplineFamily::Fine:
            requested=="involute"?document::SplineFamily::Involute:document::SplineFamily::Straight;
        auto* create=window.findChild<QAction*>(requested=="fine"?"mechFineSplineAction":
            requested=="involute"?"mechInvoluteSplineAction":"mechSplineAction");
        check(create&&create->isEnabled()&&!create->icon().isNull(),"Spline command/icon unavailable");
        {
            const auto palette=application.palette();const auto icon=create->icon();
            std::array<QImage,3> images;const auto calls=kernel::body_calculation_count.load();
            for(int i=0;i<3;++i) {
                auto themed=palette;themed.setColor(QPalette::WindowText,i==1?QColor("#eeeeee"):QColor("#202020"));
                application.setPalette(themed);flush();
                images[i]=icon.pixmap(48,48).toImage();
                check(!images[i].isNull(),"Spline icon missing after theme change");
                images[i].save(QString::fromStdWString((directory/(i==1?"spline-icon-dark.png":"spline-icon-light.png")).wstring()));
            }
            application.setPalette(palette);flush();
            check(images[0]!=images[1]&&images[0]==images[2],"Spline icon did not follow Light/Dark/Light");
            check(kernel::body_calculation_count.load()==calls,"Spline icon theme change calculated geometry");
        }
        auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QWidget*>("modelWorkspace"));auto* tree=window.findChild<QTreeWidget*>("documentTree");check(view&&tree,"Spline workspace missing");
        const auto editor=[&]{return dynamic_cast<PrimitivePropertiesDialog*>(window.findChild<QWidget*>("mechSplinePropertiesDialog"));};
        const auto baseline=window.execute_console_command("documents").data;auto calls=kernel::body_calculation_count.load();
        create->trigger();flush();check(editor()&&editor()->mech_spline_panel(),"Spline creation dialog missing");
        check(document::spline_family(editor()->mech_spline_panel()->parameters().catalogue)==family,
            "Spline action opened the wrong profile family");
        editor()->reject();flush();check(window.execute_console_command("documents").data==baseline&&kernel::body_calculation_count.load()==calls,"Spline create/Cancel mutated geometry");
        create->trigger();flush();auto* dialog=editor();
        view->fit_all();flush();std::optional<QPointF> hit;
        const auto& refs=native->session.calculated_boundaries().back().mesh.original_references;
        const auto cylinder=std::ranges::find_if(refs.triangle_references,[](const auto& f){return f.surface&&f.surface->kind==kernel::SurfaceGeometry::Kind::Cylinder;});
        check(cylinder!=refs.triangle_references.end(),"Spline GUI cylinder missing");
        for(int y=25;y<view->height()-25&&!hit;y+=9)for(int x=25;x<view->width()-25&&!hit;x+=9) {
            const auto candidates=view->selection_candidates_at({double(x),double(y)});
            if(!candidates.empty()&&candidates.front().kind==viewer::CandidateKind::Face&&
                candidates.front().owner_id==shaft.id&&candidates.front().semantic_key==cylinder->semantic_key)hit=QPointF(x,y);
        }
        check(hit.has_value(),"Spline support cannot be picked");click(view,*hit);
        auto* axis_type=dialog->findChild<QComboBox*>("placementReferenceType0");
        check(axis_type&&axis_type->currentData().toInt()==1,"Spline first cylinder did not default to its axis");
        check(dialog->mech_spline_panel()->parameters().major_diameter==30.,"Picked cylinder diameter did not reach the spline catalogue");
        check(document::spline_family(dialog->mech_spline_panel()->parameters().catalogue)==family,
            "Cylinder changed spline family");
        const auto* sizes=dialog->findChild<QComboBox*>("mechSplineSize");check(sizes&&sizes->count()>0,"Matching spline sizes are missing");
        for(int row=0;row<sizes->count();++row)
            check(document::spline_size(dialog->mech_spline_panel()->parameters().catalogue,sizes->itemData(row).toString().toStdString()).major_diameter==30.,
                "Spline size list contains a different shaft diameter");
        const auto select_plane=[&](const char* semantic) {
            const auto origin=native->session.document().body_history.find(body)->origin().id;
            QTreeWidgetItem* plane=nullptr;
            for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole+5)==semantic&&
                ((*it)->data(0,Qt::UserRole+6).isValid()?(*it)->data(0,Qt::UserRole+6):(*it)->data(0,Qt::UserRole)).toString().toStdString()==origin){plane=*it;break;}
            check(plane,"Spline placement plane missing");for(auto* a=plane->parent();a;a=a->parent())a->setExpanded(true);
            tree->scrollToItem(plane);flush();click(tree->viewport(),tree->visualItemRect(plane).center());
        };
        select_plane("origin:plane:yz");select_plane("origin:plane:xy");
        auto placed=dialog->pending_value().placement.references;
        check(placed.size()>=3&&placed[0].use_axis&&placed[1].use_angle&&!placed[2].use_angle&&
            !placed[2].orientation_only,"Spline did not infer Angle then distance from the selected planes");
        const auto editable_minor=[&]{
            return std::ranges::any_of(view->mesh().dimensions,[&](const auto& d){
                return d.reference.owner_id==dialog->container_id()&&d.reference.semantic_key=="parameter:spline_minor"&&d.driving;
            });
        };
        check(!editable_minor(),"A nominal spline diameter was editable");
        dialog->findChild<QComboBox*>("mechSplineCatalogue")->setCurrentIndex(0);flush();
        check(editable_minor(),"Custom spline minor diameter is read-only");
        const auto minor=dialog->mech_spline_panel()->parameters().minor_diameter;
        check(dialog->set_inline_parameter_value("spline_minor",minor+.01),"Custom spline diameter edit rejected");flush();
        check(std::abs(dialog->mech_spline_panel()->parameters().minor_diameter-minor-.01)<1.e-7,
            "Custom spline diameter edit missed the draft");
        dialog->reject();flush();
        check(window.execute_console_command("documents").data==baseline,"Spline inferred placement Cancel mutated the document");
        create->trigger();flush();dialog=editor();click(view,*hit);
        select_plane("origin:plane:xy");select_plane("origin:plane:yz");
        placed=dialog->pending_value().placement.references;
        check(placed.size()>=3&&placed[0].use_axis&&!placed[1].use_angle&&!placed[1].orientation_only&&
            placed[2].use_angle,"Spline did not infer distance then Angle from the selected planes");
        check(dialog->set_inline_parameter_value("placement:reference_offset:1",60),"Spline axial distance unavailable");flush();
        auto* angular=dialog->findChild<QComboBox*>("placementReferenceType2");
        check(angular&&angular->currentData().toInt()==2,"Spline plane did not default to Angle");
        if(auto* lock=dialog->findChild<QAction*>("valueLock:placement:reference_offset:2");lock&&lock->isChecked()){lock->trigger();flush();}
        check(dialog->set_inline_parameter_value("placement:reference_offset:2",37),"Spline Angle value unavailable");flush();
        auto* reverse=dialog->findChild<QComboBox*>("featureSideMode1");check(reverse&&reverse->count()==3,"Spline ordinary reverse side missing");
        reverse->setCurrentIndex(2);flush();
        check(dialog->pending_value().feature.sides[1].angle_degrees==45.,"New spline rotary runout did not default to 45 degrees");
        check(dialog->set_inline_parameter_value("side0_length",30)&&dialog->set_inline_parameter_value("side1_angle",90),"Spline length/rotation unavailable");flush();
        check(kernel::body_calculation_count.load()==calls&&!view->transient_edges().empty(),"Spline preview calculated material or omitted wire");
        const auto parent_id=dialog->container_id();const auto placement=dialog->pending_value().placement;
        const auto has_dimension=[&](const char* key) {
            return std::ranges::any_of(view->mesh().dimensions,[&](const auto& d){return d.reference.owner_id==parent_id&&d.reference.semantic_key==key;});
        };
        check(has_dimension("parameter:side0_length")&&has_dimension("parameter:side1_angle")&&has_dimension("parameter:spline_major"),"Spline creation omitted live dimensions");
        const auto preview_wire=view->transient_edges();
        window.grab().save(QString::fromStdWString((directory/"mech-spline-create.png").wstring()));
        dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();check(!editor(),"Spline OK failed");
        const auto save=[&]{window.findChild<QAction*>("saveDocumentAction")->trigger();flush();check(!view->mesh().triangles.empty(),"Spline final Body disappeared from the View");return document::PartDocument::load(file);};
        auto persisted=save();const auto* parent=persisted.find_container(parent_id);
        check(parent&&parent->feature_kind==document::FeatureKind::MechSpline,"Spline parent did not persist");
        check(document::spline_family(parent->mech_spline.catalogue)==family,"Spline profile family changed on save");
        check(parent->mech_spline.trim_runout&&!parent->feature.rotation_axis_visible,"Spline runout defaults did not persist");
        check(same_placement(parent->placement,placement),"Spline placement did not persist");
        const auto section=std::ranges::find(persisted.sketches,parent->feature.sketch_id,&sketcher::Sketch::id);
        check(section!=persisted.sketches.end(),"Spline tool section did not persist");
        const auto committed_wire=workspace::mech_spline_preview_edges({*parent,*persisted.find_container(parent_id+":cut"),*persisted.find_container(parent_id+":pattern"),*section});
        check(preview_wire.size()==committed_wire.size(),"Spline preview/result wire count changed");
        for(std::size_t i=0;i<preview_wire.size();++i) {
            check(preview_wire[i].points.size()==committed_wire[i].points.size(),"Spline preview/result stroke changed");
            for(std::size_t j=0;j<preview_wire[i].points.size();++j) {
                const auto a=preview_wire[i].points[j],b=committed_wire[i].points[j];
                check(std::hypot(a.x-b.x,a.y-b.y,a.z-b.z)<1.e-8,"Spline preview moved after OK");
            }
        }
        const auto row=[&]()->QTreeWidgetItem* {for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole).toString().toStdString()==parent_id&&(*it)->data(0,Qt::UserRole+3)=="part-container")return *it;return nullptr;};
        check(row()&&row()->childCount()>=2,"Spline children not grouped");
        check(!row()->data(0,Qt::UserRole+40).toBool(),"Valid newly created spline is red in the Tree");
        const auto rotary_axis=[&](const auto& axis){return axis.reference.owner_id==parent_id+":cut"&&axis.reference.semantic_key=="axis:primary";};
        check(std::ranges::none_of(view->mesh().axes,rotary_axis),"Hidden runout axis is still displayed");
        check(std::ranges::any_of(view->mesh().original_references.axes,rotary_axis),"Hiding the runout axis removed its reference");
        check(std::ranges::none_of(view->mesh().edges,[&](const auto& edge) {
            return edge.reference.owner_id==section->id&&
                edge.reference.semantic_key=="segment:"+parent->feature.axis_segment_id;
        }),"Hidden runout axis is still visible as a Sketch construction line");
        calls=kernel::body_calculation_count.load();
        window.show_tree_item_properties(row());flush();
        check(has_dimension("parameter:side0_length")&&has_dimension("parameter:side1_angle"),"Spline Properties omitted live dimensions");
        auto* show_axis=editor()->findChild<QCheckBox*>("featureRotationAxis");
        check(show_axis&&show_axis->isVisible()&&!show_axis->isChecked(),"Common rotation-axis switch missing");
        show_axis->setChecked(true);editor()->buttons()->button(QDialogButtonBox::Ok)->click();flush();
        check(!editor()&&std::ranges::any_of(view->mesh().axes,rotary_axis),"Rotation-axis switch did not show the axis");
        check(kernel::body_calculation_count.load()==calls,"Rotation-axis display calculated geometry");
        window.findChild<QAction*>("undoAction")->trigger();flush();
        check(std::ranges::none_of(view->mesh().axes,rotary_axis),"Axis display Undo failed");
        window.findChild<QAction*>("redoAction")->trigger();flush();
        check(std::ranges::any_of(view->mesh().axes,rotary_axis),"Axis display Redo failed");
        window.findChild<QAction*>("undoAction")->trigger();flush();
        window.show_tree_item_properties(row());flush();
        auto* trim=editor()->findChild<QCheckBox*>("mechSplineTrimRunout");
        check(trim&&trim->isChecked(),"Runout trim switch missing");trim->setChecked(false);flush();
        editor()->reject();flush();
        check(save().find_container(parent_id)->mech_spline.trim_runout,"Runout trim Cancel committed");
        calls=kernel::body_calculation_count.load();const auto revision=window.execute_console_command("documents").data;
        window.show_tree_item_properties(row());flush();check(editor(),"Spline Properties cannot reopen");
        editor()->buttons()->button(QDialogButtonBox::Ok)->click();flush();check(!editor(),"Spline unchanged OK failed");
        check(kernel::body_calculation_count.load()==calls&&window.execute_console_command("documents").data==revision,"Spline unchanged OK recalculated or committed");
        tree->scrollToItem(row());flush();click(tree->viewport(),tree->visualItemRect(row()).center());
        check(std::ranges::none_of(view->mesh().dimensions,[&](const auto& d){return d.reference.owner_id==parent_id&&d.reference.semantic_key.starts_with("parameter:side");}),"Spline single click exposed dimensions");
        const auto position=QPointF(tree->visualItemRect(row()).center());
        QMouseEvent twice(QEvent::MouseButtonDblClick,position,QPointF(tree->viewport()->mapToGlobal(position.toPoint())),Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
        QApplication::sendEvent(tree->viewport(),&twice);flush();
        check(std::ranges::any_of(view->mesh().dimensions,[&](const auto& d){return d.reference.owner_id==parent_id&&d.reference.semantic_key=="parameter:side0_length";}),"Spline double click omitted dimensions");
        check(kernel::body_calculation_count.load()==calls,"Spline inspection calculated material");
        const auto& selected_wire=view->container_inspection_wire();
        check(selected_wire.size()==committed_wire.size(),"Spline inspection differs from its clipped creation preview");
        for(std::size_t i=0;i<committed_wire.size();++i) {
            check(selected_wire[i].points.size()==committed_wire[i].points.size(),"Spline inspection retained untrimmed points");
            for(std::size_t j=0;j<committed_wire[i].points.size();++j) {
                const auto a=selected_wire[i].points[j],b=committed_wire[i].points[j];
                check(std::hypot(a.x-b.x,a.y-b.y,a.z-b.z)<1.e-8,"Spline inspection changed the clipped creation wire");
            }
        }
        if(family==document::SplineFamily::Straight)for(double offset:{3.,1.,0.}) {
            const auto& dimensions=view->mesh().dimensions;
            const auto d=std::ranges::find_if(dimensions,[&](const auto& d){return d.reference.owner_id==parent_id&&d.reference.semantic_key=="parameter:spline_offset";});
            check(d!=dimensions.end()&&d->driving&&d->measurement_direction.has_value(),"Zero tool offset dimension is unavailable");
            viewer::ViewerCandidate candidate;candidate.kind=viewer::CandidateKind::Dimension;candidate.owner_id=parent_id;
            candidate.semantic_key=d->reference.semantic_key;candidate.geometry_index=d-dimensions.begin();
            const auto label=view->candidate_dimension_label_position(candidate);check(label.has_value(),"Tool offset has no selectable label");
            click(view,*label);
            QMouseEvent double_click(QEvent::MouseButtonDblClick,QPointF(*label),QPointF(view->mapToGlobal(*label)),Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
            QApplication::sendEvent(view,&double_click);flush();
            auto* value=view->findChild<QLineEdit*>("inlineDimensionValueEdit");check(value,"Tool offset mouse editor did not open");
            value->setText(QString::number(offset));QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);QApplication::sendEvent(value,&enter);flush();
            // Ordinary parameter editing uses the shared pending Properties transaction.
            if(editor()){editor()->buttons()->button(QDialogButtonBox::Ok)->click();flush();}
            persisted=save();check(persisted.find_container(parent_id)->mech_spline.tool_offset==offset,"Tool offset mouse edit did not persist");
            const auto& section=*std::ranges::find(persisted.sketches,persisted.find_container(parent_id)->feature.sketch_id,&sketcher::Sketch::id);
            check(std::abs(section.find_point(section.id+":right-mouth")->y-15.-offset)<1.e-8,"Tool offset edit violated outline equation");
            window.show_tree_item_properties(row());flush();editor()->reject();flush();
            tree->scrollToItem(row());flush();
            const auto pos=QPointF(tree->visualItemRect(row()).center());QMouseEvent inspect(QEvent::MouseButtonDblClick,pos,QPointF(tree->viewport()->mapToGlobal(pos.toPoint())),Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
            QApplication::sendEvent(tree->viewport(),&inspect);flush();
        }
        for(double length:{32.,28.,30.}) {
            if(family!=document::SplineFamily::Straight&&length!=32.)break;
            const auto previous=persisted.find_container(parent_id)->feature.sides[0].length;
            window.show_tree_item_properties(row());flush();dialog=editor();check(dialog,"Spline edit unavailable");
            check(dialog->set_inline_parameter_value("side0_length",length),"Spline length edit failed");flush();
            dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();check(!editor(),"Spline edit OK failed");
            persisted=save();check(persisted.find_container(parent_id)->feature.sides[0].length==length,"Spline edit did not persist");
            window.findChild<QAction*>("undoAction")->trigger();flush();check(save().find_container(parent_id)->feature.sides[0].length==previous,"Spline Undo failed");
            window.findChild<QAction*>("redoAction")->trigger();flush();persisted=save();check(persisted.find_container(parent_id)->feature.sides[0].length==length,"Spline Redo failed");
        }
        window.show_tree_item_properties(row());flush();dialog=editor();calls=kernel::body_calculation_count.load();
        check(dialog&&dialog->set_inline_parameter_value("placement:reference_offset:2",-90),"Spline angular edit unavailable");flush();
        dialog->set_reference_inspected(0,true);flush();dialog->clear_reference_highlights();
        dialog->resize(dialog->width()+40,dialog->height()+60);flush();dialog->reject();flush();
        check(same_placement(save().find_container(parent_id)->placement,placement)&&kernel::body_calculation_count.load()==calls,"Spline Cancel/inspection/resize changed geometry");
        window.show_tree_item_properties(row());flush();dialog=editor();
        ui::ContainerPlacementSection* placement_controls=nullptr;
        for(auto* object:dialog->findChildren<QObject*>())if(auto* controls=dynamic_cast<ui::ContainerPlacementSection*>(object))placement_controls=controls;
        check(placement_controls,"Spline shared placement controls missing");
        auto* table=placement_controls->reference_table();
        for(int index:{2,1,0}) {
            auto* remove=table->cellWidget(index,0)->findChild<QPushButton*>();check(remove,"Spline reference removal unavailable");remove->click();flush();
        }
        click(table->viewport(),table->visualItemRect(table->item(0,1)).center());
        const auto origin_id=persisted.body_history.find(body)->origin().id;QTreeWidgetItem* origin=nullptr;
        for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole).toString().toStdString()==origin_id){origin=*it;break;}
        check(origin,"Spline Body Origin missing");for(auto* a=origin->parent();a;a=a->parent())a->setExpanded(true);
        tree->scrollToItem(origin);flush();click(tree->viewport(),tree->visualItemRect(origin).center());
        check(document::placement_references_use_whole_origin(dialog->pending_value().placement.references),"Spline whole-Origin entry unavailable");
        dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();check(!editor(),"Spline whole-Origin OK failed");
        persisted=save();check(document::placement_references_use_whole_origin(persisted.find_container(parent_id)->placement.references),"Spline whole-Origin did not persist");
        window.show_tree_item_properties(row());flush();check(document::placement_references_use_whole_origin(editor()->pending_value().placement.references),"Spline whole-Origin edit lost references");editor()->reject();flush();
        window.findChild<QAction*>("undoAction")->trigger();flush();persisted=save();
        check(same_placement(persisted.find_container(parent_id)->placement,placement),"Whole-Origin Undo lost original axis placement");
        if(family!=document::SplineFamily::Straight) {
            check(document::spline_family(persisted.find_container(parent_id)->mech_spline.catalogue)==family,
                "Spline profile family changed after Undo");
            view->fit_all();flush();window.grab().save(QString::fromStdWString((directory/"mech-spline-result.png").wstring()));
            std::cout<<"Spline GUI passed "<<requested.toStdString()<<std::endl;
            return 0;
        }
        window.show_tree_item_properties(row());flush();dialog=editor();
        auto* end=dialog->findChild<QComboBox*>("featureSideEnd0");check(end&&end->count()==2,"Spline straight end conditions missing");
        end->setCurrentIndex(1);flush();
        auto* targets=dialog->findChild<QTableWidget*>("featureSideTargets0");check(targets&&targets->rowCount()>0,"Spline Up To table missing");
        click(targets->viewport(),targets->visualItemRect(targets->item(0,3)).center());
        select_plane("origin:plane:xy");flush();
        check(dialog->pending_value().feature.sides[0].targets.size()==1,"Spline Up To plane click did not assign reference");
        QElapsedTimer wait;wait.start();
        while(dialog->property("featureExactPreviewState").toString()=="pending"&&wait.elapsed()<30000){QThread::msleep(20);flush();}
        check(dialog->property("featureExactPreviewState")=="idle"&&!view->transient_edges().empty(),"Spline Up To analytical preview unavailable");
        check(dialog->property("featureExactPreviewCalculations").toInt()==0,"Spline planar Up To unnecessarily calculated material");
        dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();check(!editor(),"Spline Up To confirmation failed");
        persisted=save();check(persisted.reference_errors.empty()&&persisted.find_container(parent_id)->feature.sides[0].extrusion_extent==document::EndCondition::UpTo,"Spline Up To did not persist");
        calls=kernel::body_calculation_count.load();const auto up_to_revision=window.execute_console_command("documents").data;
        window.show_tree_item_properties(row());flush();dialog=editor();wait.restart();
        while(wait.elapsed()<300){QThread::msleep(20);flush();}
        check(dialog->property("featureExactPreviewState")=="idle"&&dialog->property("featureExactPreviewCalculations").toInt()==0&&!view->transient_edges().empty(),"Spline unchanged Up To lost its analytical wire");
        dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();check(!editor(),"Spline unchanged Up To OK failed");
        check(kernel::body_calculation_count.load()==calls&&window.execute_console_command("documents").data==up_to_revision,"Spline unchanged Up To recalculated or committed");
        window.show_tree_item_properties(row());flush();dialog=editor();
        targets=dialog->findChild<QTableWidget*>("featureSideTargets0");
        click(targets->viewport(),targets->visualItemRect(targets->item(1,3)).center());
        QTreeWidgetItem* sloped_row=nullptr;
        for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole).toString().toStdString()==sloped.entity_id&&(*it)->data(0,Qt::UserRole+5)=="plane"){sloped_row=*it;break;}
        check(sloped_row,"Spline sloped datum missing");
        for(auto* a=sloped_row->parent();a;a=a->parent())a->setExpanded(true);
        tree->scrollToItem(sloped_row);flush();
        click(tree->viewport(),tree->visualItemRect(sloped_row).center());
        check(dialog->pending_value().feature.sides[0].targets.size()==2,"Spline second datum was not accepted");
        // Infinite datums have no finite authored patch from which to infer
        // the retained side. Supply the ordinary table's explicit choices.
        for(const auto [r,c]:{std::pair{0,5},std::pair{1,4}}) {
            auto* choice=targets->cellWidget(r,c)->findChild<QComboBox*>();
            check(choice&&choice->isEnabled(),"Spline datum side choice missing");choice->setCurrentIndex(2);
        }
        flush();
        wait.restart();
        while(dialog->property("featureExactPreviewState").toString()=="pending"&&wait.elapsed()<30000){QThread::msleep(20);flush();}
        check(dialog->property("featureExactPreviewState")=="ready"&&!view->transient_edges().empty(),"Spline ordered Up To exact preview unavailable");
        check(dialog->property("featureExactPreviewCalculations").toInt()==1,"Spline ordered Up To repeated its native preview");
        dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();check(!editor(),"Spline ordered Up To confirmation failed");
        persisted=save();check(persisted.reference_errors.empty(),"Spline ordered Up To saved reference errors");
        calls=kernel::body_calculation_count.load();const auto ordered_revision=window.execute_console_command("documents").data;
        window.show_tree_item_properties(row());flush();dialog=editor();wait.restart();
        while(wait.elapsed()<300){QThread::msleep(20);flush();}
        check(dialog->property("featureExactPreviewState")=="ready"&&dialog->property("featureExactPreviewCalculations").toInt()==0&&!view->transient_edges().empty(),"Spline unchanged ordered Up To lost stored wire");
        dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();check(!editor(),"Spline unchanged ordered Up To OK failed");
        check(kernel::body_calculation_count.load()==calls&&window.execute_console_command("documents").data==ordered_revision,"Spline unchanged ordered Up To recalculated or committed");
        view->fit_all();flush();window.grab().save(QString::fromStdWString((directory/"mech-spline-result.png").wstring()));
        std::cout<<"Spline GUI: creation, cylinder Axis + plane + Angle, whole Origin, rotary side, zero-offset mouse editing, preview/result agreement, analytical and ordered Up To preview/no-op, native save, grouped Tree, inspection, repeated edits, Undo/Redo and Cancel passed\n";
        return 0;
    }catch(const std::exception& error){window.grab().save(QString::fromStdWString((directory/"mech-spline-failure.png").wstring()));std::cerr<<error.what()<<'\n';return 1;}
}
