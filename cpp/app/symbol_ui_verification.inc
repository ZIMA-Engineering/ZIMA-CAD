int verify_symbol_ui(QApplication& application,zima::app::AssemblyWorkspaceWindow& window,const std::filesystem::path& directory) {
    using namespace zima;
    const auto check=[](bool value,const char* message){if(!value)throw std::runtime_error(message);};
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    const auto settle_view=[&]{QEventLoop animation;QTimer::singleShot(950,&animation,&QEventLoop::quit);animation.exec();flush();};
    try {
        {
            viewer::MeshView probe;probe.resize(640,480);
            kernel::AnnotationStroke annotation;annotation.kind=1;annotation.role=1;
            annotation.grip={12,16,0};annotation.direction_tip={1,1,1};annotation.right=10;
            kernel::ViewerEdge edge;edge.reference={"fixed-leader","symbol:fixed-leader",{}};edge.annotation=annotation;
            kernel::ViewerMesh mesh;mesh.edges.push_back(edge);probe.set_mesh(mesh,false);
            probe.set_symbol_handle_callbacks([&]()->std::optional<viewer::SymbolHandles>{
                return viewer::SymbolHandles{"fixed-leader",annotation.contact,annotation.grip,{0,0,1}};
            },{});
            for(float angle:{0.F,35.F,90.F,150.F}) {
                const auto rotation=QQuaternion::fromEulerAngles(angle,angle*.7F,angle*.3F);
                auto camera=probe.camera_state();camera[0]=rotation.scalar();camera[1]=rotation.x();camera[2]=rotation.y();camera[3]=rotation.z();camera[4]=50;
                probe.set_camera_state(camera);
                const auto contact=probe.symbol_handle_position(0),elbow=probe.symbol_handle_position(1);
                check(contact&&elbow&&std::abs(contact->x()-elbow->x())<.001,"Model edge leader is not vertical after orbit");
                const auto& points=probe.mesh().edges.front().points;
                const auto delta=kernel::dimension_sub(points.back(),points.front());
                check(std::abs(std::sqrt(kernel::dimension_dot(delta,delta))-20)<1e-5,"Model orbit changed leader length in mm");
                const double pixels=QLineF(*contact,*elbow).length();
                camera[4]=25;probe.set_camera_state(camera);
                const auto zoom_contact=probe.symbol_handle_position(0),zoom_elbow=probe.symbol_handle_position(1);
                check(zoom_contact&&zoom_elbow&&std::abs(QLineF(*zoom_contact,*zoom_elbow).length()-2*pixels)<.01,"Model leader does not zoom with its millimetre length");
            }
        }
        const auto prepare=[](auto& text){app::rebuild_sketch_text_contours(text,true);};
        const auto target=directory/"symbol-ui.tblz";
        drawing::save_template_sketch(drawing::create_template_sketch(true,"Symbols"),target);
        check(window.open_document_path(QString::fromStdString(document::path_to_utf8(target))),"Cannot open symbol fixture");window.show();flush();
        auto* insert=window.findChild<QAction*>("insertSymbolAction");auto* save=window.findChild<QAction*>("saveDocumentAction");
        auto* tree=window.findChild<QTreeWidget*>("documentTree");auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>("modelWorkspace"));
        check(insert&&insert->isEnabled()&&tree&&view&&save,"Symbol command unavailable");
        auto chosen_symbol=std::filesystem::current_path()/"config/symbols/drawing-conventions/ZE-PROJECTION-METHOD.symz";
        QTimer chooser;QObject::connect(&chooser,&QTimer::timeout,[&]{if(auto* file=window.findChild<QFileDialog*>()) {
            file->findChild<QLineEdit*>("fileNameEdit")->setText(QString::fromStdString(document::path_to_utf8(chosen_symbol)));
            QMetaObject::invokeMethod(file,"accept",Qt::QueuedConnection);chooser.stop();
        }});
        for(bool accept:{false,true}) {
            chooser.start(100);insert->trigger();chooser.stop();flush();auto* dialog=window.findChild<QDialog*>("symbolPropertiesDialog");
            check(dialog,"Symbol insertion dialog missing");check((dialog->windowFlags()&Qt::WindowType_Mask)==Qt::SubWindow,"Symbol uses a native property dialog");
            dialog->findChild<QDoubleSpinBox*>("symbolPlacement0")->setValue(25);
            dialog->findChild<QDoubleSpinBox*>("symbolPlacement1")->setValue(15);
            if(accept) {
                QMouseEvent confirm(QEvent::MouseButtonDblClick,QPointF(20,20),QPointF(view->mapToGlobal(QPoint(20,20))),Qt::MiddleButton,Qt::MiddleButton,Qt::NoModifier);
                QApplication::sendEvent(view,&confirm);
            }else dialog->reject();flush();save->trigger();flush();
            check(drawing::load_template_sketch(target,prepare).symbols.size()==(accept?1:0),"Symbol OK/Cancel did not preserve ownership");
        }
        const auto original=drawing::load_template_sketch(target,prepare).symbols.front();
        const auto select=[&](){QTreeWidgetItemIterator it(tree);while(*it){auto* item=*it++;if(item->data(0,Qt::UserRole+3)=="sketch-symbol"){tree->setCurrentItem(item);return item;}}return static_cast<QTreeWidgetItem*>(nullptr);};
        auto* item=select();check(item,"Symbol Tree row missing");flush();
        check(view->confirmed_candidate()&&view->confirmed_candidate()->kind==viewer::CandidateKind::Symbol,"Tree did not select symbol in View");
        for(const QString language:{"cs","en","de","fr","ru","it","pl"}) {
            auto settings=app::ApplicationSettings::load();settings.language=language;
            QSettings config(QString::fromStdString(document::path_to_utf8((directory/"symbol-language.ini"))),QSettings::IniFormat);config.setValue("Application/Language",language);config.sync();
            QTemporaryDir translated;QFile::copy(config.fileName(),translated.filePath("config.ini"));settings=app::ApplicationSettings::load(translated.path());
            app::apply_application_translations(application,settings);
            bool explode_localized=false;
            QTimer::singleShot(0,&window,[&] {
                auto* menu=qobject_cast<QMenu*>(QApplication::activePopupWidget());
                auto* action=window.findChild<QAction*>("explodeSketchSymbolAction");
                explode_localized=menu&&action&&menu->actions().contains(action)&&action->text()==settings.qt_translations.value("Rozložit symbol");
                if(menu)menu->close();
            });
            tree->customContextMenuRequested(tree->visualItemRect(select()).center());flush();
            check(explode_localized,"Explode context action does not follow the selected language");
            window.show_tree_item_properties(select());flush();auto* dialog=window.findChild<QDialog*>("symbolPropertiesDialog");check(dialog,"Cannot edit symbol");
            check(dialog->findChild<QCheckBox*>("symbolCadVariant")->text()==settings.qt_translations.value("Podle nastavení výkresu"),"Symbol translation differs");
            dialog->findChild<QDoubleSpinBox*>("symbolPlacement0")->setValue(99);dialog->reject();flush();save->trigger();flush();
            check(drawing::load_template_sketch(target,prepare).symbols.front()==original,"Symbol edit Cancel changed document");
            auto* text_options=new app::SketchTextPropertiesDialog(sketcher::Sketch::create_text(),std::array<double,2>{0,0},{},[](auto){},&window,true,false,std::nullopt,true);
            {
                auto locked=sketcher::Sketch::create_default();auto label=sketcher::Sketch::create_text();label.value="Pinned";
                app::rebuild_sketch_text_contours(label,false);locked.add_text(std::move(label));locked.set_point_fixed(locked.texts.front().anchor_point_id,true);
                const auto before=locked.serialized();
                auto* constrained=new app::SketchTextPropertiesDialog(locked.texts.front(),std::array<double,2>{0,0},{},[&](auto pending){locked.update_text(std::move(pending));},&window);
                constrained->show();constrained->set_anchor(10,0);flush();
                constrained->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
                const auto key=QStringLiteral("The text position is controlled by its anchor constraints.");
                auto* error=constrained->findChild<QLabel*>("sketchTextError");
                check(error&&settings.qt_translations.contains(key)&&error->text()==settings.qt_translations.value(key),"Constrained text error does not follow the selected language");
                check(locked.serialized()==before,"Rejected text Properties changed its fixed anchor");constrained->reject();flush();
            }
            const auto* readable=text_options->findChild<QComboBox*>("symbolTextDrawingOrientation");
            check(readable&&readable->itemText(0)==settings.qt_translations.value("Se značkou")&&readable->itemText(1)==settings.qt_translations.value("Zachovat čitelnost"),"Symbol text orientation translation differs");
            text_options->reject();flush();
            symbols::Placement translated_symbol;translated_symbol.symbol=original;
            auto* attachment_options=new app::SymbolAttachmentDialog(translated_symbol,[](auto){},&window,true);
            check(attachment_options->findChild<QCheckBox*>("symbolPerpendicularLeader")->text()==settings.qt_translations.value("Odkaz kolmý k entitě"),"Perpendicular leader translation differs");
            const auto* shelf=attachment_options->findChild<QComboBox*>("symbolShelfMode");
            auto* ending=attachment_options->findChild<QComboBox*>("symbolLeaderEnding");
            check(ending&&ending->itemText(0)==settings.qt_translations.value("Šipka")&&ending->itemText(1)==settings.qt_translations.value("Trojúhelník")&&ending->itemText(2)==settings.qt_translations.value("Tečka"),"Leader ending choices are untranslated");
            check(shelf&&shelf->itemText(0)==settings.qt_translations.value("Pod symbolem")&&shelf->itemText(1)==settings.qt_translations.value("K uchopovacímu bodu"),"Shelf choices are untranslated");
            auto* perpendicular=attachment_options->findChild<QCheckBox*>("symbolPerpendicularLeader");
            ending->setCurrentIndex(1);check(perpendicular->isChecked()&&!perpendicular->isEnabled()&&attachment_options->pending_placement().perpendicular_leader,"Triangle does not enforce perpendicular entry");
            ending->setCurrentIndex(0);check(perpendicular->isEnabled(),"Arrow retained the triangle input restriction");
            attachment_options->reject();flush();
            const auto weld_definition=symbols::Definition::load(std::filesystem::current_path()/"config/symbols/welding/ZE-WELDING-ISO2553.symz");
            sketcher::SymbolInstance weld;weld.id="localized-weld";weld.definition=weld_definition.serialized();weld.variant=weld_definition.default_variant;
            symbols::Placement weld_placement;weld_placement.symbol=weld;weld_placement.leader=true;
            auto* weld_options=new app::SymbolAttachmentDialog(weld_placement,[](auto){},&window);
            auto* around=weld_options->findChild<QCheckBox*>("symbolWeldAllAround");
            check(around&&around->text()==settings.qt_translations.value("Svar dokola"),"All-around option is untranslated");
            around->setChecked(true);check(weld_options->pending_placement().weld_all_around,"All-around checkbox does not update pending annotation");
            auto* variant=weld_options->findChild<QComboBox*>("symbolVariant");
            check(variant->itemText(variant->findData("FILLET/arrow_side")).endsWith(settings.qt_translations.value("ISO 2553 A — strana šipky")),"Weld arrow-side label is untranslated");
            check(variant->itemText(variant->findData("FILLET/other_side")).endsWith(settings.qt_translations.value("ISO 2553 A — opačná strana")),"Weld other-side label is untranslated");
            variant->setCurrentIndex(variant->findData("SPOT/interface"));
            check(variant->currentText()==settings.qt_translations.value("Resistance spot weld")&&
                around->isHidden()&&!weld_options->pending_placement().weld_all_around,"Spot label or all-around state");
            check(app::symbol_field_name(weld_definition,"Spot diameter")==settings.qt_translations.value("Spot weld diameter")&&
                app::symbol_field_name(weld_definition,"Spot series")==settings.qt_translations.value("Count (pitch), e.g. 3 (30)"),"Spot labels are untranslated");
            variant->setCurrentIndex(variant->findData("FILLET/arrow_side"));
            check(!around->isHidden()&&weld_options->pending_placement().weld_all_around,"Returning to fillet lost the all-around option");
            auto* contour=weld_options->findChild<QComboBox*>("symbolWeldContour");
            check(contour&&contour->count()==4&&contour->itemText(3)==settings.qt_translations.value("Concave weld face"),
                  "Missing localized weld contour");
            contour->setCurrentIndex(3);
            check(weld_options->pending_placement().symbol.variant=="FILLET/concave/arrow_side","Missing concave symbol");
            variant->setCurrentIndex(variant->findData("FLARE-V/both_sides"));
            check(weld_options->pending_placement().symbol.variant=="FLARE-V/concave/both_sides","Flare contour lost on side change");
            variant->setCurrentIndex(variant->findData("SPOT/interface"));
            check(contour->isHidden()&&weld_options->pending_placement().symbol.variant=="SPOT/interface","Spot inherited a contour");
            weld_options->reject();flush();
            auto* layout_dialog=new app::SymbolDialog(weld,{},[](auto){},&window);
            layout_dialog->enable_weld_layout([](const auto&,bool){});
            layout_dialog->show();flush();
            auto* options=layout_dialog->findChild<QComboBox*>("symbolVariant");
            auto* segments=layout_dialog->findChild<QCheckBox*>("weldSegments");
            check(segments&&segments->text()==settings.qt_translations.value("Insert dimensionable weld segments in the sketch"),
                "Segment layout option untranslated");
            segments->click();flush();
            for(const auto* key:{"Number of segments","Weld segment length","Pitch between starts"}) {
                const auto labels=layout_dialog->findChildren<QLabel*>();
                check(std::ranges::any_of(labels,[&](QLabel* l){return l->isVisible()&&l->text()==settings.qt_translations.value(key);}),
                    "Segment size labels untranslated");
            }
            options->setCurrentIndex(options->findData("SPOT/interface"));flush();
            auto* spots=layout_dialog->findChild<QCheckBox*>("spotWeldCircles");
            check(spots&&spots->isVisible()&&spots->text()==settings.qt_translations.value("Insert dimensionable circles in the sketch")&&
                !segments->isVisible(),"Spot layout option untranslated or fillet options visible");
            const auto* scroll=layout_dialog->findChild<QScrollArea*>("symbolPropertiesScroll");
            check(scroll->widget()->width()<=scroll->viewport()->width(),"Spot fields clipped on initial display");
            layout_dialog->reject();flush();

        }
        app::apply_application_translations(application,app::ApplicationSettings::load());
        window.show_tree_item_properties(select());flush();auto* dialog=window.findChild<QDialog*>("symbolPropertiesDialog");
        dialog->findChild<QCheckBox*>("symbolCadVariant")->setChecked(false);auto* variant=dialog->findChild<QComboBox*>("symbolVariant");variant->setCurrentIndex(variant->findData("third_angle"));
        dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();save->trigger();flush();
        const auto edited=drawing::load_template_sketch(target,prepare).symbols.front();check(edited.variant=="third_angle"&&!edited.use_cad_variant,"Symbol variant did not persist");
        view->clear_selection();view->fit_all();flush();
        const auto rendered=view->grabFramebuffer();
        rendered.save(QString::fromStdString(document::path_to_utf8((directory/"symbol-framebuffer.png"))));
        std::size_t symbol_pixels=0;
        for(int y=0;y<rendered.height();++y)for(int x=0;x<rendered.width();++x) {
            const auto color=rendered.pixelColor(x,y);
            // The current projection definition uses the green plotting pen;
            // orange Sketch axes cannot satisfy this geometry check.
            if(color.green()>150&&color.green()>color.red()*1.5&&color.green()>color.blue()*1.5)++symbol_pixels;
        }
        check(symbol_pixels>100,"Symbol geometry is stored but not painted in Sketcher");
        window.grab().save(QString::fromStdString(document::path_to_utf8((directory/"symbol-editor.png"))));
        const auto definition=symbols::projection_method();const auto editable=directory/"editable-symbol.symz";
        definition.save(editable);
        check(window.open_document_path(QString::fromStdString(document::path_to_utf8(editable))),"Cannot open native symbol document");flush();
        check(!insert->isEnabled(),"Symbol editor offers recursive symbol insertion");
        check(!window.findChild<QComboBox*>("symbolSketchChoice"),"Obsolete symbol Sketch dropdown remains");
        const auto enter_symbol_sketch=[&](const std::string& sketch_id){
            QTreeWidgetItem* item=nullptr;
            {
                QTreeWidgetItemIterator it(tree);
                while(*it){auto* candidate=*it++;if(candidate->data(0,Qt::UserRole).toString().toStdString()==sketch_id&&candidate->data(0,Qt::UserRole+3)=="part-sketch"){item=candidate;break;}}
            }
            check(item,"Native symbol Sketch is missing from its Body");window.show_tree_item_properties(item);flush();
            auto* open=window.findChild<QPushButton*>("sketchOpenButton");check(open,"Native Sketch properties unavailable");open->click();flush();
        };
        check(!document::PartDocument::load(editable).body_history.active_body_id().empty(),"Symbol opens without an active Body");
        const auto symbol_body=document::PartDocument::load(editable).body_history.active_body_id();
        const auto activate_symbol_body=[&](const std::string& body){
            const auto result=window.execute_console_command(QString::fromStdString(commands::Json{{"command","body.activate"},{"arguments",{{"body",body}}}}.dump()));flush();check(result.ok,"Symbol Body activation failed");};
        activate_symbol_body({});auto* symbol_tools=window.findChild<QToolBar*>("toolsToolbar");
        check(symbol_tools&&!symbol_tools->actions().contains(window.findChild<QAction*>("featureShortcut3Action")),"Symbol Body-list offers modeling commands");
        activate_symbol_body(symbol_body);
        check(symbol_tools->actions().contains(window.findChild<QAction*>("featureShortcut3Action")),"Symbol active Body lacks modeling commands");
        save->trigger();flush();
        check(symbols::Definition::load(editable).serialized()==definition.serialized(),"GUI Save changed variant metadata or native format");
        auto* create=window.findChild<QAction*>("newDocumentAction");check(create,"New document action unavailable");create->trigger();flush();
        auto* fresh=window.findChild<QDialog*>("newDocumentDialog");check(fresh,"New document dialog unavailable");
        bool offered=false;for(auto* radio:fresh->findChildren<QRadioButton*>())if(radio->property("documentType")=="symbol") {radio->setChecked(true);offered=true;}
        const auto fresh_name=QString("NEW-SYMBOL-%1").arg(QString::fromStdString(document::PartDocument::create_default().document_id)).toUpper();
        check(offered,"New Symbol document not offered");fresh->findChild<QLineEdit*>("newDocumentFileName")->setText(fresh_name);
        fresh->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        check(!window.findChild<QDialog*>("newDocumentDialog"),"New Symbol failed");save->trigger();flush();
        const auto fresh_path=directory/(fresh_name.toStdString()+".symz");
        check(std::filesystem::exists(fresh_path),"New Symbol GUI Save did not write SYMZ");
        check(symbols::Definition::load(fresh_path).insertion_point==std::array<double,2>{0,0},"New Symbol grip is not the origin");
        enter_symbol_sketch(symbols::Definition::load(fresh_path).sketches.front().id);
        auto* text_action=window.findChild<QAction*>("sketchTextAction");check(text_action&&text_action->isEnabled(),"Symbol text command unavailable");
        for(bool accept:{false,true}) {
            text_action->trigger();flush();
            auto* text_dialog=dynamic_cast<app::SketchTextPropertiesDialog*>(window.findChild<QDialog*>("sketchTextProperties"));
            check(text_dialog,"Symbol text editor missing");text_dialog->set_anchor(2,1);
            auto* orientation=text_dialog->findChild<QComboBox*>("symbolTextDrawingOrientation");
            check(orientation&&orientation->count()==2&&!orientation->currentData().toBool(),"Symbol text orientation option missing or enabled by default");
            orientation->setCurrentIndex(1);
            text_dialog->findChild<QPlainTextEdit*>("sketchTextValue")->setPlainText("Ra 3.2");
            auto* text_action_kind=text_dialog->findChild<QComboBox*>("textFieldAction");
            check(text_action_kind&&text_action_kind->findData("today")==-1,"Symbol text list settings are missing or offer an unsupported action");
            text_action_kind->setCurrentIndex(text_action_kind->findData("list"));
            text_dialog->findChild<QPlainTextEdit*>("textFieldChoices")->setPlainText("Ra 3.2\nRa 6.3");
            text_dialog->findChild<QCheckBox*>("textFieldAllowCustom")->setChecked(false);
            check(!text_dialog->findChild<QCheckBox*>("sketchTextFlipped")->isChecked(),"New symbol text is reflected");
            if(accept)text_dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();else text_dialog->reject();
            flush();save->trigger();flush();
            const auto authored=symbols::Definition::load(fresh_path);
            check(authored.sketches.front().texts.size()==(accept?1:0),"Symbol text OK/Cancel failed");
            check(authored.fields.size()==(accept?1:0),"Symbol text choice metadata did not follow OK/Cancel");
            if(accept) {
                check(authored.fields.begin()->second.choices==std::vector<std::string>{"Ra 3.2","Ra 6.3"}&&!authored.fields.begin()->second.allow_custom,"Symbol text choices were not saved");
                const auto& t=authored.sketches.front().texts.front();
                check(t.drawing_keep_readable&&t.value=="Ra 3.2"&&!t.modeling_geometry&&t.height==2.5&&!t.flipped,"Symbol text properties lost");
                auto rebuilt=t;app::rebuild_sketch_text_contours(rebuilt,true);
                check(rebuilt.contours==t.contours,"Symbol text orientation differs after evaluation/reopen");
                auto* reopened_text=new app::SketchTextPropertiesDialog(t,std::array<double,2>{t.anchor_x,t.anchor_y},{},[](auto){},&window,true,false,std::nullopt,true);
                auto* reopened_orientation=reopened_text->findChild<QComboBox*>("symbolTextDrawingOrientation");
                check(reopened_orientation&&reopened_orientation->currentData().toBool(),"Reopened text lost readable setting");
                reopened_orientation->setCurrentIndex(0);reopened_text->reject();flush();save->trigger();flush();
                check(symbols::Definition::load(fresh_path).sketches.front().texts.front().drawing_keep_readable,"Cancel changed saved text readability");
            }
        }
        auto* family_action=window.findChild<QAction*>("familyTableAction");check(family_action&&family_action->isEnabled(),"Symbol Family Table unavailable");
        for(bool accept:{false,true}) {
            family_action->trigger();flush();auto* family=window.findChild<QDialog*>("symbolFamilyDialog");check(family,"Symbol Family Table opened the model table");
            auto* table=family->findChild<QTableWidget*>("symbolFamilyTable");check(table&&table->rowCount()==1&&table->columnCount()==3,"Symbol Family Table did not expose Sketch/text visibility");
            family->findChild<QPushButton*>("symbolVariantAdd")->click();flush();
            const int row=table->currentRow();table->item(row,0)->setText("Hidden text");table->item(row,2)->setCheckState(Qt::Unchecked);
            const int old_height=table->height(),row_height=table->rowHeight(0);
            family->resize(family->width(),family->height()+60);flush();
            check(table->height()>=old_height+50&&table->rowHeight(0)==row_height,"Resizing the symbol table did not grow its viewport with fixed rows");
            window.grab().save(QString::fromStdString(document::path_to_utf8((directory/"symbol-family-table.png"))));
            if(accept) {
                QMouseEvent confirm(QEvent::MouseButtonDblClick,QPointF(20,20),QPointF(view->mapToGlobal(QPoint(20,20))),Qt::MiddleButton,Qt::MiddleButton,Qt::NoModifier);
                QApplication::sendEvent(view,&confirm);
            }else family->reject();flush();save->trigger();flush();
            const auto authored=symbols::Definition::load(fresh_path);
            check(authored.variants.size()==(accept?2:1),"Family Table OK/Cancel failed");
            if(accept) {
                check(authored.evaluate("Hidden text").front().texts.empty(),"Family text visibility was not evaluated");
                sketcher::SymbolInstance instance;instance.id="authored-ui";instance.definition=authored.serialized();instance.variant=authored.default_variant;
                auto* options=new app::SymbolDialog(instance,{},[](auto){},&window);options->show();flush();
                auto* field=options->findChild<QComboBox*>("symbolField:Ra 3.2");auto* variants=options->findChild<QComboBox*>("symbolVariant");
                check(field&&field->count()==2&&!field->isEditable()&&variants->count()==2,"Authored variant/text lists missing from insertion properties");
                variants->setCurrentIndex(variants->findData("Hidden text"));flush();check(!field->isVisible(),"Hidden text field still offered by insertion");
                options->reject();flush();
            }
        }
        view->fit_all();flush();
        window.grab().save(QString::fromStdString(document::path_to_utf8((directory/"symbol-authoring.png"))));
        auto model=document::PartDocument::create_default();auto cylinder=test::circular_feature(model,8,25);model.history.push_back(cylinder);model.insert_history_entry(document::PartHistoryKind::Feature,cylinder.id);
        kernel::OcctKernel kernel;const auto model_path=directory/"symbol-attachment.prtz";model.save(model_path,kernel.evaluate_history(model.kernel_operations()));
        check(window.open_document_path(QString::fromStdString(document::path_to_utf8(model_path))),"Cannot open model symbol fixture");flush();
        check(insert->isEnabled(),"Model symbol insertion unavailable");view->set_view_direction({1,-1,.5});view->fit_all();flush();
        for(bool accept:{false,true}) {
            chooser.start(100);insert->trigger();chooser.stop();flush();
            auto* attachment=dynamic_cast<app::SymbolAttachmentDialog*>(window.findChild<QDialog*>("symbolAttachmentDialog"));check(attachment,"Model symbol attachment dialog missing");
            check((attachment->windowFlags()&Qt::WindowType_Mask)==Qt::SubWindow,"Attachment uses native dialog");
            settle_view();
            std::optional<QPointF> hit;
            for(int y=8;y<view->height()&&!hit;y+=8)for(int x=8;x<view->width();x+=8){const QPointF p(x,y);if(attachment->geometry().contains(view->mapTo(&window,p.toPoint())))continue;const auto offered=view->selection_candidates_at(p);
                if(!offered.empty()&&offered.front().kind==viewer::CandidateKind::Face&&offered.front().owner_id==cylinder.id){hit=p;break;}}
            check(hit.has_value(),"Common picker did not offer symbol attachment face");const auto p=*hit;
            QCursor::setPos(view->mapToGlobal(p.toPoint()));flush();
            QMouseEvent move(QEvent::MouseMove,p,QPointF(view->mapToGlobal(p.toPoint())),Qt::NoButton,Qt::NoButton,Qt::NoModifier);QApplication::sendEvent(view,&move);
            QMouseEvent press(QEvent::MouseButtonPress,p,QPointF(view->mapToGlobal(p.toPoint())),Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
            QMouseEvent release(QEvent::MouseButtonRelease,p,QPointF(view->mapToGlobal(p.toPoint())),Qt::LeftButton,Qt::NoButton,Qt::NoModifier);
            QApplication::sendEvent(view,&press);QApplication::sendEvent(view,&release);flush();
            if(!attachment->pending_placement().reference){window.grab().save(QString::fromStdString(document::path_to_utf8((directory/"symbol-pick-failure.png"))));
                const auto offered=view->offered_candidate();std::cerr<<"Pick: "<<p.x()<<","<<p.y()<<" active="<<attachment->active()<<" offered="<<(offered?offered->semantic_key:"none")<<"\n";}
            check(attachment->pending_placement().reference.has_value(),"Model face click did not attach symbol");
            check(!attachment->active(),"Reference input remained armed after symbol attachment");
            attachment->findChild<QCheckBox*>("symbolLeader")->setChecked(true);attachment->findChild<QDoubleSpinBox*>("symbolPlacement0")->setValue(15);
            if(accept)attachment->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();else attachment->reject();flush();save->trigger();flush();
            check(document::PartDocument::load(model_path).symbol_annotations.size()==(accept?1:0),"Model symbol OK/Cancel failed");
        }
        QTreeWidgetItem* model_symbol=nullptr;
        {QTreeWidgetItemIterator rows(tree);while(*rows){auto* row=*rows++;if(row->data(0,Qt::UserRole+3)=="model-symbol"){model_symbol=row;break;}}}
        check(model_symbol,"Model symbol Tree row missing");tree->setCurrentItem(model_symbol);flush();
        check(view->confirmed_candidate()&&view->confirmed_candidate()->kind==viewer::CandidateKind::Symbol,"Model Tree/View symbol selection failed");
        const auto contact_handle=view->symbol_handle_position(0),grip_handle=view->symbol_handle_position(1);
        check(contact_handle&&grip_handle&&view->symbol_handle_position(2),"Selected model leader does not expose three handles");
        std::optional<QPointF> symbol_hit;
        for(int y=-12;y<=12&&!symbol_hit;y+=2)for(int x=-12;x<=12;++x){const auto p=*grip_handle+QPointF(x,y);
            const auto candidates=view->selection_candidates_at(p);if(!candidates.empty()&&candidates.front().kind==viewer::CandidateKind::Symbol){symbol_hit=p;break;}}
        check(symbol_hit.has_value(),"Ordinary Part hover does not offer symbol");
        auto* symbols_filter=window.findChild<QAction*>("showSymbolsAction");check(symbols_filter,"Symbols display filter missing");
        symbols_filter->setChecked(false);flush();
        check(!view->symbol_handle_position(0),"Hidden symbol retained editing handle");
        for(const auto& c:view->selection_candidates_at(*symbol_hit))check(c.kind!=viewer::CandidateKind::Symbol,"Hidden symbol is still pickable");
        symbols_filter->setChecked(true);view->set_reference_visibility(viewer::ReferenceVisibility::Sketches,false);view->set_reference_visibility(viewer::ReferenceVisibility::Dimensions,false);flush();
        const auto symbol_candidates=view->selection_candidates_at(*symbol_hit);
        check(std::ranges::any_of(symbol_candidates,[](const auto& c){return c.kind==viewer::CandidateKind::Symbol;}),"Symbols depend on Sketch/Dimension display filters");
        view->set_reference_visibility(viewer::ReferenceVisibility::Sketches,true);view->set_reference_visibility(viewer::ReferenceVisibility::Dimensions,true);
        view->confirm_reference(model_symbol->data(0,Qt::UserRole).toString().toStdString(),"symbol:"+model_symbol->data(0,Qt::UserRole).toString().toStdString(),{},viewer::CandidateKind::Symbol);
        const auto stored=document::PartDocument::load(model_path).symbol_annotations.front();
        window.show_tree_item_properties(model_symbol);flush();auto* attachment=dynamic_cast<app::SymbolAttachmentDialog*>(window.findChild<QDialog*>("symbolAttachmentDialog"));
        check(attachment&&attachment->pending_placement()==stored,"Model symbol reopen lost contact or text values");
        const auto drag_grip=view->symbol_handle_position(1);check(drag_grip.has_value(),"Editing symbol grip missing");
        const auto send_handle=[&](QEvent::Type type,QPointF pos,Qt::MouseButton button,Qt::MouseButtons buttons){
            QMouseEvent event(type,pos,QPointF(view->mapToGlobal(pos.toPoint())),button,buttons,Qt::NoModifier);QApplication::sendEvent(view,&event);flush();
        };
        send_handle(QEvent::MouseButtonPress,*drag_grip,Qt::LeftButton,Qt::LeftButton);
        send_handle(QEvent::MouseMove,*drag_grip+QPointF(35,20),Qt::NoButton,Qt::LeftButton);
        send_handle(QEvent::MouseButtonRelease,*drag_grip+QPointF(35,20),Qt::LeftButton,Qt::NoButton);
        check(attachment->pending_placement().symbol.x!=stored.symbol.x||attachment->pending_placement().symbol.y!=stored.symbol.y,"Symbol grip drag did not move preview");
        check(attachment->pending_placement().reference==stored.reference,"Grip drag replaced contact reference");
        auto* shelf_mode=attachment->findChild<QComboBox*>("symbolShelfMode");auto* shelf_length=attachment->findChild<QDoubleSpinBox*>("symbolShelfLength");
        check(shelf_mode&&shelf_length,"Shelf controls missing");shelf_mode->setCurrentIndex(1);shelf_length->setValue(3);flush();
        const auto shelf_end=view->symbol_handle_position(2);check(shelf_end.has_value(),"Short shelf end missing");
        const auto previous_length=attachment->pending_placement().shelf_length;
        send_handle(QEvent::MouseButtonPress,*shelf_end,Qt::LeftButton,Qt::LeftButton);
        send_handle(QEvent::MouseMove,*shelf_end+QPointF(28,0),Qt::NoButton,Qt::LeftButton);
        send_handle(QEvent::MouseButtonRelease,*shelf_end+QPointF(28,0),Qt::LeftButton,Qt::NoButton);
        check(std::abs(attachment->pending_placement().shelf_length-previous_length)>.01,"Short shelf drag did not change length");
        check(attachment->pending_placement().reference==stored.reference,"Shelf resizing replaced reference");
        const auto edit_contact=view->symbol_handle_position(0);check(edit_contact.has_value(),"Editing contact missing");
        send_handle(QEvent::MouseButtonPress,*edit_contact,Qt::LeftButton,Qt::LeftButton);
        send_handle(QEvent::MouseButtonRelease,*edit_contact,Qt::LeftButton,Qt::NoButton);
        check(attachment->active(),"Contact handle did not arm reference replacement");
        attachment->reject();flush();save->trigger();flush();
        check(document::PartDocument::load(model_path).symbol_annotations.front()==stored,"Cancel committed handle preview");
        view->clear_selection();view->fit_all();flush();window.grab().save(QString::fromStdString(document::path_to_utf8((directory/"symbol-attachment.png"))));
        const auto previous_library=chosen_symbol;
        for(const auto* library:{"welding/ZE-WELDING-ISO2553.symz","geometric-tolerances/ZE-GEOMETRIC-TOLERANCES-ISO1101.symz","geometric-tolerances/ZE-DATUM-FEATURE.symz"}) {
            chosen_symbol=std::filesystem::current_path()/"config/symbols"/library;
            chooser.start(100);insert->trigger();chooser.stop();flush();
            auto* editor=dynamic_cast<app::SymbolAttachmentDialog*>(window.findChild<QDialog*>("symbolAttachmentDialog"));check(editor,"Structured model symbol editor missing");
            editor->end_entry();flush();
            for(int handle=0;handle<3;++handle)check(view->symbol_handle_position(handle).has_value(),"Weld/tolerance/datum model preview has no manipulation handles");
            editor->reject();flush();
        }
        chosen_symbol=previous_library;save->trigger();flush();
        check(document::PartDocument::load(model_path).symbol_annotations==std::vector{stored},"Cancelling structured symbols changed the Part");
        auto assembly_model=assembly::AssemblyDocument::create_default();assembly::PartOccurrence occurrence;
        occurrence.occurrence_id="symbol-ui-occurrence";occurrence.name="symbol-attachment.prtz";occurrence.source_document_id=model.document_id;occurrence.source_path=model_path;
        occurrence.calculated_source=document::component_source(model,kernel.evaluate_history(model.kernel_operations()));assembly_model.components.push_back(occurrence);
        const auto assembly_path=directory/"symbol-assembly.asmz";assembly_model.save(assembly_path);
        QTimer error_guard;QObject::connect(&error_guard,&QTimer::timeout,[&] {
            for(auto* widget:QApplication::topLevelWidgets())if(auto* message=qobject_cast<QMessageBox*>(widget);message&&message->isVisible()) {
                std::cerr<<"Unexpected Assembly fixture dialog: "<<message->text().toStdString()<<"\n";message->reject();
            }
        });error_guard.start(100);
        check(window.open_document_path(QString::fromStdString(document::path_to_utf8(assembly_path))),"Cannot open Assembly symbol fixture");error_guard.stop();flush();view->set_view_direction({1,-1,.5});view->fit_all();flush();
        chooser.start(100);insert->trigger();chooser.stop();flush();
        auto* assembly_symbol=dynamic_cast<app::SymbolAttachmentDialog*>(window.findChild<QDialog*>("symbolAttachmentDialog"));check(assembly_symbol,"Assembly symbol dialog missing");settle_view();
        std::optional<QPointF> assembly_hit;
        for(int y=8;y<view->height()&&!assembly_hit;y+=8)for(int x=8;x<view->width();x+=8){const QPointF p(x,y);if(assembly_symbol->geometry().contains(view->mapTo(&window,p.toPoint())))continue;const auto offered=view->selection_candidates_at(p);
            if(!offered.empty()&&offered.front().kind==viewer::CandidateKind::Face&&offered.front().owner_id==cylinder.id){assembly_hit=p;break;}}
        check(assembly_hit.has_value(),"Assembly face not offered for symbol");const auto ap=*assembly_hit;QCursor::setPos(view->mapToGlobal(ap.toPoint()));flush();
        QMouseEvent assembly_move(QEvent::MouseMove,ap,QPointF(view->mapToGlobal(ap.toPoint())),Qt::NoButton,Qt::NoButton,Qt::NoModifier);QApplication::sendEvent(view,&assembly_move);
        QMouseEvent assembly_press(QEvent::MouseButtonPress,ap,QPointF(view->mapToGlobal(ap.toPoint())),Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(view,&assembly_press);
        QMouseEvent assembly_release(QEvent::MouseButtonRelease,ap,QPointF(view->mapToGlobal(ap.toPoint())),Qt::LeftButton,Qt::NoButton,Qt::NoModifier);QApplication::sendEvent(view,&assembly_release);flush();
        check(assembly_symbol->pending_placement().reference&&assembly_symbol->pending_placement().reference->document_id==model.document_id&&!assembly_symbol->pending_placement().reference->instance_path.empty(),"Assembly symbol lost source document or occurrence identity");
        assembly_symbol->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();save->trigger();flush();
        check(assembly::AssemblyDocument::load(assembly_path).symbol_annotations.size()==1,"Assembly symbol did not persist");
        auto sheet_doc=drawing::DrawingDocument::create_default();
        kernel::ViewerMesh line_mesh;kernel::ViewerEdge line;line.reference={cylinder.id,"symbol-test-edge",{}};line.points={{-30,0,0},{30,0,0}};line_mesh.edges.push_back(line);
        auto drawing_view=drawing::DrawingDocument::create_view(model.document_id,model_path,line_mesh);
        drawing_view.camera={{1,0,0},{0,1,0},{0,0,1}};drawing_view.x=100;drawing_view.y=180;drawing_view.scale=1;
        drawing::capture_measurement_geometry(drawing_view,line_mesh);sheet_doc.sheets.front().views={drawing_view};
        const auto drawing_path=directory/"symbol-sheet.drwz";sheet_doc.save(drawing_path);
        check(window.open_document_path(QString::fromStdString(document::path_to_utf8(drawing_path))),"Cannot open Drawing symbol fixture");flush();
        auto* drawing_window=dynamic_cast<app::DrawingWindow*>(window.findChild<QWidget*>("drawingWorkspace"));
        auto* canvas=drawing_window?drawing_window->findChild<QWidget*>("drawingCanvas"):nullptr;
        auto* insert_sheet=drawing_window?drawing_window->findChild<QAction*>("drawingSymbolAction"):nullptr;
        check(drawing_window&&canvas&&insert_sheet&&insert_sheet->isEnabled(),"Drawing symbol command unavailable");
        chosen_symbol=std::filesystem::current_path()/"config/symbols/surface-texture/ZE-SURFACE-TEXTURE-ISO21920.symz";
        for(bool accept:{false,true}) {
            chooser.start(100);insert_sheet->trigger();chooser.stop();flush();
            auto* editor=dynamic_cast<app::SymbolAttachmentDialog*>(window.findChild<QDialog*>("symbolAttachmentDialog"));
            check(editor,"Drawing symbol dialog missing");
            check(!editor->buttons()->button(QDialogButtonBox::Ok)->isEnabled(),"Drawing symbol can commit without an entity");
            check(editor->pending_placement().perpendicular_leader,"Drawing roughness does not default to a perpendicular leader");
            const QPointF empty(15,15);
            for(const auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                QMouseEvent event(type,empty,QPointF(canvas->mapToGlobal(empty.toPoint())),Qt::LeftButton,
                    type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
                QApplication::sendEvent(canvas,&event);
            }
            flush();check(!editor->pending_placement().reference&&editor->active()&&!editor->buttons()->button(QDialogButtonBox::Ok)->isEnabled(),
                "Empty Drawing click placed or disarmed a symbol");
            window.grab().save(QString::fromStdString(document::path_to_utf8((directory/"symbol-before-reference.png"))));
            auto* roughness=editor->findChild<QComboBox*>("symbolField:Specification");
            auto* process=editor->findChild<QComboBox*>("symbolVariant");
            check(roughness&&roughness->findText("Ra 6.3")>=0&&process&&process->count()==3,"Roughness variants or value choices are missing from Drawing insertion");
            auto* scroll=editor->findChild<QScrollArea*>("symbolPropertiesScroll");
            const auto in_view=[&](QWidget* field){return scroll->viewport()->rect().contains(QRect(field->mapTo(scroll->viewport(),QPoint{}),field->size()));};
            check(in_view(roughness)&&in_view(process)&&in_view(editor->findChild<QTableWidget*>("symbolReference")),"Initial symbol window hides reference, variant or roughness controls");
            check(editor->findChild<QTableWidget*>("symbolReference")->mapTo(editor,QPoint{}).y()<process->mapTo(editor,QPoint{}).y(),"Symbol properties reordered attachment below variant");
            editor->grab().save(QString::fromStdString(document::path_to_utf8((directory/"symbol-properties-full.png"))));
            roughness->setCurrentText("Ra 6.3");process->setCurrentIndex(process->findData("no_material_removal"));
            const auto rect=drawing_window->sheet_rectangle_for_test();const auto& sheet=drawing_window->document_for_test().sheets.front();
            const double zoom=rect.width()/sheet.width_mm();
            const QPointF point=rect.topLeft()+QPointF(sheet.width_mm()-92.7,sheet.height_mm()-180)*zoom;
            QMouseEvent move(QEvent::MouseMove,point,QPointF(canvas->mapToGlobal(point.toPoint())),Qt::NoButton,Qt::NoButton,Qt::NoModifier);QApplication::sendEvent(canvas,&move);
            QMouseEvent press(QEvent::MouseButtonPress,point,QPointF(canvas->mapToGlobal(point.toPoint())),Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(canvas,&press);
            QMouseEvent release(QEvent::MouseButtonRelease,point,QPointF(canvas->mapToGlobal(point.toPoint())),Qt::LeftButton,Qt::NoButton,Qt::NoModifier);QApplication::sendEvent(canvas,&release);flush();
            check(editor->pending_placement().reference.has_value(),"Drawing common picker did not attach symbol");
            check(std::abs(editor->pending_placement().frame.origin.x-92.7)<1e-5,"Drawing symbol snapped away from its continuous edge contact");
            check(editor->buttons()->button(QDialogButtonBox::Ok)->isEnabled(),"Drawing symbol stayed disabled after entity selection");
            editor->findChild<QCheckBox*>("symbolLeader")->setChecked(true);editor->findChild<QDoubleSpinBox*>("symbolPlacement0")->setValue(20);
            if(accept)editor->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();else editor->reject();flush();
            check(drawing_window->document_for_test().sheets.front().symbol_annotations.size()==(accept?1:0),"Drawing symbol Cancel/OK failed");
        }
        save->trigger();flush();check(drawing::DrawingDocument::load(drawing_path).sheets.front().symbol_contacts.size()==1,"Drawing symbol reference did not persist");
        const auto sheet_symbol=drawing_window->document_for_test().sheets.front().symbol_annotations.front();
        check(sheet_symbol.symbol.variant=="no_material_removal"&&sheet_symbol.symbol.text_values.at("Specification")=="Ra 6.3","Drawing did not persist selected roughness variant/value");
        const auto sheet_key="drawing-symbol:"+sheet_symbol.symbol.id;drawing_window->select_tree_entities({sheet_key},sheet_key);flush();
        QMenu sheet_menu;drawing_window->populate_selection_menu(sheet_menu);auto* sheet_properties=sheet_menu.findChild<QAction*>("drawingEntityPropertiesAction");
        check(sheet_properties,"Drawing symbol Properties action missing");sheet_properties->trigger();flush();
        auto* reopened_symbol=dynamic_cast<app::SymbolAttachmentDialog*>(window.findChild<QDialog*>("symbolAttachmentDialog"));
        check(reopened_symbol&&reopened_symbol->pending_placement()==sheet_symbol,"Drawing symbol Properties lost reference or local pose");
        {
            auto* scroll=reopened_symbol->findChild<QScrollArea*>("symbolPropertiesScroll");
            auto* field=reopened_symbol->findChild<QComboBox*>("symbolField:Specification");
            check(scroll->viewport()->rect().contains(QRect(field->mapTo(scroll->viewport(),QPoint{}),field->size())),"Reopened symbol window hides roughness");
        }
        check(reopened_symbol->findChild<QComboBox*>("symbolField:Specification")->currentText()=="Ra 6.3","Reopening roughness lost the chosen text");
        reopened_symbol->findChild<QComboBox*>("symbolField:Specification")->setCurrentText("Ra 12.5");
        {
            reopened_symbol->findChild<QCheckBox*>("symbolPerpendicularLeader")->setChecked(true);flush();
            auto value=reopened_symbol->pending_placement();
            check(value.paper_tangent.has_value(),"Straight Drawing symbol has no contact tangent");
            const auto mesh=value.viewer_mesh(0.,true);
            const auto stroke=std::ranges::find_if(mesh.edges,[](const auto& edge){return edge.annotation&&edge.annotation->role==1;});
            check(stroke!=mesh.edges.end()&&stroke->points.size()==2,"Perpendicular Drawing leader is missing");
            const auto a=stroke->points.front(),b=stroke->points.back(),t=*value.paper_tangent;
            check(std::abs((b.x-a.x)*t.x+(b.y-a.y)*t.y)<1e-8,"Drawing leader is not perpendicular after checking the option");
            const auto rect=drawing_window->sheet_rectangle_for_test();const auto& page=drawing_window->document_for_test().sheets.front();const double zoom=rect.width()/page.width_mm();
            const auto start=rect.topLeft()+QPointF(page.width_mm()-value.frame.origin.x,page.height_mm()-value.frame.origin.y)*zoom;
            const auto delta=QPointF(-t.x,-t.y)*10*zoom;
            const auto send=[&](QEvent::Type type,QPointF p,Qt::MouseButton button,Qt::MouseButtons buttons){QMouseEvent event(type,p,QPointF(canvas->mapToGlobal(p.toPoint())),button,buttons,Qt::NoModifier);QApplication::sendEvent(canvas,&event);flush();};
            send(QEvent::MouseButtonPress,start,Qt::LeftButton,Qt::LeftButton);send(QEvent::MouseMove,start+delta,Qt::NoButton,Qt::LeftButton);send(QEvent::MouseButtonRelease,start+delta,Qt::LeftButton,Qt::NoButton);
            const auto moved=reopened_symbol->pending_placement();
            check(moved.reference==value.reference&&std::hypot(moved.frame.origin.x-value.frame.origin.x,moved.frame.origin.y-value.frame.origin.y)>9.9,"Drawing arrow handle cannot slide on its original entity");
            check(drawing_window->document_for_test().sheets.front().symbol_annotations.front()==sheet_symbol,"Dragging a pending symbol committed before OK");
            const auto second_start=rect.topLeft()+QPointF(page.width_mm()-moved.frame.origin.x,page.height_mm()-moved.frame.origin.y)*zoom;
            send(QEvent::MouseButtonPress,second_start,Qt::LeftButton,Qt::LeftButton);
            send(QEvent::MouseMove,second_start+delta,Qt::NoButton,Qt::LeftButton);
            QKeyEvent escape(QEvent::KeyPress,Qt::Key_Escape,Qt::NoModifier);QApplication::sendEvent(canvas,&escape);flush();
            check(reopened_symbol->isVisible()&&reopened_symbol->pending_placement()==moved,"Escape did not restore the pending arrow drag");
            reopened_symbol->findChild<QCheckBox*>("symbolPerpendicularLeader")->setChecked(false);flush();
        }
        reopened_symbol->findChild<QComboBox*>("symbolShelfMode")->setCurrentIndex(1);reopened_symbol->findChild<QDoubleSpinBox*>("symbolShelfLength")->setValue(8);flush();
        {
            const auto value=reopened_symbol->pending_placement();const auto end=value.frame.world({value.symbol.x,value.symbol.y,0});
            const auto rect=drawing_window->sheet_rectangle_for_test();const auto& page=drawing_window->document_for_test().sheets.front();const double zoom=rect.width()/page.width_mm();
            const auto start=rect.topLeft()+QPointF(page.width_mm()-end.x,page.height_mm()-end.y)*zoom;
            const auto send=[&](QEvent::Type type,QPointF p,Qt::MouseButton button,Qt::MouseButtons buttons){QMouseEvent event(type,p,QPointF(canvas->mapToGlobal(p.toPoint())),button,buttons,Qt::NoModifier);QApplication::sendEvent(canvas,&event);flush();};
            send(QEvent::MouseButtonPress,start,Qt::LeftButton,Qt::LeftButton);send(QEvent::MouseMove,start+QPointF(24,0),Qt::NoButton,Qt::LeftButton);send(QEvent::MouseButtonRelease,start+QPointF(24,0),Qt::LeftButton,Qt::NoButton);
            check(std::abs(reopened_symbol->pending_placement().shelf_length-8)>.01,"Drawing shelf end drag did not resize preview");
            check(reopened_symbol->pending_placement().reference==value.reference,"Drawing shelf drag replaced attachment");
        }
        reopened_symbol->findChild<QDoubleSpinBox*>("symbolPlacement0")->setValue(99);reopened_symbol->reject();flush();
        check(drawing_window->document_for_test().sheets.front().symbol_annotations.front()==sheet_symbol,"Drawing symbol edit Cancel changed stored annotation");
        {
            const auto& page=drawing_window->document_for_test().sheets.front();
            const auto view_id=page.symbol_contacts.at(sheet_symbol.symbol.id).view_id;
            drawing_window->select_view_for_test(view_id);flush();
            const auto center=drawing_window->view_rectangle_center_for_test(view_id);check(center.has_value(),"Symbol source view rectangle missing");
            const auto before_view=*std::ranges::find(page.views,view_id,&drawing::DrawingView::id);
            const auto before=page.symbol_annotations.front().viewer_mesh(0.);
            const auto send=[&](QEvent::Type type,QPointF pos,Qt::MouseButton button,Qt::MouseButtons buttons){QMouseEvent e(type,pos,QPointF(canvas->mapToGlobal(pos.toPoint())),button,buttons,Qt::NoModifier);QApplication::sendEvent(canvas,&e);flush();};
            // The center is occupied by the attached arrow; grab empty space in the view rectangle.
            const auto grab=*center+QPointF(-25,0);
            send(QEvent::MouseButtonPress,grab,Qt::LeftButton,Qt::LeftButton);
            send(QEvent::MouseMove,grab+QPointF(35,22),Qt::NoButton,Qt::LeftButton);
            send(QEvent::MouseButtonRelease,grab+QPointF(35,22),Qt::LeftButton,Qt::NoButton);
            const auto& moved_page=drawing_window->document_for_test().sheets.front();
            const auto after_view=*std::ranges::find(moved_page.views,view_id,&drawing::DrawingView::id);
            const double dx=after_view.x-before_view.x,dy=after_view.y-before_view.y;
            check(std::hypot(dx,dy)>1,"View rectangle GUI drag did not move");
            const auto after=moved_page.symbol_annotations.front().viewer_mesh(0.);
            for(std::size_t e=0;e<before.edges.size();++e)for(std::size_t i=0;i<before.edges[e].points.size();++i){
                const auto a=before.edges[e].points[i],b=after.edges[e].points[i];
                check(std::abs(b.x-a.x-dx)<1e-7&&std::abs(b.y-a.y-dy)<1e-7,"GUI view drag detached a symbol stroke");
            }
        }
        const auto attach_pending_symbol=[&](app::SymbolAttachmentDialog* editor) {
            const auto& page=drawing_window->document_for_test().sheets.front();
            const auto contact=page.symbol_contacts.at(sheet_symbol.symbol.id);
            const auto& view=*std::ranges::find(page.views,contact.view_id,&drawing::DrawingView::id);
            drawing::DimensionAttachment attachment;attachment.reference={sheet_symbol.reference->owner_id,sheet_symbol.reference->semantic_key,sheet_symbol.reference->instance_path};attachment.parameter=contact.parameter;
            const auto location=drawing::resolve_dimension_attachment(view,attachment);check(location.has_value(),"Symbol target missing");
            const auto rect=drawing_window->sheet_rectangle_for_test();const double zoom=rect.width()/page.width_mm();
            const QPointF point=rect.topLeft()+QPointF(page.width_mm()-view.x+location->x*view.scale,page.height_mm()-view.y-location->y*view.scale)*zoom;
            for(const auto type:{QEvent::MouseMove,QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                QMouseEvent event(type,point,QPointF(canvas->mapToGlobal(point.toPoint())),type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,
                    type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);QApplication::sendEvent(canvas,&event);flush();
            }
            check(editor->pending_placement().reference.has_value(),"Symbol did not attach to Drawing entity");
        };
        chosen_symbol=std::filesystem::current_path()/"config/symbols/geometric-tolerances/ZE-GEOMETRIC-TOLERANCES-ISO1101.symz";
        chooser.start(100);insert_sheet->trigger();chooser.stop();flush();
        auto* free_symbol=dynamic_cast<app::SymbolAttachmentDialog*>(window.findChild<QDialog*>("symbolAttachmentDialog"));check(free_symbol,"Free Drawing symbol dialog missing");
        free_symbol->findChild<QComboBox*>("symbolVariant")->setCurrentIndex(free_symbol->findChild<QComboBox*>("symbolVariant")->findData("PERPENDICULARITY/default"));
        free_symbol->findChild<QDoubleSpinBox*>("symbolOrigin0")->setValue(90);free_symbol->findChild<QDoubleSpinBox*>("symbolOrigin1")->setValue(140);
        free_symbol->findChild<QComboBox*>("symbolField:Secondary datum")->setCurrentText("B");
        check(!free_symbol->buttons()->button(QDialogButtonBox::Ok)->isEnabled(),"Tolerance can commit without an entity");
        {
            const auto& page=drawing_window->document_for_test().sheets.front();
            const auto contact=page.symbol_contacts.at(sheet_symbol.symbol.id);
            const auto& view=*std::ranges::find(page.views,contact.view_id,&drawing::DrawingView::id);
            drawing::DimensionAttachment attachment;attachment.reference={sheet_symbol.reference->owner_id,sheet_symbol.reference->semantic_key,sheet_symbol.reference->instance_path};attachment.parameter=contact.parameter;
            const auto location=drawing::resolve_dimension_attachment(view,attachment);check(location.has_value(),"Tolerance target missing");
            const auto rect=drawing_window->sheet_rectangle_for_test();const double zoom=rect.width()/page.width_mm();
            const QPointF point=rect.topLeft()+QPointF(page.width_mm()-view.x+location->x*view.scale,page.height_mm()-view.y-location->y*view.scale)*zoom;
            for(const auto type:{QEvent::MouseMove,QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                QMouseEvent event(type,point,QPointF(canvas->mapToGlobal(point.toPoint())),type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,
                    type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);QApplication::sendEvent(canvas,&event);flush();
            }
            check(free_symbol->pending_placement().reference.has_value(),"Tolerance did not attach to Drawing entity");
        }
        free_symbol->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        check(drawing_window->document_for_test().sheets.front().symbol_annotations.size()==2,"Attached Drawing tolerance was not committed");
        save->trigger();flush();
        drawing_window->render_sheet_for_test(false).save(QString::fromStdString(document::path_to_utf8((directory/"symbol-sheet.png"))));
        drawing_window->export_pdf(directory/"symbol-sheet.pdf");drawing_window->export_dxf(directory/"symbol-sheet.dxf");
        check(std::filesystem::file_size(directory/"symbol-sheet.pdf")>1000&&std::filesystem::file_size(directory/"symbol-sheet.dxf")>1000,"Symbol export missing");
        auto imported_symbols=sketcher::Sketch::create_default();const auto dxf_check=interchange::import_dxf(directory/"symbol-sheet.dxf",imported_symbols);
        check(dxf_check.imported_entities>10,"Exported symbol DXF has no readable vector geometry");
        const auto tolerance_definition=symbols::Definition::load(std::filesystem::current_path()/"config/symbols/geometric-tolerances/ZE-GEOMETRIC-TOLERANCES-ISO1101.symz");
        sketcher::SymbolInstance tolerance;tolerance.id="tolerance-ui";tolerance.definition=tolerance_definition.serialized();tolerance.variant="PERPENDICULARITY/default";
        std::optional<sketcher::SymbolInstance> accepted_tolerance;
        auto* tolerance_dialog=new app::SymbolDialog(tolerance,{},[&](auto value){accepted_tolerance=std::move(value);},&window);tolerance_dialog->show();flush();
        const auto tolerance_field=[&](const char* name){return tolerance_dialog->findChild<QComboBox*>(QString("symbolField:")+name);};
        auto* tolerance_variants=tolerance_dialog->findChild<QComboBox*>("symbolVariant");
        for(const auto& [variant,row]:tolerance_definition.variants) {
            tolerance_variants->setCurrentIndex(tolerance_variants->findData(QString::fromStdString(variant)));flush();
            const bool uses_datums=std::ranges::find(row.sketches,tolerance_definition.fields.at("Primary datum").sketch_id)!=row.sketches.end();
            for(const auto* field:{"Primary datum","Secondary datum","Tertiary datum"})check(tolerance_field(field)->isVisible()==uses_datums,"Datum fields do not follow the selected tolerance type");
        }
        tolerance_variants->setCurrentIndex(tolerance_variants->findData("PERPENDICULARITY/default"));flush();
        const auto submit_tolerance=[&]{tolerance_dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();};
        tolerance_field("Tolerance")->setCurrentText("-0.1");submit_tolerance();check(!accepted_tolerance,"Negative geometric tolerance accepted");
        tolerance_field("Tolerance")->setCurrentText("0,05");tolerance_field("Primary datum")->setCurrentText("");submit_tolerance();check(!accepted_tolerance,"Orientation tolerance accepted without datum");
        tolerance_field("Primary datum")->setCurrentText("a");tolerance_field("Tertiary datum")->setCurrentText("C");submit_tolerance();check(!accepted_tolerance,"Gap in datum precedence accepted");
        tolerance_field("Secondary datum")->setCurrentText("B");submit_tolerance();check(accepted_tolerance&&accepted_tolerance->text_values.at("Tolerance")=="0.05"&&accepted_tolerance->text_values.at("Primary datum")=="A","Valid geometric tolerance was not normalized and committed");
        chosen_symbol=std::filesystem::current_path()/"config/symbols/welding/ZE-WELDING-ISO2553.symz";
        window.resize(1024,680);flush();
        const auto drag_pending_symbol=[&](app::SymbolAttachmentDialog* editor,int handle,QPointF delta) {
            editor->end_entry();flush();
            // The GPU child owns painting and updates the on-screen pick handles.
            if(auto* surface=canvas->findChild<QOpenGLWidget*>())surface->repaint();else canvas->repaint();
            flush();
            const auto value=editor->pending_placement();
            const auto mesh=value.viewer_mesh(std::atan2(value.frame.x.y,-value.frame.x.x)*180/std::acos(-1.),true);
            const auto edge=std::ranges::find_if(mesh.edges,[](const auto& e){return e.annotation&&e.annotation->role==1;});
            check(edge!=mesh.edges.end(),"Structured symbol has no shared manipulation layout");
            const auto& a=*edge->annotation;const kernel::Vec3 right{-1,0,0},up{0,1,0};
            const bool left=kernel::dimension_dot(kernel::dimension_sub(a.contact,a.grip),right)<=0;
            const auto point=kernel::annotation_handles(a,right,up,left,true)[handle];
            const auto rect=drawing_window->sheet_rectangle_for_test();const auto& page=drawing_window->document_for_test().sheets.front();const double zoom=rect.width()/page.width_mm();
            const auto start=rect.topLeft()+QPointF(page.width_mm()-point.x,page.height_mm()-point.y)*zoom;
            const auto send=[&](QEvent::Type type,QPointF p,Qt::MouseButton button,Qt::MouseButtons buttons){QMouseEvent event(type,p,QPointF(canvas->mapToGlobal(p.toPoint())),button,buttons,Qt::NoModifier);QApplication::sendEvent(canvas,&event);flush();};
            send(QEvent::MouseButtonPress,start,Qt::LeftButton,Qt::LeftButton);send(QEvent::MouseMove,start+delta,Qt::NoButton,Qt::LeftButton);send(QEvent::MouseButtonRelease,start+delta,Qt::LeftButton,Qt::NoButton);
            const auto& moved=editor->pending_placement();
            const auto moved_mesh=moved.viewer_mesh(std::atan2(moved.frame.x.y,-moved.frame.x.x)*180/std::acos(-1.),true);
            const auto moved_edge=std::ranges::find_if(moved_mesh.edges,[](const auto& e){return e.annotation&&e.annotation->role==1;});
            check(moved_edge!=moved_mesh.edges.end(),"Dragging lost the shared manipulation layout");
            const auto& moved_layout=*moved_edge->annotation;
            const bool moved_left=kernel::dimension_dot(kernel::dimension_sub(moved_layout.contact,moved_layout.grip),right)<=0;
            // Perpendicular placement projects authored X/Y onto the contact normal.
            // Resizing can change the visible grip through shelf length alone.
            const auto displacement=kernel::dimension_sub(kernel::annotation_handles(moved_layout,right,up,moved_left,true)[handle],point);
            if(kernel::dimension_dot(displacement,displacement)<1e-8) {
                window.grab().save(QString::fromStdString(document::path_to_utf8((directory/"symbol-grip-failure.png"))));
                throw std::runtime_error("Structured symbol grip does not move its preview: "+symbols::Definition::from_serialized(value.symbol.definition).id+" handle "+std::to_string(handle));
            }
            check(editor->pending_placement().reference==value.reference,"Dragging a structured symbol changed its reference");
        };
        for(const double offset:{-30.,30.}) {
            const auto before=drawing_window->document_for_test().sheets.front().symbol_annotations.size();
            for(bool accept:{false,true}) {
                chooser.start(100);insert_sheet->trigger();chooser.stop();flush();
                auto* editor=dynamic_cast<app::SymbolAttachmentDialog*>(window.findChild<QDialog*>("symbolAttachmentDialog"));check(editor,"Weld editor missing");
                check(editor->findChild<QCheckBox*>("symbolLeader")->isChecked(),"Weld did not default to a leader");
                auto* variant=editor->findChild<QComboBox*>("symbolVariant");variant->setCurrentIndex(variant->findData(offset<0?"FILLET/other_side":"FILLET/arrow_side"));
                editor->findChild<QCheckBox*>("symbolWeldAllAround")->setChecked(true);
                const auto prefix=offset<0?"Other":"Arrow";
                editor->findChild<QDoubleSpinBox*>("symbolOrigin0")->setValue(140);editor->findChild<QDoubleSpinBox*>("symbolOrigin1")->setValue(offset<0?110:80);
                attach_pending_symbol(editor);
                editor->findChild<QDoubleSpinBox*>("symbolPlacement0")->setValue(offset);editor->findChild<QDoubleSpinBox*>("symbolPlacement1")->setValue(12);
                editor->findChild<QComboBox*>(QString("symbolField:%1 size").arg(prefix))->setCurrentText("a4");
                editor->findChild<QComboBox*>(QString("symbolField:%1 length").arg(prefix))->setCurrentText("3 x 50 (100)");
                auto* ok=editor->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);
                check(window.rect().contains(QRect(ok->mapTo(&window,QPoint()),ok->size())),"Weld OK button is outside laptop window");
                drag_pending_symbol(editor,1,{15,8});
                if(accept)ok->click();else editor->reject();flush();
                check(drawing_window->document_for_test().sheets.front().symbol_annotations.size()==before+(accept?1:0),"Weld OK/Cancel differs");
            }
            window.findChild<QAction*>("undoAction")->trigger();flush();
            check(drawing_window->document_for_test().sheets.front().symbol_annotations.size()==before,"Weld Undo failed");
            window.findChild<QAction*>("redoAction")->trigger();flush();
            check(drawing_window->document_for_test().sheets.front().symbol_annotations.size()==before+1,"Weld Redo failed");
        }
        {
            const auto before=drawing_window->document_for_test().sheets.front().symbol_annotations.size();
            for(bool accept:{false,true}) {
                chooser.start(100);insert_sheet->trigger();chooser.stop();flush();
                auto* editor=dynamic_cast<app::SymbolAttachmentDialog*>(window.findChild<QDialog*>("symbolAttachmentDialog"));
                check(editor,"Spot editor missing");
                auto* variant=editor->findChild<QComboBox*>("symbolVariant");
                variant->setCurrentIndex(variant->findData("SPOT/interface"));
                editor->findChild<QDoubleSpinBox*>("symbolOrigin0")->setValue(65);
                editor->findChild<QDoubleSpinBox*>("symbolOrigin1")->setValue(95);
                attach_pending_symbol(editor);
                auto* diameter=editor->findChild<QComboBox*>("symbolField:Spot diameter");
                auto* series=editor->findChild<QComboBox*>("symbolField:Spot series");
                check(diameter&&series&&diameter->isVisible()&&series->isVisible()&&series->currentText().isEmpty()&&
                    !editor->findChild<QComboBox*>("symbolField:Arrow size")->isVisible(),"Incorrect spot fields");
                auto* ok=editor->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);
                diameter->setCurrentText("0");ok->click();flush();
                check(drawing_window->document_for_test().sheets.front().symbol_annotations.size()==before,"Zero spot diameter accepted");
                diameter->setCurrentText("5,5");series->setCurrentText("3 (0)");ok->click();flush();
                check(drawing_window->document_for_test().sheets.front().symbol_annotations.size()==before,"Zero spot pitch accepted");
                series->setCurrentText("3(30,5)");
                if(accept)ok->click();else editor->reject();flush();
                const auto& marks=drawing_window->document_for_test().sheets.front().symbol_annotations;
                check(marks.size()==before+(accept?1:0),"Spot OK/Cancel differs");
                if(accept)check(marks.back().symbol.variant=="SPOT/interface"&&marks.back().symbol.text_values.at("Spot diameter")=="5.5"&&
                    marks.back().symbol.text_values.at("Spot series")=="3 (30.5)","Spot parameters were not normalized");
            }
            window.findChild<QAction*>("undoAction")->trigger();flush();
            check(drawing_window->document_for_test().sheets.front().symbol_annotations.size()==before,"Spot Undo failed");
            window.findChild<QAction*>("redoAction")->trigger();flush();
            check(drawing_window->document_for_test().sheets.front().symbol_annotations.size()==before+1,"Spot Redo failed");
        }
        for(const bool datum:{false,true}) {
            chosen_symbol=std::filesystem::current_path()/"config/symbols/geometric-tolerances"/(datum?"ZE-DATUM-FEATURE.symz":"ZE-GEOMETRIC-TOLERANCES-ISO1101.symz");
            for(bool accept:{false,true}) {
                const auto before=drawing_window->document_for_test().sheets.front().symbol_annotations;
                chooser.start(100);insert_sheet->trigger();chooser.stop();flush();
                auto* editor=dynamic_cast<app::SymbolAttachmentDialog*>(window.findChild<QDialog*>("symbolAttachmentDialog"));check(editor,"Framed symbol editor missing");
                editor->findChild<QDoubleSpinBox*>("symbolOrigin0")->setValue(130);editor->findChild<QDoubleSpinBox*>("symbolOrigin1")->setValue(datum?35:60);
                attach_pending_symbol(editor);
                editor->findChild<QDoubleSpinBox*>("symbolPlacement0")->setValue(30);editor->findChild<QDoubleSpinBox*>("symbolPlacement1")->setValue(12);
                check(editor->findChild<QDoubleSpinBox*>("symbolShelfLength")->isVisible(),"Tolerance has no editable horizontal landing");
                if(!datum) {
                    auto* scroll=editor->findChild<QScrollArea*>("symbolPropertiesScroll");
                    for(const auto* key:{"Primary datum","Secondary datum","Tertiary datum"}) {
                        auto* field=editor->findChild<QComboBox*>(QString("symbolField:")+key);check(field&&field->isVisible(),"Default tolerance does not expose datum entries");
                        check(scroll->viewport()->rect().contains(QRect(field->mapTo(scroll->viewport(),QPoint{}),field->size())),"Default tolerance hides datum entries below the viewport");
                    }
                    editor->findChild<QComboBox*>("symbolField:Secondary datum")->setCurrentText("B");editor->findChild<QComboBox*>("symbolField:Tertiary datum")->setCurrentText("C");
                    editor->grab().save(QString::fromStdString(document::path_to_utf8((directory/"tolerance-properties.png"))));
                }
                drag_pending_symbol(editor,1,{12,8});
                const auto length=editor->pending_placement().shelf_length;drag_pending_symbol(editor,2,{12,0});
                check(std::abs(editor->pending_placement().shelf_length-length)>.1,"Tolerance end grip does not resize the horizontal landing");
                if(accept)editor->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();else editor->reject();flush();
                if(!accept)check(drawing_window->document_for_test().sheets.front().symbol_annotations==before,"Cancel committed tolerance grip edits");
                else check(drawing_window->document_for_test().sheets.front().symbol_annotations.size()==before.size()+1,"Tolerance/datum insertion failed");
            }
        }
        save->trigger();flush();
        const auto reopened=drawing::DrawingDocument::load(drawing_path);
        check(reopened.sheets.front().symbol_annotations==drawing_window->document_for_test().sheets.front().symbol_annotations,"Weld values lost on save/reopen");
        chosen_symbol=std::filesystem::current_path()/"config/symbols/sheetm/ZE-BEND-NOTE.symz";
        const auto before_bend=drawing_window->document_for_test().sheets.front().symbol_annotations;
        for(bool accept:{false,true}) {
            chooser.start(100);insert_sheet->trigger();chooser.stop();flush();
            auto* editor=dynamic_cast<app::SymbolAttachmentDialog*>(window.findChild<QDialog*>("symbolAttachmentDialog"));
            check(editor,"Manual bend-note editor missing");
            auto* text=editor->findChild<QComboBox*>("symbolField:Text");check(text&&text->isEditable(),"Bend note has no unrestricted Text field");
            text->setCurrentText(QString::fromUtf8("Ohyb 37° dolů"));
            attach_pending_symbol(editor);
            editor->findChild<QCheckBox*>("symbolLeader")->setChecked(true);
            editor->findChild<QDoubleSpinBox*>("symbolPlacement0")->setValue(25);
            editor->findChild<QDoubleSpinBox*>("symbolPlacement1")->setValue(20);flush();
            check(editor->pending_placement().symbol.text_values.at("Text")=="Ohyb 37° dolů","Bend note inferred or changed the authored angle/direction");
            if(accept)editor->buttons()->button(QDialogButtonBox::Ok)->click();else editor->reject();flush();
            const auto& annotations=drawing_window->document_for_test().sheets.front().symbol_annotations;
            if(!accept)check(annotations==before_bend,"Bend-note Cancel changed the Drawing");
            else check(annotations.size()==before_bend.size()+1&&annotations.back().symbol.text_values.at("Text")=="Ohyb 37° dolů",
                "Manual bend note did not commit its authored text");
        }
        save->trigger();flush();
        check(drawing::DrawingDocument::load(drawing_path).sheets.front().symbol_annotations==drawing_window->document_for_test().sheets.front().symbol_annotations,
            "Manual bend-note embedding or placement lost on native save/reopen");
        drawing_window->render_sheet_for_test(false).save(QString::fromStdString(document::path_to_utf8((directory/"weld-tolerance-sheet.png"))));
        drawing_window->export_pdf(directory/"weld-tolerance-sheet.pdf");drawing_window->export_dxf(directory/"weld-tolerance-sheet.dxf");
        auto exported=sketcher::Sketch::create_default();
        check(interchange::import_dxf(directory/"weld-tolerance-sheet.dxf",exported).imported_entities>30,"Weld DXF lacks vector geometry");
        // Check the model-size layout independently of the paper symbol.
        {
            QTemporaryDir translated;
            QSettings config(translated.filePath("config.ini"),QSettings::IniFormat);
            config.setValue("Application/Language","cs");config.sync();
            app::AssemblyWorkspaceWindow spot_window(QString::fromStdString(document::path_to_utf8(directory)),translated.path());
            spot_window.resize(1280,850);spot_window.show();flush();
            auto* spot_tree=spot_window.findChild<QTreeWidget*>("documentTree");
            auto* spot_view=dynamic_cast<viewer::MeshView*>(spot_window.findChild<QOpenGLWidget*>("modelWorkspace"));
            auto* spot_insert=spot_window.findChild<QAction*>("insertSymbolAction");
            QTimer spot_chooser;QObject::connect(&spot_chooser,&QTimer::timeout,[&]{
                if(auto* file=spot_window.findChild<QFileDialog*>()) {
                    file->findChild<QLineEdit*>("fileNameEdit")->setText(QString::fromStdString(document::path_to_utf8(chosen_symbol)));
                    QMetaObject::invokeMethod(file,"accept",Qt::QueuedConnection);spot_chooser.stop();
                }
            });
            check(spot_tree&&spot_view&&spot_insert,"Spot fixture controls missing");
            auto layout=assembly::AssemblyDocument::create_default();
            auto sketch=sketcher::Sketch::create_default();sketch.name="Weld layout";
            layout.insert_sketch(sketch);layout.resolve_constructions();
            const auto path=directory/"spot-row.asmz";layout.save(path);
            check(spot_window.open_document_path(QString::fromStdString(document::path_to_utf8(path))),"Cannot open spot sketch fixture");flush();
            QTreeWidgetItem* item{};
            for(QTreeWidgetItemIterator it(spot_tree);*it;++it)if((*it)->data(0,Qt::UserRole+3)=="assembly-sketch-container"&&
                    (*it)->data(0,Qt::UserRole).toString().toStdString()==layout.sketch_containers.front().id)item=*it;
            check(item,"Spot sketch missing in Assembly tree");
            spot_window.show_tree_item_properties(item);flush();
            auto* open=spot_window.findChild<QPushButton*>("sketchOpenButton");check(open&&open->isVisible(),"Spot sketch edit unavailable");
            app::SketchPropertiesDialog* parent{};
            for(auto* dialog:spot_window.findChildren<QDialog*>())if(dialog->isVisible())
                if(auto* props=dynamic_cast<app::SketchPropertiesDialog*>(dialog))parent=props;
            check(parent,"Spot sketch Properties missing");
            open->click();settle_view();flush();
            check(spot_window.active_sketch_for_test()&&spot_window.active_sketch_for_test()->id==sketch.id&&spot_insert->isEnabled(),"Symbol unavailable in Assembly sketch");
            chosen_symbol=std::filesystem::current_path()/"config/symbols/welding/ZE-WELDING-ISO2553.symz";
            for(bool accept:{false,true}) {
                spot_chooser.start(100);spot_insert->trigger();spot_chooser.stop();flush();
                auto* editor=spot_window.findChild<QDialog*>("symbolPropertiesDialog");check(editor,"Spot sketch editor missing");
                auto* variant=editor->findChild<QComboBox*>("symbolVariant");
                variant->setCurrentIndex(variant->findData("SPOT/interface"));flush();
                auto* circles=editor->findChild<QCheckBox*>("spotWeldCircles");
                check(circles&&circles->isVisible()&&circles->isChecked(),"Spot sketch circles unavailable");
                auto* scale=editor->findChild<QDoubleSpinBox*>("symbolPlacement3");
                check(!scale->isVisible(),"Paper scale offered for model circles");
                circles->click();check(scale->isVisible(),"Paper scale unavailable for spot symbol");
                scale->setValue(2);circles->click();
                editor->findChild<QDoubleSpinBox*>("symbolPlacement0")->setValue(10);
                editor->findChild<QDoubleSpinBox*>("symbolPlacement1")->setValue(15);
                editor->findChild<QDoubleSpinBox*>("symbolPlacement2")->setValue(90);
                editor->findChild<QComboBox*>("symbolField:Spot diameter")->setCurrentText("5,5");
                auto* series=editor->findChild<QComboBox*>("symbolField:Spot series");
                auto* ok=editor->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);
                series->setCurrentText("3 (4)");ok->click();flush();
                check(spot_window.active_sketch_for_test()->circles.empty(),"Overlapping spot row accepted");
                series->setCurrentText("3 (30)");flush();
                check(!editor->findChild<QLabel*>("propertiesSubmitError")->isVisible(),"Stale spot pitch error");
                if(accept)editor->grab().save(QString::fromStdString(document::path_to_utf8(directory/"spot-properties.png")));
                check(spot_window.active_sketch_for_test()->circles.empty(),"Spot preview changed live geometry");
                if(accept)ok->click();else editor->reject();flush();
                check(spot_window.active_sketch_for_test()->circles.size()==(accept?3:0),"Spot sketch OK/Cancel");
            }
            const auto result=*spot_window.active_sketch_for_test();
            check(result.symbols.empty(),"Spot sketch duplicated the paper symbol");
            for(std::size_t i=0;i<3;++i) {
                const auto& circle=result.circles[i];const auto* p=result.find_point(circle.center_point_id);
                check(p&&!p->fixed&&std::abs(p->x-10)<1e-8&&std::abs(p->y-(15+30*i))<1e-8&&
                    std::abs(circle.radius-2.75)<1e-8,"Incorrect model-size spot geometry");
            }
            spot_window.findChild<QAction*>("undoAction")->trigger();flush();
            check(spot_window.active_sketch_for_test()->circles.empty(),"Spot geometry was not one transaction");
            spot_window.findChild<QAction*>("redoAction")->trigger();flush();
            check(spot_window.active_sketch_for_test()->circles==result.circles,"Spot Redo changed identity");
            spot_view->fit_all();flush();spot_window.grab().save(QString::fromStdString(document::path_to_utf8(directory/"spot-row.png")));
            spot_chooser.start(100);spot_insert->trigger();spot_chooser.stop();flush();
            auto* run=spot_window.findChild<QDialog*>("symbolPropertiesDialog");check(run,"Weld layout editor missing");
            auto* lines=run->findChild<QCheckBox*>("weldSegments");
            check(lines&&lines->isVisible()&&!lines->isChecked(),"Fillet annotation default changed");
            lines->click();flush();
            auto* variants=run->findChild<QComboBox*>("symbolVariant");
            for(const auto* variant:{"SQUARE-BUTT/arrow_side","BEVEL-BUTT/other_side","V-BUTT/arrow_side","FILLET/arrow_side"}) {
                const int index=variants->findData(variant);check(index>=0,"Missing weld type");
                variants->setCurrentIndex(index);flush();
                check(lines->isVisible()&&lines->isChecked()&&!run->findChild<QDoubleSpinBox*>("symbolPlacement3")->isVisible(),
                    "Model segment selection lost on weld type change");
            }
            auto* count=run->findChild<QSpinBox*>("weldSegmentCount");
            auto* length=run->findChild<QDoubleSpinBox*>("weldSegmentLength");
            auto* pitch=run->findChild<QDoubleSpinBox*>("weldSegmentPitch");
            auto* commit=run->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);
            check(count&&length&&pitch&&pitch->isVisible(),"Segment size panel missing");
            count->setValue(1);check(!pitch->isEnabled(),"Single segment requires pitch");
            count->setValue(4);length->setValue(10);pitch->setValue(8);
            run->findChild<QDoubleSpinBox*>("symbolPlacement0")->setValue(25);
            run->findChild<QDoubleSpinBox*>("symbolPlacement1")->setValue(15);
            run->findChild<QDoubleSpinBox*>("symbolPlacement2")->setValue(90);
            commit->click();flush();
            check(spot_window.active_sketch_for_test()->segments.empty()&&run->isVisible(),"Overlapping segments accepted");
            pitch->setValue(20);flush();
            check(!run->findChild<QLabel*>("propertiesSubmitError")->isVisible(),"Stale segment pitch error");
            run->grab().save(QString::fromStdString(document::path_to_utf8(directory/"weld-segment-properties.png")));
            commit->click();flush();
            const auto complete=*spot_window.active_sketch_for_test();
            check(complete.segments.size()==4&&complete.circles==result.circles&&complete.symbols.empty(),"Lost spots or extra symbol");
            for(std::size_t i=0;i<4;++i) {
                const auto& line=complete.segments[i];
                const auto* start=complete.find_point(line.first_point_id);const auto* end=complete.find_point(line.second_point_id);
                check(start&&end&&std::abs(start->x-25)<1e-8&&std::abs(end->x-25)<1e-8&&
                    std::abs(start->y-(15+20*i))<1e-8&&std::abs(end->y-(25+20*i))<1e-8,"Incorrect weld segment");
            }
            spot_window.findChild<QAction*>("undoAction")->trigger();flush();
            check(spot_window.active_sketch_for_test()->points==result.points&&spot_window.active_sketch_for_test()->segments.empty(),"Run Undo lost spots");
            spot_window.findChild<QAction*>("redoAction")->trigger();flush();
            check(spot_window.active_sketch_for_test()->segments==complete.segments,"Run Redo lost segment identity");
            spot_view->fit_all();flush();spot_window.grab().save(QString::fromStdString(document::path_to_utf8(directory/"weld-layout.png")));
            // Locate a real point on screen through the orthographic view rays,
            // then drag through normal mouse events, undoing each edit.
            const auto local=[&](QPointF p) {
                const auto ray=spot_view->ray_at(p);check(ray.has_value(),"Weld view ray missing");
                return complete.intersect_ray(ray->first,ray->second).value();
            };
            const auto mouse=[&](QEvent::Type type,QPointF p,Qt::MouseButton button,Qt::MouseButtons held) {
                QMouseEvent event(type,p,QPointF(spot_view->mapToGlobal(p.toPoint())),button,held,Qt::NoModifier);
                QApplication::sendEvent(spot_view,&event);flush();
            };
            for(const auto& id:{complete.circles[1].center_point_id,complete.segments[2].second_point_id}) {
                const auto* p=complete.find_point(id);
                const auto a=local({0,0}),b=local({100,0}),c=local({0,100});
                const double ux=(b[0]-a[0])/100,uy=(b[1]-a[1])/100,vx=(c[0]-a[0])/100,vy=(c[1]-a[1])/100;
                const double det=ux*vy-uy*vx;
                const QPointF hit(((p->x-a[0])*vy-(p->y-a[1])*vx)/det,(ux*(p->y-a[1])-uy*(p->x-a[0]))/det);
                const auto to=hit+QPointF(47,23);
                mouse(QEvent::MouseMove,hit,Qt::NoButton,Qt::NoButton);
                mouse(QEvent::MouseButtonPress,hit,Qt::LeftButton,Qt::LeftButton);
                mouse(QEvent::MouseMove,to,Qt::NoButton,Qt::LeftButton);
                mouse(QEvent::MouseButtonRelease,to,Qt::LeftButton,Qt::NoButton);
                const auto* q=spot_window.active_sketch_for_test()->find_point(id);
                check(q&&std::hypot(q->x-p->x,q->y-p->y)>1e-4,"Weld layout point did not move on drag");
                spot_window.findChild<QAction*>("undoAction")->trigger();flush();
                check(spot_window.active_sketch_for_test()->points==complete.points,"Weld layout drag Undo failed");
            }
            spot_window.findChild<QAction*>("finishSketchAction")->trigger();flush();
            check(parent->isVisible(),"Finish did not restore spot sketch Properties");
            parent->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            spot_window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
            const auto restored=assembly::AssemblyDocument::load(path);
            check(restored.sketches.at(0).circles==result.circles&&restored.sketches.at(0).points==complete.points&&
                restored.sketches.at(0).segments==complete.segments&&restored.components.empty(),"Weld layout changed on save or added a component");
        }
        std::cout<<"Symbol placement and editing, seven languages and dimensionable Assembly weld layouts passed\n";return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
