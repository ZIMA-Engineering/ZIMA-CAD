int verify_profile_edit_visibility(QApplication& application,
    zima::app::AssemblyWorkspaceWindow& window) {
    using namespace zima::document;
    try {
        const auto fixture=qEnvironmentVariable("ZIMA_VERIFY_PROFILE_EDIT_VISIBILITY_FILE");
        if(fixture.isEmpty())throw std::runtime_error("Missing profile edit visibility fixture");
        std::vector<zima::kernel::BodyResult> calculated;
        const auto document=PartDocument::load(
            std::filesystem::path(fixture.toStdWString()),&calculated);
        const bool sketch_case=qEnvironmentVariableIsSet(
            "ZIMA_VERIFY_SKETCH_EDIT_VISIBILITY");
        auto found=document.history.end();
        if(sketch_case) {
            for(auto candidate=document.history.begin();candidate!=document.history.end();++candidate)
                if(candidate->feature_kind==FeatureKind::Sketch)found=candidate;
        } else if(const auto target=qEnvironmentVariable("ZIMA_VERIFY_PROFILE_EDIT_TARGET");!target.isEmpty())
            found=std::ranges::find(document.history,target.toStdString(),&HistoryContainer::id);
        else found=std::ranges::find(document.history,std::string("Tažení 03"),&HistoryContainer::name);
        if(found==document.history.end())throw std::runtime_error(
            sketch_case?"Sketch fixture is missing":"Tažení 03 is missing");
        const auto* body=document.body_owner_for_object(found->id);
        if(!body)throw std::runtime_error("Visibility target has no owning Body");
        const auto flush=[&]{application.processEvents();
            QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
            application.processEvents();};
        window.resize(1400,900);window.show();flush();
        QElapsedTimer elapsed;elapsed.start();
        if(!window.open_document_path(fixture))throw std::runtime_error("Cannot open visibility fixture");
        flush();
        std::cout<<"Profile fixture GUI open_ms="<<elapsed.elapsed()<<std::endl;
        if(!activate_test_body(application,window,body->scope.id))
            throw std::runtime_error("Cannot activate visibility target Body");
        auto* tree=window.findChild<QTreeWidget*>("documentTree");
        auto* view=dynamic_cast<zima::viewer::MeshView*>(
            window.findChild<QOpenGLWidget*>("modelWorkspace"));
        if(!tree||!view)throw std::runtime_error("Missing visibility test UI");
        QTreeWidgetItem* row{};
        for(QTreeWidgetItemIterator i(tree);*i;++i)
            if((*i)->data(0,Qt::UserRole).toString().toStdString()==found->id&&
                (*i)->data(0,Qt::UserRole+3).toString()=="part-container") {row=*i;break;}
        if(!row)throw std::runtime_error("Cannot find visibility target tree row");
        const auto before_vertices=view->mesh().vertices.size();
        elapsed.restart();window.show_tree_item_properties(row);flush();
        std::cout<<"Profile fixture GUI properties_ms="<<elapsed.elapsed()<<std::endl;
        QDialog* dialog{};
        for(auto* child:window.findChildren<QDialog*>())
            if(child->isVisible()&&
                ((sketch_case&&dynamic_cast<zima::app::SketchPropertiesDialog*>(child))||
                 (!sketch_case&&dynamic_cast<zima::app::PrimitivePropertiesDialog*>(child)))) {
                dialog=child;break;
            }
        if(!dialog||!dialog->isVisible())throw std::runtime_error(
            "Visibility target Properties did not open");
        const auto& rollback=view->mesh();
        const auto capture=view->grabFramebuffer();
        if(const auto path=qEnvironmentVariable("ZIMA_PROFILE_EDIT_CAPTURE");!path.isEmpty())
            capture.save(path);
        std::cout<<"Profile edit visibility before_vertices="<<before_vertices
            <<" rollback_vertices="<<rollback.vertices.size()
            <<" rollback_triangles="<<rollback.triangles.size()/3
            <<" rollback_edges="<<rollback.edges.size()
            <<" transient_edges="<<view->property("transientEdgeCount").toULongLong()
            <<'\n';
        // The first import has an empty input history; its editable wire is
        // the transient preview, not a preceding solid.
        if(!qEnvironmentVariableIsSet("ZIMA_VERIFY_PROFILE_IMPORT_MOVE")&&
                (rollback.vertices.empty()||rollback.triangles.empty()))
            throw std::runtime_error("Opening Properties hid the rollback model");
        if(capture.isNull())throw std::runtime_error("Editing Tažení 03 has no rendered View");
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_PROFILE_DEFAULT_ORIGIN")) {
            auto* origin=dialog->findChild<QPushButton*>("containerDefaultOriginButton");
            if(!origin)throw std::runtime_error("Default Origin button missing");
            const auto calculations=zima::kernel::body_calculation_count.load();
            elapsed.restart();origin->click();flush();
            std::cout<<"STEP profile default_origin_ms="<<elapsed.elapsed()<<" calculations="<<(zima::kernel::body_calculation_count.load()-calculations)<<std::endl;
            const auto* placement=dynamic_cast<zima::app::PlacementReferenceDialog*>(dialog);
            if(!placement||!placement_references_use_whole_origin(placement->references_without(99)))throw std::runtime_error("Default Origin did not populate its frame");
            if(zima::kernel::body_calculation_count.load()!=calculations)throw std::runtime_error("Default Origin recalculated material");
            dialog->reject();flush();return 0;
        } else if(qEnvironmentVariableIsSet("ZIMA_VERIFY_PROFILE_IMPORT_MOVE")) {
            auto* table=dialog->findChild<QTableWidget*>("primitiveReferenceTable");
            auto* offset=table?qobject_cast<QDoubleSpinBox*>(table->cellWidget(1,3)):nullptr;
            if(!offset||!offset->isEnabled())throw std::runtime_error("STEP placement offset unavailable");
            const double before=offset->value();offset->setValue(before+5.);flush();
            QPointer<QDialog> pending=dialog;elapsed.restart();
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            std::cout<<"STEP placement first_ok_ms="<<elapsed.elapsed()<<" closed="<<(!pending||!pending->isVisible())<<std::endl;
            if(pending&&pending->isVisible())throw std::runtime_error("STEP placement failed first confirmation");
            window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
            std::vector<zima::kernel::BodyResult> after;
            const auto saved=PartDocument::load(std::filesystem::path(fixture.toStdWString()),&after);
            if(saved.find_container(found->id)->placement.references[1].offset!=before+5.||after.empty()||calculated.empty()||
                    after.back().calculation_errors!=calculated.back().calculation_errors||
                    after.back().invalid_imported_geometry!=calculated.back().invalid_imported_geometry||
                    !saved.find_container(found->id)->placement.reference_valid)
                throw std::runtime_error("STEP movement changed existing diagnostics or failed its placement");
            if(!window.execute_console_command("undo").ok||!window.execute_console_command("save").ok||
                    PartDocument::load(std::filesystem::path(fixture.toStdWString())).find_container(found->id)->placement!=found->placement)
                throw std::runtime_error("STEP movement Undo did not restore placement");
            if(!window.execute_console_command("redo").ok||!window.execute_console_command("save").ok||
                    PartDocument::load(std::filesystem::path(fixture.toStdWString())).find_container(found->id)->placement!=saved.find_container(found->id)->placement)
                throw std::runtime_error("STEP movement Redo did not restore placement");
            std::cout<<"STEP move first OK, retained validity/diagnostics, native save and Undo/Redo passed\n";
            return 0;
        } else if(qEnvironmentVariableIsSet("ZIMA_VERIFY_PROFILE_EXTERNAL_CENTER")) {
            const auto target=std::ranges::find(document.sketches,found->feature.sketch_id,&zima::sketcher::Sketch::id);
            if(target==document.sketches.end())throw std::runtime_error("External center profile is missing");
            auto* edit=dialog->findChild<QPushButton*>("featureSketchButton");
            if(!edit)throw std::runtime_error("Feature Sketch button is missing");
            edit->click();flush();
            QEventLoop settled;QTimer::singleShot(950,&settled,&QEventLoop::quit);settled.exec();flush();
            for(const auto& reference:target->external_references) {
                const auto center=zima::sketcher::external_reference_center(reference);
                if(!center)continue;
                view->fit_points({target->world_point((*center)[0]-20,(*center)[1]-20),target->world_point((*center)[0]+20,(*center)[1]+20)});flush();
                const auto local=[&](QPointF p){const auto ray=view->ray_at(p);return *target->intersect_ray(ray->first,ray->second);};
                const auto a=local({0,0}),b=local({100,0}),c=local({0,100});
                const double ux=(b[0]-a[0])/100,uy=(b[1]-a[1])/100,vx=(c[0]-a[0])/100,vy=(c[1]-a[1])/100,det=ux*vy-uy*vx;
                const double x=(*center)[0]-a[0],y=(*center)[1]-a[1];const QPointF pixel((x*vy-y*vx)/det,(ux*y-uy*x)/det);
                const auto key="external_point:"+zima::sketcher::external_center_point_id(reference.id);
                for(bool dimension:{false,true}) {
                    if(dimension){window.findChild<QAction*>("sketchUniversalDimensionAction")->trigger();flush();}
                    QMouseEvent move(QEvent::MouseMove,pixel,QPointF(view->mapToGlobal(pixel.toPoint())),Qt::NoButton,Qt::NoButton,Qt::NoModifier);QApplication::sendEvent(view,&move);flush();
                    const auto candidates=view->selection_candidates_at(pixel);
                    std::cout<<"External STEP center "<<(*center)[0]<<','<<(*center)[1]<<" dimension="<<dimension<<" candidates="<<candidates.size()<<std::endl;
                    for(const auto& candidate:candidates)std::cout<<"  "<<candidate.semantic_key<<std::endl;
                    if(std::ranges::none_of(candidates,[&](const auto& candidate){return candidate.semantic_key==key;}))throw std::runtime_error("External STEP center is not selectable");
                }
                std::cout<<"External STEP center selection passed"<<std::endl;return 0;
            }
            throw std::runtime_error("External STEP curve did not expose its exact center");
        } else if(sketch_case) {
            auto* edit=dialog->findChild<QPushButton*>("sketchOpenButton");
            if(!edit||!edit->isEnabled())throw std::runtime_error(
                "Sketch Properties has no enabled editor entry");
            edit->click();flush();
            if(view->mesh().vertices.empty()||view->mesh().triangles.empty())
                throw std::runtime_error("Entering Sketcher hid its input model");
            std::cout<<"Sketch edit visibility sketcher_vertices="
                <<view->mesh().vertices.size()<<" sketcher_triangles="
                <<view->mesh().triangles.size()/3<<'\n';
        } else if(qEnvironmentVariableIsSet("ZIMA_VERIFY_PROFILE_CONFIRMATION")) {
            const auto revision=[&] {
                const zima::commands::Json command{{"command","feature.get"},{"arguments",{{"container",found->id}}}};
                const auto result=window.execute_console_command(QString::fromStdString(command.dump()));
                if(!result.ok)throw std::runtime_error(result.message);
                return result.data.at("revision").get<std::uint64_t>();
            };
            const auto current=[&]{return dynamic_cast<zima::app::PrimitivePropertiesDialog*>(window.findChild<QWidget*>("featurePropertiesDialog"));};
            auto* length=dialog->findChild<QDoubleSpinBox*>("featureSideValue0");
            if(!length||!length->isEnabled())throw std::runtime_error("Profile diagnostic length is unavailable");
            const auto initial_revision=revision();const auto calculations=zima::kernel::body_calculation_count.load();
            length->setValue(length->value()-1.);flush();
            elapsed.restart();dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            std::cout<<"Profile fixture GUI first_ok_ms="<<elapsed.elapsed()<<" closed="<<!current()
                <<" revision_delta="<<(revision()-initial_revision)<<" calculations="<<(zima::kernel::body_calculation_count.load()-calculations)<<std::endl;
            if(current()) {
                const auto* notice=current()->findChild<QLabel*>("propertiesSubmitError");
                std::cout<<"Profile fixture GUI first_error="<<(notice?notice->text().toStdString():std::string{})<<std::endl;
                const auto failed_calculations=zima::kernel::body_calculation_count.load();
                elapsed.restart();current()->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
                std::cout<<"Profile fixture GUI second_ok_ms="<<elapsed.elapsed()<<" closed="<<!current()
                    <<" revision_delta="<<(revision()-initial_revision)<<" calculations="<<(zima::kernel::body_calculation_count.load()-failed_calculations)<<std::endl;
                if(current())throw std::runtime_error("Profile diagnostic second OK did not close");
            }
            auto* save=window.findChild<QAction*>("saveDocumentAction");
            if(!save||!save->isEnabled())throw std::runtime_error("Profile diagnostic Save is unavailable");
            const auto save_calculations=zima::kernel::body_calculation_count.load();
            elapsed.restart();save->trigger();flush();
            std::cout<<"Profile fixture GUI save_ms="<<elapsed.elapsed()<<" calculations="<<(zima::kernel::body_calculation_count.load()-save_calculations)<<std::endl;
            if(zima::kernel::body_calculation_count.load()!=save_calculations)throw std::runtime_error("Profile Save calculated geometry");
            std::vector<zima::kernel::BodyResult> saved_cache;
            static_cast<void>(PartDocument::load(std::filesystem::path(fixture.toStdWString()),&saved_cache));
            if(!saved_cache.empty())for(const auto& [id,error]:saved_cache.back().calculation_errors)
                std::cout<<"Profile fixture GUI retained_error="<<id<<' '<<error<<std::endl;
            // Confirming the same valid definition again must remain a no-op.
            row=nullptr;for(QTreeWidgetItemIterator it(tree);*it;++it)
                if((*it)->data(0,Qt::UserRole).toString().toStdString()==found->id&&(*it)->data(0,Qt::UserRole+3)=="part-container"){row=*it;break;}
            if(!row)throw std::runtime_error("Saved profile Tree row is unavailable");
            elapsed.restart();window.show_tree_item_properties(row);flush();
            std::cout<<"Profile fixture GUI reopen_properties_ms="<<elapsed.elapsed()<<std::endl;
            if(!current())throw std::runtime_error("Saved profile Properties are unavailable");
            const auto unchanged_revision=revision();const auto unchanged_calculations=zima::kernel::body_calculation_count.load();
            elapsed.restart();current()->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            std::cout<<"Profile fixture GUI unchanged_ok_ms="<<elapsed.elapsed()<<" closed="<<!current()<<std::endl;
            if(current()||revision()!=unchanged_revision||zima::kernel::body_calculation_count.load()!=unchanged_calculations)
                throw std::runtime_error("Unchanged profile confirmation changed or recalculated its document");
        } else {dialog->reject();flush();}
        std::cout<<"Profile edit visibility passed\n";
        return 0;
    } catch(const std::exception& error) {
        std::cerr<<error.what()<<'\n';return 1;
    }
}
