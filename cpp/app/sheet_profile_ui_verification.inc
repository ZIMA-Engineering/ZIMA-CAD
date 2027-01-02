static int verify_sheet_profile_ui(QApplication& application,
        const std::filesystem::path& parent) {
    using namespace zima;
    const auto require=[](bool value,const char* message) {
        if(!value)throw std::runtime_error(message);
    };
    const auto flush=[&] {
        application.processEvents();
        QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
        application.processEvents();
    };
    try {
        QTemporaryDir isolated(QString::fromStdString(
            (parent/"sheet-profile-ui-XXXXXX").string()));
        require(isolated.isValid(),"Cannot isolate Sheet Profile UI test");
        const auto directory=std::filesystem::path(
            isolated.path().toStdWString());
        auto part=document::PartDocument::create_default();
        document::BodyHistoryGraph graph;
        const auto body=graph.create_body("Body");
        part.set_body_history(std::move(graph));
        document::set_sheet_metal_defaults(part,{2.5,.42});
        const auto path=directory/"sheet-profile-ui.prtz";
        part.save(path,{});

        app::AssemblyWorkspaceWindow window(isolated.path());
        window.setAttribute(Qt::WA_DontShowOnScreen);
        window.resize(1400,1000);window.show();
        require(window.open_document_path(
            QString::fromStdWString(path.wstring())),
            "Sheet Profile UI fixture did not open");
        flush();
        require(activate_test_body(application,window,body),
            "Sheet Profile Body could not activate");
        auto* sheet_mode=window.findChild<QAction*>("applicationModeAction2");
        require(sheet_mode,"Sheet Metal mode is missing");
        sheet_mode->trigger();flush();
        auto* action=window.findChild<QAction*>("sheetProfileAction");
        require(action&&action->isEnabled()&&!action->icon().isNull(),
            "Sheet Profile action is unavailable or has no icon");
        action->trigger();flush();
        auto* dialog=dynamic_cast<app::SketchPropertiesDialog*>(
            window.findChild<QDialog*>("sheetProfilePropertiesDialog"));
        require(dialog&&dialog->isVisible()&&
            dialog->windowType()==Qt::SubWindow,
            "Sheet Profile did not open in the shared internal Properties window");
        auto* custom=dialog->findChild<QCheckBox*>(
            "sheetProfileThicknessOverride");
        auto* thickness=dialog->findChild<QDoubleSpinBox*>(
            "sheetProfileThickness");
        auto* width_panel=dialog->findChild<QWidget*>(
            "sheetProfileWidthPanel");
        auto* width=dialog->findChild<QDoubleSpinBox*>(
            "featureSideValue0");
        auto* width_direction=dialog->findChild<QDoubleSpinBox*>(
            "featureDirection");
        auto* width_symmetric=dialog->findChild<QCheckBox*>(
            "featureSymmetric");
        auto* first_mode=dialog->findChild<QComboBox*>(
            "featureSideMode0");
        auto* second_mode=dialog->findChild<QComboBox*>(
            "featureSideMode1");
        auto* width_scroll=dialog->findChild<QWidget*>(
            "sheetProfileWidthScroll");
        auto* extent_options=dialog->findChild<QWidget*>(
            "featureExtentOptions");
        auto* first_side=first_mode?first_mode->parentWidget():nullptr;
        auto* dof=dialog->findChild<QLabel*>("containerPlacementDofLabel");
        auto* sketch=dialog->findChild<QPushButton*>("sketchOpenButton");
        auto* plane_selector=dialog->findChild<QWidget*>("sketchPlaneSelector");
        const auto mapped=[dialog](const QWidget* widget) {
            return QRect(widget->mapTo(dialog,QPoint{}),widget->size());
        };
        require(custom&&!custom->isChecked()&&thickness&&
            !thickness->isEnabled()&&std::abs(thickness->value()-2.5)<1e-9,
            "New Sheet Profile does not inherit the Part sheet thickness");
        require(width_panel&&width_panel->isVisible()&&width&&
                width->isVisible()&&width->isEnabled()&&
                std::abs(width->value()-50.)<1e-9&&width_direction&&
                width_direction->isVisible()&&width_direction->value()==1&&
                width_symmetric&&!width_symmetric->isChecked()&&
                first_mode&&first_mode->currentIndex()==1&&
                second_mode&&second_mode->currentIndex()==0,
            "Free Sheet Profile does not expose the shared one-side Feature extent");
        require(width_scroll&&extent_options&&first_side&&dof&&sketch&&
                plane_selector&&sketch->parentWidget()==plane_selector&&
                mapped(dof).bottom()<mapped(plane_selector).top()&&
                mapped(plane_selector).bottom()<mapped(custom).top()&&
                mapped(dof).bottom()<mapped(custom).top()&&
                mapped(thickness).bottom()<mapped(width_scroll).top()&&
                mapped(extent_options).bottom()<mapped(first_side).top(),
            "Sheet Profile controls are not ordered below placement without overlap");
        auto* first_end=dialog->findChild<QComboBox*>("featureSideEnd0");
        auto* first_targets=dialog->findChild<QTableWidget*>(
            "featureSideTargets0");
        require(first_end&&first_targets,
            "Sheet Profile lost its shared ordered Up-to target table");
        first_end->setCurrentIndex(1);flush();
        require(first_targets->isVisible()&&first_targets->rowCount()>=3&&
                dialog->sheet_profile_target_entry_active(),
            "Sheet Profile Up-to did not arm the multi-target reference table");
        require(width_symmetric->width()>=width_symmetric->sizeHint().width()&&
                mapped(extent_options).bottom()<mapped(first_side).top()&&
                mapped(first_targets).bottom()<mapped(first_side).bottom(),
            "Expanded Sheet Profile Up-to compressed or overlapped Feature controls");
        document::ExtrusionParameters::EndTarget first_limit;
        first_limit.kind=document::EndTargetKind::Plane;
        first_limit.reference={"profile-limit:first","face",{}};
        first_limit.label="First Profile limit";
        first_limit.fallback_origin={0,0,10};
        document::ExtrusionParameters::EndTarget second_limit=first_limit;
        second_limit.reference={"profile-limit:second","face",{}};
        second_limit.label="Second Profile limit";
        second_limit.fallback_origin={0,0,20};
        dialog->set_sheet_profile_end_target(first_limit,1);flush();
        first_targets->cellClicked(1,3);flush();
        require(dialog->sheet_profile_target_entry_active(),
            "Second Sheet Profile target row did not arm reference entry");
        dialog->set_sheet_profile_end_target(second_limit,1);flush();
        require(dialog->sheet_profile_width_parameters().sides[0].targets.size()==2&&
                !first_targets->cellWidget(0,4)->findChild<QComboBox*>()->isEnabled()&&
                !first_targets->cellWidget(0,5)->findChild<QComboBox*>()->isEnabled(),
            "Sheet Profile did not retain two independent envelope targets");
        auto* inspect_first=first_targets->cellWidget(0,6)->
            findChild<QToolButton*>();
        require(inspect_first,"Sheet Profile target inspection eye is missing");
        inspect_first->click();flush();
        require(std::ranges::any_of(dialog->highlighted_reference_entries(),
                [&](const auto& reference) {
                    return reference.owner_id=="profile-limit:first";
                }),
            "Sheet Profile target inspection is not independent of entry");
        for(int remaining=2;remaining>0;--remaining) {
            auto* remove=first_targets->cellWidget(0,2)->
                findChild<QPushButton*>();
            require(remove,"Sheet Profile target remove control is missing");
            remove->click();flush();
            require(static_cast<int>(dialog->sheet_profile_width_parameters().
                    sides[0].targets.size())==remaining-1,
                "Sheet Profile target removal did not update the ordered table");
        }
        first_end->setCurrentIndex(0);flush();
        require(!first_targets->isVisible()&&
                !dialog->sheet_profile_target_entry_active(),
            "Leaving Sheet Profile Up-to retained its target selection mode");
        for(int repeat=0;repeat<2;++repeat) {
            first_end->setCurrentIndex(1);flush();
            require(first_targets->isVisible()&&
                    width_symmetric->width()>=width_symmetric->sizeHint().width()&&
                    mapped(extent_options).bottom()<mapped(first_side).top(),
                "Repeated Sheet Profile Up-to expansion broke its layout");
            first_end->setCurrentIndex(0);flush();
        }
        auto* material=dialog->findChild<QComboBox*>("sheetProfileDirection");
        auto* swap_material=dialog->findChild<QPushButton*>("sheetProfileDirectionSwitch");
        require(material&&material->isVisible()&&swap_material&&swap_material->isVisible()&&
            material->count()==3&&material->currentIndex()==0&&
            mapped(plane_selector).bottom()<mapped(material).top()&&
            mapped(material).bottom()<mapped(custom).top()&&!swap_material->icon().isNull(),
            "Free Profile lost the Flat thickness direction row");
        for(int index:{1,2,0}) {
            swap_material->click();flush();
            require(material->currentIndex()==index&&!material->itemIcon(index).isNull()&&
                !width_symmetric->isChecked()&&width_direction->value()==1,
                "Profile thickness direction changed the width controls");
        }
        require(dialog->findChild<QPushButton*>(
                "sheetProfileOtherEndpoint")&&
            dialog->findChild<QPushButton*>("sheetProfileMidpoint")&&
            !dialog->findChild<QPushButton*>(
                "sheetProfileManualPlacement")&&
            dialog->findChild<QPushButton*>("sketchOpenButton"),
            "Sheet Profile still exposes manual attachment controls or lost its Sketch control");
        auto* view=dynamic_cast<viewer::MeshView*>(
            window.findChild<QOpenGLWidget*>());
        require(view,"Sheet Profile View is missing");
        const auto edit_shown_value=[&](const std::string& owner,const std::string& key,double value) {
            const auto& dimensions=view->mesh().dimensions;
            const auto shown=std::ranges::find_if(dimensions,[&](const auto& dimension) {
                return dimension.reference.owner_id==owner&&dimension.reference.semantic_key==key;
            });
            require(shown!=dimensions.end(),"Profile inspected dimension is missing");
            viewer::ViewerCandidate candidate;candidate.kind=viewer::CandidateKind::Dimension;
            candidate.owner_id=owner;candidate.semantic_key=key;
            candidate.instance_path=shown->reference.instance_path;
            candidate.geometry_index=std::distance(dimensions.begin(),shown);
            window.edit_dimension_inline(candidate);flush();
            auto* editor=view->findChild<QLineEdit*>("inlineDimensionValueEdit");
            require(editor,"Profile dimension editor did not open");editor->setText(QString::number(value));
            QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);
            QApplication::sendEvent(editor,&enter);flush();
            require(!view->findChild<QLineEdit*>("inlineDimensionValueEdit"),"Profile dimension edit was rejected");
        };

        require(view->extent_manipulators().size()==1&&
                view->extent_manipulators().front().end_key=="side0_length"&&
                std::abs(view->extent_manipulators().front().length-50.)<1e-9,
            "One-side free Profile has no Side 1 width manipulator");
        width->setValue(60);flush();
        require(view->extent_manipulators().size()==1&&
                view->extent_manipulators().front().end_key=="side0_length"&&
                std::abs(view->extent_manipulators().front().length-60.)<1e-9,
            "First-side free Profile did not update its purple width manipulator");
        const auto forward_direction=view->extent_manipulators().front().direction;
        view->set_view_direction({1,1,1});view->fit_all();flush();
        const auto project=[&](kernel::Vec3 point) {
            const auto center=view->ray_at(
                {view->width()*.5,view->height()*.5});
            require(center.has_value(),
                "Sheet Profile width manipulator camera ray is missing");
            const auto normal=center->second;
            const auto dot=[](kernel::Vec3 a,kernel::Vec3 b) {
                return a.x*b.x+a.y*b.y+a.z*b.z;
            };
            const auto sub=[](kernel::Vec3 a,kernel::Vec3 b) {
                return kernel::Vec3{a.x-b.x,a.y-b.y,a.z-b.z};
            };
            const auto hit=[&](QPointF screen) {
                const auto ray=view->ray_at(screen);
                require(ray.has_value(),
                    "Sheet Profile width manipulator projection ray is missing");
                const double t=dot(sub(point,ray->first),normal)/
                    dot(ray->second,normal);
                return kernel::Vec3{ray->first.x+t*ray->second.x,
                    ray->first.y+t*ray->second.y,
                    ray->first.z+t*ray->second.z};
            };
            const auto origin=hit({0,0});
            const auto u=sub(hit({100,0}),origin);
            const auto v=sub(hit({0,100}),origin);
            const auto r=sub(point,origin);
            const double uu=dot(u,u),vv=dot(v,v),uv=dot(u,v);
            const double determinant=uu*vv-uv*uv;
            require(std::abs(determinant)>1e-12,
                "Sheet Profile width manipulator projection is degenerate");
            return QPointF(100*(dot(r,u)*vv-dot(r,v)*uv)/determinant,
                100*(dot(r,v)*uu-dot(r,u)*uv)/determinant);
        };
        const auto handle=view->extent_manipulators().front();
        const double handle_norm=std::hypot(std::hypot(handle.direction.x,
            handle.direction.y),handle.direction.z);
        require(handle_norm>1e-12,
            "Sheet Profile width manipulator has no direction");
        const kernel::Vec3 handle_direction{
            handle.direction.x/handle_norm,handle.direction.y/handle_norm,
            handle.direction.z/handle_norm};
        const auto along=[&](double length) {
            return kernel::Vec3{
                handle.origin.x+handle_direction.x*length,
                handle.origin.y+handle_direction.y*length,
                handle.origin.z+handle_direction.z*length};
        };
        const auto drag_from=project(along(60));
        const auto drag_to=project(along(80));
        const auto revision_before_drag=
            window.execute_console_command("documents").data;
        for(const auto type:{QEvent::MouseButtonPress,QEvent::MouseMove,
                QEvent::MouseButtonRelease}) {
            const auto position=type==QEvent::MouseButtonPress?
                drag_from:drag_to;
            QMouseEvent event(type,position,
                QPointF(view->mapToGlobal(position.toPoint())),
                type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,
                type==QEvent::MouseButtonRelease?Qt::NoButton:Qt::LeftButton,
                Qt::NoModifier);
            QApplication::sendEvent(view,&event);flush();
        }
        require(std::abs(width->value()-80.)<.1&&
                view->extent_manipulators().size()==1&&
                std::abs(view->extent_manipulators().front().length-80.)<.1,
            "Dragging the purple Profile manipulator did not update width and preview");
        require(window.execute_console_command("documents").data==
                revision_before_drag,
            "Dragging the purple Profile manipulator changed the document before OK");
        const auto reverse_drag_from=project(along(80));
        const auto reverse_drag_to=project(along(-40));
        for(const auto type:{QEvent::MouseButtonPress,QEvent::MouseMove,
                QEvent::MouseButtonRelease}) {
            const auto position=type==QEvent::MouseButtonPress?
                reverse_drag_from:reverse_drag_to;
            QMouseEvent event(type,position,
                QPointF(view->mapToGlobal(position.toPoint())),
                type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,
                type==QEvent::MouseButtonRelease?Qt::NoButton:Qt::LeftButton,
                Qt::NoModifier);
            QApplication::sendEvent(view,&event);flush();
        }
        require(std::abs(width->value()-40.)<.1&&
                width_direction->value()==-1&&
                view->extent_manipulators().size()==1&&
                std::abs(view->extent_manipulators().front().length-40.)<.1,
            "Dragging the Profile width through its origin did not switch sides");
        require(window.execute_console_command("documents").data==
                revision_before_drag,
            "Side-switching the Profile manipulator changed the document before OK");
        width_direction->setValue(-1);flush();
        require(view->extent_manipulators().size()==1&&
                forward_direction.x*view->extent_manipulators().front().direction.x+
                forward_direction.y*view->extent_manipulators().front().direction.y+
                forward_direction.z*view->extent_manipulators().front().direction.z<-.999,
            "Second-side free Profile did not reverse its purple width manipulator");
        width_direction->setValue(1);
        width_symmetric->setChecked(true);
        width->setValue(50);flush();
        require(view->extent_manipulators().size()==2&&
                std::ranges::all_of(view->extent_manipulators(),[](const auto& handle) {
                    return (handle.end_key=="side0_length"||
                            handle.end_key=="side1_length")&&
                        std::abs(handle.length-50.)<1e-9;
                }),
            "Symmetric Profile is not dimensioned as 50 mm plus 50 mm");
        const auto free_draft=dialog->pending_value().first;
        require(free_draft.points.empty()&&free_draft.segments.empty()&&
                free_draft.arcs.empty()&&free_draft.dimensions.empty()&&
                free_draft.constraints.empty(),
            "Free Profile unexpectedly pre-created Sketch geometry");
        dialog->findChild<QPushButton*>("sketchOpenButton")->click();flush();
        QEventLoop empty_view_settle;
        QTimer::singleShot(950,&empty_view_settle,&QEventLoop::quit);
        empty_view_settle.exec();flush();
        const double dpi=view->physicalDpiY()>=50&&view->physicalDpiY()<=400
            ?view->physicalDpiY():96.;
        const double physical_scale=view->height()*25.4/(2.*dpi);
        require(std::abs(view->camera_state()[4]-physical_scale)<.05,
            "Empty Profile Sketcher did not start at monitor physical scale");
        window.findChild<QAction*>("finishSketchAction")->trigger();flush();
        require(dialog->isVisible(),
            "Empty Profile did not return from Sketcher");
        auto [driver,placement]=dialog->pending_value();
        static_cast<void>(placement);
        require(driver.points.empty()&&driver.segments.empty()&&
                driver.arcs.empty()&&driver.dimensions.empty()&&
                driver.constraints.empty(),
            "Entering an empty Profile Sketcher created geometry");
        static_cast<void>(driver.add_segment(0,0,20,0));
        static_cast<void>(driver.add_arc(20,5,20,0,25,5));
        static_cast<void>(driver.add_segment(25,5,25,25));
        dialog->set_pending_sketch(std::move(driver));flush();
        require(!view->transient_edges().empty(),
            "Sheet Profile Sketch return produced no cyan feature wire");
        material->setCurrentIndex(2);flush();
        require(!view->transient_edges().empty(),"Centered Profile lost its preview");
        dialog->findChild<QDialogButtonBox*>()->button(
            QDialogButtonBox::Ok)->click();flush();
        require(!window.findChild<QDialog*>("sheetProfilePropertiesDialog"),
            "Sheet Profile OK did not close Properties");
        window.findChild<QAction*>("saveDocumentAction")->trigger();flush();

        auto saved=document::PartDocument::load(path);
        const auto parent_feature=std::ranges::find(saved.history,
            document::FeatureKind::SheetProfile,
            &document::HistoryContainer::feature_kind);
        require(parent_feature!=saved.history.end()&&
            parent_feature->sheet_profile.material_side==0&&
            !parent_feature->sheet_profile.thickness_override&&
            std::abs(parent_feature->sheet_profile.thickness-2.5)<1e-9,
            "Sheet Profile creation lost inherited thickness");
        std::vector<std::string> children;
        for(const auto& feature:saved.history)
            if(feature.sheet_profile_binding.parent_id==parent_feature->id)
                children.push_back(feature.id);
        require(children.size()==3,
            "Sheet Profile UI did not create Flat/Bend/Flat native children");
        kernel::OcctKernel kernel;
        const auto calculated=kernel.evaluate_history(saved.kernel_operations());
        require(!calculated.empty()&&
            calculated.back().calculation_errors.empty(),
            "Sheet Profile GUI OK did not calculate its generated features");
        const auto calculated_body=calculated.back().body_outputs.find(body);
        require(calculated_body!=calculated.back().body_outputs.end()&&
            !calculated_body->second->kernel_shape.empty()&&
            calculated_body->second->volume>0,
            "Sheet Profile GUI OK produced no visible solid Body");

        auto* tree=window.findChild<QTreeWidget*>("documentTree");
        QTreeWidgetItem* profile_row{};
        std::map<std::string,QTreeWidgetItem*> child_rows;
        for(QTreeWidgetItemIterator row(tree);*row;++row) {
            const auto id=(*row)->data(0,Qt::UserRole).toString().toStdString();
            if(id==parent_feature->id)profile_row=*row;
            if(std::ranges::find(children,id)!=children.end())child_rows[id]=*row;
        }
        require(profile_row&&child_rows.size()==children.size()&&
            std::ranges::all_of(children,[&](const auto& id) {
                return child_rows.at(id)->parent()==profile_row;
            }),"Generated Sheet Profile children are not grouped below Profile");

        const auto selection_calls=kernel::body_calculation_count.load();
        const auto selection_revision=window.execute_console_command("documents").data;
        // In the model a free Profile is one authored item.  A click on any
        // calculated Flat/Bend selects the parent and a double-click inspects
        // the route instead of exposing the child's derived XYZ/RX/RY/RZ.
        view->fit_all();flush();
        std::optional<QPointF> child_hit;
        for(int y=4;y<view->height()&&!child_hit;y+=4)
            for(int x=4;x<view->width()&&!child_hit;x+=4) {
                const auto candidates=view->selection_candidates_at(
                    QPointF(x,y));
                if(std::ranges::any_of(candidates,[&](const auto& candidate) {
                        return candidate.kind==viewer::CandidateKind::Container&&
                            std::ranges::find(children,candidate.owner_id)!=
                                children.end();
                    }))child_hit=QPointF(x,y);
            }
        require(child_hit.has_value(),
            "Free Profile has no selectable calculated segment in View");
        const auto send_mouse=[&](QEvent::Type type,Qt::MouseButton button,
                Qt::MouseButtons buttons) {
            QMouseEvent event(type,*child_hit,
                QPointF(view->mapToGlobal(child_hit->toPoint())),button,buttons,
                Qt::NoModifier);
            QApplication::sendEvent(view,&event);flush();
        };
        send_mouse(QEvent::MouseMove,Qt::NoButton,Qt::NoButton);
        require(view->offered_candidate()&&view->offered_candidate()->owner_id==parent_feature->id,
            "Profile hover did not offer the whole group first");
        static_cast<void>(view->grabFramebuffer());
        require(view->property("gpuSourceWireVertexCount").toULongLong()>0,
            "Whole Profile hover has no authored preview wire");
        send_mouse(QEvent::MouseButtonPress,Qt::LeftButton,Qt::LeftButton);
        send_mouse(QEvent::MouseButtonRelease,Qt::LeftButton,Qt::NoButton);
        require(tree->currentItem()&&
                tree->currentItem()->data(0,Qt::UserRole).toString().toStdString()==
                    parent_feature->id,
            "Clicking a free Profile segment did not select the parent Profile");
        send_mouse(QEvent::MouseButtonDblClick,Qt::LeftButton,Qt::LeftButton);
        require(std::ranges::any_of(view->mesh().edges,[&](const auto& edge) {
                return edge.reference.owner_id==parent_feature->sheet_profile.sketch_id&&edge.overlay;
            }),"Profile double-click did not reveal the driver Sketch");
        require(std::ranges::none_of(view->mesh().dimensions,
                [&](const auto& dimension) {
                    return (dimension.reference.owner_id==parent_feature->id||
                            std::ranges::find(children,
                                dimension.reference.owner_id)!=children.end())&&
                        dimension.reference.semantic_key.starts_with(
                            "parameter:placement:");
                }),
            "Free Profile double-click exposed a generated placement angle");
        send_mouse(QEvent::MouseButtonPress,Qt::MiddleButton,Qt::MiddleButton);
        send_mouse(QEvent::MouseButtonRelease,Qt::MiddleButton,Qt::NoButton);

        profile_row=nullptr;
        QTreeWidgetItem* free_child_row{};
        for(QTreeWidgetItemIterator row(tree);*row;++row)
            if(const auto id=(*row)->data(0,Qt::UserRole).toString().toStdString();
                    id==parent_feature->id)profile_row=*row;
            else if(id==children.front())free_child_row=*row;
        require(profile_row&&free_child_row,
            "Profile row disappeared after model double-click inspection");
        tree->setCurrentItem(free_child_row);
        tree->itemDoubleClicked(free_child_row,0);flush();
        require(tree->currentItem()&&
                tree->currentItem()->data(0,Qt::UserRole).toString().toStdString()==
                    children.front()&&
                std::ranges::none_of(view->mesh().dimensions,
                [&](const auto& dimension) {
                    return std::ranges::find(children,
                                dimension.reference.owner_id)!=children.end()&&
                        dimension.reference.semantic_key.starts_with(
                            "parameter:placement:");
                }),
            "Tree double-click did not inspect the selected Profile child");
        require(kernel::body_calculation_count.load()==selection_calls&&
                window.execute_console_command("documents").data==selection_revision,
            "Profile selection or inspection calculated material or changed document revision");
        send_mouse(QEvent::MouseButtonPress,Qt::MiddleButton,Qt::MiddleButton);
        send_mouse(QEvent::MouseButtonRelease,Qt::MiddleButton,Qt::NoButton);
        profile_row=nullptr;
        for(QTreeWidgetItemIterator row(tree);*row;++row)
            if((*row)->data(0,Qt::UserRole).toString().toStdString()==
                    parent_feature->id) {
                profile_row=*row;break;
            }
        require(profile_row,
            "Profile row disappeared after Tree double-click inspection");

        window.show_tree_item_properties(profile_row);flush();
        dialog=dynamic_cast<app::SketchPropertiesDialog*>(
            window.findChild<QDialog*>("sheetProfilePropertiesDialog"));
        require(dialog&&dialog->isVisible(),
            "Saved Sheet Profile Properties did not reopen");
        material=dialog->findChild<QComboBox*>("sheetProfileDirection");
        require(material&&material->isVisible()&&material->currentIndex()==2,
            "Profile thickness symmetry did not reopen");
        dialog->reject();flush();
        profile_row=nullptr;
        for(QTreeWidgetItemIterator row(tree);*row;++row)
            if((*row)->data(0,Qt::UserRole).toString().toStdString()==
                    parent_feature->id) {
                profile_row=*row;break;
            }
        require(profile_row,"Sheet Profile row disappeared after Cancel");

        // The Edit action exposes only the shared two-side extent controls.
        // Ordinary Bend/Flat Properties remain unavailable while bound.
        for(const auto& child_id:{children.front(),children.at(1)}) {
            const auto* source=saved.find_container(child_id);
            const bool is_bend=source->feature_kind==document::FeatureKind::Bend;
            const auto open_extent=[&] {
                QTreeWidgetItem* child_row{};
                for(QTreeWidgetItemIterator row(tree);*row;++row)
                    if((*row)->data(0,Qt::UserRole).toString().toStdString()==child_id) {
                        child_row=*row;break;
                    }
                require(child_row,"Profile child Edit row is missing");
                tree->setCurrentItem(child_row);tree->scrollToItem(child_row);flush();
                bool invoked{};
                QTimer::singleShot(0,&window,[&] {
                    auto* menu=window.findChild<QMenu*>("partHistoryMenu");
                    auto* action=menu?menu->findChild<QAction*>("editHistoryObject"):nullptr;
                    if(!action||!action->isEnabled()){if(menu)menu->close();return;}
                    invoked=true;menu->setActiveAction(action);
                    QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);
                    QApplication::sendEvent(menu,&enter);
                });
                tree->customContextMenuRequested(tree->visualItemRect(child_row).center());flush();
                require(invoked,"Profile child Edit action is unavailable");
                auto* edit=dynamic_cast<app::SketchPropertiesDialog*>(window.findChild<QDialog*>("sheetProfileChildEditDialog"));
                require(edit&&edit->isVisible()&&edit->windowType()==Qt::SubWindow,
                    "Profile child Edit did not reuse the internal extent window");
                require(edit->findChild<QDoubleSpinBox*>("featureSideValue0")->isVisible()&&
                    !edit->findChild<QLineEdit*>("sketchName")->isEnabled(),
                    "Profile child Edit exposes independent feature properties");
                return edit;
            };
            auto* edit=open_extent();
            auto* length=edit->findChild<QDoubleSpinBox*>("featureSideValue0");
            const auto target=length->value()+7.;length->setValue(target);flush();
            edit->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();
            window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
            require(!document::PartDocument::load(path).find_container(child_id)->sheet_profile_binding.width,
                "Cancelled child extent escaped into the document");
            edit=open_extent();edit->findChild<QDoubleSpinBox*>("featureSideValue0")->setValue(target);flush();
            edit->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            if(auto* failed=window.findChild<QDialog*>("sheetProfileChildEditDialog"))
                throw std::runtime_error("Child extent did not commit: "+failed->findChild<QLabel*>("sketchPropertiesError")->text().toStdString());
            window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
            auto changed=document::PartDocument::load(path);
            const auto own=changed.find_container(child_id)->sheet_profile_binding.width;
            require(own&&std::abs(own->sides[0].length-target)<1e-8,"Child extent was not saved");
            for(const auto& sibling:children)if(sibling!=child_id)
                require(!changed.find_container(sibling)->sheet_profile_binding.width,"Child extent modified a sibling");
            const auto no_op_revision=window.execute_console_command("documents").data;
            const auto no_op_calls=kernel::body_calculation_count.load();
            edit=open_extent();
            edit->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            if(window.execute_console_command("documents").data!=no_op_revision||kernel::body_calculation_count.load()!=no_op_calls)
                std::cerr<<"Child no-op: revision="<<(window.execute_console_command("documents").data==no_op_revision)
                    <<" calculations="<<(kernel::body_calculation_count.load()-no_op_calls)<<'\n';
            require(!window.findChild<QDialog*>("sheetProfileChildEditDialog")&&
                    window.execute_console_command("documents").data==no_op_revision&&
                    kernel::body_calculation_count.load()==no_op_calls,
                "Unchanged child extent calculated material or created a transaction");
            window.findChild<QAction*>("undoAction")->trigger();flush();
            window.findChild<QAction*>("redoAction")->trigger();flush();
            window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
            require(document::PartDocument::load(path).find_container(child_id)->sheet_profile_binding.width==own,
                "Child extent changed after Undo/Redo");
            window.findChild<QAction*>("undoAction")->trigger();flush();
        }

        // Every non-master generated Bend exposes only its existing end
        // profile corrections. The parent route continues to own radius,
        // angle, placement and material values.
        const auto generated_bend=std::ranges::find_if(saved.history,
            [&](const auto& feature) {
                return feature.sheet_profile_binding.parent_id==
                        parent_feature->id&&
                    feature.feature_kind==document::FeatureKind::Bend;
            });
        require(generated_bend!=saved.history.end(),
            "Free Profile has no generated Bend for correction editing");
        QTreeWidgetItem* bend_row{};
        for(QTreeWidgetItemIterator row(tree);*row;++row)
            if((*row)->data(0,Qt::UserRole).toString().toStdString()==
                    generated_bend->id) {
                bend_row=*row;break;
            }
        require(bend_row,
            "Generated Profile Bend is missing from the Tree");
        window.show_tree_item_properties(bend_row);flush();
        require(!window.findChild<QDialog*>("bendPropertiesDialog"),"Bound Bend opened independent Properties");
        tree->setCurrentItem(bend_row);tree->itemDoubleClicked(bend_row,0);flush();
        const auto generated_end=sketcher::Sketch::from_serialized(generated_bend->bend.auxiliary_sketches[1]);
        edit_shown_value(generated_end.id,"dimension:"+generated_end.id+":difference:first",3);
        window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
        const auto corrected_free=document::PartDocument::load(path);
        const auto* corrected_bend=corrected_free.find_container(
            generated_bend->id);
        require(corrected_bend&&
                std::abs(document::bend_profile_extensions(
                    *corrected_bend)[0]-3)<1e-8,
            "Generated Profile Bend correction did not commit");
        window.findChild<QAction*>("undoAction")->trigger();flush();
        window.findChild<QAction*>("redoAction")->trigger();flush();
        window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
        const auto corrected_after_redo=document::PartDocument::load(path);
        const auto* corrected_bend_after_redo=
            corrected_after_redo.find_container(generated_bend->id);
        require(corrected_bend_after_redo&&
                std::abs(document::bend_profile_extensions(
                    *corrected_bend_after_redo)[0]-3)<1e-8,
            "Generated Profile Bend correction changed after Undo/Redo");

        profile_row=nullptr;
        for(QTreeWidgetItemIterator row(tree);*row;++row)
            if((*row)->data(0,Qt::UserRole).toString().toStdString()==
                    parent_feature->id) {
                profile_row=*row;break;
            }
        require(profile_row,
            "Sheet Profile row disappeared after Bend correction Undo/Redo");

        bool exploded{};
        QTimer::singleShot(0,&window,[&] {
            auto* menu=window.findChild<QMenu*>("partHistoryMenu");
            auto* explode=menu?menu->findChild<QAction*>(
                "explodeSheetProfileAction"):nullptr;
            if(!explode||!explode->isEnabled())return;
            exploded=true;menu->setActiveAction(explode);
            QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);
            QApplication::sendEvent(menu,&enter);
        });
        tree->customContextMenuRequested(
            tree->visualItemRect(profile_row).center());flush();
        require(exploded,"Explode Profile context action is unavailable");
        window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
        auto decomposed=document::PartDocument::load(path);
        require(!decomposed.find_container(parent_feature->id)&&
            std::ranges::all_of(children,[&](const auto& id) {
                const auto* child=decomposed.find_container(id);
                return child&&child->sheet_profile_binding.parent_id.empty();
            }),"Explode Profile did not retain independent native children");
        const auto decomposed_result=kernel.evaluate_history(
            decomposed.kernel_operations());
        require(!decomposed_result.empty()&&
                decomposed_result.back().calculation_errors.empty()&&
                decomposed_result.back().body_outputs.contains(body)&&
                decomposed_result.back().body_outputs.at(body)->volume>0,
            "Exploded Profile children no longer calculate a solid Body");
        window.findChild<QAction*>("undoAction")->trigger();flush();
        window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
        auto restored=document::PartDocument::load(path);
        require(restored.find_container(parent_feature->id)&&
            std::ranges::all_of(children,[&](const auto& id) {
                const auto* child=restored.find_container(id);
                return child&&child->sheet_profile_binding.parent_id==
                    parent_feature->id;
            }),"Undo did not restore the complete Sheet Profile group");
        window.findChild<QAction*>("redoAction")->trigger();flush();
        window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
        decomposed=document::PartDocument::load(path);
        require(!decomposed.find_container(parent_feature->id)&&
            std::ranges::all_of(children,[&](const auto& id) {
                const auto* child=decomposed.find_container(id);
                return child&&child->sheet_profile_binding.parent_id.empty();
            }),"Redo did not decompose the same Sheet Profile group");

        auto attached_part=document::PartDocument::create_default();
        document::BodyHistoryGraph attached_graph;
        const auto attached_body=attached_graph.create_body("Attached Profile body");
        attached_part.set_body_history(std::move(attached_graph));
        document::set_sheet_metal_defaults(attached_part,{2.5,.42});
        auto stock=document::PartDocument::create_sketch_container();
        stock.feature_kind=document::FeatureKind::Flat;
        stock.flat.thickness=2.5;stock.flat.thickness_override=true;
        auto stock_outline=sketcher::Sketch::create_default();
        stock_outline.owner_container_id=stock.id;
        stock.flat.sketch_id=stock_outline.id;
        const auto stock_edges=stock_outline.add_rectangle(0,0,60,40);
        auto stock_width=stock_outline.create_segment_dimension(
            stock_edges[0],sketcher::DimensionKind::DistanceX);
        stock_width.id=stock_outline.id+":source-width";
        stock_width.placement=std::array{30.,-10.};
        stock_outline.apply_dimension(std::move(stock_width));
        auto stock_height=stock_outline.create_segment_dimension(
            stock_edges[1],sketcher::DimensionKind::DistanceY);
        stock_height.id=stock_outline.id+":source-height";
        stock_height.placement=std::array{70.,20.};
        stock_outline.apply_dimension(std::move(stock_height));
        attached_part.insert_history_entry(
            document::PartHistoryKind::Feature,stock.id);
        attached_part.history.push_back(stock);
        attached_part.sketches.push_back(stock_outline);
        auto attached_results=workspace::calculate_part_with_resolved_references(
            kernel,attached_part);
        require(!attached_results.empty()&&
            attached_results.back().calculation_errors.empty(),
            "Attached Profile UI source Flat did not calculate");
        const auto& attached_edges=
            attached_results.back().mesh.original_references.edges;
        auto attached_edge=attached_edges.end();
        for(auto edge=attached_edges.begin();edge!=attached_edges.end();++edge)
            try {
                const auto refs=document::bend_sheet_references(*edge);
                if(document::bend_attachment_profile_direction(refs,
                        attached_results.back().mesh.original_references)) {
                    attached_edge=edge;break;
                }
            } catch(const std::exception&) {}
        require(attached_edge!=attached_edges.end(),
            "Attached Profile UI source has no valid boundary edge");
        const auto attached_path=directory/"attached-sheet-profile-ui.prtz";
        attached_part.save(attached_path,attached_results);
        require(window.open_document_path(
                QString::fromStdWString(attached_path.wstring())),
            "Attached Profile UI fixture did not open");
        flush();
        require(activate_test_body(application,window,attached_body),
            "Attached Profile Body could not activate");
        sheet_mode=window.findChild<QAction*>("applicationModeAction2");
        require(sheet_mode,"Sheet Metal mode disappeared");
        sheet_mode->trigger();flush();
        action=window.findChild<QAction*>("sheetProfileAction");
        require(action&&action->isEnabled(),
            "Attached Profile action is unavailable");
        action->trigger();flush();
        dialog=dynamic_cast<app::SketchPropertiesDialog*>(
            window.findChild<QDialog*>("sheetProfilePropertiesDialog"));
        require(dialog,"Attached Profile Properties did not open");
        const auto unattached_draft=dialog->pending_value().first;
        const int unattached_height=dialog->height();
        const auto unattached_position=dialog->pos();
        require(unattached_draft.points.empty()&&
                unattached_draft.segments.empty()&&
                unattached_draft.arcs.empty(),
            "Profile created geometry before an attachment edge was selected");
        auto* reference_table=dialog->findChild<QTableWidget*>(
            "sketchReferenceTable");
        require(reference_table,"Attached Profile lost shared reference entry");
        reference_table->cellClicked(0,1);flush();
        view->fit_all();flush();
        std::optional<QPointF> edge_hit;
        for(int y=4;y<view->height()&&!edge_hit;y+=4)
            for(int x=4;x<view->width();x+=4) {
                const auto candidates=view->selection_candidates_at(
                    QPointF(x,y));
                if(!std::ranges::any_of(candidates,[](const auto& candidate) {
                        return candidate.kind==viewer::CandidateKind::Edge;
                    }))continue;
                const QPointF position(x,y);
                QMouseEvent move(QEvent::MouseMove,position,
                    QPointF(view->mapToGlobal(position.toPoint())),Qt::NoButton,
                    Qt::NoButton,Qt::NoModifier);
                QApplication::sendEvent(view,&move);flush();
                const auto hovered=view->hovered_candidate();
                if(!hovered||hovered->kind!=viewer::CandidateKind::Edge)
                    continue;
                const auto offered_edge=std::ranges::find_if(
                    view->mesh().original_references.edges,
                    [&](const auto& edge) {
                        return edge.reference.owner_id==hovered->owner_id&&
                            edge.reference.semantic_key==hovered->semantic_key&&
                            edge.reference.instance_path==hovered->instance_path;
                    });
                if(offered_edge==view->mesh().original_references.edges.end()||
                        kernel::sheet_edge_role(*offered_edge)!=
                            kernel::SheetEdgeRole::Boundary)
                    continue;
                try {
                    const auto refs=document::bend_sheet_references(*offered_edge);
                    if(document::bend_attachment_profile_direction(refs,
                            view->mesh().original_references)) {
                        edge_hit=position;break;
                    }
                } catch(const std::exception&) {}
            }
        require(edge_hit.has_value(),
            "Attached Profile source edge is absent from the real 3D picker");
        for(const auto type:{QEvent::MouseMove,QEvent::MouseButtonPress,
                QEvent::MouseButtonRelease}) {
            const auto button=type==QEvent::MouseMove?
                Qt::NoButton:Qt::LeftButton;
            QMouseEvent event(type,*edge_hit,
                QPointF(view->mapToGlobal(edge_hit->toPoint())),button,
                type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,
                Qt::NoModifier);
            QApplication::sendEvent(view,&event);flush();
        }
        flush();
        const auto attached_draft=dialog->pending_value();
        require(!dialog->findChild<QWidget*>(
                    "sheetProfileWidthPanel")->isVisible()&&
                view->extent_manipulators().empty(),
            "Edge-attached Profile still exposes a free-width control or manipulator");
        const auto radius_id=attached_draft.first.id+":profile:radius";
        const auto length_id=attached_draft.first.id+":profile:length";
        const auto angle_id=attached_draft.first.id+":profile:angle";
        const auto draft_radius=std::ranges::find(
            attached_draft.first.dimensions,radius_id,
            &sketcher::SketchDimension::id);
        const auto draft_length=std::ranges::find(
            attached_draft.first.dimensions,length_id,
            &sketcher::SketchDimension::id);
        const auto draft_angle=std::ranges::find(
            attached_draft.first.dimensions,angle_id,
            &sketcher::SketchDimension::id);
        require(draft_radius!=attached_draft.first.dimensions.end()&&
                draft_length!=attached_draft.first.dimensions.end()&&
                draft_angle!=attached_draft.first.dimensions.end()&&
                draft_radius->kind==sketcher::DimensionKind::Radius&&
                draft_length->kind==sketcher::DimensionKind::Distance&&
                draft_angle->kind==sketcher::DimensionKind::AngleThreePoint&&
                std::abs(draft_radius->value-5.)<1e-8&&
                std::abs(draft_length->value-40.)<1e-8&&
                std::abs(draft_angle->value-90.)<1e-8,
            "Attached Profile UI did not preserve its R, angle and line length");
        auto* attached_edit=dialog->findChild<QPushButton*>("sketchOpenButton");
        require(attached_edit&&attached_edit->isVisible()&&attached_edit->isEnabled(),
            "Attached Profile hides its Sketch editor");
        auto* attached_plane=dialog->findChild<QWidget*>("sketchPlaneSelector");
        require(attached_plane&&attached_plane->isVisible()&&
                attached_edit->parentWidget()==attached_plane&&
                !dialog->findChild<QTableWidget*>("sketchPlaneView")->isEnabled(),
            "Attached Profile moved Sketch or hid its disabled work-plane row");
        for(const auto* name:{"sketchPlaneChoiceXY","sketchPlaneChoiceXZ","sketchPlaneChoiceYZ"})
            require(dialog->findChild<QToolButton*>(name)->isVisible()&&
                    !dialog->findChild<QToolButton*>(name)->isEnabled(),
                "Attached Profile plane presets must stay visible and disabled");
        require(!dialog->findChild<QWidget*>("sheetProfileWidthScroll")->isVisible()&&
                dialog->height()<unattached_height&&dialog->pos()==unattached_position,
            "Attached Profile did not compact its height in place");
        for(const auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
            const QPointF at=attached_edit->rect().center();
            QMouseEvent event(type,at,QPointF(attached_edit->mapToGlobal(at.toPoint())),
                Qt::LeftButton,type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
            QApplication::sendEvent(attached_edit,&event);flush();
        }
        require(!dialog->isVisible(),
            "Attached Profile did not enter Sketcher");
        QEventLoop settle;
        QTimer::singleShot(950,&settle,&QEventLoop::quit);settle.exec();
        const auto attached_start=std::ranges::find_if(
            attached_draft.first.constraints,[](const auto& constraint) {
                return !constraint.suppressed&&
                    constraint.kind==sketcher::ConstraintKind::PointReference&&
                    constraint.second_point_id=="sketch_origin";
            });
        require(attached_start!=attached_draft.first.constraints.end(),
            "Attached Profile start is not bound to the Sketch origin");
        const auto route=document::sheet_profile_route(attached_draft.first,
            attached_start->first_point_id);
        const auto route_end=route.end_point_id;
        const auto owned_arc_count=[&] {
            return std::ranges::count_if(view->mesh().edges,
                [&](const auto& edge) {
                    return edge.reference.owner_id==attached_draft.first.id&&
                        edge.reference.semantic_key.starts_with("arc:");
                });
        };
        const auto tangent_count=[&] {
            return std::ranges::count_if(view->mesh().constraint_markers,
                [](const auto& marker){return marker.label=="T";});
        };
        const auto initial_arcs=owned_arc_count();
        const auto initial_tangencies=tangent_count();
        auto* polyline=window.findChild<QAction*>("sketchPolylineAction");
        require(polyline&&polyline->isEnabled(),
            "Attached Profile cannot start a Polyline continuation");
        polyline->trigger();flush();
        std::optional<QPointF> route_end_hit;
        for(int y=2;y<view->height()&&!route_end_hit;y+=3)
            for(int x=2;x<view->width();x+=3) {
                const auto candidates=view->selection_candidates_at({
                    static_cast<qreal>(x),static_cast<qreal>(y)});
                if(std::ranges::any_of(candidates,[&](const auto& candidate) {
                        return candidate.kind==viewer::CandidateKind::SketchPoint&&
                            candidate.owner_id==attached_draft.first.id&&
                            candidate.semantic_key=="point:"+route_end;
                    })) {
                    route_end_hit=QPointF(x,y);break;
                }
            }
        require(route_end_hit.has_value(),
            "Attached Profile final endpoint is absent from the Sketch picker");
        const auto mouse=[&](QPointF position,QEvent::Type type,
                Qt::MouseButton button) {
            QMouseEvent event(type,position,
                QPointF(view->mapToGlobal(position.toPoint())),button,
                type==QEvent::MouseButtonPress?button:Qt::NoButton,
                Qt::NoModifier);
            QApplication::sendEvent(view,&event);flush();
        };
        const auto click=[&](QPointF position,Qt::MouseButton button) {
            mouse(position,QEvent::MouseMove,Qt::NoButton);
            mouse(position,QEvent::MouseButtonPress,button);
            mouse(position,QEvent::MouseButtonRelease,button);
        };
        mouse(*route_end_hit,QEvent::MouseMove,Qt::NoButton);
        const auto endpoint_offers=view->selection_candidates_at(*route_end_hit);
        const auto endpoint_offered=[&] {
            const auto offered=view->hovered_candidate();
            return offered&&offered->kind==viewer::CandidateKind::SketchPoint&&
                offered->owner_id==attached_draft.first.id&&
                offered->semantic_key=="point:"+route_end;
        };
        for(std::size_t cycle=0;cycle<endpoint_offers.size()&&
                !endpoint_offered();++cycle)
            click(*route_end_hit,Qt::RightButton);
        require(endpoint_offered(),
            "Attached Profile final endpoint cannot be activated in the Sketch picker");
        click(*route_end_hit,Qt::LeftButton);
        QPointF extension_end=*route_end_hit+QPointF(90,-70);
        if(!view->rect().adjusted(10,10,-10,-10).contains(
                extension_end.toPoint()))
            extension_end=*route_end_hit-QPointF(90,-70);
        std::optional<QPointF> clear_toggle;
        for(int y=10;y<view->height()-10&&!clear_toggle;y+=17)
            for(int x=10;x<view->width()-10;x+=17) {
                const QPointF point(x,y);
                if(QLineF(point,*route_end_hit).length()>40&&
                        view->selection_candidates_at(point).empty()) {
                    clear_toggle=point;break;
                }
            }
        require(clear_toggle.has_value(),
            "Attached Profile has no clear View position for the Polyline mode switch");
        click(*clear_toggle,Qt::RightButton);
        click(extension_end,Qt::LeftButton);
        QKeyEvent finish_polyline(QEvent::KeyPress,Qt::Key_Escape,
            Qt::NoModifier);
        QApplication::sendEvent(&window,&finish_polyline);flush();
        require(owned_arc_count()==initial_arcs+1&&
                tangent_count()==initial_tangencies+1,
            "Profile endpoint did not create a native tangent arc");
        window.findChild<QAction*>("undoAction")->trigger();flush();
        require(owned_arc_count()==initial_arcs,
            "Tangent Profile extension Undo failed");
        window.findChild<QAction*>("redoAction")->trigger();flush();
        require(owned_arc_count()==initial_arcs+1,
            "Tangent Profile extension Redo failed");
        window.findChild<QAction*>("undoAction")->trigger();flush();
        require(owned_arc_count()==initial_arcs,
            "Tangent Profile extension could not restore the original route");
        const auto edit_dimension=[&](const std::string& id,double value) {
            const auto& dimensions=view->mesh().dimensions;
            const auto shown=std::ranges::find_if(dimensions,
                [&](const auto& dimension) {
                    return dimension.reference.owner_id==
                            attached_draft.first.id&&
                        dimension.reference.semantic_key=="dimension:"+id;
                });
            require(shown!=dimensions.end(),
                "Attached Profile dimension is missing in Sketcher");
            viewer::ViewerCandidate candidate;
            candidate.kind=viewer::CandidateKind::Dimension;
            candidate.owner_id=shown->reference.owner_id;
            candidate.semantic_key=shown->reference.semantic_key;
            candidate.geometry_index=std::distance(dimensions.begin(),shown);
            const auto position=view->candidate_dimension_label_position(
                candidate);
            require(position.has_value(),
                "Attached Profile dimension label is missing");
            for(auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease,
                    QEvent::MouseButtonDblClick}) {
                QMouseEvent event(type,QPointF(*position),
                    QPointF(view->mapToGlobal(*position)),Qt::LeftButton,
                    type==QEvent::MouseButtonRelease?Qt::NoButton:
                        Qt::LeftButton,Qt::NoModifier);
                QApplication::sendEvent(view,&event);flush();
            }
            auto* editor=view->findChild<QLineEdit*>(
                "inlineDimensionValueEdit");
            require(editor,"Attached Profile mouse dimension editor did not open");
            editor->setText(QString::number(value));
            QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);
            QApplication::sendEvent(editor,&enter);flush();
            require(view->candidate_dimension_value(candidate)&&
                    std::abs(*view->candidate_dimension_value(candidate)-value)<
                        1e-8,
                "Attached Profile mouse dimension edit failed");
            window.findChild<QAction*>("undoAction")->trigger();flush();
            window.findChild<QAction*>("redoAction")->trigger();flush();
            require(view->candidate_dimension_value(candidate)&&
                    std::abs(*view->candidate_dimension_value(candidate)-value)<
                        1e-8,
                "Attached Profile dimension Undo/Redo failed");
        };
        edit_dimension(radius_id,7.5);
        edit_dimension(angle_id,75.);
        edit_dimension(length_id,55.);
        window.findChild<QAction*>("finishSketchAction")->trigger();flush();
        require(dialog->isVisible(),
            "Attached Profile did not return from Sketcher");
        const auto returned_draft=dialog->pending_value().first;
        const auto returned_radius=std::ranges::find(
            returned_draft.dimensions,radius_id,&sketcher::SketchDimension::id);
        const auto returned_angle=std::ranges::find(
            returned_draft.dimensions,angle_id,&sketcher::SketchDimension::id);
        const auto returned_length=std::ranges::find(
            returned_draft.dimensions,length_id,&sketcher::SketchDimension::id);
        require(returned_radius!=returned_draft.dimensions.end()&&
                returned_angle!=returned_draft.dimensions.end()&&
                returned_length!=returned_draft.dimensions.end()&&
                std::abs(returned_radius->value-7.5)<1e-8&&
                std::abs(returned_angle->value-75.)<1e-8&&
                std::abs(returned_length->value-55.)<1e-8,
            "Returning from attached Profile Sketcher shifted R, angle or length");
        const auto attached_created_preview=view->transient_edges();
        require(!attached_created_preview.empty(),
            "Attached Profile has no accepted creation preview");
        dialog->findChild<QDialogButtonBox*>()->button(
            QDialogButtonBox::Ok)->click();flush();
        require(!window.findChild<QDialog*>("sheetProfilePropertiesDialog"),
            "Attached Profile OK did not close Properties");
        window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
        const auto attached_saved=document::PartDocument::load(attached_path);
        const auto attached_parent=std::ranges::find(attached_saved.history,
            document::FeatureKind::SheetProfile,
            &document::HistoryContainer::feature_kind);
        require(attached_parent!=attached_saved.history.end(),
            "Attached Profile GUI did not persist its parent");
        const auto attached_route=std::ranges::find(attached_saved.sketches,
            attached_parent->sheet_profile.sketch_id,&sketcher::Sketch::id);
        const auto* attached_master=attached_saved.find_container(
            attached_parent->sheet_profile.master_feature_id);
        require(attached_route!=attached_saved.sketches.end()&&
                attached_master&&
                attached_master->feature_kind==document::FeatureKind::Bend&&
                attached_master->bend.sheet_attachment&&
                std::abs(attached_master->bend.radius-5.)<1e-8&&
                std::abs(attached_master->bend.angle_degrees-75.)<1e-8,
            "Attached Profile GUI did not persist its real attached Bend");
        const auto saved_radius=std::ranges::find(attached_route->dimensions,
            radius_id,&sketcher::SketchDimension::id);
        const auto saved_length=std::ranges::find(attached_route->dimensions,
            length_id,&sketcher::SketchDimension::id);
        const auto saved_angle=std::ranges::find(attached_route->dimensions,
            angle_id,&sketcher::SketchDimension::id);
        require(saved_radius!=attached_route->dimensions.end()&&
                saved_length!=attached_route->dimensions.end()&&
                saved_angle!=attached_route->dimensions.end()&&
                std::abs(saved_radius->value-7.5)<1e-8&&
                std::abs(saved_length->value-55.)<1e-8&&
                std::abs(saved_angle->value-75.)<1e-8,
            "Attached Profile GUI dimension edits did not persist");

        std::vector<kernel::ViewerEdge> attached_stored_preview;
        const auto attached_defaults=document::sheet_metal_defaults(
            attached_saved);
        for(const auto& child:attached_saved.history) {
            if(child.sheet_profile_binding.parent_id!=attached_parent->id)
                continue;
            const auto& child_sketch_id=child.feature_kind==
                    document::FeatureKind::Bend
                ?child.bend.sketch_id:child.flat.sketch_id;
            const auto child_sketch=std::ranges::find(
                attached_saved.sketches,child_sketch_id,&sketcher::Sketch::id);
            require(child_sketch!=attached_saved.sketches.end(),
                "Saved attached Profile child lost its Sketch");
            auto child_preview=child.feature_kind==document::FeatureKind::Bend
                ?document::bend_preview(child,*child_sketch,attached_defaults)
                :document::flat_preview(child,*child_sketch,attached_defaults);
            attached_stored_preview.insert(attached_stored_preview.end(),
                std::make_move_iterator(child_preview.edges.begin()),
                std::make_move_iterator(child_preview.edges.end()));
        }
        require(!attached_stored_preview.empty(),
            "Saved attached Profile has no authored Bend/Flat preview");

        // Reopening the parent Profile is an inspection until the user
        // changes a value. Its first preview must therefore be the same
        // authored route and Bend/Flat wire that was accepted on creation.
        // In particular, resolving an already attached route a second time
        // must not add the source Flat width to the Bend offset.
        const auto same_wire=[](const auto& first,const auto& second) {
            if(first.size()!=second.size())return false;
            for(std::size_t edge=0;edge<first.size();++edge) {
                if(first[edge].points.size()!=second[edge].points.size())
                    return false;
                for(std::size_t point=0;point<first[edge].points.size();
                        ++point) {
                    const auto a=first[edge].points[point];
                    const auto b=second[edge].points[point];
                    if(std::hypot(std::hypot(a.x-b.x,a.y-b.y),a.z-b.z)>
                            1e-8)
                        return false;
                }
            }
            return true;
        };
        QTreeWidgetItem* attached_parent_row{};
        for(QTreeWidgetItemIterator row(tree);*row;++row)
            if((*row)->data(0,Qt::UserRole).toString().toStdString()==
                    attached_parent->id) {
                attached_parent_row=*row;break;
            }
        require(attached_parent_row,
            "Attached Profile parent is missing before Properties reopen");
        window.show_tree_item_properties(attached_parent_row);flush();
        dialog=dynamic_cast<app::SketchPropertiesDialog*>(
            window.findChild<QDialog*>("sheetProfilePropertiesDialog"));
        require(dialog&&dialog->isVisible(),
            "Attached Profile parent Properties did not reopen");
        const auto reopened_pending=dialog->pending_value();
        require(reopened_pending.first.serialized()==attached_route->serialized(),
            "Opening attached Profile Properties changed its route or frame");
        require(same_wire(view->transient_edges(),attached_stored_preview),
            "Opening attached Profile Properties shifted its Bend/Flat preview");
        dialog->reject();flush();
        window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
        require(document::PartDocument::load(attached_path).serialized()==
                attached_saved.serialized(),
            "Cancelling reopened attached Profile Properties changed the document");

        attached_parent_row=nullptr;
        for(QTreeWidgetItemIterator row(tree);*row;++row)
            if((*row)->data(0,Qt::UserRole).toString().toStdString()==
                    attached_parent->id) {
                attached_parent_row=*row;break;
            }
        require(attached_parent_row,
            "Attached Profile parent disappeared after reopen Cancel");
        window.show_tree_item_properties(attached_parent_row);flush();
        dialog=dynamic_cast<app::SketchPropertiesDialog*>(
            window.findChild<QDialog*>("sheetProfilePropertiesDialog"));
        require(dialog,"Attached Profile parent did not reopen for no-op OK");
        dialog->findChild<QDialogButtonBox*>()->button(
            QDialogButtonBox::Ok)->click();flush();
        window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
        require(document::PartDocument::load(attached_path).serialized()==
                attached_saved.serialized(),
            "Unchanged attached Profile Properties committed a shifted definition");

        // Exercise the user's actual edit path through source Flat Properties.
        // A thickness change moves the attached Bend end; the generated Flat
        // must consume the new end frame instead of retaining the old route.
        QTreeWidgetItem* stock_row{};
        for(QTreeWidgetItemIterator row(tree);*row;++row)
            if((*row)->data(0,Qt::UserRole).toString().toStdString()==
                    stock.id) {
                stock_row=*row;break;
            }
        require(stock_row,"Attached Profile source Flat is missing from Tree");
        window.show_tree_item_properties(stock_row);flush();
        auto* stock_dialog=dynamic_cast<app::SketchPropertiesDialog*>(
            window.findChild<QDialog*>("flatPropertiesDialog"));
        auto* stock_thickness=stock_dialog?
            stock_dialog->findChild<QDoubleSpinBox*>("flatThickness"):nullptr;
        require(stock_dialog&&stock_thickness,
            "Attached Profile source Flat Properties did not open");
        stock_thickness->setValue(4);flush();
        stock_dialog->findChild<QDialogButtonBox*>()->button(
            QDialogButtonBox::Ok)->click();flush();
        window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
        const auto source_edited=document::PartDocument::load(attached_path);
        const auto source_edited_parent=std::ranges::find(source_edited.history,
            attached_parent->id,&document::HistoryContainer::id);
        require(source_edited_parent!=source_edited.history.end()&&
                std::abs(source_edited_parent->sheet_profile.thickness-4)<1e-8,
            "Source Flat thickness did not reach the attached Profile");
        const auto source_edited_driver=std::ranges::find(
            source_edited.sketches,source_edited_parent->sheet_profile.sketch_id,
            &sketcher::Sketch::id);
        require(source_edited_driver!=source_edited.sketches.end(),
            "Source Flat thickness change lost the Profile route");
        const auto source_edited_route=document::sheet_profile_route(
            *source_edited_driver,
            source_edited_parent->sheet_profile.start_point_id);
        const auto* source_edited_master=source_edited.find_container(
            source_edited_parent->sheet_profile.master_feature_id);
        const auto source_edited_flat=std::ranges::find_if(
            source_edited.history,[&](const auto& feature) {
                return feature.sheet_profile_binding.parent_id==
                        source_edited_parent->id&&
                    feature.sheet_profile_binding.curve_id==
                        source_edited_route.spans.back().curve_id;
            });
        require(source_edited_master&&
                source_edited_flat!=source_edited.history.end()&&
                std::abs(source_edited_master->bend.thickness-4)<1e-8&&
                std::abs(source_edited_flat->flat.thickness-4)<1e-8,
            "Source Flat thickness updated the Profile Bend but not its following Flat");
        const auto source_edited_flat_sketch=std::ranges::find(
            source_edited.sketches,source_edited_flat->flat.sketch_id,
            &sketcher::Sketch::id);
        const auto source_edited_bend_end=sketcher::Sketch::from_serialized(
            source_edited_master->bend.auxiliary_sketches[1]);
        const auto frame_distance=[](kernel::Vec3 a,kernel::Vec3 b) {
            return std::hypot(std::hypot(a.x-b.x,a.y-b.y),a.z-b.z);
        };
        const auto frame_dot=[](kernel::Vec3 a,kernel::Vec3 b) {
            return a.x*b.x+a.y*b.y+a.z*b.z;
        };
        require(source_edited_flat_sketch!=source_edited.sketches.end()&&
                frame_distance(source_edited_flat_sketch->resolved_origin,
                    source_edited_bend_end.resolved_origin)<1e-8&&
                frame_dot(source_edited_flat_sketch->resolved_x_axis,
                    source_edited_bend_end.resolved_x_axis)>1-1e-8&&
                frame_dot(source_edited_flat_sketch->resolved_y_axis,
                    source_edited_bend_end.resolved_normal)>1-1e-8&&
                frame_dot(source_edited_flat_sketch->resolved_normal,
                    source_edited_bend_end.resolved_y_axis)<-1+1e-8,
            "Source Flat thickness left the following Profile Flat on the old path");

        // The shared View cycle starts at the whole group and then exposes
        // its individual spans. The Tree retains the parent's full menu.
        view->set_standard_view(viewer::StandardView::Isometric);
        view->fit_all();flush();
        std::optional<QPointF> profile_context_hit;
        std::size_t detail_index{};
        for(int y=4;y<view->height()&&!profile_context_hit;y+=4)
            for(int x=4;x<view->width()&&!profile_context_hit;x+=4) {
                const auto candidates=view->selection_candidates_at(QPointF(x,y));
                if(candidates.empty()||candidates.front().owner_id!=source_edited_parent->id)continue;
                for(std::size_t i=1;i<candidates.size();++i)
                    if(candidates[i].owner_id==source_edited_flat->id) {
                        profile_context_hit=QPointF(x,y);detail_index=i;break;
                    }
            }
        if(!profile_context_hit) {
            window.grab().save(QString::fromStdWString((parent/"profile-selection-failure.png").wstring()));
            std::map<std::string,int> offered;
            for(int y=4;y<view->height();y+=12)for(int x=4;x<view->width();x+=12)
                for(const auto& candidate:view->selection_candidates_at(QPointF(x,y)))
                    ++offered[std::to_string(static_cast<int>(candidate.kind))+":"+candidate.owner_id];
            std::cerr<<"Profile parent="<<source_edited_parent->id<<" child="<<source_edited_flat->id<<" candidates:";
            for(const auto& [key,count]:offered)std::cerr<<' '<<key<<'='<<count;
            std::cerr<<'\n';
        }
        require(profile_context_hit.has_value(),"Profile whole-to-detail candidates missing");
        const auto send_profile_context_mouse=[&](QEvent::Type type,
                Qt::MouseButton button,Qt::MouseButtons buttons) {
            QMouseEvent event(type,*profile_context_hit,
                QPointF(view->mapToGlobal(profile_context_hit->toPoint())),
                button,buttons,Qt::NoModifier);
            QApplication::sendEvent(view,&event);flush();
        };
        send_profile_context_mouse(QEvent::MouseMove,Qt::NoButton,Qt::NoButton);
        require(view->offered_candidate()&&view->offered_candidate()->owner_id==source_edited_parent->id,
            "Profile hover did not start with the whole group");
        for(std::size_t i=0;i<detail_index;++i) {
            send_profile_context_mouse(QEvent::MouseButtonPress,Qt::RightButton,Qt::RightButton);
            send_profile_context_mouse(QEvent::MouseButtonRelease,Qt::RightButton,Qt::NoButton);
        }
        require(view->offered_candidate()&&view->offered_candidate()->owner_id==source_edited_flat->id,
            "Right-click did not reach the Profile Flat");
        send_profile_context_mouse(QEvent::MouseButtonPress,Qt::LeftButton,Qt::LeftButton);
        send_profile_context_mouse(QEvent::MouseButtonRelease,Qt::LeftButton,Qt::NoButton);
        if(!tree->currentItem()||tree->currentItem()->data(0,Qt::UserRole).toString().toStdString()!=source_edited_flat->id) {
            std::cerr<<"Profile detail expected="<<source_edited_flat->id<<" tree="
                <<(tree->currentItem()?tree->currentItem()->data(0,Qt::UserRole).toString().toStdString():"<none>")<<" candidates:";
            for(const auto& candidate:view->selection_candidates_at(*profile_context_hit))
                std::cerr<<' '<<static_cast<int>(candidate.kind)<<':'<<candidate.owner_id;
            std::cerr<<'\n';
        }
        require(tree->currentItem()&&tree->currentItem()->data(0,Qt::UserRole).toString().toStdString()==source_edited_flat->id,
            "Profile detail selection did not synchronize the Tree");
        bool protected_child=false;
        auto* child_row=tree->currentItem();
        tree->scrollToItem(child_row);flush();
        QTimer::singleShot(0,&window,[&] {
            auto* menu=qobject_cast<QMenu*>(QApplication::activePopupWidget());if(!menu)return;
            auto* properties=menu->findChild<QAction*>("historyObjectProperties");
            auto* edit=menu->findChild<QAction*>("editHistoryObject");
            protected_child=properties&&!properties->isEnabled()&&edit&&edit->isEnabled();
            menu->close();
        });
        QMetaObject::invokeMethod(tree,"customContextMenuRequested",Qt::DirectConnection,
            Q_ARG(QPoint,tree->visualItemRect(child_row).center()));flush();
        require(protected_child,"Bound Profile child must offer Edit with Properties disabled");

        const auto edit_inspected_dimension=[&](const std::string& owner,
                const std::string& dimension_id,double value) {
            const auto& dimensions=view->mesh().dimensions;
            const auto shown=std::ranges::find_if(dimensions,
                [&](const auto& dimension) {
                    return dimension.reference.owner_id==owner&&
                        dimension.reference.semantic_key==
                            "dimension:"+dimension_id;
                });
            require(shown!=dimensions.end(),
                "Inspected Profile dependency dimension is missing in View");
            viewer::ViewerCandidate candidate;
            candidate.kind=viewer::CandidateKind::Dimension;
            candidate.owner_id=shown->reference.owner_id;
            candidate.semantic_key=shown->reference.semantic_key;
            candidate.instance_path=shown->reference.instance_path;
            candidate.geometry_index=std::distance(dimensions.begin(),shown);
            window.edit_dimension_inline(candidate);flush();
            auto* editor=view->findChild<QLineEdit*>(
                "inlineDimensionValueEdit");
            require(editor,
                "Profile dependency dimension editor did not open");
            editor->setText(QString::number(value));
            QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,
                Qt::NoModifier);
            QApplication::sendEvent(editor,&enter);flush();
        };
        const auto material_interval=[](const sketcher::Sketch& sketch) {
            const auto segment=std::ranges::find_if(sketch.segments,
                [](const auto& value){return !value.construction;});
            if(segment==sketch.segments.end())
                throw std::runtime_error("Profile material edge is missing");
            const auto* first=sketch.find_point(segment->first_point_id);
            const auto* last=sketch.find_point(segment->second_point_id);
            if(!first||!last)
                throw std::runtime_error("Profile material edge endpoint is missing");
            std::array result{first->x,last->x};
            std::ranges::sort(result);return result;
        };

        // Exercise the user's direct 3D dimension path. It must use the Flat
        // transaction, recalculate the selected boundary and regenerate its
        // dependent Profile instead of changing only the source Sketch.
        const auto* selected_source_edge=document::current_sheet_attachment_edge(
            source_edited_parent->placement.references,
            view->mesh().original_references);
        require(selected_source_edge&&selected_source_edge->points.size()>=2,
            "Attached Profile source edge is unavailable before dimension edit");
        const auto edge_first=selected_source_edge->points.front();
        const auto edge_last=selected_source_edge->points.back();
        const double selected_source_length=std::hypot(std::hypot(
            edge_last.x-edge_first.x,edge_last.y-edge_first.y),
            edge_last.z-edge_first.z);
        const bool source_width=selected_source_length>50;
        const auto source_dimension_id=stock_outline.id+
            (source_width?":source-width":":source-height");
        const double source_dimension_value=source_width?80.:70.;
        window.show_parameter_dimensions(stock.id);flush();
        edit_inspected_dimension(stock_outline.id,source_dimension_id,
            source_dimension_value);
        window.findChild<QAction*>("undoAction")->trigger();flush();
        window.findChild<QAction*>("redoAction")->trigger();flush();
        window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
        const auto source_dimension_edited=document::PartDocument::load(
            attached_path);
        const auto edited_source_sketch=std::ranges::find(
            source_dimension_edited.sketches,stock_outline.id,
            &sketcher::Sketch::id);
        const auto edited_source_dimension=std::ranges::find(
            edited_source_sketch->dimensions,source_dimension_id,
            &sketcher::SketchDimension::id);
        const auto* dimension_parent=source_dimension_edited.find_container(
            source_edited_parent->id);
        const auto dimension_driver=std::ranges::find(
            source_dimension_edited.sketches,
            dimension_parent->sheet_profile.sketch_id,&sketcher::Sketch::id);
        const auto dimension_route=document::sheet_profile_route(
            *dimension_driver,dimension_parent->sheet_profile.start_point_id);
        const auto* dimension_master=source_dimension_edited.find_container(
            dimension_parent->sheet_profile.master_feature_id);
        const auto dimension_flat=std::ranges::find_if(
            source_dimension_edited.history,[&](const auto& feature) {
                return feature.sheet_profile_binding.parent_id==
                        dimension_parent->id&&
                    feature.sheet_profile_binding.curve_id==
                        dimension_route.spans.back().curve_id;
            });
        const auto dimension_master_start=std::ranges::find(
            source_dimension_edited.sketches,dimension_master->bend.sketch_id,
            &sketcher::Sketch::id);
        const auto dimension_flat_sketch=std::ranges::find(
            source_dimension_edited.sketches,dimension_flat->flat.sketch_id,
            &sketcher::Sketch::id);
        const auto dimension_end=sketcher::Sketch::from_serialized(
            dimension_master->bend.auxiliary_sketches[1]);
        const auto dimension_end_interval=material_interval(dimension_end);
        const auto dimension_flat_interval=material_interval(
            *dimension_flat_sketch);
        require(edited_source_sketch!=source_dimension_edited.sketches.end()&&
                edited_source_dimension!=edited_source_sketch->dimensions.end()&&
                dimension_parent&&dimension_driver!=
                    source_dimension_edited.sketches.end()&&
                dimension_master&&dimension_flat!=
                    source_dimension_edited.history.end()&&
                dimension_master_start!=
                    source_dimension_edited.sketches.end()&&
                dimension_flat_sketch!=
                    source_dimension_edited.sketches.end()&&
                std::abs(edited_source_dimension->value-
                    source_dimension_value)<1e-8&&
                std::abs((dimension_end_interval[1]-
                    dimension_end_interval[0])-source_dimension_value)<1e-8&&
                std::abs(dimension_end_interval[0]-
                    dimension_flat_interval[0])<1e-8&&
                std::abs(dimension_end_interval[1]-
                    dimension_flat_interval[1])<1e-8,
            "Direct source Flat dimension edit did not regenerate the complete attached Profile");
        window.findChild<QAction*>("undoAction")->trigger();flush();
        static_cast<void>(window.finish_parameter_dimensions());flush();

        // The first real edge-attached Bend is the only generated child that
        // remains directly inspectable.  It exposes R/angle, never its
        // derived placement Euler angles.
        view->fit_all();flush();
        std::optional<QPointF> master_hit;
        std::size_t master_candidate{};
        for(int y=4;y<view->height()&&!master_hit;y+=4)
            for(int x=4;x<view->width()&&!master_hit;x+=4) {
                const auto candidates=view->selection_candidates_at(
                    QPointF(x,y));
                if(candidates.empty())continue;
                for(std::size_t i=0;i<candidates.size();++i)
                    if(candidates[i].kind==viewer::CandidateKind::Container&&
                       candidates[i].owner_id==attached_master->id) {
                        master_hit=QPointF(x,y);master_candidate=i;break;
                    }
            }
        require(master_hit.has_value(),
            "Attached Profile first Bend is not selectable in View");
        const auto send_attached_mouse=[&](QEvent::Type type,
                Qt::MouseButton button,Qt::MouseButtons buttons) {
            QMouseEvent event(type,*master_hit,
                QPointF(view->mapToGlobal(master_hit->toPoint())),button,
                buttons,Qt::NoModifier);
            QApplication::sendEvent(view,&event);flush();
        };
        send_attached_mouse(QEvent::MouseMove,Qt::NoButton,Qt::NoButton);
        for(std::size_t i=0;i<master_candidate;++i) {
            send_attached_mouse(QEvent::MouseButtonPress,Qt::RightButton,Qt::RightButton);
            send_attached_mouse(QEvent::MouseButtonRelease,Qt::RightButton,Qt::NoButton);
        }
        send_attached_mouse(QEvent::MouseButtonPress,
            Qt::LeftButton,Qt::LeftButton);
        send_attached_mouse(QEvent::MouseButtonRelease,
            Qt::LeftButton,Qt::NoButton);
        require(tree->currentItem()&&
                tree->currentItem()->data(0,Qt::UserRole).toString().toStdString()==
                    attached_master->id,
            "Attached Profile first Bend did not retain its edit exception");
        send_attached_mouse(QEvent::MouseButtonDblClick,
            Qt::LeftButton,Qt::LeftButton);
        const auto bend_path=sketcher::Sketch::from_serialized(
            attached_master->bend.auxiliary_sketches[0]);
        require(std::ranges::any_of(view->mesh().dimensions,
                [&](const auto& dimension) {
                    return dimension.reference.owner_id==bend_path.id&&
                        dimension.reference.semantic_key.starts_with(
                            "dimension:");
                })&&
                std::ranges::none_of(view->mesh().dimensions,
                [&](const auto& dimension) {
                    return dimension.reference.owner_id==attached_master->id&&
                        dimension.reference.semantic_key.starts_with(
                            "parameter:placement:");
                }),
            "Attached Profile first Bend did not show clean R/angle inspection");
        send_attached_mouse(QEvent::MouseButtonPress,
            Qt::MiddleButton,Qt::MiddleButton);
        send_attached_mouse(QEvent::MouseButtonRelease,
            Qt::MiddleButton,Qt::NoButton);
        QTreeWidgetItem* attached_master_row{};
        for(QTreeWidgetItemIterator row(tree);*row;++row)
            if((*row)->data(0,Qt::UserRole).toString().toStdString()==
                    attached_master->id) {
                attached_master_row=*row;break;
            }
        require(attached_master_row,
            "Attached Profile first Bend is missing from Tree");
        tree->setCurrentItem(attached_master_row);
        tree->itemDoubleClicked(attached_master_row,0);flush();
        require(tree->currentItem()&&
                tree->currentItem()->data(0,Qt::UserRole).toString().toStdString()==
                    attached_master->id&&
                std::ranges::any_of(view->mesh().dimensions,
                [&](const auto& dimension) {
                    return dimension.reference.owner_id==bend_path.id&&
                        dimension.reference.semantic_key.starts_with(
                            "dimension:");
                }),
            "Tree double-click lost the attached first-Bend exception");

        const auto edit_attached_bend_angle=[&](double angle) {
            QTreeWidgetItem* master_row{};
            for(QTreeWidgetItemIterator row(tree);*row;++row)
                if((*row)->data(0,Qt::UserRole).toString().toStdString()==
                        attached_master->id) {
                    master_row=*row;break;
                }
            require(master_row,
                "Attached Profile first Bend row disappeared before Properties edit");
            window.show_tree_item_properties(master_row);flush();
            require(!window.findChild<QDialog*>("bendPropertiesDialog"),"Bound master opened independent Properties");
            tree->setCurrentItem(master_row);tree->itemDoubleClicked(master_row,0);flush();
            const auto shown_angle=std::ranges::find_if(view->mesh().dimensions,[&](const auto& dimension) {
                return dimension.reference.owner_id==bend_path.id&&dimension.kind==kernel::ViewerDimensionKind::Angular&&
                    dimension.reference.semantic_key.starts_with("dimension:");
            });
            require(shown_angle!=view->mesh().dimensions.end(),"Attached Bend angle inspection is missing");
            const auto angle_key=shown_angle->reference.semantic_key;
            edit_shown_value(bend_path.id,angle_key,angle);
            window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
            const auto edited=document::PartDocument::load(attached_path);
            const auto parent=std::ranges::find(edited.history,
                document::FeatureKind::SheetProfile,
                &document::HistoryContainer::feature_kind);
            require(parent!=edited.history.end(),
                "Attached Profile parent disappeared after Bend Properties edit");
            const auto driver=std::ranges::find(edited.sketches,
                parent->sheet_profile.sketch_id,&sketcher::Sketch::id);
            require(driver!=edited.sketches.end(),
                "Attached Profile route disappeared after Bend Properties edit");
            const auto angle_dimension=std::ranges::find(driver->dimensions,
                angle_id,&sketcher::SketchDimension::id);
            const auto length_dimension=std::ranges::find(driver->dimensions,
                length_id,&sketcher::SketchDimension::id);
            const auto route=document::sheet_profile_route(*driver,
                parent->sheet_profile.start_point_id);
            require(angle_dimension!=driver->dimensions.end()&&
                    length_dimension!=driver->dimensions.end()&&
                    std::abs(angle_dimension->value-angle)<1e-8&&
                    std::abs(length_dimension->value-55)<1e-8&&
                    std::abs(std::abs(route.spans.front().turn_degrees)-angle)<1e-8&&
                    std::abs(route.spans.back().length-55)<1e-8,
                "Attached Profile Bend Properties accumulated or restored an old route value");
            const auto* master=edited.find_container(
                parent->sheet_profile.master_feature_id);
            const auto flat=std::ranges::find_if(edited.history,
                [&](const auto& feature) {
                    return feature.sheet_profile_binding.parent_id==parent->id&&
                        feature.sheet_profile_binding.curve_id==
                            route.spans.back().curve_id;
                });
            require(master&&flat!=edited.history.end()&&
                    flat->feature_kind==document::FeatureKind::Flat&&
                    flat->flat.direction==document::ExtrusionDirection::Reverse,
                "Attached Profile Bend Properties flipped its following Flat");
            const auto bend_end=sketcher::Sketch::from_serialized(
                master->bend.auxiliary_sketches[1]);
            const auto flat_sketch=std::ranges::find(edited.sketches,
                flat->flat.sketch_id,&sketcher::Sketch::id);
            const auto distance=[](kernel::Vec3 a,kernel::Vec3 b) {
                return std::hypot(std::hypot(a.x-b.x,a.y-b.y),a.z-b.z);
            };
            const auto dot=[](kernel::Vec3 a,kernel::Vec3 b) {
                return a.x*b.x+a.y*b.y+a.z*b.z;
            };
            require(flat_sketch!=edited.sketches.end()&&
                    distance(flat_sketch->resolved_origin,
                        bend_end.resolved_origin)<1e-8&&
                    dot(flat_sketch->resolved_normal,
                        bend_end.resolved_y_axis)<-1+1e-8,
                "Attached Profile following Flat detached from its edited Bend");
        };
        edit_attached_bend_angle(60);
        edit_attached_bend_angle(105);
        edit_attached_bend_angle(60);
        const auto verify_following_end_width=[&](
                const document::PartDocument& edited) {
            const auto* parent=edited.find_container(attached_parent->id);
            require(parent,
                "Attached Profile parent disappeared during end-width edit");
            const auto* master=edited.find_container(
                parent->sheet_profile.master_feature_id);
            const auto driver=std::ranges::find(edited.sketches,
                parent->sheet_profile.sketch_id,&sketcher::Sketch::id);
            require(master&&driver!=edited.sketches.end(),
                "Attached Profile Bend or route disappeared during end-width edit");
            const auto route=document::sheet_profile_route(*driver,
                parent->sheet_profile.start_point_id);
            const auto flat=std::ranges::find_if(edited.history,
                [&](const auto& feature) {
                    return feature.sheet_profile_binding.parent_id==parent->id&&
                        feature.sheet_profile_binding.curve_id==
                            route.spans.back().curve_id;
                });
            require(flat!=edited.history.end()&&
                    flat->feature_kind==document::FeatureKind::Flat,
                "Attached Profile following Flat disappeared during end-width edit");
            const auto flat_sketch=std::ranges::find(edited.sketches,
                flat->flat.sketch_id,&sketcher::Sketch::id);
            require(flat_sketch!=edited.sketches.end(),
                "Attached Profile following Flat lost its Sketch");
            const auto end=sketcher::Sketch::from_serialized(
                master->bend.auxiliary_sketches[1]);
            const auto end_interval=material_interval(end);
            const auto flat_interval=material_interval(*flat_sketch);
            require(std::abs(end_interval[0]-flat_interval[0])<1e-8&&
                    std::abs(end_interval[1]-flat_interval[1])<1e-8,
                "Following Profile Flat width is not tied to the Bend end edge");
            return end_interval;
        };
        const auto before_end_width=document::PartDocument::load(attached_path);
        const auto initial_end_width=verify_following_end_width(before_end_width);
        const auto* initial_width_parent=before_end_width.find_container(
            attached_parent->id);
        const auto* initial_width_master=before_end_width.find_container(
            initial_width_parent->sheet_profile.master_feature_id);
        const auto initial_width_start=std::ranges::find(
            before_end_width.sketches,initial_width_master->bend.sketch_id,
            &sketcher::Sketch::id);
        require(initial_width_start!=before_end_width.sketches.end(),
            "Attached Profile first Bend lost its start Sketch");
        window.show_parameter_dimensions(initial_width_master->id);flush();
        edit_inspected_dimension(initial_width_start->id,
            initial_width_start->id+":position:first",6);
        window.findChild<QAction*>("undoAction")->trigger();flush();
        window.findChild<QAction*>("redoAction")->trigger();flush();
        window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
        const auto offset_edited=document::PartDocument::load(attached_path);
        const auto offset_end_width=verify_following_end_width(offset_edited);
        const auto* offset_parent=offset_edited.find_container(
            attached_parent->id);
        const auto* offset_master=offset_edited.find_container(
            offset_parent->sheet_profile.master_feature_id);
        const auto offset_start=std::ranges::find(offset_edited.sketches,
            offset_master->bend.sketch_id,&sketcher::Sketch::id);
        const auto offset_dimension=std::ranges::find(
            offset_start->dimensions,offset_start->id+":position:first",
            &sketcher::SketchDimension::id);
        require(offset_start!=offset_edited.sketches.end()&&
                offset_dimension!=offset_start->dimensions.end()&&
                std::abs(offset_dimension->value-6)<1e-8&&
                std::abs((offset_end_width[1]-offset_end_width[0])-
                    (initial_end_width[1]-initial_end_width[0]))>1,
            "First Bend endpoint offset did not regenerate the following Profile Flat");

        const auto offset_end=sketcher::Sketch::from_serialized(
            offset_master->bend.auxiliary_sketches[1]);
        window.show_parameter_dimensions(offset_master->id);flush();
        edit_inspected_dimension(offset_end.id,
            offset_end.id+":difference:first",4);
        window.findChild<QAction*>("undoAction")->trigger();flush();
        window.findChild<QAction*>("redoAction")->trigger();flush();
        window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
        const auto end_edited=document::PartDocument::load(attached_path);
        const auto accepted_end_width=verify_following_end_width(end_edited);
        const auto* accepted_parent=end_edited.find_container(
            attached_parent->id);
        const auto* accepted_master=end_edited.find_container(
            accepted_parent->sheet_profile.master_feature_id);
        const auto accepted_end=sketcher::Sketch::from_serialized(
            accepted_master->bend.auxiliary_sketches[1]);
        const auto accepted_difference=std::ranges::find(
            accepted_end.dimensions,accepted_end.id+":difference:first",
            &sketcher::SketchDimension::id);
        require(accepted_difference!=accepted_end.dimensions.end()&&
                std::abs(accepted_difference->value-4)<1e-8&&
                std::abs((accepted_end_width[1]-accepted_end_width[0])-
                    (offset_end_width[1]-offset_end_width[0]))>1,
            "Bend end extension did not regenerate the following Profile Flat");
        std::cout<<"Sheet Profile dialog, attachment, dimensions, Tree, Explode and Undo/Redo passed\n";
        return 0;
    } catch(const std::exception& error) {
        std::cerr<<error.what()<<'\n';return 1;
    }
}

