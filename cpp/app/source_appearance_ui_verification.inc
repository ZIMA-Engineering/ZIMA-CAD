if(qEnvironmentVariableIsSet("ZIMA_VERIFY_SOURCE_APPEARANCE_ONLY")) {
    auto other=part;other.document_id=document::PartDocument::create_default().document_id;other.name="Second source";
    const auto& original=window.workspace_.open_part(part.document_id)->session;
    const auto calculated=original.calculated_boundaries();
    window.workspace_.add_part(other,calculated,directory/"second-source.prtz");
    auto owner=assembly::AssemblyDocument::create_default();owner.name="Source colour batch";
    for(unsigned i=0;i<3;++i) {
        const auto& source=i==2?other:part;
        auto occurrence=assembly::AssemblyDocument::create_part_occurrence(source.name,source.document_id,
            i==2?directory/"second-source.prtz":path,document::component_source(source,calculated));
        occurrence.placement.x=double(i)*150;owner.components.push_back(std::move(occurrence));
    }
    window.workspace_.add_assembly(owner,directory/"colour-batch.asmz");window.workspace_.display_top_level(owner.document_id);window.workspace_.activate(owner.document_id);
    window.refresh_tabs();window.refresh_scene();view->fit_all();flush();
    const auto appearance=[&](const std::string& id){return workspace::part_appearance(window.workspace_.open_part(id)->session.document());};
    const auto first_initial=appearance(part.document_id),second_initial=appearance(other.document_id);
    const auto native_count=kernel::body_calculation_count.load();
    const auto select_two_in_view=[&] {
        tree->clearSelection();view->clear_selection();
        const auto release=qScopeGuard([&]{qt_handleKeyEvent(window.windowHandle(),QEvent::KeyRelease,Qt::Key_Control,Qt::NoModifier,{},false,1);});
        for(unsigned i:{0u,2u}) {
            const auto path=assembly::InstancePath{}.child(owner.components[i].occurrence_id).encoded();
            const auto mods=i==0?Qt::NoModifier:Qt::ControlModifier;
            qt_handleKeyEvent(window.windowHandle(),i==0?QEvent::KeyRelease:QEvent::KeyPress,Qt::Key_Control,mods,{},false,1);flush();
            check(QApplication::keyboardModifiers().testFlag(Qt::ControlModifier)==(i==2),"Private View test did not establish the Ctrl modifier");
            std::optional<QPointF> hit;
            for(int y=16;y<view->height()-16&&!hit;y+=8)for(int x=16;x<view->width()-16&&!hit;x+=8) {
                const auto candidates=view->selection_candidates_at({double(x),double(y)});
                if(!candidates.empty()&&candidates.front().kind==viewer::CandidateKind::Occurrence&&candidates.front().instance_path==path)hit=QPointF(x,y);
            }
            check(hit.has_value(),"Colour source has no selectable whole-Part region in View");
            for(const auto type:{QEvent::MouseMove,QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                QMouseEvent event(type,*hit,view->mapToGlobal(hit->toPoint()),type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,
                    type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,mods);QApplication::sendEvent(view,&event);flush();
            }
        }
        check(tree->selectedItems().size()==2&&window.custom_body_color_action_->isEnabled(),"Ctrl View selection did not retain both source Parts for colour editing");
    };
    const auto select_two=[&] {
        tree->clearSelection();
        for(unsigned i:{0u,2u}) {
            auto* item=row(owner.components[i].occurrence_id);check(item,"Part occurrence Tree row missing");
            for(auto* parent=item->parent();parent;parent=parent->parent())parent->setExpanded(true);
            tree->scrollToItem(item);flush();const QPointF at=tree->visualItemRect(item).center();
            const QPointF global=tree->viewport()->mapToGlobal(at.toPoint());
            for(const auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                QMouseEvent event(type,at,global,Qt::LeftButton,type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,
                    i==0?Qt::NoModifier:Qt::ControlModifier);QApplication::sendEvent(tree->viewport(),&event);flush();
            }
        }
        check(tree->selectedItems().size()==2,"Ctrl Tree selection did not retain both Parts");
        check(window.custom_body_color_action_->isEnabled(),"Selected Parts did not enable appearance");
    };
    const auto open=[&] {
        window.custom_body_color_action_->trigger();flush();auto* dialog=dynamic_cast<AppearanceDialog*>(window.properties_dialog_);
        check(dialog,"Assembly colour dialog did not open");
        check(!dialog->findChild<QTableWidget*>("appearanceGroups")->isVisible()&&
            !dialog->findChild<QPushButton*>("appearanceAddGroup")&&
            !dialog->findChild<QPushButton*>("appearanceClearFaces")&&
            !dialog->findChild<QPushButton*>("appearanceDefaults")->isVisible(),"Assembly colour dialog exposes face groups");
        return dialog;
    };
    const auto choose=[&](AppearanceDialog* dialog) {
        auto* categories=dialog->findChild<QComboBox*>("appearanceCategory");
        categories->setCurrentIndex(categories->findData(QString::fromUtf8("Plasty")));flush();
        auto* palette=dialog->findChild<QListWidget*>("appearancePalette");
        const auto styles=document::default_surface_palette();QListWidgetItem* selected=nullptr;
        for(int i=0;i<palette->count();++i)if(styles.at(palette->item(i)->data(Qt::UserRole).toUInt()).id=="plastic-smoked")selected=palette->item(i);
        check(selected,"Smoked plastic swatch missing");palette->scrollToItem(selected);flush();click(palette->viewport(),palette->visualItemRect(selected).center());
    };
    const auto close=[&](AppearanceDialog* dialog,bool accept) {
        auto* actions=dialog->findChild<QDialogButtonBox*>();check(actions,"Appearance confirmation controls missing");
        click(actions->button(accept?QDialogButtonBox::Ok:QDialogButtonBox::Cancel),actions->button(accept?QDialogButtonBox::Ok:QDialogButtonBox::Cancel)->rect().center());
        wait([&]{return !window.properties_dialog_;});
    };
    for(const auto* language:{"cs","en","de","fr","ru"}) {
        QTemporaryDir temporary;QSettings ini(temporary.filePath("config.ini"),QSettings::IniFormat);
        ini.setValue("Application/Language",language);ini.setValue("Paths/Localization",QDir::current().absoluteFilePath("config/localization"));ini.sync();
        const auto localized=ApplicationSettings::load(temporary.path());apply_application_translations(application,localized);
        select_two();select_two_in_view();const auto revision=window.workspace_.open_assembly(owner.document_id)->session.revision();
        auto* dialog=open();choose(dialog);close(dialog,false);
        check(appearance(part.document_id)==first_initial&&appearance(other.document_id)==second_initial,"Cancel changed a source Part");
        dialog=open();close(dialog,true);
        check(window.workspace_.open_assembly(owner.document_id)->session.revision()==revision,"Unchanged mixed-source OK created history");
        dialog=open();choose(dialog);check(dialog->grab().save(QString::fromStdWString((directory/(std::string("source-colours-")+language+".png")).wstring())),"Colour screenshot failed");close(dialog,true);
        for(const auto& id:{part.document_id,other.document_id}) {
            const auto value=appearance(id);check(value.body.color=="#80000000"&&value.bodies.empty()&&value.groups.empty(),"Batch did not colour the whole source Part");
        }
        for(const auto& occurrence:owner.components) {
            const auto value=window.workspace_.occurrence_appearance(owner.document_id,assembly::InstancePath{}.child(occurrence.occurrence_id));
            check(value&&value->body.color=="#80000000","Repeated occurrence did not inherit source colour");
        }
        window.undo_action_->trigger();flush();check(appearance(part.document_id)==first_initial&&appearance(other.document_id)==second_initial,"Assembly GUI Undo did not restore both sources");
        window.redo_action_->trigger();flush();check(appearance(part.document_id).body.color=="#80000000","Assembly GUI Redo lost source colour");
        window.undo_action_->trigger();flush();
        check(kernel::body_calculation_count.load()==native_count,"Assembly colours/Undo/Redo calculated material");
        check(window.workspace_.active_document_id()==owner.document_id&&window.workspace_.displayed_document_id()==owner.document_id,"Colour action left the active Assembly");
    }
    std::cout<<"Source colours GUI: Ctrl Tree selection, whole-Part palette, no groups, preview/Cancel/no-op, source ownership, repeated occurrences, Undo/Redo and five languages passed\n";
    return 0;
}
