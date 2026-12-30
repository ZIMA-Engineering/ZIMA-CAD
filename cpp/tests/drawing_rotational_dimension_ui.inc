#include "drawing_rotational_dimension_fixture.hpp"
#include <zima/drawing_render/symmetric_dimension_layout.hpp>
#include <QContextMenuEvent>
#include <fstream>
int verify_rotational_dimension_ui(const std::filesystem::path& input,bool include_user=true) {
    using namespace zima;using namespace drawing;
    struct Case {DrawingView view;std::vector<ProjectedMeasurementCurve> targets;DrawingDimensionKind kind;double expected;bool explicit_type{},symmetric{};};
    std::vector<Case> cases;
    std::filesystem::create_directories(input.parent_path());
    const bool outline=include_user&&qEnvironmentVariableIsSet("ZIMA_VERIFY_DRAWING_OUTLINE_FILE");
    const auto source=include_user?DrawingDocument::load(input):DrawingDocument{};
    for(const auto& sheet:source.sheets)for(const auto& view:sheet.views) {
        const auto curves=projected_measurement_curves(view);
        if(outline) {
            for(const auto& c:curves) {
                if(!c.circular||std::abs(c.sweep)>=2*std::numbers::pi-1e-7)continue;
                const double r=std::hypot(c.cosine_axis.x,c.cosine_axis.y);
                if(std::abs(r-13700./7-10)>1.e-7&&std::abs(r-13700./7+10)>1.e-7)continue;
                if(measurement_reference_geometry(view,c.source).empty())continue;
                cases.push_back({view,{c},DrawingDimensionKind::Radius,r});
                cases.push_back({view,{c},DrawingDimensionKind::Radius,r,true});
                cases.push_back({view,{c},DrawingDimensionKind::Diameter,2*r,true});
            }
            continue;
        }
        std::vector<ProjectedMeasurementCurve> shaft;
        for(const auto& c:curves) {
            if(c.diameter_offset&&std::abs(std::hypot(c.diameter_offset->x,c.diameter_offset->y)-100)<1e-8&&
                !measurement_reference_geometry(view,c.source).empty())shaft.push_back(c);
            if(c.axis&&c.circular&&c.source.semantic_key=="gear:pitch-circle") {
                cases.push_back({view,{c},DrawingDimensionKind::Diameter,2*std::hypot(c.cosine_axis.x,c.cosine_axis.y)});
                cases.push_back({view,{c},DrawingDimensionKind::Radius,std::hypot(c.cosine_axis.x,c.cosine_axis.y),true});
            }
        }
        if(shaft.size()>=2)for(bool reverse:{false,true}) {
            cases.push_back({view,{shaft[reverse?1:0],shaft[reverse?0:1]},DrawingDimensionKind::Linear,100});
            cases.push_back({view,{shaft[reverse?1:0]},DrawingDimensionKind::Diameter,100,true});
        }
    }
    if(outline)require(cases.size()==12,"Both halves of both curved frame outlines must be dimensionable");
    else if(include_user)require(cases.size()>=10,"User drawing lacks shaft sides or visible pitch circle");
    else {
        const auto view=test::pitch_dimension_view();const auto curves=projected_measurement_curves(view);
        const auto circle=*std::ranges::find_if(curves,[](const auto& c){return c.axis&&c.circular;});
        cases.push_back({view,{circle},DrawingDimensionKind::Diameter,40});
        cases.push_back({view,{circle},DrawingDimensionKind::Radius,20,true});
    }
    for(bool horizontal:{false,true})for(bool axis:{false,true})for(bool reverse:{false,true}) {
        const auto view=test::cone_dimension_view(20,horizontal);const auto curves=projected_measurement_curves(view);
        std::vector<ProjectedMeasurementCurve> sides;ProjectedMeasurementCurve center;
        for(const auto& c:curves)if(c.source.semantic_key.starts_with("drawing-contour:"))sides.push_back(c);else if(c.axis)center=c;
        require(sides.size()==2,"Cone GUI fixture missing generators");
        std::vector targets{sides[0],axis?center:sides[1]};if(reverse)std::reverse(targets.begin(),targets.end());
        cases.push_back({view,targets,DrawingDimensionKind::Angular,axis?20.:40.});
    }
    unsigned count{};
    std::set<DrawingDimensionKind> exported;
    for(double angle:{0.,20.})for(bool horizontal:{false,true})for(bool reverse:{false,true}) {
        const auto view=test::symmetric_dimension_view(angle,horizontal);const auto curves=projected_measurement_curves(view);
        const auto first=*std::ranges::find_if(curves,[&](const auto& c){return c.source.semantic_key==(reverse?"right":"left");});
        const auto second=*std::ranges::find_if(curves,[&](const auto& c){return c.source.semantic_key==(reverse?"left":"right");});
        const auto axis=*std::ranges::find_if(curves,[](const auto& c){return c.axis&&c.line;});
        cases.push_back({view,{first,axis,second},angle?DrawingDimensionKind::Angular:DrawingDimensionKind::Linear,angle?40.:20.,false,true});
    }
    for(bool horizontal:{false,true})for(bool reverse:{false,true}) {
        const auto view=test::symmetric_dimension_view(0,horizontal);const auto curves=projected_measurement_curves(view);
        const auto outline=*std::ranges::find_if(curves,[](const auto& c){return c.source.semantic_key=="left";});
        const auto axis=*std::ranges::find_if(curves,[](const auto& c){return c.axis&&c.line;});
        std::vector targets{outline,axis};if(reverse)std::reverse(targets.begin(),targets.end());
        cases.push_back({view,targets,DrawingDimensionKind::Linear,10});
    }
    for(auto test:cases) {
        auto document=DrawingDocument::create_default();auto& sheet=document.sheets.front();
        auto& view=test.view;view.parent_view_id.clear();view.projection_direction=ProjectionDirection::None;
        view.inherit_parent_breaks=false;view.show_caption=false;
        view.scale=outline?1.5:test.targets.front().source.owner_id=="cone"||test.symmetric?4:.75;
        std::vector<Point2> contacts;
        for(const auto& target:test.targets) {
            const auto fragments=measurement_reference_geometry(view,target.source);require(!fragments.empty(),"Dimension reference has no displayed strokes");
            const auto& line=*std::ranges::max_element(fragments,{},[](const auto& p){return p.size();});
            if(target.circular)contacts.push_back(line[line.size()/8]);
            else contacts.push_back({.63*line.front().x+.37*line.back().x,.63*line.front().y+.37*line.back().y});
        }
        Point2 focus=contacts.front();if(contacts.size()>1)focus={(focus.x+contacts.back().x)/2,(focus.y+contacts.back().y)/2};
        view.x=sheet.width_mm()/2+focus.x*view.scale;view.y=sheet.height_mm()/2-focus.y*view.scale;
        sheet.views={view};workspace::Workspace live;
        if(test.symmetric) {
            auto part=zima::document::PartDocument::create_default();part.document_id=view.source_document_id;
            document.source_document_id=part.document_id;live.add_part(part);
        }
        live.add_drawing(document);
        app::DrawingWindow window(&live,false);window.setAttribute(Qt::WA_DontShowOnScreen);window.resize(1500,1100);
        window.edit_workspace_document(document.document_id);window.show();flush();
        auto* canvas=window.findChild<QWidget*>("drawingCanvas");require(canvas,"Rotational dimension canvas missing");
        auto* state=live.open_drawing(document.document_id);const auto revision=state->revision();
        const auto calculations=kernel::body_calculation_count.load();
        const auto ratio=[&]{return window.sheet_rectangle_for_test().height()/sheet.height_mm();};
        const auto screen=[&](Point2 p){const auto box=window.sheet_rectangle_for_test();return QPointF(box.right()-view.x*ratio()+p.x*view.scale*ratio(),box.bottom()-view.y*ratio()-p.y*view.scale*ratio());};
        for(bool cancel:{true,false}) {
            window.findChild<QAction*>("drawingDimensionAction")->trigger();flush();app::DrawingDimensionDialog* pending{};
            for(auto* candidate:window.findChildren<QDialog*>())if(auto* d=dynamic_cast<app::DrawingDimensionDialog*>(candidate);d&&d->isVisible())pending=d;
            require(pending,"Rotational dimension dialog missing");
            if(test.explicit_type){pending->findChild<QComboBox*>("drawingDimensionType")->setCurrentIndex(int(test.kind));flush();}
            for(std::size_t i=0;i<contacts.size();++i) {
                const auto p=screen(contacts[i]);mouse(canvas,QEvent::MouseMove,p,Qt::NoButton,Qt::NoButton);
                const auto origin=screen({0,0});const double scale=view.scale*ratio();
                const Point2 actual{(p.x()-origin.x())/scale,-(p.y()-origin.y())/scale};
                auto candidates=measurement_candidates(view,actual,8/scale,pending->pick_request());
                for(auto& c:candidates)c.distance*=scale;
                std::stable_sort(candidates.begin(),candidates.end(),measurement_candidate_precedes);
                const auto found=std::ranges::find_if(candidates,[&](const auto& c){return c.attachment.reference==test.targets[i].source&&
                    c.attachment.kind==(test.targets[i].circular||test.kind==DrawingDimensionKind::Diameter?DimensionAttachmentKind::CurvePoint:DimensionAttachmentKind::Line);});
                require(found!=candidates.end(),"GUI command did not offer rotational reference");
                const auto cycle=[&] {
                    mouse(canvas,QEvent::MouseButtonPress,p,Qt::RightButton,Qt::RightButton);
                    mouse(canvas,QEvent::MouseButtonRelease,p,Qt::RightButton,Qt::NoButton);
                    QContextMenuEvent context(QContextMenuEvent::Mouse,p.toPoint(),canvas->mapToGlobal(p.toPoint()));
                    QApplication::sendEvent(canvas,&context);flush();
                };
                if(test.symmetric&&i==2) {
                    const auto before=pending->value();
                    for(std::size_t n=0;n<candidates.size();++n)cycle();
                    require(pending->value()==before,"Symmetric third-reference cycling changed dimension layout");
                }
                for(auto it=candidates.begin();it!=found;++it)cycle();
                mouse(canvas,QEvent::MouseButtonPress,p,Qt::LeftButton,Qt::LeftButton);mouse(canvas,QEvent::MouseButtonRelease,p,Qt::LeftButton,Qt::NoButton);
                const auto row=test.symmetric&&i==2?1:i;
                if(outline) {
                    const double t=pending->value().attachments.at(row).parameter;
                    require(t>.03&&t<.97,"Curved outline contact slipped to an endpoint");
                }
                if(pending->value().attachments.at(row).reference!=test.targets[i].source) {
                    std::cerr<<"Case "<<count<<" expected "<<test.targets[i].source.semantic_key<<" received "<<pending->value().attachments.at(row).reference.semantic_key<<" candidate "<<std::distance(candidates.begin(),found)<<'/'<<candidates.size()<<std::endl;
                    throw std::runtime_error("Mouse bound a different rotational reference");
                }
            }
            require(pending->placing()&&pending->value().kind==test.kind,"Automatic rotational dimension chose wrong type");
            require(pending->value().symmetry_axis.has_value()==test.symmetric,"Outline-axis-outline lost symmetric presentation");
            require(state->revision()==revision,"Picking modified Drawing before OK");
            if(cancel){pending->reject();flush();require(state->revision()==revision,"Cancel changed Drawing");continue;}
            Point2 placement{focus.x+20,focus.y+20};
            if(test.kind==DrawingDimensionKind::Angular) {
                const auto a=*measurement_line_support(test.targets.front()),b=*measurement_line_support(test.targets.back());
                const Point2 u{a.second.x-a.first.x,a.second.y-a.first.y},v{b.second.x-b.first.x,b.second.y-b.first.y};
                const double t=((b.first.x-a.first.x)*v.y-(b.first.y-a.first.y)*v.x)/(u.x*v.y-u.y*v.x);
                const Point2 apex{a.first.x+t*u.x,a.first.y+t*u.y};
                placement={apex.x+1.1*(focus.x-apex.x),apex.y+1.1*(focus.y-apex.y)};
            }
            pick(canvas,screen(placement));
            auto* ok=pending->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);require(ok->isEnabled(),"Rotational dimension cannot commit");ok->click();flush();
        }
        mouse(canvas,QEvent::MouseButtonDblClick,{5,5},Qt::MiddleButton,Qt::MiddleButton);flush();
        const auto created=state->document().sheets.front().dimensions;require(created.size()==1,"Dimension not committed");
        require(state->undo()&&state->document().sheets.front().dimensions.empty()&&state->redo()&&state->document().sheets.front().dimensions==created,"Dimension Undo/Redo changed attachments");
        window.edit_workspace_document(document.document_id);flush();
        for(const auto delta:std::array{QPointF(15,-20),QPointF(-25,30),QPointF(10,-10)}) {
            const auto grip=window.annotation_handle_for_test(created.front().id,0,true);require(grip.has_value(),"Dimension label handle missing");
            const auto before=state->document().sheets.front().dimensions;
            pick(canvas,*grip);mouse(canvas,QEvent::MouseButtonPress,*grip,Qt::LeftButton,Qt::LeftButton);
            mouse(canvas,QEvent::MouseMove,*grip+delta,Qt::NoButton,Qt::LeftButton);mouse(canvas,QEvent::MouseButtonRelease,*grip+delta,Qt::LeftButton,Qt::NoButton);
            const auto after=state->document().sheets.front().dimensions;
            const auto evaluated=evaluate_drawing_dimension(*state->document().find_view(view.id),after.front());
            if(!(after!=before&&evaluated.state==MeasurementState::Resolved&&std::abs(evaluated.presentations.front().value-test.expected)<1e-7)) {
                std::cerr<<"Drag case "<<count<<" changed="<<(after!=before)<<" state="<<int(evaluated.state)<<" actual="<<(evaluated.presentations.empty()?-1:evaluated.presentations.front().value)<<" expected="<<test.expected<<std::endl;
                canvas->grab().save(QString::fromStdString((input.parent_path()/"rotational-drag-failed.png").string()));
            }
            require(after!=before&&evaluated.state==MeasurementState::Resolved&&std::abs(evaluated.presentations.front().value-test.expected)<1e-7,"Rotational dimension drag changed its analytic value");
            require(state->undo()&&state->document().sheets.front().dimensions==before&&state->redo()&&state->document().sheets.front().dimensions==after,"Dimension drag Undo/Redo failed");window.edit_workspace_document(document.document_id);flush();
        }
        QTemporaryDir temporary;const auto path=std::filesystem::path(temporary.path().toStdString())/"rotational.drwz";
        if(test.symmetric) {
            const auto before=state->document().sheets.front().dimensions;const auto revision=state->revision();
            const auto open_properties=[&] {
                const auto grip=window.annotation_handle_for_test(created.front().id,0,true);require(grip.has_value(),"Symmetric label missing");
                pick(canvas,*grip);
                mouse(canvas,QEvent::MouseButtonDblClick,*grip,Qt::LeftButton,Qt::LeftButton);
                for(auto* candidate:window.findChildren<QDialog*>())if(auto* p=dynamic_cast<app::DrawingDimensionDialog*>(candidate);p&&p->isVisible())return p;
                throw std::runtime_error("Symmetric dimension Properties missing");
            };
            auto* properties=open_properties();
            auto* toggle=properties->findChild<QCheckBox*>("drawingDimensionSymmetric");require(toggle&&toggle->isChecked(),"Properties lost symmetric state");
            toggle->setChecked(false);properties->reject();flush();
            require(state->revision()==revision&&state->document().sheets.front().dimensions==before,"Cancel changed symmetry");
            properties=open_properties();
            auto* table=properties->findChild<QTableWidget*>("drawingDimensionReferences");require(table&&table->rowCount()==3,"Symmetry axis repair row missing");
            auto* action=table->findChild<QWidget*>("tableRowAction2");require(action,"Axis clear action missing");
            qobject_cast<QPushButton*>(action->property("_removeWidget").value<QObject*>())->click();flush();
            require(properties->value().symmetry_axis&&!properties->value().symmetry_axis->valid()&&properties->entering(),"Clear did not arm symmetry axis replacement");
            pick(canvas,screen(contacts[1]));
            require(properties->value().symmetry_axis==before.front().symmetry_axis,"Axis replacement changed reference identity");
            properties->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            if(state->revision()!=revision||state->document().sheets.front().dimensions!=before) {
                std::ofstream(input.parent_path()/"symmetric-before.json")<<serialize_drawing_dimensions(before);
                std::ofstream(input.parent_path()/"symmetric-after.json")<<serialize_drawing_dimensions(state->document().sheets.front().dimensions);
                canvas->grab().save(QString::fromStdString((input.parent_path()/"symmetric-properties.png").string()));
            }
            require(state->revision()==revision&&state->document().sheets.front().dimensions==before,"Unchanged symmetric Properties created a transaction");
        }
        state->document().save(path);const auto loaded=DrawingDocument::load(path);
        const auto measured=evaluate_drawing_dimension(loaded.sheets.front().views.front(),loaded.sheets.front().dimensions.front());
        require(measured.state==MeasurementState::Resolved&&std::abs(measured.presentations.front().value-test.expected)<1e-7,"Native reopen changed rotational measurement");
        require(kernel::body_calculation_count.load()==calculations,"Dimension interaction calculated model geometry");
        if(test.symmetric) {
            const auto& d=measured.presentations.front();
            const auto project=[](kernel::Vec3 p){return QPointF(p.x,-p.y);};
            auto layout=viewer::dimension_text_presentation(d,project,QFont{},QString::number(test.expected),.5,1,2.5,.75,false,1.5,false);
            drawing_render::shorten_symmetric_dimension(layout,d,project,1);
            require(layout.valid&&layout.arrows.size()==1,"Symmetric dimension must have exactly one arrow");
            auto origin=(project(d.line_first)+project(d.line_second))*.5;if(test.kind==DrawingDimensionKind::Angular)origin=project(d.witness_first);
            const auto normal=viewer::dimension_screen_unit(project(d.line_second)-project(d.line_first));
            bool overrun=false;
            for(const auto& line:layout.curves)for(const auto p:line) {
                const double distance=viewer::dimension_screen_dot(p-origin,normal);
                require(distance<=3+1e-8,"Symmetric dimension line passed its 3 mm overrun");
                overrun=overrun||std::abs(distance-3)<1e-8;
            }
            require(overrun,"Symmetric dimension line does not end just beyond its axis");
            require(window.render_sheet_for_test(true).save(QString::fromStdString((input.parent_path()/("symmetric-print-"+std::to_string(count)+".png")).string())),"Symmetric print render failed");
            if(exported.insert(test.kind).second) {
                window.export_pdf(input.parent_path()/("symmetric-"+std::to_string(count)+".pdf"));
                window.export_dxf(input.parent_path()/("symmetric-"+std::to_string(count)+".dxf"));
            }
        }
        require(canvas->grab().save(QString::fromStdString((input.parent_path()/("rotational-gui-"+std::to_string(count)+".png")).string())),"Rotational GUI capture failed");
        std::cout<<"Rotational GUI "<<count++<<" value="<<test.expected<<": picking, Cancel, OK, drags, Undo/Redo and reopen passed"<<std::endl;
    }
    return 0;
}