static int verify_cut_sheet_attachments_ui(QApplication& application,
        const std::filesystem::path& parent) {
    using namespace zima;
    const auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    const auto click=[&](QWidget* widget,QPointF at,Qt::MouseButton button=Qt::LeftButton) {
        for(const auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
            QMouseEvent event(type,at,QPointF(widget->mapToGlobal(at.toPoint())),button,
                type==QEvent::MouseButtonPress?Qt::MouseButtons(button):Qt::NoButton,Qt::NoModifier);
            QApplication::sendEvent(widget,&event);flush();
        }
    };
    try {
        const auto source=std::filesystem::path(qEnvironmentVariable("ZIMA_VERIFY_CUT_SHEET_ATTACHMENTS").toStdWString());
        std::vector<kernel::BodyResult> cached;
        auto fixture=document::PartDocument::load(source,&cached);
        check(!cached.empty(),"Cut attachment fixture has no calculated data");
        const bool fresh=qEnvironmentVariableIsSet("ZIMA_VERIFY_CUT_SHEET_FRESH");
        if(fresh) {
            kernel::OcctKernel native;
            cached=workspace::calculate_part_with_resolved_references(native,fixture);
            check(!cached.empty()&&cached.back().calculation_errors.empty(),"Cut attachment source regeneration failed");
        }
        std::vector<kernel::ViewerEdge> fragments;
        const bool branches=qEnvironmentVariableIsSet("ZIMA_VERIFY_SHEET_BRANCH_MODE");
        if(branches) {
            for(const auto& feature:fixture.history)if(feature.feature_kind==document::FeatureKind::Flat&&feature.flat.sheet_attachment)
                for(const auto side:{kernel::SheetFaceRole::SideA,kernel::SheetFaceRole::SideB}) {
                    const kernel::ViewerEdge* selected=nullptr;double highest=-INFINITY;
                    for(const auto& edge:cached.back().mesh.edges) {
                        if(edge.reference.owner_id!=feature.id||edge.points.size()!=2||
                                kernel::sheet_edge_role(edge)!=kernel::SheetEdgeRole::Boundary||
                                std::ranges::none_of(edge.edge_treatment_side_references,[&](const auto& face){return face.sheet_role==side;}))continue;
                        const auto height=(edge.points[0].z+edge.points[1].z)*.5;
                        if(height>highest){highest=height;selected=&edge;}
                    }
                    check(selected,"Branch GUI fixture has lost one material-side boundary");
                    fragments.push_back(*selected);
                }
            check(fragments.size()==4,"Branch GUI fixture must have two walls with both material skins");
        } else for(const auto& edge:cached.back().mesh.edges) {
            if(!edge.reference.semantic_key.starts_with("boolean:subtract:split-edge:"))continue;
            if(std::ranges::none_of(edge.edge_treatment_side_references,[](const auto& face){return face.sheet_role==kernel::SheetFaceRole::SideA;}))continue;
            try {static_cast<void>(document::flat_sheet_references(edge));fragments.push_back(edge);}
            catch(const std::exception&) {}
        }
        if(!branches)check(fragments.size()==2,"Cut fixture must have two surviving Side A fragments");
        QTemporaryDir isolated(QString::fromStdWString((parent/"cut-attachment-ui-XXXXXX").wstring()));
        check(isolated.isValid(),"Cannot isolate cut attachment GUI");
        const auto directory=std::filesystem::path(isolated.path().toStdWString());
        for(std::size_t segment=0;segment<fragments.size();++segment)for(int kind=0;kind<3;++kind)for(bool center:{false,true}) {
            if(qEnvironmentVariableIsSet("ZIMA_VERIFY_CUT_SHEET_LAST")&&!(segment==1&&kind==2&&center))continue;
            const auto path=directory/("case-"+std::to_string(segment)+"-"+std::to_string(kind)+(center?"-center":"-end")+".prtz");
            if(fresh)fixture.save(path,cached);else std::filesystem::copy_file(source,path);
            app::AssemblyWorkspaceWindow window(isolated.path());
            window.setAttribute(Qt::WA_DontShowOnScreen);window.resize(1600,1000);window.show();
            check(window.open_document_path(QString::fromStdWString(path.wstring())),"Cannot open cut attachment copy");flush();
            check(activate_test_body(application,window,fixture.body_history.active_body_id()),"Cannot activate cut fixture Body");
            window.findChild<QAction*>("applicationModeAction2")->trigger();flush();
            auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>("modelWorkspace"));
            check(view,"Missing cut attachment View");
            view->set_standard_view(viewer::StandardView::Isometric);view->fit_all();flush();
            {QEventLoop settle;QTimer::singleShot(950,&settle,&QEventLoop::quit);settle.exec();}
            const auto& edge=fragments[segment];
            const auto open=[&] {
                window.findChild<QAction*>(kind==0?"flatAction":kind==1?"bendAction":"sheetProfileAction")->trigger();flush();
                return dynamic_cast<app::SketchPropertiesDialog*>(window.findChild<QDialog*>(
                    kind==0?"flatPropertiesDialog":kind==1?"bendPropertiesDialog":"sheetProfilePropertiesDialog"));
            };
            auto* dialog=open();check(dialog,"Cut attachment Properties did not open");
            auto* references=dialog->findChild<QTableWidget*>("sketchReferenceTable");
            references->cellClicked(0,1);view->set_selection_filter(viewer::SelectionFilter::Curves);flush();
            const auto a=edge.points.front(),b=edge.points.back();
        const auto project=[&](kernel::Vec3 point) {
            const auto center=view->ray_at(
                {view->width()*.5,view->height()*.5});
            check(center.has_value(),
                "Sheet Profile width manipulator camera ray is missing");
            const auto normal=center->second;
            const auto dot=[](kernel::Vec3 a,kernel::Vec3 b) {
                return a.x*b.x+a.y*b.y+a.z*b.z;
            };
            const auto sub=[](kernel::Vec3 a,kernel::Vec3 b) {
                return kernel::Vec3{a.x-b.x,a.y-b.y,a.z-b.z};
            };
            const auto hit=[&](QPointF screen) {
                const auto ray=view->ray_at(screen);
                check(ray.has_value(),
                    "Sheet Profile width manipulator projection ray is missing");
                const double t=dot(sub(point,ray->first),normal)/
                    dot(ray->second,normal);
                return kernel::Vec3{ray->first.x+t*ray->second.x,
                    ray->first.y+t*ray->second.y,
                    ray->first.z+t*ray->second.z};
            };
            const auto origin=hit({0,0});
            const auto u=sub(hit({100,0}),origin);
            const auto v=sub(hit({0,100}),origin);
            const auto r=sub(point,origin);
            const double uu=dot(u,u),vv=dot(v,v),uv=dot(u,v);
            const double determinant=uu*vv-uv*uv;
            check(std::abs(determinant)>1e-12,
                "Sheet Profile width manipulator projection is degenerate");
            return QPointF(100*(dot(r,u)*vv-dot(r,v)*uv)/determinant,
                100*(dot(r,v)*uu-dot(r,u)*uv)/determinant);
        };
            const auto projected=project({(a.x+b.x)*.5,(a.y+b.y)*.5,(a.z+b.z)*.5});
            std::optional<QPointF> hit;std::size_t offered_index{};
            for(int dy=-5;dy<=5&&!hit;++dy)for(int dx=-5;dx<=5&&!hit;++dx) {
                const auto at=projected+QPointF(dx,dy);const auto candidates=view->selection_candidates_at(at);
                for(std::size_t i=0;i<candidates.size();++i)
                    if(candidates[i].kind==viewer::CandidateKind::Edge&&candidates[i].owner_id==edge.reference.owner_id&&
                            candidates[i].semantic_key==edge.reference.semantic_key) {hit=at;offered_index=i;break;}
            }
            check(hit.has_value(),"Common picker does not offer the short cut edge");
            QMouseEvent move(QEvent::MouseMove,*hit,QPointF(view->mapToGlobal(hit->toPoint())),Qt::NoButton,Qt::NoButton,Qt::NoModifier);
            QApplication::sendEvent(view,&move);flush();
            for(std::size_t i=0;i<offered_index;++i)click(view,*hit,Qt::RightButton);
            check(view->hovered_candidate()&&view->hovered_candidate()->semantic_key==edge.reference.semantic_key,
                "Hover cycles to a different cut fragment");
            click(view,*hit);view->set_selection_filter(viewer::SelectionFilter::All);flush();
            if(center) {
                auto* midpoint=dialog->findChild<QPushButton*>(kind==0?"flatMidpoint":kind==1?"bendMidpoint":"sheetProfileMidpoint");
                check(midpoint&&midpoint->isVisible()&&midpoint->isEnabled(),"Midpoint attachment control is unavailable");
                click(midpoint,midpoint->rect().center());
                check(midpoint->isChecked(),"Midpoint attachment click was rejected");
            }
            const auto pending=dialog->pending_value();
            check(pending.second.references.size()==3&&pending.second.references.front().semantic_key==edge.reference.semantic_key,
                "Cut edge click lost the selected fragment");
            const auto created=pending.first.owner_container_id;
            check(document::sheet_attachment_at_midpoint(pending.second.references)==center,"Wrong attachment anchor in preview");
            auto* editor=dialog->findChild<QPushButton*>("sketchOpenButton");
            check(editor&&editor->isVisible()&&editor->isEnabled(),"Attached feature hides its Sketch editor");
            click(editor,editor->rect().center());check(!dialog->isVisible(),"Visible Sketch button did not open Sketcher");
            if(center&&kind<2)for(double value:{6.,8.,10.}) {
                // Sketch entry animates the camera. Resolve the label only
                // after that transition, otherwise event processing between
                // press and double-click can move it away from the test click.
                QElapsedTimer settle;settle.start();
                const auto animating=[&] {
                    const auto animations=view->findChildren<QVariantAnimation*>();
                    return std::ranges::any_of(animations,[](const auto* animation) {
                        return animation->state()==QAbstractAnimation::Running;
                    });
                };
                while(animating()&&settle.elapsed()<5000) {
                    QEventLoop loop;QTimer::singleShot(16,&loop,&QEventLoop::quit);loop.exec();
                }
                check(!animating(),"Midpoint dimension camera did not settle");
                flush();
                std::cout<<"Midpoint dimension camera settled ms="<<settle.elapsed()<<'\n'<<std::flush;
                const auto key="dimension:"+pending.first.id+(kind==0?":midpoint:last":":position:last");
                const auto& dimensions=view->mesh().dimensions;
                const auto shown=std::ranges::find_if(dimensions,[&](const auto& d) {
                    return d.reference.owner_id==pending.first.id&&d.reference.semantic_key==key;
                });
                check(shown!=dimensions.end(),"Midpoint dimension is missing in Sketcher");
                viewer::ViewerCandidate candidate;candidate.kind=viewer::CandidateKind::Dimension;
                candidate.owner_id=shown->reference.owner_id;candidate.semantic_key=key;
                candidate.geometry_index=std::distance(dimensions.begin(),shown);
                const auto position=view->candidate_dimension_label_position(candidate);
                check(position.has_value(),"Midpoint dimension label is missing");
                for(auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease,QEvent::MouseButtonDblClick,QEvent::MouseButtonRelease}) {
                    QMouseEvent event(type,QPointF(*position),QPointF(view->mapToGlobal(*position)),Qt::LeftButton,
                        type==QEvent::MouseButtonRelease?Qt::NoButton:Qt::LeftButton,Qt::NoModifier);
                    QApplication::sendEvent(view,&event);flush();
                }
                auto* input=view->findChild<QLineEdit*>("inlineDimensionValueEdit");
                check(input,"Midpoint dimension double-click did not open its editor");
                input->setText(QString::number(value));QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);
                QApplication::sendEvent(input,&enter);flush();
                check(view->candidate_dimension_value(candidate)&&std::abs(*view->candidate_dimension_value(candidate)-value)<1e-8,
                    "Midpoint dimension mouse edit failed");
                window.findChild<QAction*>("undoAction")->trigger();flush();
                window.findChild<QAction*>("redoAction")->trigger();flush();
                check(view->candidate_dimension_value(candidate)&&std::abs(*view->candidate_dimension_value(candidate)-value)<1e-8,
                    "Midpoint dimension Undo/Redo failed");
            }
            window.findChild<QAction*>("finishSketchAction")->trigger();flush();check(dialog->isVisible(),"Sketcher did not return to attached Properties");
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            if(auto* failed=window.findChild<QDialog*>(kind==0?"flatPropertiesDialog":kind==1?"bendPropertiesDialog":"sheetProfilePropertiesDialog")) {
                QString messages;for(auto* label:failed->findChildren<QLabel*>())messages+=label->text()+"; ";
                throw std::runtime_error("Cut attachment OK failed kind "+std::to_string(kind)+": "+messages.toStdString());
            }
            window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
            std::vector<kernel::BodyResult> saved_cache;const auto saved=document::PartDocument::load(path,&saved_cache);
            const auto* feature=saved.find_container(created);
            check(feature&&feature->placement.reference_valid&&!saved_cache.empty()&&saved_cache.back().calculation_errors.empty(),
                "Cut attachment did not save valid geometry and references");
            if(center)check(document::sheet_attachment_at_midpoint(feature->placement.references)&&
                std::hypot(feature->placement.x-(a.x+b.x)*.5,feature->placement.y-(a.y+b.y)*.5,feature->placement.z-(a.z+b.z)*.5)<1e-6,
                "Saved midpoint is not the center of the selected cut fragment");
            auto* tree=window.findChild<QTreeWidget*>("documentTree");QTreeWidgetItem* row{};
            for(QTreeWidgetItemIterator it(tree);*it;++it)
                if((*it)->data(0,Qt::UserRole).toString().toStdString()==created&&(*it)->data(0,Qt::UserRole+3)=="part-container") {row=*it;break;}
            check(row,"Attached feature is missing from Tree");
            check(!row->data(0,app::missing_reference_role).toBool(),"Valid cut attachment is red in Tree");
            window.show_tree_item_properties(row);flush();
            dialog=dynamic_cast<app::SketchPropertiesDialog*>(window.findChild<QDialog*>(
                kind==0?"flatPropertiesDialog":kind==1?"bendPropertiesDialog":"sheetProfilePropertiesDialog"));
            check(dialog,"Attached feature cannot reopen Properties");editor=dialog->findChild<QPushButton*>("sketchOpenButton");
            check(editor&&editor->isVisible()&&editor->isEnabled(),"Reopened attachment hides its Sketch editor");
            click(editor,editor->rect().center());check(!dialog->isVisible(),"Reopened attachment cannot enter Sketcher");
            window.findChild<QAction*>("finishSketchAction")->trigger();flush();
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();
            window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
            check(document::PartDocument::load(path).serialized()==saved.serialized(),"Attachment Cancel changed the saved document");
            if(fresh) {
                auto regenerated=saved;kernel::OcctKernel native;
                const auto calculated=workspace::calculate_part_with_resolved_references(native,regenerated);
                if(!regenerated.find_container(created)->placement.reference_valid||!calculated.back().calculation_errors.empty()) {
                    saved.save(parent/"cut-attachment-failed-input.prtz",saved_cache);
                    regenerated.save(parent/"cut-attachment-failed-output.prtz",calculated);
                    std::cerr<<"Cold attachment valid="<<regenerated.find_container(created)->placement.reference_valid<<'\n';
                    for(const auto& [owner,error]:calculated.back().calculation_errors)std::cerr<<owner<<": "<<error<<'\n';
                }
                check(regenerated.find_container(created)->placement.reference_valid&&calculated.back().calculation_errors.empty(),
                    "Cut attachment failed cold regeneration after GUI editing");
                const auto& references=regenerated.find_container(created)->placement.references;
                check(references==feature->placement.references,"Cold regeneration changed the exact cut attachment identity");
            }
            std::cout<<"Cut attachment GUI fragment "<<segment<<" kind "<<kind<<" midpoint="<<center<<" passed\n"<<std::flush;
        }
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}

