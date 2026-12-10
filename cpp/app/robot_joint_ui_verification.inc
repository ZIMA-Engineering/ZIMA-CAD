int verify_robot_joints_ui(QApplication& app,AssemblyWorkspaceWindow& window,
        viewer::MeshView& view,workspace::Workspace& live) {
    const auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    const auto flush=[&]{app.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
        app.processEvents();view.repaint();view.makeCurrent();view.context()->functions()->glFinish();view.doneCurrent();};
    const auto command=[&](const char* name,commands::Json args=commands::Json::object()) {
        const auto result=window.execute_console_command(QString::fromStdString(commands::Json{{"command",name},{"arguments",args}}.dump()));
        if(!result.ok)throw std::runtime_error(result.message);flush();return result.data;
    };
    const auto file=QFileInfo(qEnvironmentVariable("ZIMA_VERIFY_ASSEMBLY_NAVIGATION_FILE"));
    check(QDir::fromNativeSeparators(file.canonicalPath()).contains("/build/verification/"),"Robot tests require a private native copy");
    const auto id=live.active_document_id();
    const auto initial=live.open_assembly(id)->session.document();
    const auto calculations=kernel::body_calculation_count.load();
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_ROBOT_PROPERTIES_ONLY")) {
        const bool baseline=qEnvironmentVariableIsSet("ZIMA_VERIFY_ROBOT_PROPERTIES_BASELINE");
        for(const auto& part:initial.components)for(std::size_t row=0;row<part.placement_references.size();++row) {
            if(part.placement_references[row].mate_type!=assembly::MateKind::PlaneAngle||part.placement_references[row].offset_locked)continue;
            const auto path=assembly::InstancePath{}.child(part.occurrence_id).encoded();
            auto* tree=window.findChild<QTreeWidget*>();QTreeWidgetItem* item{};
            for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole+1).toString().toStdString()==path&&
                (*it)->data(0,Qt::UserRole+3).toString()=="part-occurrence"){item=*it;break;}
            check(item,"Robot Properties component missing");window.show_tree_item_properties(item);flush();
            ComponentPropertiesDialog* dialog{};
            for(auto* candidate:window.findChildren<QDialog*>())if(auto* properties=dynamic_cast<ComponentPropertiesDialog*>(candidate))dialog=properties;
            check(dialog,"Robot Properties did not open");
            // Recreate first entry with two complete constraints and a private
            // placement different from the saved model, including invalid STEP.
            {
                auto partial=part.placement_references;partial.resize(2);
                dialog->set_placement_references(partial);flush();
                const auto pending=dialog->pending_value();const auto vertices=view.mesh().vertices;
                auto* origin=dialog->findChild<QPushButton*>("containerOriginSelectionButton");check(origin,"Robot Origin chooser missing");
                for(int toggle=0;toggle<2;++toggle) {
                    for(auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                        const QPointF at=origin->rect().center();QMouseEvent event(type,at,origin->mapToGlobal(at.toPoint()),Qt::LeftButton,
                            type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);QApplication::sendEvent(origin,&event);flush();
                    }
                    check(dialog->pending_value().placement==pending.placement&&dialog->placement_references()==pending.placement_references&&view.mesh().vertices==vertices,"Robot Origin button changed draft placement before a pick");
                }
                dialog->set_placement_references(part.placement_references);flush();
            }
            auto* table=dialog->findChild<QTableWidget*>();check(table,"Robot placement table missing");
            auto* field=qobject_cast<QDoubleSpinBox*>(table->cellWidget(static_cast<int>(row),4));check(field,"Robot angle field missing");
            const auto before=live.open_assembly(id)->session.document();const auto revision=live.open_assembly(id)->session.revision();
            const auto initial_mesh=view.mesh();
            for(double delta:{1.,-1.,2.,0.}) {
                QElapsedTimer timer;timer.start();field->setValue(part.placement_references[row].offset+delta);flush();
                std::cout<<"Robot Properties "<<part.name<<" delta="<<delta<<" preview_ms="<<timer.nsecsElapsed()/1e6<<std::endl;
                check(live.open_assembly(id)->session.revision()==revision,"Properties preview committed a live robot change");
                if(!baseline) {
                    auto expected=before;auto* component=expected.find_occurrence(part.occurrence_id);
                    *component=dialog->pending_value();assembly::ComponentPlacementContext(expected).solve(expected,part.occurrence_id,false);
                    check(component->placement==dialog->pending_value().placement,"Properties preview did not solve the edited component");
                    const auto measured=expected.measure_placement_reference(component->placement_references[row]);
                    check(measured&&std::abs(std::remainder(*measured-component->placement_references[row].offset,360.))<1e-6,
                        "Properties preview violates the exact angle equation");
                    // Root-only preview keeps every follower's displayed exact
                    // reference point stationary until the explicit OK.
                    for(const auto& point:initial_mesh.original_references.points)if(point.reference.instance_path!=path) {
                        const auto found=std::ranges::find(view.mesh().original_references.points,point.reference,&kernel::ViewerPoint::reference);
                        check(found!=view.mesh().original_references.points.end()&&found->position==point.position,
                            "Properties preview moved a follower before OK");
                    }
                }
            }
            dialog->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
            check(live.open_assembly(id)->session.document().serialized()==before.serialized(),"Robot Properties Cancel changed construction");
        }
        check(kernel::body_calculation_count.load()==calculations,"Properties preview recalculated material");
        std::cout<<"Robot numeric Properties preview, private state and Cancel completed; baseline="<<baseline<<std::endl;return 0;
    }
    for(bool alternate:{false,true}) {
        QWidget host(&window);
        host.setProperty("zimaDocumentUnits",QVariantMap{{"Length",alternate?"in":"mm"},{"Angle",alternate?"rad":"deg"}});
        auto unconstrained=initial.components.front();unconstrained.placement_references.clear();
        unconstrained.grounded=false;unconstrained.value_locks.clear();
        ComponentPropertiesDialog dialog(unconstrained,[](auto){},&host);
        for(const auto* name:{"componentTranslation","componentRotation"})
            for(auto* field:dialog.findChildren<QDoubleSpinBox*>(name)) {
                field->setValue(0);
                field->stepDown();check(std::abs(field->value()+1)<1e-10,"Assembly zero-to-negative step is not one native unit");
                field->stepDown();check(std::abs(field->value()+2)<1e-10,"Assembly negative step was refined");
                for(double expected:{-1.,0.,1.,2.}) {
                    QKeyEvent up(QEvent::KeyPress,Qt::Key_Up,Qt::NoModifier);QApplication::sendEvent(field,&up);
                    check(std::abs(field->value()-expected)<1e-10,"Assembly signed keyboard steps changed with display units");
                }
                field->setValue(.125);field->stepDown();check(std::abs(field->value()+.875)<1e-10,"Assembly fixed step quantized an authored fraction");
            }
    }
    const auto mouse=[&](QEvent::Type type,QPointF p,Qt::MouseButton button,Qt::MouseButtons buttons) {
        QMouseEvent event(type,p,QPointF(view.mapToGlobal(p.toPoint())),button,buttons,Qt::NoModifier);
        QApplication::sendEvent(&view,&event);flush();
    };
    const auto dot=[](kernel::Vec3 a,kernel::Vec3 b){return a.x*b.x+a.y*b.y+a.z*b.z;};
    const auto sub=[](kernel::Vec3 a,kernel::Vec3 b){return kernel::Vec3{a.x-b.x,a.y-b.y,a.z-b.z};};
    std::size_t joints=0,accepted=0,rejected=0;
    for(const auto& part:initial.components)for(std::size_t row=0;row<part.placement_references.size();++row) {
        if(part.placement_references[row].mate_type!=assembly::MateKind::PlaneAngle||part.placement_references[row].offset_locked)continue;
        ++joints;
        const auto path=assembly::InstancePath{}.child(part.occurrence_id).encoded();
        const auto key="placement-reference:"+part.occurrence_id+":"+std::to_string(row)+":handle";
        for(double delta:{-1.,1.,-15.,15.}) {
            view.confirm_occurrence(path);
            mouse(QEvent::MouseButtonDblClick,{view.width()/2.,view.height()/2.},Qt::LeftButton,Qt::LeftButton);
            auto candidate=viewer::ViewerCandidate{viewer::CandidateKind::Dimension,0,0,id,key,{}};
            const auto found=std::ranges::find_if(view.mesh().dimensions,[&](const auto& d){return d.reference.semantic_key==key;});
            check(found!=view.mesh().dimensions.end(),"Robot angular dimension missing after double-click");
            candidate.geometry_index=std::size_t(found-view.mesh().dimensions.begin());const auto dimension=*found;
            check(dimension.rotation_handle,"Unlocked robot hinge has an ordinary angle instead of a rotation arm");
            const auto center=dimension.witness_first;
            auto normal=dimension.plane_normal;const auto size=std::sqrt(dot(normal,normal));
            normal={normal.x/size,normal.y/size,normal.z/size};
            const auto u=sub(dimension.line_first,center);
            const kernel::Vec3 v{normal.y*u.z-normal.z*u.y,normal.z*u.x-normal.x*u.z,normal.x*u.y-normal.y*u.x};
            view.set_camera_frame({center.x+normal.x*500,center.y+normal.y*500,center.z+normal.z*500},
                {-normal.x,-normal.y,-normal.z},u,viewer::ProjectionMode::Orthographic,160,45);flush();
            const auto project=[&](kernel::Vec3 point) {
                const auto hit=[&](QPointF pixel) {
                    const auto ray=view.ray_at(pixel);check(ray.has_value(),"Robot viewport ray unavailable");
                    const auto t=dot(normal,sub(center,ray->first))/dot(normal,ray->second);
                    return kernel::Vec3{ray->first.x+t*ray->second.x,ray->first.y+t*ray->second.y,ray->first.z+t*ray->second.z};
                };
                const auto zero=hit({0,0}),a=sub(hit({100,0}),zero),b=sub(hit({0,100}),zero),p=sub(point,zero);
                const auto aa=dot(a,a),ab=dot(a,b),bb=dot(b,b),det=aa*bb-ab*ab;
                return QPointF(100*(dot(p,a)*bb-dot(p,b)*ab)/det,100*(dot(p,b)*aa-dot(p,a)*ab)/det);
            };
            const auto& session=live.open_assembly(id)->session;
            const auto before=session.document();const auto revision=session.revision();
            const auto old=before.find_occurrence(part.occurrence_id)->placement_references[row].offset;
            const auto angle=std::clamp(old+delta,-179.,179.);
            auto expected=before;expected.find_occurrence(part.occurrence_id)->placement_references[row].offset=angle;
            bool permitted=true;
            try{assembly::ComponentPlacementContext(expected).solve(expected,part.occurrence_id);}
            catch(const std::exception&){permitted=false;}
            const auto tip=view.dimension_handle_position(candidate,0);check(tip.has_value(),"Robot arm endpoint missing");
            const auto offers=view.selection_candidates_at(*tip);
            check(!offers.empty()&&offers.front().semantic_key==key,"Common picker does not prioritize robot arm endpoint");
            const double radians=angle*std::acos(-1.)/180.;
            const auto at=project({center.x+u.x*std::cos(radians)+v.x*std::sin(radians),
                center.y+u.y*std::cos(radians)+v.y*std::sin(radians),center.z+u.z*std::cos(radians)+v.z*std::sin(radians)});
            QElapsedTimer timer;timer.start();
            mouse(QEvent::MouseMove,*tip,Qt::NoButton,Qt::NoButton);
            mouse(QEvent::MouseButtonPress,*tip,Qt::LeftButton,Qt::LeftButton);
            mouse(QEvent::MouseMove,*tip+QPointF(3,3),Qt::NoButton,Qt::LeftButton);
            mouse(QEvent::MouseMove,at,Qt::NoButton,Qt::LeftButton);
            mouse(QEvent::MouseButtonRelease,at,Qt::LeftButton,Qt::NoButton);
            const auto& after=live.open_assembly(id)->session;
            const auto actual=after.document().find_occurrence(part.occurrence_id)->placement_references[row].offset;
            std::cout<<"Robot GUI "<<part.name<<" delta="<<delta<<" permitted="<<permitted<<" before="<<old<<" after="<<actual
                <<" complete_ms="<<timer.nsecsElapsed()/1e6<<std::endl;
            if(permitted) {
                check(std::abs(actual-angle)<.05,"Robot arm did not retain the permitted angle");++accepted;
                const auto measured=after.document().measure_placement_reference(after.document().find_occurrence(part.occurrence_id)->placement_references[row]);
                check(measured&&std::abs(std::remainder(*measured-actual,360.))<1e-6,"Robot GUI angle violates exact native equation");
                command("undo");
                for(const auto& item:before.components) {
                    const auto* restored=live.open_assembly(id)->session.document().find_occurrence(item.occurrence_id);
                    check(restored&&restored->placement==item.placement&&restored->placement_references==item.placement_references,
                        "Robot drag Undo did not restore occurrence placement and references");
                }
                command("redo");check(std::abs(live.open_assembly(id)->session.document().find_occurrence(part.occurrence_id)->placement_references[row].offset-angle)<.05,"Robot drag Redo failed");
                command("undo");
            }else {
                ++rejected;check(after.revision()==revision&&actual==old,"Blocked robot movement changed the construction Assembly");
            }
        }
    }
    check(joints>0&&accepted>0,"Robot fixture did not exercise angular controls");
    check(kernel::body_calculation_count.load()==calculations,"Robot manipulation recalculated material geometry");
    std::cout<<"Robot GUI joints="<<joints<<" accepted="<<accepted<<" constrained_rejections="<<rejected<<" body_calculations=0\n";
    return 0;
}
