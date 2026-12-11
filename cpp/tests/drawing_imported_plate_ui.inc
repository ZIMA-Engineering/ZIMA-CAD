#include "drawing_imported_plate_fixture.hpp"
int verify_drawing_imported_plate_ui() {
    using namespace zima;using namespace drawing;
    QTemporaryDir temporary;require(temporary.isValid(),"Imported plate directory missing");
    const auto directory=std::filesystem::path(temporary.path().toStdWString());
    unsigned cases{};
    for(int precision:{3,6})for(bool reverse:{false,true})for(bool automatic:{false,true}) {
        if(precision==6&&!automatic)continue;
        const auto view=test::imported_plate_dimension_view();
        auto document=DrawingDocument::create_default();document.sheets.front().format=SheetFormat::A3;document.sheets.front().views={view};
        workspace::Workspace live;live.add_drawing(document);
        app::DrawingWindow window(&live,false);window.setAttribute(Qt::WA_DontShowOnScreen);window.resize(1500,1000);
        auto settings=app::ApplicationSettings::load();settings.drawing_dimension_decimal_places=precision;window.set_view_defaults(settings);
        window.edit_workspace_document(document.document_id);window.show();flush();
        auto* canvas=window.findChild<QWidget*>("drawingCanvas");require(canvas,"Imported plate canvas missing");
        const auto screen=[&](Point2 p){const auto box=window.sheet_rectangle_for_test();const double zoom=box.height()/document.sheets.front().height_mm();return QPointF(box.right()-view.x*zoom+p.x*view.scale*zoom,box.bottom()-view.y*zoom-p.y*view.scale*zoom);};
        auto* state=live.open_drawing(document.document_id);const auto revision=state->revision();
        const auto calculations=kernel::body_calculation_count.load();
        window.findChild<QAction*>("drawingDimensionAction")->trigger();flush();
        app::DrawingDimensionDialog* pending{};
        for(auto* candidate:window.findChildren<QDialog*>())if(auto* d=dynamic_cast<app::DrawingDimensionDialog*>(candidate);d&&d->isVisible())pending=d;
        require(pending,"Imported plate Properties missing");
        pending->findChild<QComboBox*>("drawingDimensionType")->setCurrentIndex(automatic?5:int(DrawingDimensionKind::Linear));flush();
        for(int i=0;i<2;++i) {
            const auto& curve=view.measurement_geometry->curves[(i+int(reverse))%2];
            const Point2 contact=curve.circle?Point2{330,22.99994655932}:Point2{465.5,-10.000039315425};
            const auto point=screen(contact);mouse(canvas,QEvent::MouseMove,point,Qt::NoButton,Qt::NoButton);
            const double scale=view.scale*window.sheet_rectangle_for_test().height()/document.sheets.front().height_mm();
            auto candidates=measurement_candidates(view,contact,8/scale,pending->pick_request());
            for(auto& c:candidates)c.distance*=scale;std::stable_sort(candidates.begin(),candidates.end(),measurement_candidate_precedes);
            const auto target=std::ranges::find_if(candidates,[&](const auto& c){return c.attachment.reference==curve.source&&c.attachment.kind==DimensionAttachmentKind::Line;});
            require(target!=candidates.end(),"Imported plate line was not offered in the canvas");
            for(auto it=candidates.begin();it!=target;++it){mouse(canvas,QEvent::MouseButtonPress,point,Qt::RightButton,Qt::RightButton);mouse(canvas,QEvent::MouseButtonRelease,point,Qt::RightButton,Qt::NoButton);QContextMenuEvent menu(QContextMenuEvent::Mouse,point.toPoint(),canvas->mapToGlobal(point.toPoint()));QApplication::sendEvent(canvas,&menu);flush();}
            mouse(canvas,QEvent::MouseButtonPress,point,Qt::LeftButton,Qt::LeftButton);mouse(canvas,QEvent::MouseButtonRelease,point,Qt::LeftButton,Qt::NoButton);
            require(pending->value().attachments.at(i).reference==curve.source,"Imported plate mouse chose another reference");
        }
        require(pending->placing()&&pending->value().style.decimals==precision,"Imported plate GUI ignored global dimension precision");
        if(precision==6) {
            require(pending->value().kind==DrawingDimensionKind::Angular,"Fine global precision hid a measurable tiny angle");
            pending->reject();flush();require(state->revision()==revision&&state->document().sheets.front().dimensions.empty(),"Angular Cancel changed the Drawing");
            continue;
        }
        require(pending->value().kind==DrawingDimensionKind::Linear,"Imported plate GUI chose an angular dimension");
        const auto expected=evaluate_drawing_dimension(view,pending->value()).presentations.front().value;
        require(std::abs(expected-33)<.002,"Imported plate distance differs from its independent 33 mm scale check");
        pick(canvas,screen({510,6}));
        auto* ok=pending->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);require(ok->isEnabled(),"Imported plate OK disabled");ok->click();flush();
        const auto created=state->document().sheets.front().dimensions;
        require(created.size()==1&&state->revision()==revision+1,"Imported plate confirmation history differs");
        const auto check=[&](const DrawingDocument& doc){const auto result=evaluate_drawing_dimension(*doc.find_view(view.id),doc.sheets.front().dimensions.front());require(result.state==MeasurementState::Resolved&&result.presentations.front().kind==kernel::ViewerDimensionKind::Linear&&std::abs(result.presentations.front().value-expected)<1e-10,"Imported plate edit/reopen lost exact linear value");};
        check(state->document());
        require(state->undo()&&state->document().sheets.front().dimensions.empty()&&state->redo()&&state->document().sheets.front().dimensions==created,"Imported plate Undo/Redo lost references");
        window.edit_workspace_document(document.document_id);flush();
        for(const QPointF delta:{QPointF(8,-12),QPointF(-16,20)}){const auto grip=window.annotation_handle_for_test(created.front().id,0,true);require(grip.has_value(),"Imported plate text grip missing");pick(canvas,*grip);mouse(canvas,QEvent::MouseButtonPress,*grip,Qt::LeftButton,Qt::LeftButton);mouse(canvas,QEvent::MouseMove,*grip+delta,Qt::NoButton,Qt::LeftButton);mouse(canvas,QEvent::MouseButtonRelease,*grip+delta,Qt::LeftButton,Qt::NoButton);check(state->document());}
        const auto saved=directory/("imported-plate-"+std::to_string(cases)+".drwz");state->document().save(saved);check(DrawingDocument::load(saved));
        require(kernel::body_calculation_count.load()==calculations&&*view.measurement_geometry==*state->document().find_view(view.id)->measurement_geometry,"Imported plate dimension changed its source geometry");
        require(canvas->grab().save(QString("build/imported-plate-%1.png").arg(cases++)),"Imported plate capture failed");
    }
    std::cout<<"Imported plate GUI: automatic/explicit linear, both selection orders, exact values, drags, Undo/Redo and native reopen passed\n";
    return 0;
}