static int verify_converted_sheet_selection_ui(QApplication& application,
        const std::filesystem::path& parent) {
    using namespace zima;
    const auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    try {
        const auto source=std::filesystem::path(qEnvironmentVariable("ZIMA_VERIFY_CONVERTED_SHEET_SELECTION").toStdWString());
        const auto path=parent/"converted-sheet-selection-copy.prtz";
        std::filesystem::copy_file(source,path,std::filesystem::copy_options::overwrite_existing);
        const auto model=document::PartDocument::load(path);
        std::set<std::string> sources;
        std::map<std::string,bool> children;
        for(const auto& feature:model.history)
            if(feature.feature_kind==document::FeatureKind::SheetFromBody)
                for(const auto& binding:feature.sheet_from_body.child_bindings) {
                    if(binding.detached)continue;
                    children.emplace(binding.feature_id,binding.bend);
                    for(const auto& face:binding.faces) {
                        sources.insert(face.reference.owner_id);
                    }
                }
        check(!sources.empty()&&!children.empty(),"Selection fixture has no converted sheet children");
        app::AssemblyWorkspaceWindow window(QString::fromStdWString(parent.wstring()));
        window.setAttribute(Qt::WA_DontShowOnScreen);window.resize(1600,1000);window.show();
        check(window.open_document_path(QString::fromStdWString(path.wstring())),"Cannot open selection fixture");flush();
        check(activate_test_body(application,window,model.body_history.active_body_id()),"Cannot activate selection fixture Body");
        auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>("modelWorkspace"));
        auto* tree=window.findChild<QTreeWidget*>("documentTree");
        auto* sheet_mode=window.findChild<QToolButton*>("sheetMetalModeButton");
        auto* solid_mode=window.findChild<QToolButton*>("modelingModeButton");
        check(view&&tree&&sheet_mode&&solid_mode,"Selection workspace missing");
        // The saved report has its cursor immediately after the conversion
        // group, before its generated children. Dragging below that collapsed
        // group must restore the complete executable history, not count the
        // group as a single operation.
        if(model.effective_history_cursor()<model.history_order.size()) {
            QTreeWidgetItem* marker{};QTreeWidgetItem* group{};
            for(QTreeWidgetItemIterator it(tree);*it;++it) {
                if((*it)->data(0,Qt::UserRole+3)=="part-insert-here")marker=*it;
                const auto* owner=model.find_container((*it)->data(0,Qt::UserRole).toString().toStdString());
                if(owner&&owner->feature_kind==document::FeatureKind::SheetFromBody&&
                    (*it)->data(0,Qt::UserRole+3)=="part-container")group=*it;
            }
            check(marker&&group,"Conversion history cursor rows are missing");
            group->setExpanded(false);tree->scrollToItem(group);flush();
            const QPointF from=tree->visualItemRect(marker).center();
            const QPointF to(tree->visualItemRect(group).center().x(),
                std::max(tree->visualItemRect(group).bottom(),tree->visualItemRect(marker).bottom())+20);
            for(const auto type:{QEvent::MouseButtonPress,QEvent::MouseMove,QEvent::MouseButtonRelease}) {
                const auto position=type==QEvent::MouseButtonPress?from:to;
                QMouseEvent event(type,position,QPointF(tree->viewport()->mapToGlobal(position.toPoint())),
                    type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,
                    type==QEvent::MouseButtonRelease?Qt::NoButton:Qt::LeftButton,Qt::NoModifier);
                QApplication::sendEvent(tree->viewport(),&event);flush();
            }
            window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
            const auto restored=document::PartDocument::load(path);
            check(restored.effective_history_cursor()==restored.history_order.size()&&
                !view->mesh().triangles.empty(),"Dragging Insert here past conversion did not restore its complete model");
            std::cout<<"Converted history cursor restored all "<<restored.history_order.size()<<" rows\n";
        }
        for(const auto visibility:{viewer::ReferenceVisibility::Origins,viewer::ReferenceVisibility::Planes,
                viewer::ReferenceVisibility::Sketches,viewer::ReferenceVisibility::Axes})
            view->set_reference_visibility(visibility,false);
        sheet_mode->click();view->fit_all();flush();
        const auto state=window.execute_console_command("documents").data;
        const auto revision=view->base_mesh_revision();
        const auto project=[&](kernel::Vec3 point) {
            const auto center=view->ray_at({view->width()*.5,view->height()*.5});check(center.has_value(),"Selection camera ray missing");
            const auto normal=center->second;
            const auto dot=[](kernel::Vec3 a,kernel::Vec3 b){return a.x*b.x+a.y*b.y+a.z*b.z;};
            const auto sub=[](kernel::Vec3 a,kernel::Vec3 b){return kernel::Vec3{a.x-b.x,a.y-b.y,a.z-b.z};};
            const auto hit=[&](QPointF screen) {
                const auto ray=view->ray_at(screen);check(ray.has_value(),"Selection projection ray missing");
                const double t=dot(sub(point,ray->first),normal)/dot(ray->second,normal);
                return kernel::Vec3{ray->first.x+t*ray->second.x,ray->first.y+t*ray->second.y,ray->first.z+t*ray->second.z};
            };
            const auto origin=hit({0,0}),u=sub(hit({100,0}),origin),v=sub(hit({0,100}),origin),r=sub(point,origin);
            const double uu=dot(u,u),vv=dot(v,v),uv=dot(u,v),det=uu*vv-uv*uv;
            return QPointF(100*(dot(r,u)*vv-dot(r,v)*uv)/det,100*(dot(r,v)*uu-dot(r,u)*uv)/det);
        };
        struct SelectionSample {QPointF screen;std::string owner;kernel::Vec3 center;std::array<float,11> camera;};
        std::map<bool,SelectionSample> positions;
        const auto focus=[&](kernel::Vec3 point) {
            // Inspect the narrow bend face at the same useful close-up scale
            // as the reported interaction, outside nearby Sketch wire picks.
            view->fit_points({{point.x-15,point.y-15,point.z-15},
                              {point.x+15,point.y+15,point.z+15}});
        };
        const auto& mesh=view->mesh().original_references;
        std::cout<<"Converted selection geometry: actual="<<view->mesh().triangle_references.size()
            <<" original="<<mesh.triangle_references.size()<<" vertices="<<mesh.vertices.size()<<'\n';
        std::set<std::tuple<std::string,std::string,std::string>> selection_owners;
        for(const auto& reference:mesh.triangle_references)
            selection_owners.emplace(reference.owner_id,reference.display_owner_id,reference.sheet_owner);
        for(const auto& [owner,display,sheet]:selection_owners)
            std::cout<<"Converted selection owner="<<owner<<" display="<<display<<" sheet="<<sheet<<'\n';
        std::map<std::string,int> sample_counts;
        for(const auto direction:std::array<kernel::Vec3,8>{{{1,1,1},{-1,1,1},{1,-1,1},{-1,-1,1},{1,1,-1},{-1,1,-1},{1,-1,-1},{-1,-1,-1}}}) {
        view->set_view_direction(direction);
        // View changes animate for 850 ms. Sample a settled camera so the
        // projection, hover and subsequent clicks use the same orientation.
        QEventLoop camera_wait;QTimer::singleShot(900,&camera_wait,&QEventLoop::quit);camera_wait.exec();
        view->fit_all();flush();
        for(std::size_t triangle=0;triangle<mesh.triangle_references.size()&&positions.size()<2;++triangle) {
            const auto& ref=mesh.triangle_references[triangle];
            const auto owner=ref.display_owner_id.empty()?ref.sheet_owner:ref.display_owner_id;
            const auto child=children.find(owner);
            if(child==children.end()||positions.contains(child->second)||triangle*3+2>=mesh.triangles.size())continue;
            kernel::Vec3 point{};
            for(std::size_t corner=0;corner<3;++corner) {
                const auto& vertex=mesh.vertices.at(mesh.triangles[triangle*3+corner]);
                point.x+=vertex.x/3;point.y+=vertex.y/3;point.z+=vertex.z/3;
            }
            focus(point);
            const auto screen=project(point);if(!view->rect().contains(screen.toPoint()))continue;
            const auto candidates=view->selection_candidates_at(screen);
            if(candidates.empty())++sample_counts["empty"];
            else {
                const auto& first=candidates.front();
                ++sample_counts[std::to_string(static_cast<int>(first.kind))+":"+first.owner_id+
                    (std::ranges::any_of(candidates,[&](const auto& c){return sources.contains(c.owner_id);})?":source":":no-source")];
            }
            if(candidates.empty()||candidates.front().kind!=viewer::CandidateKind::Container)continue;
            const auto offered_child=children.find(candidates.front().owner_id);
            if(offered_child==children.end())continue;
            if(std::ranges::any_of(candidates,[&](const auto& candidate){return sources.contains(candidate.owner_id);}))
                positions.emplace(offered_child->second,SelectionSample{screen,offered_child->first,point,view->camera_state()});
        }
        if(positions.size()==2)break;
        }
        if(positions.size()!=2) {
            std::cerr<<"Selection samples positions="<<positions.size()<<" children="<<children.size()<<" sources="<<sources.size()<<'\n';
            for(const auto& [key,count]:sample_counts)std::cerr<<key<<" "<<count<<'\n';
        }
        check(positions.size()==2,"Cannot find both Flat and Bend surfaces with their original solid aliases");
        for(int repeat=0;repeat<3;++repeat)for(const auto& [bend,position]:positions) {
            const auto& [sample_screen,owner,center,camera]=position;
            sheet_mode->click();flush();
            focus(center);view->set_camera_state(camera);view->clear_selection();flush();
            auto screen=project(center);
            const auto candidates=view->selection_candidates_at(screen);
            check(!candidates.empty()&&candidates.front().owner_id==owner,"Sheet Metal did not prioritize the actual child");
            check(std::ranges::any_of(candidates,[&](const auto& candidate){return candidate.kind==viewer::CandidateKind::Container&&sources.contains(candidate.owner_id);}),
                "Sheet Metal lost the original Solid cycling choice");
            const auto first_source=std::ranges::find_if(candidates,[&](const auto& candidate) {
                return candidate.kind==viewer::CandidateKind::Container&&sources.contains(candidate.owner_id);
            });
            check(first_source!=candidates.end(),"Converted source selection is missing");
            const auto non_fillet_source=std::ranges::find_if(candidates,[&](const auto& candidate) {
                const auto* source=model.find_container(candidate.owner_id);
                return sources.contains(candidate.owner_id)&&source&&source->feature_kind!=document::FeatureKind::Fillet;
            });
            if(non_fillet_source!=candidates.end())
                check(model.find_container(first_source->owner_id)->feature_kind!=document::FeatureKind::Fillet,
                    "Source Fillet preempted the original Solid");
            const auto mouse=[&](QEvent::Type type,Qt::MouseButton button,Qt::MouseButtons buttons) {
                QMouseEvent event(type,screen,QPointF(view->mapToGlobal(screen.toPoint())),button,buttons,Qt::NoModifier);
                QApplication::sendEvent(view,&event);flush();
            };
            mouse(QEvent::MouseMove,Qt::NoButton,Qt::NoButton);
            check(view->offered_candidate()&&view->offered_candidate()->owner_id==owner,"Actual hover offers the wrong converted child");
            for(std::size_t cycle=0;cycle<candidates.size()&&
                    (!view->offered_candidate()||!sources.contains(view->offered_candidate()->owner_id));++cycle) {
                mouse(QEvent::MouseButtonPress,Qt::RightButton,Qt::RightButton);
                mouse(QEvent::MouseButtonRelease,Qt::RightButton,Qt::NoButton);
            }
            check(view->offered_candidate()&&sources.contains(view->offered_candidate()->owner_id),
                "Right-click cycling did not offer the original Solid");
            view->clear_selection();mouse(QEvent::MouseMove,Qt::NoButton,Qt::NoButton);
            mouse(QEvent::MouseButtonPress,Qt::LeftButton,Qt::LeftButton);
            mouse(QEvent::MouseButtonRelease,Qt::LeftButton,Qt::NoButton);
            check(tree->currentItem()&&tree->currentItem()->data(0,Qt::UserRole).toString().toStdString()==owner,
                "Converted child click did not synchronize Tree");
            check(view->confirmed_candidate()&&view->confirmed_candidate()->owner_id==owner,"Converted child confirmation lost ownership");
            solid_mode->click();flush();
            check(view->confirmed_candidate()&&view->confirmed_candidate()->owner_id==owner&&
                tree->currentItem()&&tree->currentItem()->data(0,Qt::UserRole).toString().toStdString()==owner,
                "Workspace switch desynchronized the confirmed View/Tree selection");
            view->clear_selection();
            screen=project(center);
            const auto original=view->selection_candidates_at(screen);
            check(std::ranges::any_of(original,[&](const auto& candidate){return sources.contains(candidate.owner_id);}),"Modeling lost the original Solid/Fillet offer");
            mouse(QEvent::MouseMove,Qt::NoButton,Qt::NoButton);
            check(view->offered_candidate()&&view->offered_candidate()->owner_id==original.front().owner_id,"Mode switch retained stale Sheet Metal hover");
            check(window.execute_console_command("documents").data==state&&view->base_mesh_revision()==revision,
                "Mode switch or selection changed the document or republished geometry");
            std::cout<<"Converted "<<(bend?"Bend":"Flat")<<" hover/click/mode cycle "<<repeat<<" passed\n"<<std::flush;
        }
        // Conversion allowance is the user's zero. Exercise the ordinary
        // View editor, not a second command-specific correction control.
        const auto bend_child=std::find_if(model.history.rbegin(),model.history.rend(),[&](const auto& entry){
            const auto child=children.find(entry.id);return child!=children.end()&&child->second;
        });
        check(bend_child!=model.history.rend(),"Converted correction fixture has no Bend");
        const auto bend_id=bend_child->id;
        const auto* original_bend=model.find_container(bend_id);
        check(original_bend&&original_bend->bend.conversion_base_extensions.has_value(),"Converted correction basis is missing");
        const auto basis=*original_bend->bend.conversion_base_extensions;
        sheet_mode->click();window.show_parameter_dimensions(bend_id);flush();
        for(bool last:{false,true})for(double delta:{.25,-.5,0.}) {
            const auto suffix=last?":position:last":":position:first";
            const auto before_edit=document::PartDocument::load(path);
            const auto before_start=std::ranges::find(before_edit.sketches,original_bend->bend.sketch_id,&sketcher::Sketch::id);
            const auto before_dimension=std::ranges::find(before_start->dimensions,before_start->id+suffix,&sketcher::SketchDimension::id);
            const auto expected=sketcher::dimension_value_from_input(*before_dimension,delta,before_start->plane);
            const auto& dimensions=view->mesh().dimensions;
            const auto found=std::ranges::find_if(dimensions,[&](const auto& value){return value.reference.semantic_key.ends_with(suffix);});
            check(found!=dimensions.end(),"Converted first Sketch correction is absent from View");
            viewer::ViewerCandidate candidate;candidate.kind=viewer::CandidateKind::Dimension;
            candidate.owner_id=found->reference.owner_id;candidate.semantic_key=found->reference.semantic_key;
            candidate.instance_path=found->reference.instance_path;candidate.geometry_index=std::distance(dimensions.begin(),found);
            window.edit_dimension_inline(candidate);flush();
            QPointer<QLineEdit> editor=view->findChild<QLineEdit*>("inlineDimensionValueEdit");
            check(editor&&editor->isVisible(),"Converted first Sketch correction cannot be edited in View");
            editor->setText(QString::number(delta));
            QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);QApplication::sendEvent(editor,&enter);flush();
            check(!editor||!editor->isVisible(),"Converted first Sketch correction edit was rejected");
            window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
            const auto saved=document::PartDocument::load(path);
            const auto start=std::ranges::find(saved.sketches,original_bend->bend.sketch_id,&sketcher::Sketch::id);
            const auto d=std::ranges::find(start->dimensions,start->id+suffix,&sketcher::SketchDimension::id);
            const auto support=std::ranges::find(start->external_references,d->first_point_id,&sketcher::SketchExternalReference::id);
            check(support!=start->external_references.end()&&support->cached_points.size()==1,
                "First Sketch correction lost its source point");
            check(std::abs(start->find_point(d->second_point_id)->x-support->cached_points.front()[0]-expected)<1e-7,
                "First Sketch correction violates its exact endpoint equation");
            const auto end=sketcher::Sketch::from_serialized(saved.find_container(bend_id)->bend.auxiliary_sketches[1]);
            for(const auto& dimension:end.dimensions)
                if(dimension.id.ends_with(":difference:first")||dimension.id.ends_with(":difference:last"))
                    check(std::abs(dimension.value)<1e-9,"First Sketch edit changed a second Sketch correction");
            window.findChild<QAction*>("undoAction")->trigger();flush();
            window.findChild<QAction*>("redoAction")->trigger();flush();
            window.show_parameter_dimensions(bend_id);flush();
        }
        view->grab().save(QString::fromStdWString((parent/"converted-bend-first-corrections.png").wstring()));
        std::cout<<"Converted Bend first Sketch View corrections, persistence and Undo/Redo passed\n";
        for(bool last:{false,true})for(double delta:{.25,-.5,0.}) {
            const auto suffix=last?":difference:last":":difference:first";
            const auto& dimensions=view->mesh().dimensions;
            const auto found=std::ranges::find_if(dimensions,[&](const auto& value){return value.reference.semantic_key.ends_with(suffix);});
            check(found!=dimensions.end(),"Converted output correction is absent from View");
            viewer::ViewerCandidate candidate;candidate.kind=viewer::CandidateKind::Dimension;
            candidate.owner_id=found->reference.owner_id;candidate.semantic_key=found->reference.semantic_key;
            candidate.instance_path=found->reference.instance_path;candidate.geometry_index=std::distance(dimensions.begin(),found);
            window.edit_dimension_inline(candidate);flush();
            QPointer<QLineEdit> editor=view->findChild<QLineEdit*>("inlineDimensionValueEdit");
            check(editor&&editor->isVisible(),"Converted correction cannot be edited in View");
            if(delta==.25)check(editor->text().startsWith("0"),"Conversion allowance did not display as user zero");
            editor->setText(QString::number(delta));
            QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);QApplication::sendEvent(editor,&enter);flush();
            check(!editor||!editor->isVisible(),"Converted correction edit was rejected");
            window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
            const auto saved=document::PartDocument::load(path);
            const auto* edited=saved.find_container(bend_id);
            check(edited&&edited->bend.conversion_base_extensions==original_bend->bend.conversion_base_extensions,
                "User correction rewrote the computed conversion allowance");
            check(std::abs(document::bend_profile_extensions(*edited)[last?1:0]-basis[last?1:0]-delta)<1e-7,
                "View correction did not add the authored delta to its computed allowance");
            window.findChild<QAction*>("undoAction")->trigger();flush();
            window.findChild<QAction*>("redoAction")->trigger();flush();
            window.show_parameter_dimensions(bend_id);flush();
        }
        std::cout<<"Converted Bend user-zero View corrections, negative deltas, persistence and Undo/Redo passed\n";
        check(window.finish_parameter_dimensions(),"Converted Bend inspection cannot finish");flush();
        // Add an isolated read-only support before the converted Body. The
        // production input's earlier rounded end caps do not cross the local
        // endpoint axis: binding to their finite curves must rightly fail.
        auto contact_model=document::PartDocument::load(path);
        const auto contact_body=contact_model.body_history.active_body_id();
        const auto contact_end=sketcher::Sketch::from_serialized(
            contact_model.find_container(bend_id)->bend.auxiliary_sketches[1]);
        const auto contact_line=std::ranges::find_if(contact_end.segments,[](const auto& line){return !line.construction;});
        check(contact_line!=contact_end.segments.end(),"Converted contact fixture has no endpoint line");
        const auto* contact_point=contact_end.find_point(contact_line->first_point_id);
        check(contact_point,"Converted contact fixture has no endpoint");
        kernel::ViewerMesh contact_position;
        contact_position.vertices.push_back(contact_end.world_point(contact_point->x+5.,contact_point->y));
        const auto support_center=contact_model.place_body_mesh(std::move(contact_position),contact_body).vertices.front();
        const auto support_body=contact_model.body_history.create_body("Intersection support");
        contact_model.body_history.activate(support_body);
        auto support_sketch=sketcher::Sketch::create_default();
        // Place a finite native support across the actual endpoint axis. The
        // old absolute coordinates only intersected the original small fixture.
        static_cast<void>(support_sketch.add_rectangle(support_center.x-3.,support_center.y-3.,
            support_center.x+3.,support_center.y+3.));
        auto contact_support=document::PartDocument::create_feature_container(support_sketch.id);
        support_sketch.owner_container_id=contact_support.id;contact_support.feature.sides[0].length=6.;
        contact_support.placement.z=support_center.z-3.;
        contact_model.sketches.push_back(support_sketch);
        contact_model.insert_history_entry(document::PartHistoryKind::Feature,contact_support.id);
        contact_model.history.push_back(contact_support);
        contact_model.body_history.move_body(support_body,0);
        contact_model.body_history.activate(contact_body);
        contact_model.set_body_history(contact_model.body_history);
        kernel::OcctKernel contact_kernel;
        const auto support_calculation=workspace::calculate_part_with_resolved_references(contact_kernel,contact_model);
        check(!support_calculation.empty()&&support_calculation.back().calculation_errors.empty(),"Intersection support fixture failed");
        contact_model.save(path,support_calculation);
        check(window.execute_console_command(QString::fromStdString(nlohmann::json{{"command","close"},{"arguments",{{"discard",true}}}}.dump())).ok,
            "Cannot reopen isolated contact fixture");
        check(window.open_document_path(QString::fromStdWString(path.wstring())),"Cannot open isolated contact fixture");flush();
        check(activate_test_body(application,window,contact_body),"Cannot activate contact fixture Body");
        QTreeWidgetItem* bend_row{};
        for(QTreeWidgetItemIterator it(tree);*it;++it)
            if((*it)->data(0,Qt::UserRole).toString().toStdString()==original_bend->bend.sketch_id&&
                (*it)->data(0,Qt::UserRole+3)=="part-sketch"){bend_row=*it;break;}
        check(bend_row,"Converted Bend row missing before endpoint contact edit");
        window.show_tree_item_properties(bend_row);flush();
        auto* properties=window.findChild<QDialog*>("bendPropertiesDialog");
        check(properties,"Converted Bend Properties cannot open");
        properties->findChild<QPushButton*>("bendEndSketchButton")->click();flush();
        QEventLoop end_camera;QTimer::singleShot(950,&end_camera,&QEventLoop::quit);end_camera.exec();
        check(window.active_sketch_for_test(),"Converted end Sketch did not open");
        const auto end_frame=*window.active_sketch_for_test();
        const auto end_segment=std::ranges::find_if(end_frame.segments,[](const auto& s){return !s.construction;});
        check(end_segment!=end_frame.segments.end(),"Converted end Sketch has no native line");
        const auto point_id=end_segment->first_point_id;
        QTreeWidgetItem* dimension_row{};
        for(QTreeWidgetItemIterator it(tree);*it;++it)
            if((*it)->data(0,Qt::UserRole).toString().toStdString()==end_frame.id+":difference:first")dimension_row=*it;
        check(dimension_row,"Converted end correction dimension row missing");
        tree->setCurrentItem(dimension_row);flush();
        QKeyEvent remove(QEvent::KeyPress,Qt::Key_Delete,Qt::NoModifier);
        QApplication::sendEvent(&window,&remove);flush();
        check(window.active_sketch_for_test()->dimensions.size()+1==end_frame.dimensions.size(),
            "Converted endpoint dimension was not deleted");
        // Locate a real preceding source face whose intersection crosses the
        // endpoint's local X support. Selection and C below use mouse events.
        std::optional<kernel::FaceReference> contact_face;
        kernel::Vec3 face_center{};double expected_x{};
        const auto& visible_input=view->mesh();
        kernel::ViewerReferenceGeometry input;
        input.vertices=visible_input.vertices;
        input.triangles=visible_input.triangles;
        input.triangle_references=visible_input.triangle_references;
        std::set<std::pair<std::string,std::string>> checked_faces;
        double nearest=std::numeric_limits<double>::infinity();
        for(std::size_t t=0;t<visible_input.triangle_references.size();++t) {
            const auto& face=visible_input.triangle_references[t];
            if(face.owner_id!=contact_support.id)continue;
            if(face.owner_id==bend_id||!checked_faces.emplace(face.owner_id,face.semantic_key).second)continue;
            const auto paths=end_frame.intersect_external_face(input,face);
            if(!paths||paths->size()!=1||paths->front().size()<2)continue;
            const auto a=paths->front().front(),b=paths->front().back();
            if(std::ranges::any_of(paths->front(),[&](const auto& p) {
                return std::abs((p[0]-a[0])*(b[1]-a[1])-(p[1]-a[1])*(b[0]-a[0]))>1e-6;
            }))continue;
            // External finite curves retain their real domain. Test a real
            // crossing, not an extrapolation beyond the selected source face.
            if(std::abs(a[1]-b[1])<1e-6||a[1]*b[1]>1e-8)continue;
            const double x=a[0]-a[1]*(b[0]-a[0])/(b[1]-a[1]);
            const double distance=std::abs(x-end_frame.find_point(point_id)->x);
            if(distance>=nearest||distance>20)continue;
            nearest=distance;contact_face=face;expected_x=x;face_center={};
            for(unsigned corner=0;corner<3;++corner) {
                const auto p=visible_input.vertices.at(visible_input.triangles.at(t*3+corner));
                face_center.x+=p.x/3;face_center.y+=p.y/3;face_center.z+=p.z/3;
            }
        }
        check(contact_face.has_value(),"Converted end fixture has no crossing source face");
        const auto mouse=[&](QPointF p,QEvent::Type type,Qt::MouseButton button,Qt::MouseButtons buttons=Qt::NoButton) {
            QMouseEvent event(type,p,QPointF(view->mapToGlobal(p.toPoint())),button,
                type==QEvent::MouseButtonPress?Qt::MouseButtons(button):buttons,Qt::NoModifier);
            QApplication::sendEvent(view,&event);flush();
        };
        const auto pick=[&](kernel::Vec3 position,const std::string& owner,const std::string& key,viewer::CandidateKind kind) {
            const auto p=project(position);mouse(p,QEvent::MouseMove,Qt::NoButton);
            const auto candidates=view->selection_candidates_at(p);
            std::cout<<"Converted endpoint pick "<<owner<<' '<<key<<" candidates="<<candidates.size()<<std::endl;
            const auto matches=[&](const auto& c){return c.owner_id==owner&&c.semantic_key==key&&c.kind==kind;};
            check(std::ranges::any_of(candidates,matches),
                "Converted endpoint contact candidate is absent from the real picker");
            for(std::size_t cycle=0;cycle<candidates.size()&&(!view->hovered_candidate()||!matches(*view->hovered_candidate()));++cycle) {
                mouse(p,QEvent::MouseButtonPress,Qt::RightButton);mouse(p,QEvent::MouseButtonRelease,Qt::RightButton);
            }
            check(view->hovered_candidate()&&matches(*view->hovered_candidate()),"Converted endpoint contact cycling chose another identity");
            mouse(p,QEvent::MouseButtonPress,Qt::LeftButton);mouse(p,QEvent::MouseButtonRelease,Qt::LeftButton);
        };
        view->set_view_direction({1,-1,-1},0);view->fit_all();flush();
        QEventLoop contact_camera;QTimer::singleShot(950,&contact_camera,&QEventLoop::quit);contact_camera.exec();flush();
        window.findChild<QAction*>("sketchIntersectionReferenceAction")->trigger();flush();
        pick(face_center,contact_face->owner_id,contact_face->semantic_key,viewer::CandidateKind::Face);
        const auto* intersected=window.active_sketch_for_test();
        const auto intersection=std::ranges::find_if(intersected->external_references,[](const auto& r){return r.intersection.has_value();});
        check(intersection!=intersected->external_references.end()&&!intersection->broken&&intersection->cached_points.size()==2,
            "Embedded Bend face intersection did not create one valid reference line");
        const auto reference=*intersection;
        const auto& cached=reference.cached_points;
        const auto midpoint=intersected->world_point((cached[0][0]+cached[1][0])/2,(cached[0][1]+cached[1][1])/2);
        const auto edge=std::ranges::find_if(view->mesh().edges,[&](const auto& e){return e.reference.owner_id==end_frame.id&&
            e.reference.semantic_key=="external_edge:"+reference.id;});
        check(edge!=view->mesh().edges.end()&&edge->points.size()>=2,"Embedded intersection line is absent from Sketch display");
        for(const auto& p:edge->points) {
            const auto delta=kernel::Vec3{p.x-intersected->resolved_origin.x,p.y-intersected->resolved_origin.y,p.z-intersected->resolved_origin.z};
            const auto n=intersected->resolved_normal;
            check(std::abs(delta.x*n.x+delta.y*n.y+delta.z*n.z)<1e-6,"Intersection line is drawn outside its Sketch plane");
        }
        window.findChild<QAction*>("sketchCoincidentAction")->trigger();flush();
        const auto* endpoint=window.active_sketch_for_test()->find_point(point_id);
        pick(window.active_sketch_for_test()->world_point(endpoint->x,endpoint->y),end_frame.id,"point:"+point_id,viewer::CandidateKind::SketchPoint);
        pick(midpoint,end_frame.id,"external_edge:"+reference.id,viewer::CandidateKind::SketchExternalReference);
        const auto* contacted=window.active_sketch_for_test();
        if(std::ranges::none_of(contacted->constraints,[&](const auto& c){return !c.suppressed&&
            c.kind==sketcher::ConstraintKind::PointOnLine&&c.geometry_id==reference.id&&c.first_point_id==point_id;})) {
            std::ofstream(parent/"endpoint-contact-sketch.json")<<contacted->serialized();
            window.grab().save(QString::fromStdWString((parent/"endpoint-contact-failure.png").wstring()));
            std::cerr<<"Endpoint C wanted "<<point_id<<" x="<<expected_x<<" source="<<reference.id<<'\n';
            for(auto* label:window.findChildren<QLabel*>())if(label->isVisible()&&!label->text().isEmpty())
                std::cerr<<"Endpoint C status "<<label->text().toStdString()<<'\n';
            try {auto probe=*contacted;static_cast<void>(probe.add_point_on_line_constraint(point_id,reference.id));
                std::cerr<<"Endpoint C native probe succeeded\n";}
            catch(const std::exception& error){std::cerr<<"Endpoint C native probe: "<<error.what()<<'\n';}
        }
        check(std::ranges::any_of(contacted->constraints,[&](const auto& c){return !c.suppressed&&
            c.kind==sketcher::ConstraintKind::PointOnLine&&c.geometry_id==reference.id&&c.first_point_id==point_id;}),
            "C did not bind the ordinary Bend endpoint to the intersection");
        check(std::abs(contacted->find_point(point_id)->x-expected_x)<1e-5&&
            std::abs(contacted->find_point(point_id)->y)<1e-6,"Embedded C did not satisfy both support equations");
        window.findChild<QAction*>("finishSketchAction")->trigger();flush();
        check(properties->isVisible()&&!window.active_sketch_for_test(),"Intersection-driven Bend cannot leave Sketcher");
        properties->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        check(!window.findChild<QDialog*>("bendPropertiesDialog"),"Intersection-driven Bend cannot commit");
        window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
        const auto contacted_part=document::PartDocument::load(path);
        const auto* saved_support=contacted_part.find_container(contact_support.id);
        check(saved_support&&*saved_support==contact_support,"Endpoint C modified its source feature");
        const auto stored=sketcher::Sketch::from_serialized(contacted_part.find_container(bend_id)->bend.auxiliary_sketches[1]);
        check(std::abs(stored.find_point(point_id)->x-expected_x)<1e-5&&
            std::ranges::none_of(stored.dimensions,[&](const auto& d){return d.id==end_frame.id+":difference:first";}),
            "Commit/reopen recreated the deleted dimension or lost the C endpoint");
        std::cout<<"Converted Bend endpoint face intersection display, C selection, equations and commit passed\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}

