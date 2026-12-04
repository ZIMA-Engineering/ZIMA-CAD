int verify_perpendicular_placement_ui(QApplication& application,const std::filesystem::path& directory) {
    using namespace zima;
    std::cout.setf(std::ios::unitbuf);
    try {
        const auto check=[](bool ok,const char* text){if(!ok)throw std::runtime_error(text);};
        const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
        for(bool opening:{false,true}) {
            auto part=document::PartDocument::create_default();auto source=test::rectangular_feature(part,{80,40,20});
            part.history={source};document::BodyHistoryGraph graph;const auto body=graph.create_body("Distance supports");
            graph.insert({document::PartHistoryKind::Feature,source.id});part.set_body_history(graph);
            kernel::OcctKernel engine;const auto calculated=workspace::calculate_part_with_resolved_references(engine,part);
            const auto& g=calculated.back().mesh.original_references;
            std::vector<document::ConstructionReference> refs;
            const auto face=std::ranges::find_if(g.triangle_references,[&](const auto& f){return f.owner_id==source.id&&f.surface&&
                f.surface->kind==kernel::SurfaceGeometry::Kind::Plane&&std::abs(f.surface->origin.z-10)<1e-8&&std::abs(f.surface->axis.z)>.999;});
            check(face!=g.triangle_references.end(),"GUI top face absent");
            refs.push_back({face->instance_path,face->owner_id,face->semantic_key,0,true});
            for(unsigned axis=0;axis<2;++axis) {
                const auto edge=std::ranges::find_if(g.edges,[&](const auto& e){const auto m=kernel::edge_midpoint(e);return e.reference.owner_id==source.id&&m&&
                    std::abs(m->position.z-10)<1e-8&&std::abs(m->position.x-(axis?-40:0))<1e-8&&std::abs(m->position.y-(axis?0:-20))<1e-8;});
                check(edge!=g.edges.end(),"GUI original edge absent");
                refs.push_back({edge->reference.instance_path,edge->reference.owner_id,edge->reference.semantic_key});
            }
            const auto file=directory/(opening?"distance-opening.prtz":"distance-point.prtz");part.save(file,calculated);
            app::AssemblyWorkspaceWindow window(QString::fromStdWString(directory.wstring()));window.setAttribute(Qt::WA_DontShowOnScreen);
            window.resize(1200,900);window.show();check(window.open_document_path(QString::fromStdWString(file.wstring())),"Cannot open distance fixture");flush();
            check(activate_test_body(application,window,body),"Cannot activate distance Body");flush();
            const auto dialog=[&]() -> app::PrimitivePropertiesDialog* {
                for(auto* d:window.findChildren<QDialog*>())if(auto* p=dynamic_cast<app::PrimitivePropertiesDialog*>(d);p&&p->isVisible())return p;
                return nullptr;
            };
            auto* action=window.findChild<QAction*>(opening?"threadAction":"featureShortcut0Action");
            check(action&&action->isEnabled(),"Distance target command unavailable");action->trigger();flush();
            check(dialog(),"Distance Properties missing");
            for(unsigned i=0;i<3;++i){check(dialog()->set_reference(i,refs[i],QString::fromStdString(refs[i].semantic_key)),"Distance input rejected");flush();}
            const auto table=[&]{auto* t=dialog()->findChild<QTableWidget*>("primitiveReferenceTable");check(t,"Distance table missing");return t;};
            const auto type=[&](unsigned row){auto* c=qobject_cast<QComboBox*>(table()->cellWidget(row,2));check(c,"Distance type missing");return c;};
            const auto value=[&](unsigned row){auto* v=qobject_cast<QDoubleSpinBox*>(table()->cellWidget(row,3));check(v,"Distance value missing");return v;};
            const auto computations=kernel::body_calculation_count.load();
            for(unsigned i=1;i<3;++i){check(type(i)->findData(5)>=0,"Picked edge does not offer Distance");type(i)->setCurrentIndex(type(i)->findData(5));flush();}
            const auto directions=dialog()->pending_value().placement.references;
            const double first_sign=directions[1].perpendicular_distance->direction[1]<0?-1.:1.;
            const double second_sign=directions[2].perpendicular_distance->direction[0]<0?-1.:1.;
            value(1)->setValue(18*first_sign);flush();value(2)->setValue(8*second_sign);flush();
            const auto p=dialog()->pending_value();
            check(p.placement.references[1].perpendicular_distance&&p.placement.references[2].perpendicular_distance,"Pending Distance mode lost");
            check(std::abs(p.placement.x+32)<1e-8&&std::abs(p.placement.y+2)<1e-8&&std::abs(p.placement.z-10)<1e-8,"GUI edge-distance equations failed");
            check(kernel::body_calculation_count.load()==computations,"Distance reference/type/value entry calculated material");
            dialog()->buttons()->button(QDialogButtonBox::Ok)->click();flush();check(!dialog(),"Distance creation did not commit");
            window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
            auto saved=document::PartDocument::load(file);const auto* target=saved.find_container(p.id);
            check(target&&target->placement.references==p.placement.references&&target->placement.reference_valid,"Saved Distance definition differs");
            auto* tree=window.findChild<QTreeWidget*>("documentTree");
            const auto reopen=[&]{QTreeWidgetItem* row{};for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole).toString().toStdString()==p.id){row=*it;break;}
                check(row,"Distance Tree row missing");window.show_tree_item_properties(row);flush();check(dialog(),"Cannot reopen Distance Properties");};
            reopen();check(type(1)->currentData().toInt()==5&&type(2)->currentData().toInt()==5,"Reopened Distance type lost");
            const auto before=kernel::body_calculation_count.load();dialog()->buttons()->button(QDialogButtonBox::Ok)->click();flush();
            check(!dialog()&&kernel::body_calculation_count.load()==before,"Unchanged Distance OK recalculated");
            reopen();value(1)->setValue(16*first_sign);flush();dialog()->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
            window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
            check(document::PartDocument::load(file).find_container(p.id)->placement==target->placement,"Distance Cancel changed the model");
            reopen();value(1)->setValue(17*first_sign);flush();dialog()->buttons()->button(QDialogButtonBox::Ok)->click();flush();check(!dialog(),"Distance edit did not commit");
            for(const auto* command:{"undoAction","redoAction"}){window.findChild<QAction*>(command)->trigger();flush();}
            window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
            saved=document::PartDocument::load(file);target=saved.find_container(p.id);
            check(target&&target->placement.reference_valid&&std::abs(target->placement.y+3)<1e-8,"Distance edit Undo/Redo/save failed");
            reopen();const auto retained=dialog()->pending_value().placement;
            for(unsigned row:{0u,1u,2u}) {
                auto* cell=table()->cellWidget(row,0);auto* clear=cell?cell->findChild<QPushButton*>():nullptr;
                check(clear,"Distance reference clear missing");clear->click();flush();
            }
            check(dialog()->pending_value().placement.references.empty(),"Clearing all Distance rows retained a reference");
            auto* entry=dynamic_cast<ui::ReferenceCellItem*>(table()->item(0,1));
            check(table()->rowCount()==1&&entry&&entry->is_active_input(),"Final removal did not reactivate the first visible reference field");
            const auto released=dialog()->pending_value().placement;
            check(std::hypot(released.x-retained.x,released.y-retained.y,released.z-retained.z)<1e-8,"Clearing placement moved the container");
            check(dialog()->set_reference(0,refs.front(),"New support"),"Cannot enter a new support after clearing all");flush();
            dialog()->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
            std::cout<<"PASS Distance "<<(opening?"Opening":"Point")<<" GUI: creation, type/offset entry, no preview calculation, OK, save, reopen, unchanged OK, Cancel, edit and Undo/Redo.\n";
        }
        return 0;
    }catch(const std::exception& e){std::cerr<<"Distance GUI: "<<e.what()<<'\n';return 1;}
}
