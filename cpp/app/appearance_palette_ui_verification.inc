if(qEnvironmentVariableIsSet("ZIMA_VERIFY_PALETTE_ONLY")) {
    QTemporaryDir preferences;check(preferences.isValid(),"Palette preferences fixture unavailable");
    const auto previous_config=window.application_settings_.config_path;
    const auto previous_base=window.application_settings_.base_config_path;
    window.application_settings_.config_path=preferences.filePath("config.ini");
    window.application_settings_.base_config_path=window.application_settings_.config_path;
    const auto restore_config=qScopeGuard([&]{window.application_settings_.config_path=previous_config;window.application_settings_.base_config_path=previous_base;});
    const auto palette_path=preferences.filePath("appearances.json");
    const auto stored=[&] {
        QFile file(palette_path);if(!file.exists())return std::vector<kernel::NamedStyle>{};
        check(file.open(QIODevice::ReadOnly),"Cannot read saved palette");return document::deserialize_palette(file.readAll().toStdString());
    };
    auto& session=window.workspace_.open_part(part.document_id)->session;
    const auto original=session.document().serialized();const auto calculations=kernel::body_calculation_count.load();
    const auto open=[&] {
        window.show_body_color_dialog();flush();auto* dialog=dynamic_cast<AppearanceDialog*>(window.properties_dialog_);
        check(dialog,"Part appearance did not open");
        check(!dialog->findChild<QPushButton*>("appearanceAddGroup")&&!dialog->findChild<QPushButton*>("appearanceClearFaces"),"Obsolete group buttons are still present");
        return dialog;
    };
    const auto close=[&](QDialog* dialog,bool accept) {
        auto* buttons=dialog->findChild<QDialogButtonBox*>();check(buttons,"Confirmation buttons missing");
        auto* button=buttons->button(accept?QDialogButtonBox::Ok:QDialogButtonBox::Cancel);click(button,button->rect().center());flush();
    };
    const auto button=[&](AppearanceDialog* dialog,const char* name){auto* b=dialog->findChild<QPushButton*>(name);check(b,"Appearance action missing");click(b,b->rect().center());};
    const auto choose_smoked=[&](AppearanceDialog* dialog) {
        auto* category=dialog->findChild<QComboBox*>("appearanceCategory");category->setCurrentIndex(category->findData(QString::fromUtf8("Plasty")));flush();
        auto* list=dialog->findChild<QListWidget*>("appearancePalette");
        const auto presets=document::default_surface_palette();QListWidgetItem* item=nullptr;
        for(int i=0;i<list->count();++i){const auto index=list->item(i)->data(Qt::UserRole).toUInt();if(index<presets.size()&&presets[index].id=="plastic-smoked")item=list->item(i);}
        check(item,"Smoked plastic not offered");click(list->viewport(),list->visualItemRect(item).center());
        check(!dialog->findChild<QPushButton*>("appearanceRemoveColor")->isEnabled()&&!dialog->findChild<QPushButton*>("appearanceUpdateColor")->isEnabled(),"Factory color is editable");
    };
    const auto menu_delete=[&](AppearanceDialog* dialog,QListWidgetItem* item,bool allowed) {
        auto* list=dialog->findChild<QListWidget*>("appearancePalette");list->scrollToItem(item);flush();bool seen=false;
        QTimer timer;timer.setInterval(20);QObject::connect(&timer,&QTimer::timeout,&window,[&] {
            if(auto* menu=qobject_cast<QMenu*>(QApplication::activePopupWidget())) {
                auto* action=menu->findChild<QAction*>("appearanceRemoveColorAction");
                if(!action)return;seen=true;check(action->isEnabled()==allowed,"Palette context deletion protection is wrong");
                if(allowed)click(menu,menu->actionGeometry(action).center());else menu->close();
            }
        });timer.start();
        QMetaObject::invokeMethod(list,"customContextMenuRequested",Qt::DirectConnection,Q_ARG(QPoint,list->visualItemRect(item).center()));timer.stop();flush();
        check(seen,"Palette context menu was not exercised");
    };
    const auto add_face=[&](AppearanceDialog* dialog) {
        auto* table=dialog->findChild<QTableWidget*>("appearanceGroups");const auto count=dialog->pending().groups.size();
        check(table->rowCount()==int(count)+1,"Group table must have one empty trailing row");
        auto* entry=table->item(table->rowCount()-1,4);table->scrollToItem(entry);flush();click(table->viewport(),table->visualItemRect(entry).center());
        dialog->grab().save(QString::fromStdWString((directory/"appearance-group-entry.png").wstring()));
        check(dynamic_cast<ui::ReferenceCellItem*>(table->item(table->rowCount()-1,4))->is_active_input(),"Clicking the trailing group field did not arm reference entry");
        check(dialog->pending().groups.size()==count,"Arming an empty row persisted an empty group");
        std::optional<QPointF> point;
        for(int y=30;y<view->height()-30&&!point;y+=10)for(int x=30;x<view->width()-30&&!point;x+=10) {
            const auto offered=view->selection_candidates_at({double(x),double(y)});
            if(!offered.empty()&&offered.front().kind==viewer::CandidateKind::Face&&offered.front().geometry==viewer::CandidateGeometry::Display) {
                const auto key=offered.front().owner_id+"::"+offered.front().semantic_key;
                if(std::ranges::none_of(dialog->pending().groups,[&](const auto& g){return std::ranges::find(g.faces,key)!=g.faces.end();}))point=QPointF(x,y);
            }
        }
        check(point.has_value(),"Appearance View face picker unavailable");click(view,*point);
        check(dialog->pending().groups.size()==count+1&&!dialog->pending().groups.back().faces.empty(),"View click did not populate the new group");
    };
    for(const auto* language:{"cs","en","de","fr","ru"}) {
        QTemporaryDir settings;QSettings ini(settings.filePath("config.ini"),QSettings::IniFormat);ini.setValue("Application/Language",language);
        ini.setValue("Paths/Localization",QDir::current().absoluteFilePath("config/localization"));ini.sync();
        auto localized=ApplicationSettings::load(settings.path());apply_application_translations(application,localized);
        auto* dialog=open();choose_smoked(dialog);
        auto* list=dialog->findChild<QListWidget*>("appearancePalette");menu_delete(dialog,list->currentItem(),false);
        const auto selected=dialog->pending();button(dialog,"appearanceChooseColor");
        auto* picker=window.findChild<QDialog*>("appearanceColorPicker");check(picker&&picker->isVisible()&&(picker->windowFlags()&Qt::SubWindow),"Color picker does not use the internal Properties window");
        auto* hue=picker->findChild<QWidget*>("appearanceColorHue");auto* shade=picker->findChild<QWidget*>("appearanceColorShade");
        click(hue,QPointF(hue->width()/2,hue->height()*.34));click(shade,QPointF(shade->width()*.66,shade->height()*.25));
        close(picker,false);check(dialog->pending()==selected,"Color picker Cancel changed the material draft");
        button(dialog,"appearanceChooseColor");picker=window.findChild<QDialog*>("appearanceColorPicker");
        hue=picker->findChild<QWidget*>("appearanceColorHue");shade=picker->findChild<QWidget*>("appearanceColorShade");
        click(hue,QPointF(hue->width()/2,hue->height()*.34));click(shade,QPointF(shade->width()*.66,shade->height()*.25));
        const QColor chosen(picker->findChild<QLineEdit*>("appearancePickerHex")->text());
        for(const auto* theme:{"light","dark","light"}){localized.theme=theme;apply_application_appearance(application,localized);flush();}
        check(picker->grab().save(QString::fromStdWString((directory/(std::string("color-picker-")+language+".png")).wstring())),"Color picker capture failed");
        close(picker,true);
        const auto sphere_capture=[&](const char* stage) {
            auto* sphere=dynamic_cast<viewer::MeshView*>(dialog->findChild<QOpenGLWidget*>("appearanceSpherePreview"));const auto pixels=sphere->grabFramebuffer();
            pixels.save(QString::fromStdWString((directory/(std::string("sphere-")+language+"-"+stage+".png")).wstring()));
            const auto center=pixels.pixelColor(pixels.width()/2,pixels.height()/2);
            check(center.alpha()==255,"Transparent material reduced the opaque preview framebuffer alpha");
            check(center.green()>center.red()+20&&center.green()>center.blue()+20,
                "Selected green material does not render green in the preview");
        };
        sphere_capture("picker");
        for(const auto* theme:{"dark","light"}) {
            localized.theme=theme;apply_application_appearance(application,localized);flush();sphere_capture(theme);
        }
        const auto body_id=session.document().body_history.active_body_id();
        const auto style=[&](const auto& value){return body_id.empty()?value.body:value.bodies.at(body_id);};
        const auto material=style(dialog->pending());const QColor current(QString::fromStdString(material.color));
        check(current.rgb()==chosen.rgb()&&current.alpha()==128&&material.roughness==style(selected).roughness,"RGB picker changed opacity/gloss or lost the chosen shade");
        dialog->findChild<QLineEdit*>("appearanceName")->setText(QStringLiteral("My green"));button(dialog,"appearanceAddColor");
        check(dialog->findChild<QComboBox*>("appearanceCategory")->currentData()==QString::fromUtf8("Plasty"),"Custom color did not stay in Plastics");
        dialog->findChild<QLineEdit*>("appearanceName")->setText(QStringLiteral("My green revised"));button(dialog,"appearanceUpdateColor");
        check(list->currentItem()->text()=="My green revised","Custom color update failed");
        add_face(dialog);add_face(dialog);
        sphere_capture("groups");
        auto* groups=dialog->findChild<QTableWidget*>("appearanceGroups");
        auto* eye=groups->cellWidget(1,5)->findChild<QToolButton*>();click(eye,eye->rect().center());
        auto* indicator=groups->cellWidget(1,1);auto* remove=indicator->findChild<QPushButton*>();check(remove&&remove->isVisible(),"Populated group has no leading red cross");
        click(remove,remove->rect().center());check(dialog->pending().groups.size()==1,"Leading red cross did not delete the whole group");
        sphere_capture("remove");
        check(dialog->grab().save(QString::fromStdWString((directory/(std::string("appearance-palette-")+language+".png")).wstring())),"Palette dialog capture failed");
        close(dialog,false);check(session.document().serialized()==original&&stored().empty(),"Cancel changed native appearance or palette");
        dialog=open();choose_smoked(dialog);dialog->findChild<QLineEdit*>("appearanceName")->setText("Saved custom plastic");button(dialog,"appearanceAddColor");
        add_face(dialog);close(dialog,true);check(stored().size()==1,"Custom palette was not persisted on OK");
        const auto saved=session.document().serialized();check(document::PartDocument::from_serialized(saved).appearance==session.document().appearance,"Native appearance lost groups/color");
        dialog=open();auto* category=dialog->findChild<QComboBox*>("appearanceCategory");category->setCurrentIndex(category->findData(QString::fromUtf8("Plasty")));flush();
        list=dialog->findChild<QListWidget*>("appearancePalette");auto* custom=list->findItems("Saved custom plastic",Qt::MatchExactly).value(0);check(custom,"Saved color not loaded");
        const auto before=dialog->pending();menu_delete(dialog,custom,true);check(dialog->pending()==before,"Context palette deletion changed material");
        close(dialog,true);check(stored().empty()&&session.document().serialized()==saved,"Palette removal changed the model");
        window.undo_action_->trigger();flush();check(session.document().serialized()==original,"Palette/group Undo failed");
        window.redo_action_->trigger();flush();check(session.document().serialized()==saved&&stored().empty(),"Redo depends on the deleted palette swatch");
        window.undo_action_->trigger();flush();check(kernel::body_calculation_count.load()==calculations,"Appearance editing recalculated geometry");
    }
    std::cout<<"Palette GUI: protected presets, custom add/edit/context delete, independent native appearance, picker Cancel/OK and themes, automatic group row/View face selection/delete, persistence, Undo/Redo and five languages passed\n";
    return 0;
}