// Verify a saved production case without controlling the user's desktop.
static int verify_sheet_reference_tree_ui(QApplication& application,
        const std::filesystem::path& parent) {
    using namespace zima;
    const auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    try {
        const auto source=std::filesystem::path(qEnvironmentVariable("ZIMA_VERIFY_SHEET_REFERENCE_TREE").toStdWString());
        const auto path=parent/"sheet-reference-tree-copy.prtz";
        std::filesystem::copy_file(source,path,std::filesystem::copy_options::overwrite_existing);
        const auto initial=document::PartDocument::load(path);
        std::vector<std::string> attached;
        for(const auto& f:initial.history)
            if(!f.suppressed&&((f.feature_kind==document::FeatureKind::Bend&&f.bend.sheet_attachment)||
               (f.feature_kind==document::FeatureKind::Flat&&f.flat.sheet_attachment)||
               (f.feature_kind==document::FeatureKind::SheetProfile&&f.sheet_profile.sheet_attachment)))attached.push_back(f.id);
        check(!attached.empty(),"Tree fixture has no sheet attachments");
        app::AssemblyWorkspaceWindow window(QString::fromStdWString(parent.wstring()));
        window.setAttribute(Qt::WA_DontShowOnScreen);window.resize(1600,1000);window.show();
        check(window.open_document_path(QString::fromStdWString(path.wstring())),"Cannot open Tree fixture");flush();
        check(activate_test_body(application,window,initial.body_history.active_body_id()),"Cannot activate Tree fixture Body");
        window.findChild<QAction*>("applicationModeAction2")->trigger();flush();
        const auto row=[&](const std::string& id) {
            auto* tree=window.findChild<QTreeWidget*>("documentTree");
            for(QTreeWidgetItemIterator it(tree);*it;++it)
                if((*it)->data(0,Qt::UserRole).toString().toStdString()==id&&(*it)->data(0,Qt::UserRole+3)=="part-container")return *it;
            return static_cast<QTreeWidgetItem*>(nullptr);
        };
        const auto verify=[&](const char* phase) {
            for(const auto& id:attached) {
                auto* item=row(id);check(item,"Attached feature is missing from Tree");
                if(item->data(0,app::missing_reference_role).toBool())
                    throw std::runtime_error(std::string(phase)+": red Tree row "+item->text(0).toStdString());
            }
            std::cout<<"Sheet reference Tree "<<phase<<": "<<attached.size()<<" valid rows\n"<<std::flush;
        };
        verify("open");
        for(const auto& id:attached) {
            // Converted children are controlled by Sheet from Body. Their
            // derived Properties are intentionally not independently editable.
            if(initial.sheet_from_body_child_bound(id)||!initial.find_container(id)->sheet_profile_binding.parent_id.empty())continue;
            window.show_tree_item_properties(row(id));flush();
            auto* dialog=window.findChild<QDialog*>("bendPropertiesDialog");
            if(!dialog)dialog=window.findChild<QDialog*>("flatPropertiesDialog");
            if(!dialog)dialog=window.findChild<QDialog*>("sheetProfilePropertiesDialog");
            check(dialog,"Cannot reopen sheet attachment Properties");
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();
            verify("Properties Cancel");
        }
        window.findChild<QAction*>("regenerateDocumentAction")->trigger();flush();verify("Regenerate");
        window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
        std::vector<kernel::BodyResult> cache;const auto saved=document::PartDocument::load(path,&cache);
        check(!cache.empty()&&cache.back().calculation_errors.empty(),"Tree fixture regeneration failed material calculation");
        for(const auto& id:attached)check(saved.find_container(id)->placement.reference_valid,
            "Tree fixture lost a placement during Regenerate/save");
        app::AssemblyWorkspaceWindow reopened(QString::fromStdWString(parent.wstring()));
        reopened.setAttribute(Qt::WA_DontShowOnScreen);reopened.show();
        check(reopened.open_document_path(QString::fromStdWString(path.wstring())),"Cannot reopen Tree result");flush();
        auto* tree=reopened.findChild<QTreeWidget*>("documentTree");
        for(QTreeWidgetItemIterator it(tree);*it;++it)
            if((*it)->data(0,Qt::UserRole+3)=="part-container")
                check(!(*it)->data(0,app::missing_reference_role).toBool(),"Saved result reopened with red Tree row");
        std::cout<<"Sheet reference Tree save/reopen passed\n";return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
