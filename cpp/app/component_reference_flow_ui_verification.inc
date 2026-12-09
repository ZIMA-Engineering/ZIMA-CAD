static int verify_component_reference_flow(QApplication& application,AssemblyWorkspaceWindow& window,const std::filesystem::path& directory) {
    try {
        const auto check=[](bool ok,const char* text){if(!ok)throw std::runtime_error(text);};
        const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
        const auto click=[&](QWidget* widget,QPointF point,Qt::MouseButton button=Qt::LeftButton) {
            for(const auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                QMouseEvent event(type,point,QPointF(widget->mapToGlobal(point.toPoint())),button,
                    type==QEvent::MouseButtonPress?Qt::MouseButtons(button):Qt::NoButton,Qt::NoModifier);
                QApplication::sendEvent(widget,&event);
            }
            flush();
        };
        auto part=document::PartDocument::create_default();const auto feature=test::circular_feature(part,5,20);
        part.insert_history_entry(document::PartHistoryKind::Feature,feature.id);part.history.push_back(feature);
        kernel::OcctKernel kernel;const auto calculated=kernel.evaluate_history(part.kernel_operations());
        const auto source=directory/"reference-flow.prtz";part.save(source,calculated);
        auto group=assembly::AssemblyDocument::create_default();
        auto fixed=assembly::AssemblyDocument::create_part_occurrence("Fixed",part.document_id,source,calculated.back());fixed.grounded=true;
        auto moving=fixed;moving.occurrence_id=kernel::make_stable_id();moving.name="Moving";moving.grounded=false;moving.placement.x=35;
        group.components={fixed,moving};const auto file=directory/"reference-flow.asmz";group.save(file);
        window.showMaximized();check(window.open_document_path(QString::fromStdString(file.string())),"Reference flow fixture did not open");flush();
        auto* tree=window.findChild<QTreeWidget*>("documentTree");auto* view=window.findChild<QOpenGLWidget*>();
        check(tree&&view,"Reference flow Tree/View missing");
        const auto moving_path=assembly::InstancePath{{moving.occurrence_id}}.encoded();
        const auto fixed_path=assembly::InstancePath{{fixed.occurrence_id}}.encoded();
        const auto find=[&](const std::string& path,const char* kind,const std::string& key={}) {
            QTreeWidgetItem* result{};
            for(QTreeWidgetItemIterator it(tree);*it&&!result;++it)
                if((*it)->data(0,Qt::UserRole+1).toString().toStdString()==path &&
                    (*it)->data(0,Qt::UserRole+3).toString()==kind &&
                    (key.empty()||(*it)->data(0,Qt::UserRole+5).toString().toStdString()==key))result=*it;
            check(result,"Reference flow Tree row missing");return result;
        };
        const auto click_tree=[&](QTreeWidgetItem* item) {
            for(auto* parent=item->parent();parent;parent=parent->parent())tree->expandItem(parent);
            tree->scrollToItem(item);flush();click(tree->viewport(),tree->visualItemRect(item).center());
        };
        const auto open=[&] {
            window.show_tree_item_properties(find(moving_path,"part-occurrence"));flush();
            ComponentPropertiesDialog* result{};
            for(auto* candidate:window.findChildren<QDialog*>())if(auto* dialog=dynamic_cast<ComponentPropertiesDialog*>(candidate);dialog&&dialog->isVisible())result=dialog;
            check(result,"Reference flow Properties missing");return result;
        };
        auto* dialog=open();auto* table=dialog->findChild<QTableWidget*>("componentPlacementTable");check(table,"Reference flow table missing");
        int active_check{};
        const auto active=[&](int row,int column) {
            ++active_check;
            int count{};
            for(int r=0;r<table->rowCount();++r)for(int c:{1,2}) {
                auto* item=dynamic_cast<ui::ReferenceCellItem*>(table->item(r,c));
                if(item&&item->is_active_input()){++count;check(r==row&&c==column,"A different component reference cell is armed");}
            }
            if(count!=(row<0?0:1))throw std::runtime_error("Component reference active check "+std::to_string(active_check)+
                " expected row="+std::to_string(row)+" column="+std::to_string(column)+" count="+std::to_string(count));
        };
        const auto arm=[&](int row,int column){click(table->viewport(),table->visualItemRect(table->item(row,column)).center());active(row,column);};
        const auto pick=[&](int row,int column) {
            static constexpr const char* keys[]{"origin:plane:xy","origin:plane:yz","origin:plane:xz"};
            click_tree(find(column==1?moving_path:fixed_path,"origin-reference",keys[row]));
            const auto& refs=dialog->placement_references();
            check(refs.size()>static_cast<std::size_t>(row) &&
                (column==1?refs[row].component_reference:refs[row].target_reference).semantic_key==keys[row],
                "Component reference click did not store the selected plane");
        };
        const auto calls=kernel::body_calculation_count.load();
        const auto before=window.execute_console_command("documents").data;
        #include "component_placement_controls_ui_verification.inc"
        arm(0,1);
        auto* origin=dialog->findChild<QPushButton*>("containerOriginSelectionButton");check(origin,"Component Origin button missing");
        origin->click();flush();active(-1,-1);
        click_tree(find(fixed_path,"part-occurrence"));
        check(!origin->isChecked(),"Component Origin chooser did not finish");active(0,1);
        check(dialog->placement_references().empty(),"Revealing an Origin assigned a reference without confirmation");
        check(window.execute_console_command("documents").data==before,"Revealing an Origin modified a document");
        for(int row=0;row<3;++row) {
            active(row,1);pick(row,1);active(row,2);pick(row,2);
            if(row==1) {
                const auto pending=dialog->pending_value();
                auto* mesh=dynamic_cast<viewer::MeshView*>(view);check(mesh,"Component View type missing");
                const auto vertices=mesh->mesh().vertices;
                click(origin,origin->rect().center());active(-1,-1);
                check(dialog->pending_value().placement==pending.placement&&dialog->placement_references()==pending.placement_references&&mesh->mesh().vertices==vertices,
                    "Arming Origin after two draft references changed placement or material");
                click(origin,origin->rect().center());active(2,1);
                check(dialog->pending_value().placement==pending.placement&&dialog->placement_references()==pending.placement_references&&mesh->mesh().vertices==vertices,
                    "Disarming Origin changed the uncommitted component placement");
            }
        }
        active(-1,-1);
        const auto complete=dialog->placement_references();
        check(complete.size()==3&&std::abs(dialog->pending_value().placement.x)<1e-8,"Sequential planes did not align the component");
        auto partial=complete;partial[0].component_reference={};partial[2].component_reference={};
        dialog->set_placement_references(partial);arm(0,1);pick(0,1);active(2,1);pick(2,1);active(-1,-1);
        check(dialog->placement_references()[1]==complete[1],"Automatic entry replaced an already populated row");
        dialog->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
        check(window.execute_console_command("documents").data==before,"Sequential placement Cancel changed the document");
        dialog=open();table=dialog->findChild<QTableWidget*>("componentPlacementTable");
        arm(0,2);pick(0,2);active(0,1);pick(0,1);active(1,1);
        click(view,QPointF(30,30),Qt::MiddleButton);active(-1,-1);
        check(dialog->placement_references().size()==1,"Short middle click discarded entered placement");
        arm(1,1);
        for(int row=1;row<3;++row){pick(row,1);active(row,2);pick(row,2);}
        active(-1,-1);const auto expected=dialog->placement_references();
        dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
        check(window.execute_console_command("save").ok,"Sequential component placement save failed");
        check(assembly::AssemblyDocument::load(file).components[1].placement_references==expected,"Sequential component references did not persist");
        check(window.execute_console_command("undo").ok&&window.execute_console_command("redo").ok,"Sequential component placement Undo/Redo failed");
        check(window.execute_console_command("save").ok&&assembly::AssemblyDocument::load(file).components[1].placement_references==expected,
            "Sequential component placement Undo/Redo lost reference identities");
        check(kernel::body_calculation_count.load()==calls,"Component reference entry or Origin display calculated a solid");
        dialog=open();auto invalid=dialog->placement_references();invalid[0].target_reference.semantic_key="missing-plane";
        dialog->set_placement_references(invalid);
        const auto valid_documents=window.execute_console_command("documents").data;
        dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
        check(dialog->isVisible()&&window.execute_console_command("documents").data==valid_documents,
            "First failed component OK closed Properties or changed the document");
        QPointer<ComponentPropertiesDialog> guarded_dialog=dialog;
        dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
        check(!guarded_dialog||!guarded_dialog->isVisible(),"Unchanged second component OK did not close Properties");
        check(window.execute_console_command("save").ok,"Unresolved placement save failed");
        const auto unresolved=assembly::AssemblyDocument::load(file);
        check(!unresolved.components[1].placement_valid&&unresolved.components[1].placement_references==invalid,
            "Second component OK did not persist its unresolved definition");
        check(window.execute_console_command("undo").ok&&window.execute_console_command("save").ok&&
            assembly::AssemblyDocument::load(file).components[1].placement_valid,"Unresolved placement GUI Undo failed");
        check(window.execute_console_command("redo").ok&&window.execute_console_command("save").ok&&
            !assembly::AssemblyDocument::load(file).components[1].placement_valid,"Unresolved placement GUI Redo failed");
        std::cout<<"Component reference flow: Origin reveal, three rows, both entry orders, populated rows, middle stop, Cancel, save and Undo/Redo passed\n";return 0;
    }catch(const std::exception& error){std::cerr<<"Component reference flow: "<<error.what()<<'\n';return 1;}
}
