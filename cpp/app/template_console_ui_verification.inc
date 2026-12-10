// Shared by the full Console suite and its focused native-template check.
static int verify_template_console_ui(QApplication& application,AssemblyWorkspaceWindow& window,
        const std::filesystem::path& directory,const std::string& stem) {
    const auto check=[](bool condition,const char* message){if(!condition)throw std::runtime_error(message);};
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    const auto run=[&](const QString& command){
        auto result=window.execute_console_command(command);
        if(!result.ok)throw std::runtime_error(command.toStdString()+": "+result.code+": "+result.message);
        return result;
    };
    const auto json_run=[&](const char* command,commands::Json arguments) {
        return run(QString::fromStdString(commands::Json{{"command",command},{"arguments",std::move(arguments)}}.dump()));
    };
    auto* model_tree=window.findChild<QTreeWidget*>("documentTree");
    check(model_tree,"Native template Tree missing");window.showMaximized();flush();
    try {
        const auto component_menu_action=[&](const std::string& container,const char* node_kind,const char* role,const char* action_name) {
            QTreeWidgetItem* item=nullptr;
            for(QTreeWidgetItemIterator it(model_tree);*it;++it)if((*it)->data(0,Qt::UserRole).toString().toStdString()==container&&
                (*it)->data(0,Qt::UserRole+3).toString()==node_kind&&(*it)->data(0,Qt::UserRole+5).toString()==role){item=*it;break;}
            check(item,"Opening component missing from Tree");model_tree->clearSelection();model_tree->setCurrentItem(item);item->setSelected(true);model_tree->scrollToItem(item);flush();
            bool invoked=false;QString issue;QStringList offered;QTimer messages;messages.setInterval(10);
            QObject::connect(&messages,&QTimer::timeout,[&]{if(auto* box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget())){issue=box->text();box->accept();}});
            QTimer timeout;timeout.setSingleShot(true);QObject::connect(&timeout,&QTimer::timeout,[&]{if(auto* menu=qobject_cast<QMenu*>(QApplication::activePopupWidget()))menu->close();});
            messages.start();timeout.start(8000);
            QTimer::singleShot(0,&window,[&]{auto* menu=qobject_cast<QMenu*>(QApplication::activePopupWidget());if(!menu)return;
                for(auto* action:menu->actions())offered.append(action->objectName()+":"+action->text());
                if(!action_name){invoked=true;menu->close();return;}
                for(auto* action:menu->actions())if(action->objectName()==action_name){invoked=true;menu->setActiveAction(action);QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);QApplication::sendEvent(menu,&enter);return;}menu->close();});
            const auto menu_position=model_tree->visualItemRect(item).center();
            check(model_tree->itemAt(menu_position)==item,"Context menu row is not visible");
            model_tree->customContextMenuRequested(menu_position);messages.stop();timeout.stop();flush();
            if(!invoked||!issue.isEmpty())throw std::runtime_error(std::string("Tree context menu failed: ")+(action_name?action_name:"dismiss")+"; offered="+offered.join(", ").toStdString()+"; issue="+issue.toStdString());
        };
        for(const bool title:{false,true}) {
            const std::string name=stem+(title?"-template-title":"-template-frame"),suffix=title?".tblz":".frmz";
            const auto created=json_run("template.new",{{"kind",title?"title_block":"drawing_format"},{"name",name}}).data;flush();
            QPointer<QDialog> template_editor;
            const auto enter_template_sketch=[&] {
            // Native Part-based libraries enter their owned Sketch through
            // the ordinary properties window before drawing tools are enabled.
            QTreeWidgetItem* template_sketch_row=nullptr;
            for(QTreeWidgetItemIterator it(model_tree);*it;++it)
                if((*it)->data(0,Qt::UserRole+3)=="part-sketch"&&
                    (*it)->data(0,Qt::UserRole).toString().toStdString()==created.at("sketch").get<std::string>())
                    {template_sketch_row=*it;break;}
            check(template_sketch_row,"Template owned Sketch is absent from Tree");
            window.show_tree_item_properties(template_sketch_row);flush();
            QDialog* sketch_editor=nullptr;
            QPushButton* open_sketch=nullptr;
            for(auto* candidate:window.findChildren<QDialog*>())
                if(candidate->isVisible()) {
                    auto* button=candidate->findChild<QPushButton*>("sketchOpenButton");
                    if(!button)button=candidate->findChild<QPushButton*>("featureSketchButton");
                    if(button){sketch_editor=candidate;open_sketch=button;break;}
                }
            check(sketch_editor&&sketch_editor->isVisible(),"Template owned Sketch Properties did not open");
            template_editor=sketch_editor;
            check(open_sketch&&open_sketch->isEnabled(),"Template owned Sketch editor unavailable");
            open_sketch->click();flush();
            };
            const auto leave_template_sketch=[&](bool commit) {
                auto* finish=window.findChild<QAction*>("finishSketchAction");
                check(finish&&finish->isEnabled(),"Template Sketch finish unavailable");finish->trigger();flush();
                check(template_editor&&template_editor->isVisible(),"Template Sketch Properties did not resume");
                template_editor->findChild<QDialogButtonBox*>()->button(commit?QDialogButtonBox::Ok:QDialogButtonBox::Cancel)->click();flush();
                check(!template_editor||!template_editor->isVisible(),"Template Sketch confirmation did not close");
            };
            enter_template_sketch();
            const auto operations=commands::Json::array({{{"command","sketch.segment.create"},{"arguments",{{"first",{0,0}},{"second",{-20,0}}}}},
                {{"command","sketch.text.create"},{"arguments",{{"value","Console template"},{"position",{-5,3}},{"height_mm",2.5}}}}});
            const commands::Json batch={{"command","template.sketch.edit"},{"arguments",{{"operations",operations}}}};
            auto* line_action=window.findChild<QAction*>("sketchSegmentAction");check(line_action&&line_action->isEnabled(),"Missing enabled template line action");line_action->trigger();flush();
            check(window.execute_console_command(QString::fromStdString(batch.dump())).code=="editing_in_progress","Template command overwrote active drawing tool");
            window.findChild<QAction*>("viewSelectionAction")->trigger();flush();
            check(window.execute_console_command(QString::fromStdString(batch.dump())).code=="editing_in_progress","Template batch overwrote an owned Sketch draft");
            leave_template_sketch(false);
            const auto made=run(QString::fromStdString(batch.dump())).data;flush();const auto text_id=made.at("results")[1].at("text").get<std::string>();
            enter_template_sketch();
            const auto edit_text=[&]() {
                QTreeWidgetItem* item=nullptr;for(QTreeWidgetItemIterator it(model_tree);*it;++it)if((*it)->data(0,Qt::UserRole).toString().toStdString()==text_id){item=*it;break;}
                check(item,"Template text missing from Tree");component_menu_action(text_id,"sketch-geometry","",nullptr);
                check(!window.findChild<QDialog*>("sketchTextProperties"),"Dismissing text menu opened Properties");
                component_menu_action(text_id,"sketch-geometry","","sketchGeometryPropertiesAction");
                auto* dialog=window.findChild<QDialog*>("sketchTextProperties");check(dialog&&dialog->isVisible(),"Template text Properties did not open");return dialog;
            };
            auto* dialog=edit_text();check(dialog->findChild<QDoubleSpinBox*>("sketchTextHeight")->value()==2.5,"Template Properties lost CLI text size");
            check(window.execute_console_command("template.save").code=="editing_in_progress","Template save interrupted Properties");
            dialog->findChild<QDoubleSpinBox*>("sketchTextHeight")->setValue(4);
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();
            dialog=edit_text();check(dialog->findChild<QDoubleSpinBox*>("sketchTextHeight")->value()==2.5,"Template Cancel changed text");
            dialog->findChild<QDoubleSpinBox*>("sketchTextHeight")->setValue(4);dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            leave_template_sketch(true);
            run("template.save");const auto file=directory/(name+suffix);
            const auto load=[&check](const std::filesystem::path& path) {
                const auto native=zima::test::load_part_with_properties(path);
                const auto found=std::ranges::find_if(native.sketches,[](const auto& sketch){return sketch.drawing_template.has_value();});
                check(found!=native.sketches.end(),"Saved native template has no owned Sketch");return *found;
            };
            check(load(file).texts.front().height==4,"GUI template edit did not persist through CLI Save");
            run("undo");run("template.save");check(load(file).texts.front().height==2.5,"Template GUI edit did not Undo once");
            run("redo");json_run("template.save",{{"path",name+"-copy"+suffix},{"copy",true}});flush();
            check(load(directory/(name+"-copy"+suffix)).texts.front().height==4,"Template Copy lost GUI changes");
            json_run("close",{{"discard",true}});flush();json_run("template.open",{{"path",name+suffix}});flush();
            check(json_run("template.get",commands::Json::object()).data.at("sketch")==created.at("sketch"),"GUI template reopen lost Sketch identity");
            if(title) {
                const auto logo=directory/(name+".svg");{std::ofstream out(logo);out<<R"(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 4 2"><rect width="4" height="2" fill="red"/></svg>)";}
                const auto image=json_run("template.image.create",{{"path",logo.filename().string()},{"x_mm",10},{"y_mm",20},{"width_mm",20}}).data;
                const auto image_id=image.at("image").get<std::string>();flush();
                enter_template_sketch();
                const auto get_image=[&](){return json_run("template.image.get",{{"image",image_id}}).data;};
                const auto image_dialog=[&](){component_menu_action(image_id,"template-image","","templateImagePropertiesAction");auto* dialog=window.findChild<QDialog*>("templateImageDialog");check(dialog&&dialog->isVisible(),"Template image Properties missing");return dialog;};
                auto* image_properties=image_dialog();auto* width=image_properties->findChild<QDoubleSpinBox*>("templateImageValue2");auto* height=image_properties->findChild<QDoubleSpinBox*>("templateImageValue3");
                check(width->value()==20&&height->value()==10,"Image Properties lost CLI dimensions");width->setValue(24);check(height->value()==12,"GUI aspect ratio differs from CLI");
                check(window.execute_console_command(QString::fromStdString(commands::Json({{"command","template.image.remove"},{"arguments",{{"image",image_id}}}}).dump())).code=="editing_in_progress","Image command interrupted Properties");
                image_properties->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();check(get_image().at("width_mm")==20,"Image Cancel committed a preview");
                image_properties=image_dialog();image_properties->findChild<QDoubleSpinBox*>("templateImageValue2")->setValue(24);image_properties->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
                check(get_image().at("width_mm")==20,"Image child OK escaped the owned Sketch draft");
                leave_template_sketch(true);
                check(get_image().at("width_mm")==24&&get_image().at("height_mm")==12,"Image GUI OK did not reach command data");run("undo");check(get_image().at("width_mm")==20,"Image edit Undo failed");run("redo");
                json_run("template.image.set",{{"image",image_id},{"value_locks",{"height"}}});flush();enter_template_sketch();image_properties=image_dialog();height=image_properties->findChild<QDoubleSpinBox*>("templateImageValue3");width=image_properties->findChild<QDoubleSpinBox*>("templateImageValue2");
                check(height->isReadOnly(),"CLI image numeric lock did not reach GUI");width->setValue(30);check(width->value()==24&&height->value()==12,"Image aspect change ignored locked height");
                image_properties->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();
                leave_template_sketch(false);
                const auto region_id=json_run("template.region.create",{{"x_mm",0},{"y_mm",0},{"width_mm",50},{"height_mm",8},{"direction","left"}}).data.at("region").get<std::string>();flush();
                enter_template_sketch();
                const auto region_dialog=[&](){component_menu_action(region_id,"template-repeat-region","","templateRegionPropertiesAction");auto* dialog=window.findChild<QDialog*>("templateRepeatRegionDialog");check(dialog&&dialog->isVisible(),"Template region Properties missing");return dialog;};
                auto* region_properties=region_dialog();region_properties->findChild<QDoubleSpinBox*>("templateRegionValue4")->setValue(12);region_properties->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();
                check(json_run("template.region.get",{{"region",region_id}}).data.at("step_mm")==8,"Region Cancel changed pitch");
                region_properties=region_dialog();region_properties->findChild<QDoubleSpinBox*>("templateRegionValue4")->setValue(12);auto* direction=region_properties->findChild<QComboBox*>("templateRegionDirection");direction->setCurrentIndex(direction->findData("down"));region_properties->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
                check(json_run("template.region.get",{{"region",region_id}}).data.at("step_mm")==8,"Region child OK escaped the owned Sketch draft");
                region_properties=region_dialog();
                check(region_properties->findChild<QDoubleSpinBox*>("templateRegionValue4")->value()==12,
                    "Reopening region Properties lost its pending pitch");
                region_properties->reject();flush();
                window.findChild<QAction*>("undoAction")->trigger();flush();
                region_properties=region_dialog();
                check(region_properties->findChild<QDoubleSpinBox*>("templateRegionValue4")->value()==8,"Region draft Undo failed");
                region_properties->reject();flush();window.findChild<QAction*>("redoAction")->trigger();flush();
                region_properties=region_dialog();
                check(region_properties->findChild<QDoubleSpinBox*>("templateRegionValue4")->value()==12,"Region draft Redo failed");
                region_properties->reject();flush();leave_template_sketch(false);
                check(json_run("template.region.get",{{"region",region_id}}).data.at("step_mm")==8,"Parent Cancel committed a region draft");
                enter_template_sketch();region_properties=region_dialog();
                const std::array<double,5> region_values{-7,3,44,9,12};
                for(std::size_t i=0;i<region_values.size();++i)
                    region_properties->findChild<QDoubleSpinBox*>(QString("templateRegionValue%1").arg(i))->setValue(region_values[i]);
                direction=region_properties->findChild<QComboBox*>("templateRegionDirection");direction->setCurrentIndex(direction->findData("down"));
                region_properties->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
                leave_template_sketch(true);
                const auto committed_region=json_run("template.region.get",{{"region",region_id}}).data;
                const std::array<const char*,5> region_keys{"x_mm","y_mm","width_mm","height_mm","step_mm"};
                for(std::size_t i=0;i<region_values.size();++i)
                    check(committed_region.at(region_keys[i])==region_values[i],"Region GUI OK lost numeric input");
                run("undo");check(json_run("template.region.get",{{"region",region_id}}).data.at("step_mm")==8,"Region parent OK was not one Undo step");
                run("redo");check(json_run("template.region.get",{{"region",region_id}}).data==committed_region,"Region parent Redo lost exact properties");
                json_run("template.region.set",{{"region",region_id},{"value_locks",{"x","y","width","height","step"}}});
                enter_template_sketch();region_properties=region_dialog();
                for(std::size_t i=0;i<region_values.size();++i)
                    check(region_properties->findChild<QDoubleSpinBox*>(QString("templateRegionValue%1").arg(i))->isReadOnly(),
                        "Region numeric lock did not reach its owned draft editor");
                region_properties->reject();flush();leave_template_sketch(false);run("undo");
                for(const bool commit_new:{false,true}) {
                    enter_template_sketch();
                    auto* action=window.findChild<QAction*>("templateRepeatRegionAction");
                    auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QWidget*>("modelWorkspace"));
                    check(action&&action->isEnabled()&&view,"Native title-block region creation unavailable");
                    action->trigger();flush();
                    for(const auto fraction:{QPointF(.35,.35),QPointF(.55,.45)}) {
                        const QPointF local(fraction.x()*view->width(),fraction.y()*view->height());
                        const QPointF global=view->mapToGlobal(local.toPoint());
                        QMouseEvent press(QEvent::MouseButtonPress,local,global,Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
                        QMouseEvent release(QEvent::MouseButtonRelease,local,global,Qt::LeftButton,Qt::NoButton,Qt::NoModifier);
                        QApplication::sendEvent(view,&press);QApplication::sendEvent(view,&release);flush();
                    }
                    auto* pending=window.findChild<QDialog*>("templateRepeatRegionDialog");
                    check(pending&&pending->isVisible(),"Native two-corner region creation did not open Properties");
                    pending->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
                    check(json_run("template.region.list",commands::Json::object()).data.at("total")==1,
                        "New region escaped the owned draft before parent OK");
                    leave_template_sketch(commit_new);
                    check(json_run("template.region.list",commands::Json::object()).data.at("total")==size_t(commit_new?2:1),
                        "New region ignored parent OK/Cancel");
                    if(commit_new) {
                        run("undo");check(json_run("template.region.list",commands::Json::object()).data.at("total")==1,
                            "New region parent confirmation was not one Undo step");
                        run("redo");check(json_run("template.region.list",commands::Json::object()).data.at("total")==2,
                            "New region parent Redo failed");run("undo");
                    }
                }
                enter_template_sketch();component_menu_action(image_id,"template-image","","templateImageRemoveAction");leave_template_sketch(true);
                check(json_run("template.image.list",commands::Json::object()).data.at("total")==0,"GUI image removal failed");run("undo");flush();
                enter_template_sketch();component_menu_action(region_id,"template-repeat-region","","templateRegionRemoveAction");
                check(json_run("template.region.list",commands::Json::object()).data.at("total")==1,"Region removal escaped the draft");
                leave_template_sketch(false);
                check(json_run("template.region.get",{{"region",region_id}}).data==committed_region,"Parent Cancel lost a removed region");
                enter_template_sketch();component_menu_action(region_id,"template-repeat-region","","templateRegionRemoveAction");leave_template_sketch(true);
                check(json_run("template.region.list",commands::Json::object()).data.at("total")==0,"GUI region removal failed");run("undo");flush();run("template.save");
                const auto saved=load(file);check(saved.drawing_template->images.front().id==image_id&&saved.drawing_template->images.front().value_locks.contains("height")&&saved.drawing_template->repeat_regions.front().id==region_id&&saved.drawing_template->repeat_regions.front().direction=="down","GUI object save lost identity or metadata");
            }

            json_run("close",{{"discard",true}});flush();
        }
        std::cout<<"Native template Console/GUI editing, cancellation, Undo/Redo and persistence passed\n";
        return 0;
    } catch(const std::exception& error) {
        window.grab().save(QString::fromStdString(document::path_to_utf8(directory/"template-console-failure.png")));
        std::cerr<<"Native template Console contract: "<<error.what()<<'\n';return 1;
    }
}
