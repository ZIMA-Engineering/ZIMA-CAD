#include "edit_published_geometry.hpp"
#include <zima/document/named_views.hpp>
#include "profile_solid_fixture.hpp"
#include <zima/symbols/definition.hpp>
#include <zima/drawing_render/sheet_renderer.hpp>
#include <zima/drawing_render/crop_path.hpp>
#include <QDate>
#include <zima/drawing_render/pdf_export.hpp>
#include <zima/drawing_render/dxf_export.hpp>
#include "drawing_break_editor.hpp"
#include "application_settings.hpp"
#include <QSettings>
#include "drawing_annotation_layout.hpp"
#include "sketch_text_properties_dialog.hpp"
#include <QToolButton>
#include <QPlainTextEdit>
#include <QPainterPathStroker>
#include <QKeyEvent>
#include <QWheelEvent>
#include <QOpenGLWidget>
#include <QToolBar>
#include <fstream>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <zima/workspace/document_operations.hpp>
#include <zima/workspace/drawing_operations.hpp>
#include <zima/workspace/family_operations.hpp>
#include <zima/workspace/solid_state_operations.hpp>
#include <zima/workspace/engineering_metadata_operations.hpp>
#include <zima/command_host/host.hpp>
#include <zima/drawing/measurement_dimension.hpp>
#include <zima/drawing/view_orientation.hpp>
#include <zima/drawing/annotation_guides.hpp>
#include "drawing_shading.hpp"
#include "drawing_depth_view.hpp"
#include <zima/kernel/occt_kernel.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include "drawing_projection_fixture.hpp"
#include "drawing_window.hpp"
#include "drawing_detail_dialog.hpp"
#include "resource_icon.hpp"
#include <zima/workspace/workspace.hpp>
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QCursor>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QFileDialog>
#include <QLineEdit>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPushButton>
#include <QTimer>
#include <QTableWidget>
#include <QToolButton>
#include <QTemporaryDir>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <chrono>
#include <zima/workspace/drawing_projection.hpp>
#include <zima/ui/operation_activity.hpp>

namespace {
void require(bool value, const char* message) { if(!value) throw std::runtime_error(message); }
void flush() { QApplication::processEvents(); QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete); }
void mouse(QWidget* widget, QEvent::Type type, QPointF point, Qt::MouseButton button, Qt::MouseButtons buttons) {
    QMouseEvent event(type,point,QPointF(widget->mapToGlobal(point.toPoint())),button,buttons,Qt::NoModifier);
    QApplication::sendEvent(widget,&event); flush();
}
void click(QWidget* widget,QPointF point) {
    mouse(widget,QEvent::MouseButtonPress,point,Qt::LeftButton,Qt::LeftButton);
    mouse(widget,QEvent::MouseButtonRelease,point,Qt::LeftButton,Qt::NoButton);
}
void verify_drawing_origin() {
    const auto sheet=zima::drawing::DrawingDocument::create_default().sheets.front();
    zima::drawing_render::SheetRenderer renderer;renderer.set_render_sheet(&sheet);
    for(const double zoom:{.7,1.2})for(const QPointF pan:{QPointF(10,20),QPointF(65,45)}) {
        const QPoint zero(qRound(pan.x()+sheet.width_mm()*zoom),qRound(pan.y()+sheet.height_mm()*zoom));
        for(const bool printing:{false,true}) {
            QImage image(1000,1000,QImage::Format_ARGB32_Premultiplied);image.fill(printing?Qt::white:Qt::black);
            {QPainter painter(&image);renderer.paint_sheet(painter,zoom,pan,printing);}
            const auto colored=[&](QPoint p,bool x){int count=0;
                for(int dy=-2;dy<=2;++dy)for(int dx=-2;dx<=2;++dx) {
                    const auto color=image.pixelColor(p+QPoint(dx,dy));
                    if(x?color.red()>150&&color.green()<120&&color.blue()<120:
                         color.green()>140&&color.red()<120&&color.blue()<160)++count;
                }return count;};
            require((colored(zero+QPoint(-20,0),true)>0)==!printing,"Drawing X arrow has wrong origin/direction or leaked into printing");
            require((colored(zero+QPoint(0,-20),false)>0)==!printing,"Drawing Y arrow has wrong origin/direction or leaked into printing");
            require(colored(zero+QPoint(-60,0),true)==0&&colored(zero+QPoint(0,-60),false)==0,
                "Drawing Origin changes screen size with zoom");
            if(!printing)image.save("build/drawing-origin.png");
        }
    }
}
void verify_view_properties_layout(QDialog* dialog) {
    for(int i=0;i<12;++i)flush();
    auto* scroll=dialog->findChild<QScrollArea*>("drawingViewPropertiesScroll");
    auto* buttons=dialog->findChild<QDialogButtonBox*>();
    require(scroll&&buttons,"View Properties missing scrolling content or confirmation");
    require(dialog->parentWidget()->rect().contains(dialog->geometry()),"View Properties exceeds its application window");
    require(dialog->rect().contains(QRect(buttons->mapTo(dialog,QPoint{}),buttons->size())),"View confirmation buttons are clipped");
    require(scroll->widget()->width()<=scroll->viewport()->width(),"View Properties silently clips horizontally");
    for(auto* field:scroll->widget()->findChildren<QWidget*>()) {
        if(!field->isVisible()||!field->parentWidget())continue;
        const bool editor=qobject_cast<QAbstractSpinBox*>(field)||qobject_cast<QLineEdit*>(field)||
            qobject_cast<QComboBox*>(field)||qobject_cast<QAbstractButton*>(field);
        auto* parent=field->parentWidget();
        const bool viewport=parent->parentWidget()&&qobject_cast<QAbstractScrollArea*>(parent->parentWidget());
        if(editor&&!viewport&&!qobject_cast<QAbstractSpinBox*>(parent)) {
            if(!parent->rect().contains(field->geometry())||field->height()<field->minimumSizeHint().height())
                throw std::runtime_error("View Properties clips control: "+field->objectName().toStdString());
            scroll->ensureWidgetVisible(field,0,0);flush();
            require(scroll->viewport()->rect().intersects(QRect(field->mapTo(scroll->viewport(),QPoint{}),field->size())),
                "View Properties control cannot be reached by scrolling");
        }
    }
    scroll->verticalScrollBar()->setValue(0);flush();
}
}

#include "drawing_performance_probe.inc"
#include "drawing_large_assembly_probe.inc"
#include "drawing_format_ui.inc"
#include "drawing_empty_roughness_ui.inc"

void verify_drawing_depth_rendering() {
    using namespace zima::drawing;
    DrawingView view;view.display_style=DisplayStyle::VisibleEdges;
    ProjectedTriangle a,b;a.points={Point2{-10,-10},Point2{10,-10},Point2{10,10}};b.points={Point2{-10,-10},Point2{10,10},Point2{-10,10}};
    view.projected_triangles={a,b};
    ProjectedEdge front,back;front.points={{-8,4},{8,4}};front.vertex_depths={1,1};back.points={{-8,0},{8,0}};back.vertex_depths={-1,-1};view.projected_edges={front,back};
    const auto draw=[&]{return zima::app::drawing_depth_view().render(view,QRectF(-10,-10,20,20),10,10,Qt::white,Qt::gray,1,1);};
    const auto visible=draw();require(!visible.isNull(),"Depth renderer unavailable in native graphics test");
    const auto ink=[](const QImage& image,int row){int count=0;for(int y=row-2;y<=row+2;++y)for(int x=15;x<185;++x)if(qAlpha(image.pixel(x,y)))++count;return count;};
    require(ink(visible,60)>100&&ink(visible,100)==0,"Depth renderer hid front edge or exposed rear edge");
    require(draw()==visible,"Unchanged depth image was not preserved");
    zima::test::edit_published(view.projected_edges,[&](auto& values){values.back().vertex_depths={2,2};});require(ink(draw(),100)>100,"Depth cache reused a changed source depth");
    zima::test::edit_published(view.projected_edges,[&](auto& values){values.back().vertex_depths={-1,-1};});require(ink(draw(),100)==0,"Depth cache did not restore occlusion");
    zima::test::edit_published(view.projected_edges,[&](auto& values){values.front().points={{-8,6},{8,6}};});require(ink(draw(),60)==0,"Depth cache reused changed edge coordinates");
    zima::test::edit_published(view.projected_edges,[&](auto& values){values.front().points=front.points;});
    view.display_style=DisplayStyle::HiddenEdges;const auto dashed=draw();const int dashed_count=ink(dashed,100);
    view.hidden_edge_style=HiddenEdgeStyle::Gray;const auto gray=draw();
    require(dashed_count>0&&dashed_count==ink(gray,100),"Interactive hidden edges must be continuous regardless of print dash style");
    view.display_style=DisplayStyle::Shaded;const auto shaded=draw();require(qAlpha(shaded.pixel(100,100))>0,"Depth renderer lost shaded fill");
    {
        DrawingView crossing;crossing.display_style=DisplayStyle::VisibleEdges;crossing.tangent_edge_style=TangentEdgeStyle::Thin;
        ProjectedEdge radius,thin;
        for(unsigned i=0;i<=128;++i){const double angle=2*std::numbers::pi*i/128;radius.points.push_back({std::cos(angle),std::sin(angle)});radius.vertex_depths.push_back(0);}
        thin.points={{-2,0},{2,0}};thin.vertex_depths={0,0};thin.tangent=true;
        crossing.projected_edges={radius,thin};
        const auto render=[&]{return zima::app::drawing_depth_view().render(crossing,QRectF(-2,-2,4,4),50,1,Qt::white,Qt::gray,8,2);};
        const auto forward=render();zima::test::edit_published(crossing.projected_edges,[&](auto& values){std::ranges::reverse(values);});const auto reverse=render();
        require(!forward.isNull()&&forward==reverse,"Thin edge overwrote the thick radius depending on input order");
        require(forward.pixelColor(100,100)==QColor(Qt::gray),
            "Thin tangent edge did not use the hidden-edge screen tone");
        require(forward.pixelColor(149,99)==QColor(Qt::white)&&forward.pixelColor(150,100)==QColor(Qt::white),"Thin crossing covered the visible radius contour");
        zima::drawing_render::SheetRenderer renderer;
        auto sheet=DrawingDocument::create_default().sheets.front();crossing.x=sheet.width_mm()-128./80;crossing.y=sheet.height_mm()-128./80;crossing.scale=1;crossing.show_caption=false;
        crossing.output_source=std::make_shared<const zima::kernel::ViewerMesh>();sheet.views={crossing};renderer.set_render_sheet(&sheet);
        const auto paint=[&]{QImage image(256,256,QImage::Format_ARGB32_Premultiplied);image.fill(Qt::black);QPainter painter(&image);renderer.paint_sheet(painter,80,{},false);return image;};
        const auto count=[](const QImage& image){unsigned ink=0;for(int y=20;y<236;++y)for(int x=20;x<236;++x){const auto c=image.pixelColor(x,y);if(c.red()>220&&c.green()>220&&c.blue()>220)++ink;}return ink;};
        const auto local=paint();auto remote=thin;remote.points={{1000,0},{1001,0}};zima::test::edit_published(sheet.views.front().projected_edges,[&](auto& values){values.push_back(remote);});
        const auto distant=paint();require(count(local)>300&&count(distant)>count(local)*.85&&count(distant)<count(local)*1.15,"Off-screen geometry degraded the visible radius resolution");
        sheet.views.front().output_source.reset();renderer.set_render_sheet(&sheet);
        const auto software=paint();const auto muted=software.pixelColor(128,128);
        require(muted.red()>20&&muted.red()<180&&
            std::abs(muted.red()-muted.green())<=1&&
            std::abs(muted.red()-muted.blue())<=1,
            "Software Drawing fallback did not mute a thin tangent edge");
        distant.save("build/drawing-radius-stroke-priority.png");
    }
}

int verify_drawing_source_picker() {
    try {
        verify_drawing_origin();
        const auto original_palette=QApplication::palette();
        const auto tree_icon=zima::app::resource_tree_icon("drawing-sheet");
        const auto projected_icon=zima::app::resource_icon("drawing-projected-view");
        for(const bool dark:{false,true,false}) {
            auto palette=original_palette;palette.setColor(QPalette::WindowText,dark?Qt::white:Qt::black);
            QApplication::setPalette(palette);
            for(const auto* name:{"drawing","drawing-sheet","drawing-view","drawing-dimension","text","axis"}) {
                const auto icon=zima::app::resource_tree_icon(name);
                for(const auto mode:{QIcon::Normal,QIcon::Selected})
                    require(icon.pixmap(24,24,mode,QIcon::On).toImage()==icon.pixmap(24,24,mode,QIcon::Off).toImage(),
                        "Expanded drawing tree icon uses checked-command colours");
            }
            const auto image=tree_icon.pixmap(24,24).toImage();int opaque=0;
            for(int y=0;y<image.height();++y)for(int x=0;x<image.width();++x)if(image.pixelColor(x,y).alpha()>200) {
                ++opaque;require((image.pixelColor(x,y).lightness()>128)==dark,"Existing tree icon did not follow the palette");
            }
            require(opaque>10,"Drawing tree icon is blank");
            const auto projected=projected_icon.pixmap(24,24).toImage();int neutral=0,accent=0;
            for(int y=0;y<projected.height();++y)for(int x=0;x<projected.width();++x) {
                const auto color=projected.pixelColor(x,y);if(color.alpha()<200)continue;
                if(color.saturation()<20) {
                    ++neutral;require((color.lightness()>128)==dark,
                        "Existing projected-view icon did not follow the palette");
                } else if(color.green()>150&&color.blue()>200)++accent;
            }
            require(neutral>10&&accent>5,"Projected-view icon lost its outline or projection arrow");
        }
        QApplication::setPalette(original_palette);
        QTemporaryDir temporary;require(temporary.isValid(),"Cannot create drawing source fixtures");
        const auto directory=std::filesystem::u8path(temporary.path().toStdString());
        auto part=zima::document::PartDocument::create_default();
        part.history.push_back(zima::test::rectangular_feature(part));part.resolve_constructions();
        zima::kernel::OcctKernel kernel;const auto calculated=kernel.evaluate_history(part.kernel_operations());
        part.named_views=zima::document::serialize_named_views({{"Quarter",{.5F,.5F,.5F,.5F,2,30,-20,4}}});
        const auto part_path=directory/"source.prtz";part.save(part_path,calculated);
        auto assembly=zima::assembly::AssemblyDocument::create_default();
        assembly.components.push_back(zima::assembly::AssemblyDocument::create_part_occurrence("Source",part.document_id,part_path,calculated.back()));
        assembly.named_views=part.named_views;
        const auto assembly_path=directory/"source.asmz";assembly.save(assembly_path);
        for(const auto& source_path:{part_path,assembly_path}) {
            zima::workspace::Workspace workspace;auto drawing=zima::drawing::DrawingDocument::create_default();
            workspace.add_drawing(drawing);workspace.activate(drawing.document_id);workspace.display_top_level(drawing.document_id);
            zima::app::DrawingWindow window(&workspace,false);window.setAttribute(Qt::WA_DontShowOnScreen);window.edit_workspace_document(drawing.document_id);window.resize(1200,850);window.show();flush();
            window.set_view_defaults(zima::app::ApplicationSettings{});
            auto* insert=window.findChild<QAction*>("insertDrawingViewAction");require(insert,"Insert View missing");
            auto* canvas=window.findChild<QWidget*>("drawingCanvas");require(canvas,"Drawing canvas missing");
            require(!window.findChild<QComboBox*>("drawingLineweightMode"),
                "Drawing retained the slow interactive line-weight preview");
            bool unexpected_picker=false;QTimer guard;
            QObject::connect(&guard,&QTimer::timeout,[&] {
                if(auto* picker=qobject_cast<QFileDialog*>(QApplication::activeModalWidget())) {unexpected_picker=true;picker->reject();}
            });guard.start(10);
            insert->trigger();flush();
            require(!unexpected_picker&&window.document_for_test().sheets.front().views.empty(),"Unlinked Drawing must safely reject insertion without a file picker");
            drawing.source_path=source_path;
            drawing.source_document_id=source_path==part_path?part.document_id:assembly.document_id;
            workspace.open_drawing(drawing.document_id)->commit(drawing);window.edit_workspace_document(drawing.document_id);flush();
            for(const bool accept:{false,true}) {
                insert->trigger();flush();
                require(canvas->cursor().shape()==Qt::ArrowCursor,"View placement must retain the arrow cursor");
                require(!unexpected_picker,"Insert View must directly start placement for a linked Drawing");
                auto* preview_surface=canvas->findChild<QOpenGLWidget*>("drawingGpuSurface");
                const auto preview_center=canvas->rect().center();
                mouse(canvas,QEvent::MouseMove,preview_center,Qt::NoButton,Qt::NoButton);flush();
                const auto preview_ink=[&](const QImage& image,QPointF center,double scale) {
                    const auto area=QRect(qRound(center.x()*scale)-60,qRound(center.y()*scale)-60,120,120).intersected(image.rect());
                    int count=0;for(int y=area.top();y<=area.bottom();++y)for(int x=area.left();x<=area.right();++x) {
                        const auto color=image.pixelColor(x,y);
                        count+=color.red()>50&&std::abs(color.red()-color.green())<5&&std::abs(color.red()-color.blue())<5;
                    }
                    return count;
                };
                const auto placement_image=preview_surface?preview_surface->grabFramebuffer():canvas->grab().toImage();
                const double placement_scale=placement_image.width()/double(preview_surface?preview_surface->width():canvas->width());
                require(preview_ink(placement_image,preview_center,placement_scale)>20,
                    "Ordinary view placement shows no lightweight model geometry");
                const auto preview_start=std::chrono::steady_clock::now();
                click(canvas,preview_center);
                auto* properties=window.findChild<QDialog*>("drawingViewProperties");
                require(properties&&properties->isVisible(),"Insert View did not continue from placement to properties");
                const auto properties_image=preview_surface?preview_surface->grabFramebuffer():canvas->grab().toImage();
                properties_image.save("build/drawing-insert-properties-preview.png");
                const double properties_scale=properties_image.width()/double(preview_surface?preview_surface->width():canvas->width());
                require(preview_ink(properties_image,preview_center,properties_scale)>20,
                    "Ordinary creation Properties lost its lightweight model geometry");
                std::cout<<"Placed "<<source_path.extension().string()<<" preview "
                    <<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-preview_start).count()<<" ms\n";
                properties->findChild<QDialogButtonBox*>()->button(accept?QDialogButtonBox::Ok:QDialogButtonBox::Cancel)->click();flush();
                require(window.document_for_test().sheets.front().views.size()==(accept?1u:0u),"View OK/Cancel did not preserve the insertion transaction");
                if(accept)require(!window.document_for_test().sheets.front().views.front().projected_edges.empty()&&
                    !window.document_for_test().sheets.front().views.front().projected_triangles.empty(),
                    "Committed Drawing view contains no model geometry");
                if(accept&&QGuiApplication::platformName()!="offscreen"&&QGuiApplication::platformName()!="minimal") {
                    const auto center=window.view_rectangle_center_for_test(window.document_for_test().sheets.front().views.front().id);
                    auto* surface=canvas->findChild<QOpenGLWidget*>("drawingGpuSurface");
                    require(center&&surface,"Committed view has no GPU surface or bounds");
                    const auto frame=surface->grabFramebuffer();
                    frame.save("build/drawing-insert-framebuffer.png");
                    const auto verify_strokes=[](const QImage& frame,QPointF center,double scale) {
                        const auto sample=QRect(qRound(center.x()*scale)-10,qRound(center.y()*scale)-10,20,20).intersected(frame.rect());
                        int bright=0;for(int y=sample.top();y<=sample.bottom();++y)for(int x=sample.left();x<=sample.right();++x)
                            bright+=qGray(frame.pixel(x,y))>220;
                        require(!sample.isEmpty()&&bright<sample.width()*sample.height()*0.8,
                            "Inserted wire view is an opaque white rectangle on the GPU canvas");
                        int geometry_ink=0;
                        const auto interior=QRect(qRound(center.x()*scale)-60,qRound(center.y()*scale)-60,120,120).intersected(frame.rect());
                        for(int y=interior.top();y<=interior.bottom();++y)for(int x=interior.left();x<=interior.right();++x) {
                            const auto color=frame.pixelColor(x,y);
                            geometry_ink+=color.red()>50&&std::abs(color.red()-color.green())<5&&std::abs(color.red()-color.blue())<5;
                        }
                        require(geometry_ink>20,"Inserted Drawing view has no visible model strokes on the GPU canvas");
                    };
                    verify_strokes(frame,*center,frame.width()/double(surface->width()));
                    // Capturing the widget uses a second GPU paint surface and
                    // must not invalidate the live canvas's image shaders.
                    const auto capture=window.grab().toImage();
                    capture.save("build/drawing-insert-capture.png");
                    verify_strokes(capture,canvas->mapTo(&window,center->toPoint()),capture.width()/double(window.width()));
                    verify_strokes(surface->grabFramebuffer(),*center,frame.width()/double(surface->width()));
                }
            }
            insert->trigger();flush();
            click(canvas,canvas->rect().center()+QPoint(180,0));
            auto* front=window.findChild<QDialog*>("drawingViewProperties");
            require(front&&front->isVisible(),"Second independent Drawing view has no properties");
            front->findChild<QComboBox*>("drawingViewOrientation")->setCurrentIndex(0);
            front->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            const auto& views=window.document_for_test().sheets.front().views;
            require(views.size()==2&&views.front().orientation==zima::drawing::ViewOrientation::Isometric&&
                views.back().orientation==zima::drawing::ViewOrientation::Front,
                "Front view was rejected after an isometric view");
            insert->trigger();flush();click(canvas,canvas->rect().center()+QPoint(0,180));
            auto* named_properties=window.findChild<QDialog*>("drawingViewProperties");
            require(named_properties,"Named view properties missing");
            auto* choices=named_properties->findChild<QComboBox*>("drawingViewOrientation");
            const auto named_index=choices->findText("Quarter");require(named_index>=8,"Source saved view missing from Drawing choices");
            choices->setCurrentIndex(named_index);
            named_properties->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            const auto& named_view=window.document_for_test().sheets.front().views.back();
            require(std::abs(named_view.camera.horizontal.z-1)<1e-6&&std::abs(named_view.camera.vertical.x-1)<1e-6&&std::abs(named_view.camera.depth.y-1)<1e-6,
                "Saved camera changed handedness or orientation in Drawing");
            window.document_for_test().save(directory/"named-view.drwz");
            const auto reopened=zima::drawing::DrawingDocument::load(directory/"named-view.drwz");
            require(std::abs(reopened.sheets.front().views.back().camera.horizontal.z-1)<1e-6,"Saved drawing lost named orientation");
            require(workspace.documents().size()==1,"Drawing insertion opened extra model tabs");
        }
        {
            zima::workspace::Workspace workspace;
            auto family_part=part;
            family_part.name="Generic model";
            family_part.user_parameters["name"]="Generic parameter";
            family_part.user_parameter_values["name"][""]="Generic parameter";
            family_part.user_parameter_labels["name"]["cs"]="nazev";
            workspace.add_part(family_part,calculated,part_path);
            zima::document::FamilyTable table;table.instances.push_back({"Variant",{}});
            static_cast<void>(zima::workspace::set_family_table(workspace,family_part.document_id,table));
            const auto variant=zima::workspace::open_family_instance(
                workspace,kernel,family_part.document_id,"Variant",false);
            auto drawing=zima::drawing::DrawingDocument::create_default();
            drawing.source_document_id=family_part.document_id;drawing.source_path=part_path;
            drawing.sheets.front().bom_source_document_id=family_part.document_id;
            drawing.sheets.front().title_block_fields.push_back({
                .id="NAME",.expression="&nazev",.value="-"});
            drawing.sheets.front().views.push_back(zima::drawing::DrawingDocument::create_view(
                family_part.document_id,part_path,calculated.back().mesh,zima::drawing::ViewOrientation::Isometric));
            workspace.add_drawing(drawing,directory/"variants.drwz");
            workspace.activate(drawing.document_id);workspace.display_top_level(drawing.document_id);
            zima::app::DrawingWindow window(&workspace,false);window.edit_workspace_document(drawing.document_id);
            window.resize(1200,850);window.show();flush();
            auto* choices=window.findChild<QComboBox*>("drawingSourceVariant");
            auto* tabs=window.findChild<QTabBar*>("drawingSheetTabs");
            auto* add=window.findChild<QAction*>("addDrawingSheetAction");
            require(choices&&tabs&&add&&choices->count()==2,"Per-sheet Variant controls are unavailable");
            require(window.title_field_text_for_test("NAME")==std::optional<std::string>{"Generic parameter"},
                "Native Drawing title did not resolve the source Parameters name");
            const auto variant_index=choices->findData(QString::fromStdString(variant));
            require(variant_index>=0,"Drawing Variant list does not contain the Family Table row");
            choices->setCurrentIndex(variant_index);choices->activated(variant_index);flush();
            require(window.document_for_test().sheets.front().selected_source_document_id==variant&&
                window.document_for_test().sheets.front().views.front().source_document_id==family_part.document_id,
                "Sheet Variant selection changed an independent Drawing view");
            require(window.title_field_text_for_test("NAME")==std::optional<std::string>{"Generic parameter"},
                "Changing the chooser rebound the title block");
            window.load_title_block_for_test(std::filesystem::absolute("tests/fixtures/drawing-library/ZE-TITLE-BLOCK-CS.tblz"));flush();
            require(window.document_for_test().sheets.front().bom_source_document_id==variant&&
                window.title_field_text_for_test("NAME")==std::optional<std::string>{"Variant"},"Inserted title did not capture the selected variant");
            const int native_index=choices->findData(QString::fromStdString(family_part.document_id));
            choices->setCurrentIndex(native_index);choices->activated(native_index);flush();
            require(window.title_field_text_for_test("NAME")==std::optional<std::string>{"Variant"}&&
                window.document_for_test().sheets.front().bom_source_document_id==variant,"Changing Source rebound an inserted title");
            window.document_for_test().save(directory/"bound-title.drwz");
            const auto bound=zima::drawing::DrawingDocument::load(directory/"bound-title.drwz");
            require(bound.sheets.front().bom_source_document_id==variant&&bound.sheets.front().selected_source_document_id==family_part.document_id,
                "Reopening collapsed the independent title and chooser identities");
            choices->setCurrentIndex(variant_index);choices->activated(variant_index);flush();
            add->trigger();flush();
            require(window.document_for_test().sheets.size()==2&&
                window.document_for_test().sheets.back().selected_source_document_id==variant,
                "New Drawing sheet did not inherit the active variant");
            const auto generic_index=choices->findData(QString::fromStdString(family_part.document_id));
            require(generic_index>=0,"Drawing Variant list does not contain the native model");
            choices->setCurrentIndex(generic_index);choices->activated(generic_index);flush();
            require(window.document_for_test().sheets.front().selected_source_document_id==variant&&
                window.document_for_test().sheets.back().selected_source_document_id==family_part.document_id,
                "Changing one Drawing sheet changed another sheet's variant");
            tabs->setCurrentIndex(0);flush();
            require(choices->currentData().toString().toStdString()==variant,
                "Drawing Variant dropdown did not restore the first sheet selection");
            tabs->setCurrentIndex(1);flush();
            require(choices->currentData().toString().toStdString()==family_part.document_id,
                "Drawing Variant dropdown did not restore the second sheet selection");
        }
        {
            zima::workspace::Workspace workspace;
            auto drawing=zima::drawing::DrawingDocument::create_default();
            drawing.add_data_source({part.document_id,part_path,"Part"});
            drawing.add_data_source({assembly.document_id,assembly_path,"Assembly"});
            auto first=zima::drawing::DrawingDocument::create_view(part.document_id,part_path,calculated.back().mesh);
            auto child=first;child.id+="-child";child.parent_view_id=first.id;
            auto independent=zima::drawing::DrawingDocument::create_view(assembly.document_id,assembly_path,calculated.back().mesh);
            drawing.sheets.front().views={first,child,independent};
            drawing.sheets.front().bom_source_document_id=part.document_id;
            drawing.sheets.front().selected_source_document_id=assembly.document_id;
            const auto path=directory/"settings.drwz";
            workspace.add_drawing(drawing,path);workspace.activate(drawing.document_id);workspace.display_top_level(drawing.document_id);
            zima::app::DrawingWindow window(&workspace,false);window.resize(1200,850);
            window.edit_workspace_document(drawing.document_id);window.show();flush();
            auto* settings=window.findChild<QToolButton*>("drawingSettingsButton");
            auto* choices=window.findChild<QComboBox*>("drawingSourceVariant");
            auto* canvas=window.findChild<QWidget*>("drawingCanvas");
            require(settings&&!settings->icon().isNull()&&choices->count()==2,"Drawing Settings controls missing");
            auto* state=workspace.open_drawing(drawing.document_id);const auto revision=state->revision();
            const auto open=[&] {
                settings->click();flush();auto* dialog=window.findChild<QDialog*>("drawingSettingsDialog");
                require(dialog&&dialog->isVisible()&&(dialog->windowFlags()&Qt::SubWindow),"Settings are not an internal properties window");
                return dialog;
            };
            const auto remove=[&](QDialog* dialog,int row,bool accept) {
                auto* table=dialog->findChild<QTableWidget*>("drawingDataSources");require(table,"Source table missing");
                auto* cross=table->cellWidget(row,0)->findChild<QPushButton*>();require(cross,"Source remove cross missing");
                cross->click();flush();auto* confirmation=window.findChild<QDialog*>("drawingSourceRemovalConfirmation");
                require(confirmation&&confirmation->isVisible()&&!dialog->isEnabled(),"Source removal bypassed confirmation");
                confirmation->findChild<QDialogButtonBox*>()->button(accept?QDialogButtonBox::Ok:QDialogButtonBox::Cancel)->click();flush();
                require(dialog->isEnabled(),"Confirmation left Settings disabled");
            };
            auto* dialog=open();window.grab().save("build/drawing-settings-preview.png");remove(dialog,0,false);
            require(dialog->findChild<QTableWidget*>()->rowCount()==3&&state->revision()==revision,"Cancelled removal changed sources");
            remove(dialog,0,true);
            require(dialog->findChild<QTableWidget*>()->rowCount()==2&&state->document().sheets.front().views.size()==3,"Pending removal leaked before OK");
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();
            require(state->revision()==revision&&state->document().data_sources().size()==2,"Settings Cancel mutated history");
            dialog=open();remove(dialog,0,true);
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            require(state->document().sheets.front().views.size()==1&&state->document().sheets.front().bom_source_document_id.empty()&&
                window.selected_source_id()==assembly.document_id,"Source cascade removed unrelated views or rebound title");
            require(state->undo(),"Source removal has no Undo");window.edit_workspace_document(drawing.document_id);flush();
            require(state->document().sheets.front().views.size()==3&&choices->count()==2,"Undo did not restore sources and views");
            require(state->redo(),"Source removal has no Redo");window.edit_workspace_document(drawing.document_id);flush();
            dialog=open();remove(dialog,0,true);
            // The shared middle-double-click confirmation must also work over the sheet.
            mouse(canvas,QEvent::MouseButtonDblClick,canvas->rect().center(),Qt::MiddleButton,Qt::MiddleButton);
            require(state->document().data_sources().empty()&&state->document().sheets.front().views.empty()&&
                window.selected_source_id().empty()&&!choices->isEnabled()&&choices->currentData().toString().isEmpty(),"Last source left stale state");
            state->document().save(path);const auto empty=zima::drawing::DrawingDocument::load(path);
            require(empty.data_sources().empty()&&empty.source_document_id.empty(),"Empty sources did not survive reopen");
            dialog=open();auto* table=dialog->findChild<QTableWidget*>();
            QTimer pick;QObject::connect(&pick,&QTimer::timeout,[&] {
                if(auto* file=qobject_cast<QFileDialog*>(QApplication::activeModalWidget())) {
                    file->selectFile(QString::fromStdWString(part_path.wstring()));QMetaObject::invokeMethod(file,"accept",Qt::DirectConnection);pick.stop();
                }
            });pick.start(20);
            table->cellClicked(0,1);flush();
            require(table->rowCount()==2,"Cannot add a source to an empty Drawing");
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            require(window.selected_source_id()==part.document_id&&state->document().sheets.front().views.empty()&&
                state->document().sheets.front().bom_source_document_id.empty(),"Adding a source recreated removed views or rebound title");
            state->document().save(path);require(zima::drawing::DrawingDocument::load(path).data_sources().size()==1,"Unused registered source was not persisted");
            auto missing=zima::drawing::DrawingDocument::create_default();
            missing.add_data_source({"missing-source",directory/"missing.asmz","Missing assembly"});
            missing.sheets.front().bom_source_document_id="missing-source";
            workspace.add_drawing(missing,directory/"missing-source.drwz");window.edit_workspace_document(missing.document_id);flush();
            require(choices->currentText().contains("nedostupný")&&window.selected_source_id()=="missing-source",
                "Missing file lost its registered source or prevented opening Drawing");
            dialog=open();remove(dialog,0,true);dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            require(window.document_for_test().data_sources().empty(),"A missing source cannot be removed through Settings");

        }
        std::cout<<"Drawing Insert View: source safety, Part/Assembly placement, OK/Cancel and isometric plus Front passed\n";return 0;
    } catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
}
#include "drawing_box_selection_ui_contract.inc"
int verify_drawing_ui() {
    try {
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_DRAWING_BOX_SELECTION_ONLY"))return verify_drawing_box_selection();
        const auto guide_directory=qEnvironmentVariable("ZIMA_CAPTURE_GUIDE_DIALOGS");
        require(guide_directory.isEmpty()||QDir::isAbsolutePath(guide_directory),
            "ZIMA_CAPTURE_GUIDE_DIALOGS requires an absolute output directory");
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_EMPTY_ROUGHNESS_ONLY"))return verify_empty_roughness_ui();
        if(const auto output=qEnvironmentVariable("ZIMA_VERIFY_TITLE_BLOCK_EDGES");!output.isEmpty()) {
            const auto directory=std::filesystem::path(output.toStdString());std::filesystem::create_directories(directory);
            for(const auto* language:{"CS","EN","DE","FR","RU"}) {
                auto document=zima::drawing::DrawingDocument::create_default();auto& sheet=document.sheets.front();
                zima::workspace::load_drawing_template(document,sheet.id,"config/formats/ZE-TITLE-BLOCK.tblz",true,nullptr,{},std::string("ze-title-block-variant-")+language);
                const auto path=directory/(std::string(language)+".drwz");document.save(path);
                document=zima::drawing::DrawingDocument::load(path);
                const auto& reopened=document.sheets.front();
                zima::drawing_render::SheetRenderer renderer;renderer.set_render_sheet(&reopened);
                constexpr double zoom=6.;
                QImage image(qCeil(reopened.width_mm()*zoom+20),qCeil(reopened.height_mm()*zoom+20),QImage::Format_ARGB32_Premultiplied);image.fill(Qt::white);
                {QPainter painter(&image);painter.setRenderHint(QPainter::Antialiasing);renderer.paint_sheet(painter,zoom,{10,10},true);}
                require(image.copy(image.width()-1180,image.height()-550,1180,550).save(QString::fromStdString((directory/(std::string(language)+".png")).string())),"Title-block render save failed");
                zima::drawing_render::export_pdf(document,directory/(std::string(language)+".pdf"),path,nullptr,true);
            }
            std::cout<<"Five native title-block language renders and PDF exports passed\n";return 0;
        }
        if(const auto input=qEnvironmentVariable("ZIMA_VERIFY_SOLID_STATE_DRAWING");!input.isEmpty()) {
            const auto path=std::filesystem::path(input.toStdWString());
            auto drawing=zima::drawing::DrawingDocument::load(path);
            std::vector<zima::kernel::BodyResult> calculated;
            auto part=zima::document::PartDocument::load(drawing.source_path,&calculated);
            zima::workspace::Workspace live;zima::kernel::OcctKernel kernel;
            live.add_part(part,calculated,drawing.source_path);live.add_drawing(drawing,path);
            live.activate(drawing.document_id);live.display_top_level(drawing.document_id);
            zima::app::DrawingWindow window(&live,false);window.edit_workspace_document(drawing.document_id);
            window.resize(1366,900);window.show();flush();
            auto* regenerate=window.findChild<QAction*>("regenerateDrawingViewAction");
            require(regenerate&&regenerate->isEnabled(),"State drawing GUI has no Regenerate action");
            const auto dimension_view=drawing.sheets.front().dimensions.front().view_id;
            const auto dimension_value=[&] {
                const auto& current=window.document_for_test();
                const auto result=zima::drawing::evaluate_drawing_dimension(*current.find_view(dimension_view),current.sheets.front().dimensions.front());
                require(result.state!=zima::drawing::MeasurementState::Unresolved&&!result.presentations.empty(),"State drawing GUI lost its dimension");
                return result.presentations.front().value;
            };
            const auto before=dimension_value();
            const auto original=window.render_sheet_for_test(true);
            require(!original.isNull(),"State drawing GUI produced no sheet image");
            require(original.save(QString::fromStdWString((path.parent_path()/"developed-before.png").wstring())),"Cannot save state drawing image");
            const auto found=std::ranges::find_if(part.history,[](const auto& feature){return feature.feature_kind==zima::document::FeatureKind::Straighten;});
            require(found!=part.history.end(),"State drawing fixture has no Straighten feature");
            auto changed=*found;changed.solid_state.coefficient=.8;
            require(zima::workspace::commit_solid_state(live,kernel,part.document_id,changed),"Cannot edit state drawing source");
            const auto generation=live.open_part(part.document_id)->session.data_generation();
            regenerate->trigger();flush();
            require(std::abs(dimension_value()-before*.8/1.1)<1e-5,"GUI regeneration retained a stale state dimension");
            require(live.open_part(part.document_id)->session.data_generation()==generation,"Drawing GUI recalculated the source Part");
            const auto after=window.render_sheet_for_test(true);
            require(after!=original,"GUI regeneration retained the old sheet image");
            require(after.save(QString::fromStdWString((path.parent_path()/"developed-after.png").wstring())),"Cannot save changed state drawing image");
            for(const auto& sheet:window.document_for_test().sheets)for(const auto& view:sheet.views) {
                const auto* prior=drawing.find_view(view.id);require(prior,"GUI regeneration changed view identity");
                const bool same_crop=view.crop.has_value()==prior->crop.has_value()&&(!view.crop||
                    (view.crop->shape==prior->crop->shape&&view.crop->anchor==prior->crop->anchor&&view.crop->points==prior->crop->points));
                require(view.parent_view_id==prior->parent_view_id&&view.section_id==prior->section_id&&same_crop,
                    "GUI regeneration changed detail or section configuration");
            }
            window.document_for_test().save(path.parent_path()/"gui-result.drwz");
            window.export_pdf(path.parent_path()/"gui-result.pdf");window.export_dxf(path.parent_path()/"gui-result.dxf");
            require(std::filesystem::file_size(path.parent_path()/"gui-result.pdf")>100&&std::filesystem::file_size(path.parent_path()/"gui-result.dxf")>100,
                "State drawing GUI export is empty");
            // Read exported DXF group pairs, independently of the native view
            // geometry. Projected and section views retain the full measured
            // segment length, including the narrower carried continuation.
            std::ifstream dxf(path.parent_path()/"gui-result.dxf");
            std::string code,value,entity,label;
            double x1=0,y1=0,x2=0,y2=0;int full_length_edges=0;bool correct_dimension=false;
            const double expected_length=(qEnvironmentVariableIsSet("ZIMA_VERIFY_SOLID_STATE_DRAWING_CHAIN")?20.:110.)*std::acos(-1.)/2*.8;
            const auto inspect_entity=[&] {
                if(entity=="LINE"&&std::abs(x1-x2)<1e-6&&
                    std::abs(std::abs(y2-y1)-expected_length)<1e-4)++full_length_edges;
                if(entity=="TEXT"&&!label.empty()&&std::isdigit(static_cast<unsigned char>(label.front()))) {
                    std::replace(label.begin(),label.end(),',','.');
                    correct_dimension|=std::abs(std::stod(label)-expected_length)<.005;
                }
            };
            while(std::getline(dxf,code)&&std::getline(dxf,value)) {
                if(!value.empty()&&value.back()=='\r')value.pop_back();
                const auto group=std::stoi(code);
                if(group==0) {inspect_entity();entity=value;label.clear();x1=y1=x2=y2=0;}
                else if(entity=="LINE") {
                    if(group==10)x1=std::stod(value);else if(group==20)y1=std::stod(value);
                    else if(group==11)x2=std::stod(value);else if(group==21)y2=std::stod(value);
                } else if(entity=="TEXT"&&group==1)label=value;
            }
            inspect_entity();
            require(full_length_edges>=4&&correct_dimension,"State DXF retained stale geometry or dimension text");
            std::cout<<"Solid state drawing GUI: regeneration, dimension, detail, section, rendering and exports passed\n";
            return 0;
        }
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_DRAWING_FORMAT"))return verify_drawing_format_switches();
        if(const auto input=qEnvironmentVariable("ZIMA_DRAWING_PROFILE_ASSEMBLY");!input.isEmpty())return profile_large_assembly_drawing(input);
        if(const auto input=qEnvironmentVariable("ZIMA_DRAWING_PROFILE_INPUT");!input.isEmpty())return profile_drawing_ui(input);
        if(QGuiApplication::platformName()!="offscreen"&&QGuiApplication::platformName()!="minimal")verify_drawing_depth_rendering();
        {
            QTemporaryDir temporary;require(temporary.isValid(),"Quick export fixture failed");
            const auto previous=QDir::currentPath();struct Restore {QString path;~Restore(){QDir::setCurrent(path);}} restore{previous};
            QSettings settings(temporary.filePath("config.ini"),QSettings::IniFormat);
            settings.setValue("Drawing/PdfDirectory","nested/pdf");settings.setValue("Drawing/DxfDirectory","nested/export");settings.sync();
            QDir::setCurrent(temporary.path());
            auto document=zima::drawing::DrawingDocument::create_default();
            auto& first=document.sheets.front();first.frame_texts={{"FIRST_SHEET_ONLY",{30,30},3.5}};
            auto second=first;second.id="quick-second";second.name="Second";second.frame_texts={{"SECOND_SHEET_ONLY",{30,30},3.5}};document.sheets.push_back(second);
            zima::workspace::Workspace exports;const auto path=std::filesystem::path(temporary.filePath("sample.drwz").toStdWString());
            exports.add_drawing(document,path);zima::app::DrawingWindow exporter(&exports,false);exporter.edit_workspace_document(document.document_id);
            exporter.findChild<QTabBar*>("drawingSheetTabs")->setCurrentIndex(1);
            auto* pdf=exporter.findChild<QAction*>("drawingQuickExportPdfAction");auto* dxf=exporter.findChild<QAction*>("drawingQuickExportDxfAction");
            require(pdf&&dxf&&!pdf->icon().isNull()&&!dxf->icon().isNull()&&!exporter.findChild<QPushButton*>("drawingExportPdf"),"Quick export controls or icons are wrong");
            dxf->trigger();pdf->trigger();
            QFile output(temporary.filePath("nested/export/sample_2.dxf"));require(output.open(QIODevice::ReadOnly),"Quick DXF did not use drawing-relative folder and active sheet number");
            const auto bytes=output.readAll();require(bytes.contains("SECOND_SHEET_ONLY")&&!bytes.contains("FIRST_SHEET_ONLY"),"Quick DXF exported the wrong sheet");
            require(QFileInfo(temporary.filePath("nested/pdf/sample.pdf")).size()>100,"Quick PDF did not use its configured folder");
            const auto revision=exports.open_drawing(document.document_id)->revision();pdf->trigger();
            require(exports.open_drawing(document.document_id)->revision()==revision,"Quick export changed Drawing history");
        }
        QString modal_error;
        QTimer modal_catcher;
        QObject::connect(&modal_catcher,&QTimer::timeout,[&] {
            if(auto* box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
                modal_error=box->text();std::cerr<<"Drawing modal: "<<modal_error.toStdString()<<'\n';box->accept();
            }
        });
        modal_catcher.start(30);
        zima::workspace::Workspace workspace;
        auto part=zima::document::PartDocument::create_default(); part.name=guide_directory.isEmpty()?"Drawing source":"P01";
        zima::kernel::BodyResult cache;
        cache.mesh.edges={
            {{{-30,0,-20},{30,0,-20}},{"profile","curve:bottom",""}},
            {{{30,0,-20},{30,0,20}},{"profile","curve:right",""}},
            {{{30,0,20},{-30,0,20}},{"profile","curve:top",""}},
            {{{-30,0,20},{-30,0,-20}},{"profile","curve:left",""}}};
        workspace.add_part(part,{cache},"source.prtz");
        auto drawing=zima::drawing::DrawingDocument::create_default();
        drawing.source_document_id=part.document_id; drawing.source_path="source.prtz";
        drawing.source_name=part.name; workspace.add_drawing(drawing);
        workspace.activate(drawing.document_id); workspace.display_top_level(drawing.document_id);
        zima::app::DrawingWindow window(&workspace,false);window.setAttribute(Qt::WA_DontShowOnScreen);
        // This scenario verifies factory defaults, independently of personal
        // Drawing preferences in the developer's config.ini.
        window.set_view_defaults(zima::app::ApplicationSettings{});
        window.edit_workspace_document(drawing.document_id); window.resize(1920,1000); window.show(); flush();
        require(!workspace.open_drawing(drawing.document_id)->is_dirty(),"Opening Drawing marked it dirty");
        auto* canvas=window.findChild<QWidget*>("drawingCanvas");
        const auto action=[&](const char* id) {
            auto* result=window.findChild<QAction*>(id); require(result,"Drawing action missing"); return result;
        };
        const auto dialog=[&]() {
            for(auto* value:window.findChildren<QDialog*>("drawingViewProperties")) if(value->isVisible()) return value;
            return static_cast<QDialog*>(nullptr);
        };
        const auto& state=window.document_for_test();
        const auto count=[&]{return state.sheets.front().views.size();};
        auto* variants=window.findChild<QComboBox*>("drawingSourceVariant");
        require(variants && variants->count()==1 && variants->currentText().startsWith(QString::fromStdString(part.name)),
            "Source variant does not show the model name");
        window.grab();flush();
        const QPointF center=window.sheet_rectangle_for_test().center();
        action("insertDrawingViewAction")->trigger(); flush();
        require(!dialog() && count()==0,"Insert View opened a dialog or persisted before placement");
        click(canvas,center);
        require(dialog() && count()==0,"Placement must open transient unified Properties");
        require(dialog()->findChild<QComboBox*>("drawingViewOrientation")->currentIndex()==6,"First view is not isometric");
        require(dialog()->findChild<QComboBox*>("drawingViewDisplay")->currentIndex()==int(zima::drawing::DisplayStyle::HiddenEdges),"New view did not use the configured hidden-edge default");
        dialog()->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click(); flush();
        require(count()==0 && workspace.open_drawing(drawing.document_id)->document().sheets.front().views.empty(),"Cancel inserted a view");
        require(!workspace.open_drawing(drawing.document_id)->is_dirty(),"Cancel marked Drawing dirty");
        action("insertDrawingViewAction")->trigger(); click(canvas,center);
        auto* properties=dialog(); require(properties,"Second placement has no properties");
        properties->findChild<QComboBox*>("drawingViewOrientation")->setCurrentIndex(0);
        auto* display_mode=properties->findChild<QComboBox*>("drawingViewDisplay");
        auto* hidden_style=properties->findChild<QComboBox*>("drawingHiddenEdgeStyle");
        require(display_mode&&display_mode->count()==4&&!hidden_style,"View display choices are incomplete or expose the obsolete hidden-edge style");
        auto* tangent_style=properties->findChild<QComboBox*>("drawingTangentEdgeStyle");
        require(tangent_style&&tangent_style->count()==3,"Tangent edge choices are incomplete");
        tangent_style->setCurrentIndex(1);
        display_mode->setCurrentIndex(3);flush();
        require(count()==0,"Changing view display committed the pending preview");
        display_mode->setCurrentIndex(0);
        const auto view_name_prefix=QCoreApplication::translate("DrawingWindow","Pohled");
        require(properties->findChild<QLineEdit*>("drawingViewName")->text()==view_name_prefix+" 1","First view has no numbered default name");
        properties->findChild<QLineEdit*>("drawingViewName")->setText("Front test");
        properties->findChild<QCheckBox*>("drawingViewCaption")->setChecked(true);
        auto* descriptions=properties->findChild<QTableWidget*>("drawingViewDescriptions");
        require(descriptions&&descriptions->rowCount()==3,"View description rows missing");
        qobject_cast<QCheckBox*>(descriptions->cellWidget(1,1))->setChecked(true);
        qobject_cast<QCheckBox*>(descriptions->cellWidget(2,1))->setChecked(true);
        qobject_cast<QLineEdit*>(descriptions->cellWidget(2,3))->setText("CUT NOTE &document.file_stem");
        qobject_cast<QDoubleSpinBox*>(descriptions->cellWidget(2,4))->setValue(2.5);
        qobject_cast<QCheckBox*>(descriptions->cellWidget(2,0))->click();
        properties->findChild<QPushButton*>("drawingDescriptionUp")->click();
        properties->findChild<QPushButton*>("drawingDescriptionUp")->click();
        require(qobject_cast<QLineEdit*>(descriptions->cellWidget(0,3))->text().startsWith("CUT NOTE"),"Ordering selection did not follow the description row");
        properties->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click(); flush();
        require(workspace.open_drawing(drawing.document_id)->is_dirty(),"Confirmed view creation was not tracked");
        const auto tracked_revision=workspace.open_drawing(drawing.document_id)->revision();
        window.edit_workspace_document(drawing.document_id);flush();
        require(workspace.open_drawing(drawing.document_id)->revision()==tracked_revision,"Displaying current drawing created another edit");
        require(count()==1 && !dialog(),"OK did not commit one view");
        const auto original=state.sheets.front().views.front();
        window.select_view(original.id);action("editDrawingViewAction")->trigger();flush();
        require(dialog(),"Unchanged properties did not open");
        dialog()->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        require(!dialog()&&workspace.open_drawing(drawing.document_id)->revision()==tracked_revision,
            "Unchanged properties created an Undo transaction");
        require(state.sheets.front().views.front().x==original.x&&state.sheets.front().views.front().y==original.y,
            "Unchanged properties rounded stored coordinates");
        {
            const auto saved_settings=zima::app::ApplicationSettings::load();QTemporaryDir language_directory;
            const auto catalogs=std::filesystem::absolute("config/localization");
            for(const auto* language:{"cs","en","de","fr","ru"}) {
                QSettings config(language_directory.filePath("config.ini"),QSettings::IniFormat);config.setValue("Application/Language",language);
                config.setValue("Paths/Localization",QString::fromStdString(catalogs.generic_string()));config.sync();
                const auto settings=zima::app::ApplicationSettings::load(language_directory.path());zima::app::apply_application_translations(*qApp,settings);
                window.select_view(original.id);action("editDrawingViewAction")->trigger();flush();auto* editing=dialog();require(editing,"Localized view description properties missing");
                auto* table=editing->findChild<QTableWidget*>("drawingViewDescriptions");
                require(editing->windowTitle()==settings.qt_translations.value("Vlastnosti pohledu")&&
                    table&&table->horizontalHeaderItem(4)->text()==settings.qt_translations.value("Výška [mm]")&&
                    editing->findChild<QCheckBox*>("drawingViewCaption")->text()==settings.qt_translations.value("Zobrazit popis pohledu"),
                    "View properties did not follow language switch");
                verify_view_properties_layout(editing);
                const auto window_size=window.size();
                for(const QSize available:{QSize(1366,768),QSize(1920,1080)}) {
                    window.resize(available);flush();
                    verify_view_properties_layout(editing);
                    editing->grab().save(QString("build/drawing-view-fusion-%1-%2.png").arg(language).arg(available.width()));
                }
                window.resize(window_size);flush();
                const auto original_size=editing->size();editing->resize(editing->width(),std::min(window.height(),editing->height()+100));
                verify_view_properties_layout(editing);editing->resize(original_size);flush();
                qobject_cast<QLineEdit*>(table->cellWidget(0,3))->setText("CANCELLED DESCRIPTION");editing->resize(1000,850);flush();
                editing->grab().save(QString("build/drawing-view-description-%1.png").arg(language));editing->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();
                require(state.sheets.front().views.front().description_rows==original.description_rows&&workspace.open_drawing(drawing.document_id)->revision()==tracked_revision,"Description Cancel changed native state or Undo history");
                action("insertDrawingViewAction")->trigger();flush();click(canvas,center+QPointF(180,80));
                auto* creating=dialog();require(creating&&creating->windowTitle()==settings.qt_translations.value("Vložit pohled")&&
                    creating->findChild<QCheckBox*>("drawingViewCaption")->text()==settings.qt_translations.value("Zobrazit popis pohledu"),
                    "Insert View creation window did not follow language switch");
                creating->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();
                require(count()==1&&workspace.open_drawing(drawing.document_id)->revision()==tracked_revision,
                    "Localized Insert View Cancel changed Drawing history");
            }
            zima::app::apply_application_translations(*qApp,saved_settings);
        }
        require(original.tangent_edge_style==zima::drawing::TangentEdgeStyle::Thin,"Tangent edge property did not persist on OK");
        require(original.show_caption && original.name=="Front test","Caption properties were not persisted");
        require(original.description_rows[0].kind==zima::drawing::ViewDescriptionKind::Text&&original.description_rows[0].height==2.5&&original.description_rows[2].visible,
            "Description properties did not persist on OK");
        require(std::abs(original.x-state.sheets.front().width_mm()/2)<1.0 &&
                std::abs(original.y-state.sheets.front().height_mm()/2)<1.0,"Click location was not converted to sheet coordinates");
        // Descriptions live below the model bounds and move independently in paper units.
        const auto caption=window.view_label_center_for_test(original.id);require(caption&&caption->y()>center.y(),"Default description is not below the view");
        mouse(canvas,QEvent::MouseMove,*caption,Qt::NoButton,Qt::NoButton);
        const auto hover_image=canvas->grab().toImage();bool green_handle=false;
        // QWidget positions are logical pixels; the grabbed image uses device pixels.
        const auto handle_pixel=(*caption*hover_image.devicePixelRatio()).toPoint();
        const int handle_radius=qCeil(6*hover_image.devicePixelRatio());
        for(int y=-handle_radius;y<=handle_radius;++y)for(int x=-handle_radius;x<=handle_radius;++x){const auto pixel=hover_image.pixelColor(handle_pixel+QPoint(x,y));green_handle|=pixel.red()<80&&pixel.green()>180&&pixel.blue()>210;}
        if(!green_handle){std::filesystem::create_directories("Projects/test/drawing-ui");hover_image.save("Projects/test/drawing-ui/caption-hover-failure.png");}
        require(green_handle,"Hover did not highlight the caption manipulation point");
        mouse(canvas,QEvent::MouseButtonPress,*caption+QPointF(18,0),Qt::LeftButton,Qt::LeftButton);
        mouse(canvas,QEvent::MouseMove,*caption+QPointF(48,0),Qt::NoButton,Qt::LeftButton);mouse(canvas,QEvent::MouseButtonRelease,*caption+QPointF(48,0),Qt::LeftButton,Qt::NoButton);
        require(!state.sheets.front().views.front().caption_position,"Text body drag bypassed its manipulation point");
        click(canvas,*caption);require(!state.sheets.front().views.front().caption_position,"Selecting a caption changed its automatic placement");
        const auto selected_caption=canvas->grab().toImage();
        const auto caption_point=selected_caption.pixelColor((*caption*selected_caption.devicePixelRatio()).toPoint());
        require(caption_point.red()>150&&caption_point.blue()>200&&caption_point.green()<150,"Selected text manipulation point is not a solid purple dot");
        mouse(canvas,QEvent::MouseButtonPress,*caption,Qt::LeftButton,Qt::LeftButton);
        const auto guide=zima::drawing::annotation_guides(original).at(8);
        const zima::drawing::Point2 guide_mid{(guide.first.x+guide.second.x)/2,(guide.first.y+guide.second.y)/2};
        const auto paper=window.sheet_rectangle_for_test();const auto zoom=paper.width()/state.sheets.front().width_mm();
        const QPointF guide_target(paper.left()+(state.sheets.front().width_mm()-original.x+guide_mid.x)*zoom,
            paper.top()+(state.sheets.front().height_mm()-original.y-guide_mid.y)*zoom);
        mouse(canvas,QEvent::MouseMove,guide_target,Qt::NoButton,Qt::LeftButton);
        require(canvas->property("annotationSnapActive").toBool(),"Caption guide snap feedback missing");
        mouse(canvas,QEvent::MouseButtonRelease,guide_target,Qt::LeftButton,Qt::NoButton);
        require(state.sheets.front().views.front().caption_position.has_value(),"Caption drag was not saved");
        require(QLineF(*window.view_label_center_for_test(original.id),guide_target).length()<=6.01,"Caption does not follow the mouse within guide snap tolerance");
        require(state.sheets.front().views.front().x==original.x&&state.sheets.front().views.front().y==original.y,"Caption drag moved the model");
        {
            zima::kernel::OcctKernel label_kernel;auto label_directory=std::filesystem::current_path();zima::command_host::Host host(workspace,label_kernel,label_directory);
            const auto run=[&](const char* name,zima::commands::Json args=zima::commands::Json::object()) {
                auto result=host.execute({{"command",name},{"arguments",std::move(args)}});if(!result.ok)throw std::runtime_error(std::string(name)+": "+result.code+": "+result.message);return result.data;
            };
            const auto moved_position=*state.sheets.front().views.front().caption_position;const auto moved_handle=*window.view_label_center_for_test(original.id);
            const auto query=run("drawing.view.labels.get",{{"view",original.id}});
            require(query.at("caption_position_mm")==zima::commands::Json::array({moved_position.x,moved_position.y}),"CLI query did not see the actual GUI label drag");
            run("drawing.view.labels.set",{{"view",original.id},{"values",{{"caption_position_mm",nullptr}}}});window.edit_workspace_document(drawing.document_id);flush();
            require(!state.sheets.front().views.front().caption_position&&QLineF(*window.view_label_center_for_test(original.id),*caption).length()<1e-6,"CLI automatic label reset did not restore its visible handle");
            run("undo");window.edit_workspace_document(drawing.document_id);flush();
            require(QLineF(*window.view_label_center_for_test(original.id),moved_handle).length()<1e-6,"CLI Undo did not restore the GUI label drag");
            run("redo");window.edit_workspace_document(drawing.document_id);flush();require(!state.sheets.front().views.front().caption_position,"CLI label reset Redo failed");
            run("undo");window.edit_workspace_document(drawing.document_id);flush();
        }
        // The middle of this wire rectangle is far from all four edges.
        click(canvas,QPointF(3,3));
        require(!action("editDrawingViewAction")->isEnabled(),"Empty click did not clear the selection");
        mouse(canvas,QEvent::MouseMove,center,Qt::NoButton,Qt::NoButton);
        click(canvas,center);
        require(action("editDrawingViewAction")->isEnabled(),"Click inside empty rectangle interior did not select its view");
        action("editDrawingViewAction")->trigger(); flush();
        require(dialog(),"Cannot edit selected view");
        const auto rectangle=window.view_rectangle_center_for_test(original.id);require(rectangle.has_value(),"Preview has no view rectangle");
        mouse(canvas,QEvent::MouseButtonPress,*rectangle,Qt::LeftButton,Qt::LeftButton);
        mouse(canvas,QEvent::MouseMove,*rectangle+QPointF(35,-25),Qt::NoButton,Qt::LeftButton);
        mouse(canvas,QEvent::MouseButtonRelease,*rectangle+QPointF(35,-25),Qt::LeftButton,Qt::NoButton);
        const auto moved_preview=window.view_rectangle_center_for_test(original.id);
        require(moved_preview&&std::abs(moved_preview->x()-rectangle->x()-35)<.02&&std::abs(moved_preview->y()-rectangle->y()+25)<.02,"View properties preview did not follow its rectangle drag");
        require(dialog()->findChild<QDoubleSpinBox*>("drawingViewX")->value()!=original.x&&state.sheets.front().views.front().x==original.x,"Preview drag did not update fields or committed prematurely");
        dialog()->findChild<QDoubleSpinBox*>("drawingViewX")->setValue(original.x+20);
        require(state.sheets.front().views.front().x==original.x,"Property preview changed the persisted position");
        dialog()->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click(); flush();
        require(state.sheets.front().views.front().x==original.x,"Cancel failed to restore position");
        require(std::abs(window.view_rectangle_center_for_test(original.id)->x()-rectangle->x())<.02&&std::abs(window.view_rectangle_center_for_test(original.id)->y()-rectangle->y())<.02,"Cancel retained the dragged preview position");
        QContextMenuEvent context(QContextMenuEvent::Mouse,center.toPoint(),canvas->mapToGlobal(center.toPoint()));
        // The synthetic event builds the menu synchronously. Wayland can
        // dismiss its popup on the next event turn without a real input serial.
        QApplication::sendEvent(canvas,&context);
        auto* menu=canvas->findChild<QMenu*>("drawingViewContextMenu");
        require(menu && menu->actions().contains(action("projectDrawingViewAction")),"View context menu lacks projected view");
        require(!action("projectDrawingViewAction")->icon().isNull(),"Projected view context action has no icon");
        menu->grab().save("build/drawing-projected-view-menu.png");
        menu->close(); flush();
        const auto projection_revision=workspace.open_drawing(drawing.document_id)->revision();
        action("projectDrawingViewAction")->trigger();
        QKeyEvent escape(QEvent::KeyPress,Qt::Key_Escape,Qt::NoModifier);QApplication::sendEvent(canvas,&escape);flush();
        require(count()==1&&!dialog()&&workspace.open_drawing(drawing.document_id)->revision()==projection_revision,"Canceled projection changed the drawing");
        const auto source_rectangle=window.view_rectangle_for_test(original.id);
        require(source_rectangle.has_value(),"Projected source has no visible bounding rectangle");
        const std::array edge_offers{
            std::pair{QPointF(source_rectangle->right()+2,source_rectangle->top()+2),zima::drawing::ProjectionDirection::Right},
            std::pair{QPointF(source_rectangle->left()-2,source_rectangle->bottom()-2),zima::drawing::ProjectionDirection::Left},
            std::pair{QPointF(source_rectangle->right()-2,source_rectangle->top()-2),zima::drawing::ProjectionDirection::Top},
            std::pair{QPointF(source_rectangle->left()+2,source_rectangle->bottom()+2),zima::drawing::ProjectionDirection::Bottom}};
        for(const auto& [point,expected]:edge_offers) {
            window.select_view_for_test(original.id);action("projectDrawingViewAction")->trigger();
            const auto before=workspace.open_drawing(drawing.document_id)->revision();
            const auto inside=source_rectangle->center();
            mouse(canvas,QEvent::MouseMove,inside,Qt::NoButton,Qt::NoButton);click(canvas,inside);
            require(count()==1&&workspace.open_drawing(drawing.document_id)->revision()==before,
                "A projection was created before leaving the source frame");
            mouse(canvas,QEvent::MouseMove,point,Qt::NoButton,Qt::NoButton);
            mouse(canvas,QEvent::MouseMove,inside,Qt::NoButton,Qt::NoButton);click(canvas,inside);
            require(count()==1&&workspace.open_drawing(drawing.document_id)->revision()==before,
                "Returning to the source frame committed the previous projection");
            mouse(canvas,QEvent::MouseMove,point,Qt::NoButton,Qt::NoButton);click(canvas,point);
            require(count()==2&&state.sheets.front().views.back().projection_direction==expected,
                "Projected side was not offered immediately beyond the source rectangle");
            require(workspace.open_drawing(drawing.document_id)->undo(),"Rectangle-edge projection has no atomic Undo");
            window.edit_workspace_document(drawing.document_id);flush();require(count()==1,"Rectangle-edge projection Undo retained a child");
        }
        for(const auto delta:std::array{QPointF(220,70),QPointF(220,-70),QPointF(-220,70),QPointF(-220,-70),
                                      QPointF(70,220),QPointF(-70,220),QPointF(70,-220),QPointF(-70,-220)}) {
            window.select_view_for_test(original.id);action("projectDrawingViewAction")->trigger();
            mouse(canvas,QEvent::MouseMove,center+delta,Qt::NoButton,Qt::NoButton);click(canvas,center+delta);
            require(count()==2&&!dialog(),"Diagonal cursor failed to create a direct cardinal projection");
            const auto child=state.sheets.front().views.back();
            const auto expected=zima::drawing::cardinal_projection_direction({-delta.x(),-delta.y()});
            require(child.projection_direction==expected&&child.parent_view_id==original.id&&child.scale==original.scale&&child.source_document_id==original.source_document_id,
                "Off-axis projected placement changed source, scale or cardinal direction");
            require(expected==zima::drawing::ProjectionDirection::Left||expected==zima::drawing::ProjectionDirection::Right
                ?std::abs(child.y-original.y)<1e-8:std::abs(child.x-original.x)<1e-8,"Off-axis projection retained diagonal placement");
            QTemporaryDir projection_directory;require(projection_directory.isValid(),"Projection round-trip directory unavailable");
            const auto projection_file=std::filesystem::path(projection_directory.filePath("cardinal.drwz").toStdWString());
            state.save(projection_file);const auto reopened=zima::drawing::DrawingDocument::load(projection_file);
            require(reopened.sheets.front().views.back().projection_direction==expected,"Cardinal projection did not round-trip");
            require(workspace.open_drawing(drawing.document_id)->undo(),"Off-axis projection has no atomic Undo");
            window.edit_workspace_document(drawing.document_id);flush();require(count()==1,"Projection Undo retained a child");
        }
        std::cout<<"Eight diagonal cursor placements snap to four cardinal views, inherit parent inputs and undo atomically\n";
        window.select_view_for_test(original.id);
        action("projectDrawingViewAction")->trigger();
        require(canvas->cursor().shape()==Qt::ArrowCursor,"Projected placement must retain the arrow cursor");
        const QPointF right=center+QPointF(220,0);
        mouse(canvas,QEvent::MouseMove,right,Qt::NoButton,Qt::NoButton);flush();
        {
            auto* surface=canvas->findChild<QOpenGLWidget*>("drawingGpuSurface");
            const auto image=surface?surface->grabFramebuffer():canvas->grab().toImage();
            const double scale=image.width()/double(surface?surface->width():canvas->width());
            const auto area=QRect(qRound(right.x()*scale)-60,qRound(right.y()*scale)-60,120,120).intersected(image.rect());
            int wire=0,frame=0;
            for(int y=area.top();y<=area.bottom();++y)for(int x=area.left();x<=area.right();++x) {
                const auto color=image.pixelColor(x,y);
                wire+=color.red()>50&&std::abs(color.red()-color.green())<5&&std::abs(color.red()-color.blue())<5;
                frame+=color.blue()>100&&color.green()>90&&color.red()<50;
            }
            require(frame>20&&wire==0,"Projected placement must show just the bounding frame until click");
        }
        click(canvas,right);
        require(!dialog() && count()==2,"Projection placement must commit without properties");
        const auto projected_id=state.sheets.front().views.back().id;
        require(workspace.open_drawing(drawing.document_id)->undo(),"Direct projection has no Undo");
        window.edit_workspace_document(drawing.document_id);flush();require(count()==1,"Direct projection Undo did not remove the child");
        require(workspace.open_drawing(drawing.document_id)->redo(),"Direct projection has no Redo");
        window.edit_workspace_document(drawing.document_id);flush();require(count()==2,"Direct projection Redo did not restore the child");
        window.select_view_for_test(projected_id);action("editDrawingViewAction")->trigger();flush();
        require(dialog(),"Projected view must remain editable after direct insertion");
        require(!dialog()->findChild<QComboBox*>("drawingViewOrientation")->isEnabled(),"Derived orientation must be owned by projection");
        // Shared MMB-double-click confirmation must also work over the drawing canvas.
        mouse(canvas,QEvent::MouseButtonPress,right,Qt::MiddleButton,Qt::MiddleButton);
        mouse(canvas,QEvent::MouseButtonRelease,right,Qt::MiddleButton,Qt::NoButton);
        require(dialog() && count()==2,"Short middle click closed view properties");
        mouse(canvas,QEvent::MouseButtonDblClick,right,Qt::MiddleButton,Qt::MiddleButton);
        mouse(canvas,QEvent::MouseButtonRelease,right,Qt::MiddleButton,Qt::NoButton);
        require(count()==2 && !dialog(),"Middle double click did not confirm view properties");
        const auto child=state.sheets.front().views.back();
        require(child.scale==original.scale&&child.use_sheet_scale==original.use_sheet_scale&&
            child.display_style==original.display_style&&child.hidden_edge_style==original.hidden_edge_style&&
            child.tangent_edge_style==original.tangent_edge_style&&child.show_thread_leadins==original.show_thread_leadins&&
            child.show_caption==original.show_caption&&child.dimension_guide_count==original.dimension_guide_count&&
            child.dimension_guide_offset==original.dimension_guide_offset&&child.dimension_guide_spacing==original.dimension_guide_spacing,
            "Direct projection did not inherit parent display settings");
        require(child.name==(view_name_prefix+" 2").toStdString(),"Projected view has no numbered default name");
        require(child.parent_view_id==original.id && child.projection_direction==zima::drawing::ProjectionDirection::Right &&
            std::abs(child.y-original.y)<1e-6,"Projected view did not keep parent/ray placement");
        window.select_view_for_test(original.id); action("editDrawingViewAction")->trigger(); flush();
        properties=dialog(); properties->findChild<QDoubleSpinBox*>("drawingViewX")->setValue(original.x+10);
        auto* horizontal=properties->findChild<QDoubleSpinBox*>("drawingRotationHorizontal");
        auto* vertical=properties->findChild<QDoubleSpinBox*>("drawingRotationVertical");
        auto* roll=properties->findChild<QDoubleSpinBox*>("drawingRotationRoll");require(roll&&roll->singleStep()==1,"Missing in-plane rotation");
        require(horizontal&&vertical&&horizontal->singleStep()==1&&vertical->singleStep()==1,"View rotation has no degree inputs");
        horizontal->findChild<QLineEdit*>()->setText("17");horizontal->interpretText();
        vertical->findChild<QLineEdit*>()->setText("-23");vertical->interpretText();flush();
        require(horizontal->value()==17&&vertical->value()==-23,"Rotation input cannot accept typed degrees");
        require(std::abs(state.sheets.front().views.front().camera.depth.x-original.camera.depth.x)+std::abs(state.sheets.front().views.front().camera.depth.y-original.camera.depth.y)+std::abs(state.sheets.front().views.front().camera.depth.z-original.camera.depth.z)<1e-12,"Typed rotation committed before OK");
        roll->setValue(31);horizontal->setValue(0);vertical->setValue(0);roll->setValue(0);
        require(properties->findChild<QDoubleSpinBox*>("drawingGuideSpacing")->decimals()==3,"Guide spacing precision differs from offset");
        require(properties->findChild<QSpinBox*>("drawingGuideCount")!=nullptr,"Guide count control missing");
        properties->findChild<QSpinBox*>("drawingGuideCount")->setValue(7);
        properties->findChild<QDoubleSpinBox*>("drawingGuideSpacing")->setValue(1.234);
        require(properties->findChild<QDoubleSpinBox*>("drawingGuideOffset")->minimum()>0,"Snap offset permits nonpositive values");
        auto* turn=properties->findChild<QPushButton*>("drawingRotateRight");require(turn&&turn->isEnabled(),"Root view has no relative rotation");turn->click();flush();
        require(state.sheets.front().views.front().camera.depth.y==original.camera.depth.y,"Rotation preview committed before OK");
        properties->findChild<QComboBox*>("drawingViewScaleMode")->setCurrentIndex(1);
        properties->findChild<QDoubleSpinBox*>("drawingViewScale")->setValue(0.5);
        properties->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click(); flush();
        require(std::abs(state.sheets.front().views.back().x-child.x-10)<1e-6,"Parent position edit left the projected view behind");
        require(std::abs(state.sheets.front().views.front().camera.depth.x+1)<1e-9&&std::abs(state.sheets.front().views.front().camera.depth.y)<1e-9,"Relative right rotation is not 90 degrees");
        require(std::abs(state.sheets.front().views.back().camera.depth.y-1)<1e-9&&std::abs(state.sheets.front().views.back().camera.depth.x)<1e-9,"Projected child did not follow the rotated parent camera");
        require(state.sheets.front().views.front().dimension_guide_count==7&&state.sheets.front().views.front().dimension_guide_spacing==1.234,"Guide settings did not commit");
        // Four quarter turns from an oblique view restore all axes. Cancel keeps the saved view.
        window.select_view_for_test(original.id);action("editDrawingViewAction")->trigger();flush();properties=dialog();
        require(properties->findChild<QSpinBox*>("drawingGuideCount")->value()==7,"Guide count lost on dialog reopen");
        properties->findChild<QSpinBox*>("drawingGuideCount")->setValue(2);
        properties->findChild<QComboBox*>("drawingViewOrientation")->setCurrentIndex(6);
        for(int i=0;i<4;++i)properties->findChild<QPushButton*>("drawingRotateRight")->click();
        properties->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();
        require(state.sheets.front().views.front().dimension_guide_count==7,"Cancel committed guide count");
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_VIEW_CONTROLS_ONLY")) {
            auto seeded=workspace.open_drawing(drawing.document_id)->document();
            for(const auto& v:seeded.sheets.front().views) {
                auto dimension=zima::drawing::make_drawing_dimension(v.id);
                const auto& curve=v.measurement_geometry->curves.front();
                dimension.attachments={{zima::drawing::DimensionAttachmentKind::CurvePoint,curve.source,{},0},
                                       {zima::drawing::DimensionAttachmentKind::CurvePoint,curve.source,{},1}};
                zima::drawing::refresh_drawing_dimension(v,dimension);seeded.sheets.front().dimensions.push_back(dimension);
            }
            workspace.open_drawing(drawing.document_id)->commit(seeded);window.edit_workspace_document(drawing.document_id);flush();
            const auto original_dimensions=state.sheets.front().dimensions;
            window.select_view_for_test(original.id);action("editDrawingViewAction")->trigger();flush();properties=dialog();
            properties->findChild<QDoubleSpinBox*>("drawingRotationRoll")->setValue(23);
            require(state.sheets.front().dimensions==original_dimensions,"Rotation preview removed committed dimensions");
            properties->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();
            require(state.sheets.front().dimensions==original_dimensions,"Rotation Cancel removed dimensions");
            const auto saved_camera=state.sheets.front().views.front().camera;
            if(!guide_directory.isEmpty()) {
                const auto saved_settings=zima::app::ApplicationSettings::load();
                const auto capture_revision=workspace.open_drawing(drawing.document_id)->revision();
                const auto catalogs=std::filesystem::absolute("config/localization");
                QTemporaryDir language_directory;
                require(language_directory.isValid(),"Drawing guide settings directory unavailable");
                for(const QString language:{"cs","en","de","fr","ru","it","pl","es","pt","zh","ja","ar","fa","he","tr","hi"}) {
                    QSettings config(language_directory.filePath("config.ini"),QSettings::IniFormat);
                    config.setValue("Application/Language",language);
                    config.setValue("Paths/Localization",QString::fromStdString(catalogs.generic_string()));config.sync();
                    const auto settings=zima::app::ApplicationSettings::load(language_directory.path());
                    zima::app::apply_application_translations(*qApp,settings);
                    window.select_view_for_test(original.id);action("editDrawingViewAction")->trigger();flush();
                    auto* captured=dialog();require(captured,"Drawing guide Properties did not open");
                    captured->findChild<QLineEdit*>("drawingViewName")->setText("V01");
                    for(auto* field:captured->findChildren<QLineEdit*>())
                        if(field->text().startsWith("CUT NOTE"))field->setText("&document.file_stem");
                    require(captured->windowTitle()==settings.qt_translations.value("Vlastnosti pohledu"),
                        "Drawing guide Properties did not use the requested language");
                    captured->findChild<QDoubleSpinBox*>("drawingRotationHorizontal")->setValue(17);
                    captured->findChild<QDoubleSpinBox*>("drawingRotationVertical")->setValue(-23);
                    captured->findChild<QDoubleSpinBox*>("drawingRotationRoll")->setValue(31);
                    captured->findChild<QComboBox*>("drawingViewScaleMode")->setCurrentIndex(1);
                    captured->findChild<QDoubleSpinBox*>("drawingViewScale")->setValue(0.5);
                    captured->findChild<QComboBox*>("drawingViewDisplay")->setCurrentIndex(0);flush();
                    const QDir output(QDir(guide_directory).filePath(language));
                    require(QDir().mkpath(output.absolutePath()),"Cannot create Drawing guide capture directory");
                    // Capture only the freshly translated dialog: the existing
                    // surrounding DrawingWindow was created in another locale.
                    require(captured->grab().save(output.filePath("drawings.png")),
                        "Drawing guide screenshot failed");
                    captured->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();
                    require(workspace.open_drawing(drawing.document_id)->revision()==capture_revision&&
                        state.sheets.front().dimensions==original_dimensions,
                        "Drawing guide capture changed the document or Undo history");
                }
                zima::app::apply_application_translations(*qApp,saved_settings);
            }
            window.select_view_for_test(original.id);action("editDrawingViewAction")->trigger();flush();properties=dialog();
            properties->findChild<QDoubleSpinBox*>("drawingRotationHorizontal")->setValue(17);
            properties->findChild<QDoubleSpinBox*>("drawingRotationVertical")->setValue(-23);
            properties->findChild<QDoubleSpinBox*>("drawingRotationRoll")->setValue(31);
            properties->grab().save("build/drawing-view-properties.png");
            auto* scroll=properties->findChild<QWidget*>("drawingViewPropertiesScroll");
            auto* buttons=properties->findChild<QDialogButtonBox*>();
            require(scroll&&buttons&&buttons->mapTo(properties,QPoint{}).y()-scroll->mapTo(properties,QPoint(0,scroll->height())).y()<50,
                "View Properties leaves unused space below its scrolling controls");
            properties->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            require(state.sheets.front().dimensions.empty(),"Committed rotation retained Drawing dimensions in parent or projected child");
            zima::kernel::OcctKernel history_kernel;auto history_path=std::filesystem::current_path();zima::command_host::Host history(workspace,history_kernel,history_path);
            require(history.execute({{"command","undo"}}).ok,"Rotation Undo failed");window.edit_workspace_document(drawing.document_id);flush();
            require(state.sheets.front().dimensions==original_dimensions,"Rotation Undo did not restore dimensions");
            require(history.execute({{"command","redo"}}).ok,"Rotation Redo failed");window.edit_workspace_document(drawing.document_id);flush();
            require(state.sheets.front().dimensions.empty(),"Rotation Redo retained dimensions");
            const auto expected=zima::drawing::rotated_camera(saved_camera,17,-23,31);
            const auto actual=state.sheets.front().views.front().camera;
            require(std::abs(actual.horizontal.x-expected.horizontal.x)+std::abs(actual.horizontal.y-expected.horizontal.y)+std::abs(actual.horizontal.z-expected.horizontal.z)<1e-9,"In-plane angle did not commit");
            require(std::abs(actual.depth.x-expected.depth.x)+std::abs(actual.depth.y-expected.depth.y)+std::abs(actual.depth.z-expected.depth.z)<1e-9,"Typed non-quarter rotation did not commit");
            window.select_view_for_test(original.id);action("editDrawingViewAction")->trigger();flush();properties=dialog();
            properties->findChild<QPushButton*>("drawingEditBreaks")->click();flush();
            auto* break_editor=dynamic_cast<zima::app::DrawingBreakEditor*>(window.findChild<QDialog*>("drawingBreakEditor"));require(break_editor&&break_editor->isVisible()&&!properties->isVisible(),"View Properties did not open isolated break editor");
            auto* break_canvas=dynamic_cast<zima::app::BreakEditorCanvas*>(break_editor->findChild<QWidget*>("drawingBreakCanvas"));break_canvas->grab();
            auto* break_table=break_editor->findChild<QTableWidget*>("drawingBreakTable");
            click(break_table->viewport(),break_table->visualItemRect(break_table->item(0,2)).center());click(break_canvas,{break_canvas->width()*.4,break_canvas->height()*.5});
            click(break_table->viewport(),break_table->visualItemRect(break_table->item(0,3)).center());click(break_canvas,{break_canvas->width()*.6,break_canvas->height()*.5});
            break_editor->buttons()->button(QDialogButtonBox::Ok)->click();flush();
            if(!properties->isVisible()||!state.find_view(original.id)->breaks.empty()) {
                if(break_editor&&break_editor->isVisible()) {
                    break_editor->grab().save("build/drawing-break-fusion-failure.png");
                    for(const auto* label:break_editor->findChildren<QLabel*>())if(label->isVisible())std::cerr<<label->text().toStdString()<<'\n';
                }
                throw std::runtime_error("Break editor did not return an uncommitted View Properties draft");
            }
            properties->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();require(state.find_view(original.id)->breaks.size()==1,"View Properties did not commit break");
            std::cout<<"Drawing rotation and guide inputs, isolated break editor integration, preview, Cancel, OK and projected children passed\n";return 0;
        }

        require(std::abs(state.sheets.front().views.front().camera.depth.x+1)<1e-9,"Cancel changed the saved camera");
        action("editDrawingSheetAction")->trigger(); flush();
        QDialog* sheet_properties{};
        for(auto* candidate:window.findChildren<QDialog*>()) if(candidate->isVisible()) sheet_properties=candidate;
        require(sheet_properties,"Sheet properties did not open");
        sheet_properties->findChild<QDoubleSpinBox*>()->setValue(0.25);
        mouse(canvas,QEvent::MouseButtonPress,right,Qt::MiddleButton,Qt::MiddleButton);
        mouse(canvas,QEvent::MouseButtonRelease,right,Qt::MiddleButton,Qt::NoButton);
        require(sheet_properties->isVisible(),"Short MMB committed sheet properties");
        mouse(canvas,QEvent::MouseButtonDblClick,right,Qt::MiddleButton,Qt::MiddleButton);flush();
        require(state.sheets.front().views.front().scale==0.5 && state.sheets.front().views.back().scale==0.25,
            "Sheet scale did not update inherited views independently of local scale");
        const auto directory=std::filesystem::current_path()/"Projects/test/drawing-ui";
        std::filesystem::create_directories(directory);
        const auto file=directory/"view-workflow.drwz";
        state.save(file); const auto reopened=zima::drawing::DrawingDocument::load(file);
        require(reopened.sheets.front().views.front().show_caption && !reopened.sheets.front().views.front().use_sheet_scale &&
            reopened.sheets.front().views.front().scale==0.5,"View caption/local scale did not survive reopening");
        require(reopened.sheets.front().views.front().caption_position==state.sheets.front().views.front().caption_position,"Caption position did not survive reopening");
        require(std::abs(reopened.sheets.front().views.front().camera.depth.x+1)<1e-9,"Custom camera did not survive reopening");
        // Both pickers must start at the owner-provided global Formats directory.
        window.set_formats_directory(QString::fromStdString(directory.string()));
        for(const auto* name:{"drawingAddFormatButton","drawingAddTitleBlockButton"}) {
            bool correct=false;
            QTimer picker_ready;picker_ready.setInterval(10);
            QObject::connect(&picker_ready,&QTimer::timeout,&window,[&] {
                if(auto* picker=qobject_cast<QFileDialog*>(QApplication::activeModalWidget());picker&&picker->isVisible()) {
                    picker_ready.stop();
                    correct=QDir(picker->directory()).canonicalPath()==QDir(QString::fromStdString(directory.string())).canonicalPath();
                    picker->reject();
                }
            });
            picker_ready.start();
            window.findChild<QPushButton*>(name)->click(); flush();
            require(correct,"Template picker ignored global Formats directory");
        }
        window.grab().save(QString::fromStdString((directory/"drawing-workflow.png").string()));
        require(workspace.open_part(part.document_id)->session.revision()==0,"Drawing interaction modified the source Part");
        {
            auto model=workspace.open_part(part.document_id)->session.document();
            model.user_parameter_order={"stock","name","drawn_by","standard","revision"};
            model.user_parameter_labels["stock"]["cs"]="polotovar";
            model.user_parameters["name"]="First component";
            model.user_parameter_values["name"][""]="First component";
            model.user_parameter_labels["name"]["cs"]="nazev";
            model.user_parameters["drawn_by"]="Original author";
            model.user_parameter_values["drawn_by"][""]="Original author";
            model.user_parameter_labels["drawn_by"]["cs"]="kreslil";
            workspace.open_part(part.document_id)->session.commit(model,{cache});
            const auto revision=workspace.open_part(part.document_id)->session.revision();
            const auto library=std::filesystem::path(__FILE__).parent_path().parent_path().parent_path()/"tests/fixtures/drawing-library/ZE-TITLE-BLOCK-CS.tblz";
            window.load_title_block_for_test(library);flush();
            require(!state.sheets.front().title_block_fields.empty(),"Library title block did not insert");
            auto* edit=action("editDrawingTitleBlockAction");
            const auto field_center=window.title_field_center_for_test("DRAWN_BY");require(field_center.has_value(),"Title field has no rendered hit area");
            mouse(canvas,QEvent::MouseMove,*field_center,Qt::NoButton,Qt::NoButton);
            click(canvas,*field_center);
            mouse(canvas,QEvent::MouseButtonDblClick,*field_center,Qt::LeftButton,Qt::LeftButton);flush();
            auto* d=window.findChild<QDialog*>("drawingTitleBlockProperties");require(d,"Title block dialog missing");
            auto* author=d->findChild<QLineEdit*>("titleBlockField:DRAWN_BY");
            require(author && author->text()=="Original author"&&!author->isReadOnly(),"Title block did not read model Parameters");
            const auto editor_y=[](QDialog* props,const char* id){auto* editor=props->findChild<QLineEdit*>(id);require(editor,"Missing ordered title editor");return editor->mapTo(props,QPoint{}).y();};
            require(editor_y(d,"titleBlockField:parameter:polotovar")<editor_y(d,"titleBlockField:NAME")&&editor_y(d,"titleBlockField:NAME")<editor_y(d,"titleBlockField:DRAWN_BY"),"Title block ignored source Parameters order");
            auto* separator=d->findChild<QWidget*>("titleBlockValuesSeparator");auto* local=d->findChild<QComboBox*>("titleBlockChoices:ACCURACY");
            require(separator&&local&&editor_y(d,"titleBlockField:DRAWN_BY")<separator->mapTo(d,QPoint{}).y()&&separator->mapTo(d,QPoint{}).y()<local->mapTo(d,QPoint{}).y(),"Title-only values are not separated below file parameters");
            window.grab().save(QString::fromStdString((directory/"drawing-title-properties.png").string()));
            author->setText("Discard");d->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();
            require(workspace.open_part(part.document_id)->session.revision()==revision,"Title block Cancel changed model");
            edit->trigger();flush();d=window.findChild<QDialog*>("drawingTitleBlockProperties");
            d->findChild<QLineEdit*>("titleBlockField:DRAWN_BY")->setText("New author");
            d->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            require(workspace.open_part(part.document_id)->session.document().user_parameter_values.at("drawn_by").at("")=="New author", "Title block did not write back to model Parameters");
            require(workspace.open_part(part.document_id)->session.revision()==revision+1,"Title block must create one source revision");
            workspace.open_part(part.document_id)->session.undo();
            require(workspace.open_part(part.document_id)->session.document().user_parameters.at("drawn_by")=="Original author","Source Undo failed after title-block edit");
            auto assembly=zima::assembly::AssemblyDocument::create_default();
            assembly.user_parameter_order=model.user_parameter_order;assembly.user_parameters=model.user_parameters;assembly.user_parameter_labels=model.user_parameter_labels;assembly.user_parameter_values=model.user_parameter_values;
            auto second=zima::document::PartDocument::create_default();
            second.user_parameter_order={"drawn_by","name","stock"};
            second.user_parameter_labels=model.user_parameter_labels;
            second.user_parameters["name"]="Second component";
            second.user_parameter_values["name"][""]="Second component";
            second.user_parameter_labels["name"]["cs"]="nazev";
            workspace.add_part(second,{cache},"second.prtz");
            auto repeated=zima::assembly::AssemblyDocument::create_part_occurrence("First",part.document_id,"source.prtz",cache);
            assembly.components.push_back(repeated);
            repeated.occurrence_id="repeated-hidden";repeated.visible=false;assembly.components.push_back(repeated);
            assembly.components.push_back(zima::assembly::AssemblyDocument::create_part_occurrence("Second",second.document_id,"second.prtz",cache));
            repeated.occurrence_id="suppressed-tool";repeated.suppressed=true;assembly.components.push_back(repeated);
            workspace.add_assembly(assembly,std::filesystem::absolute(directory/"source.asmz"));
            auto assembly_drawing=zima::drawing::DrawingDocument::create_default();
            assembly_drawing.add_data_source({assembly.document_id,"source.asmz",assembly.name});
            workspace.add_drawing(assembly_drawing,std::filesystem::absolute(directory/"source.drwz"));
            window.edit_workspace_document(assembly_drawing.document_id);
            window.load_title_block_for_test(library);edit->trigger();flush();
            d=window.findChild<QDialog*>("drawingTitleBlockProperties");require(d,"Assembly title block missing");
            require(d->findChild<QLineEdit*>("titleBlockField:DRAWN_BY")->text()=="Original author","Assembly Parameters were not read before view insertion");
            d->findChild<QLineEdit*>("titleBlockField:DRAWN_BY")->setText("Assembly author");
            d->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            if(auto* pending=window.findChild<QDialog*>("drawingTitleBlockProperties"))throw std::runtime_error(pending->findChild<QLabel*>("titleBlockError")->text().toStdString());
            require(workspace.open_assembly(assembly.document_id)->session.document().user_parameters.at("drawn_by")=="Assembly author","Title block wrote to wrong source");
            action("insertDrawingViewAction")->trigger();click(canvas,canvas->rect().center());flush();
            require(dialog(),"Assembly view placement has no Properties");
            dialog()->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            const auto& bom_sheet=window.document_for_test().sheets.front();
            require(bom_sheet.bom_rows.size()==2 && bom_sheet.bom_rows[0].quantity==2 && bom_sheet.bom_rows[1].quantity==1,
                "Assembly BOM must group repeated/hidden components and omit suppressed components");
            zima::drawing::TitleBlockContext bom_context;
            const auto layout=zima::drawing::title_block_layout(bom_sheet,bom_context);
            const auto first=std::ranges::find(layout.texts,std::string("First component"),&zima::drawing::TemplateText::text);
            const auto second_row=std::ranges::find(layout.texts,std::string("Second component"),&zima::drawing::TemplateText::text);
            require(first!=layout.texts.end() && second_row!=layout.texts.end() &&
                std::abs(std::abs(first->position.y-second_row->position.y)-bom_sheet.repeat_regions.front().step)<1e-6,
                "Purple BOM region did not create separate rows with each Part's Parameters");
            window.grab().save(QString::fromStdString((directory/"assembly-bom-rows.png").string()));
            const auto row_center=window.title_field_center_for_test(second_row->field_id);
            require(row_center.has_value(),"Repeated BOM cell has no edit target");
            click(canvas,*row_center);mouse(canvas,QEvent::MouseButtonDblClick,*row_center,Qt::LeftButton,Qt::LeftButton);flush();
            d=window.findChild<QDialog*>("drawingTitleBlockProperties");require(d,"BOM row editor missing");
            auto* row_name=d->findChild<QLineEdit*>("titleBlockField:NAME");
            require(d->findChild<QLineEdit*>("titleBlockField:DRAWN_BY")&&d->findChild<QLineEdit*>("titleBlockField:parameter:polotovar"),"BOM cell did not open the complete title-block table");
            require(row_name&&row_name->selectedText()==row_name->text(),"BOM cell did not focus its parameter in the complete table");
            require(row_name&&!row_name->isReadOnly()&&row_name->text()=="Second component","BOM edit did not resolve its exact source Part");
            require(editor_y(d,"titleBlockField:DRAWN_BY")<editor_y(d,"titleBlockField:NAME")&&editor_y(d,"titleBlockField:NAME")<editor_y(d,"titleBlockField:parameter:polotovar"),"BOM table used parent order instead of its source Part order");
            row_name->setText("Second revised");d->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            require(workspace.open_part(second.document_id)->session.document().user_parameters.at("name")=="Second revised","BOM name did not write back to its Part");
            require(workspace.open_part(part.document_id)->session.document().user_parameters.at("name")=="First component"&&workspace.open_assembly(assembly.document_id)->session.document().user_parameters.at("name")=="First component","BOM edit modified another Part or its parent Assembly");
            require(window.document_for_test().sheets.front().bom_rows[1].parameters.at("name")=="Second revised"&&window.document_for_test().sheets.front().bom_rows[0].quantity==2,"BOM metadata or quantity failed to refresh");
            // An imported Assembly may have only quantity. Missing template
            // references belong below the rule until the source gains them.
            auto sparse=zima::assembly::AssemblyDocument::create_default();
            sparse.user_parameter_order={"mnozstvi"};sparse.user_parameters={{"mnozstvi","20"}};
            sparse.user_parameter_values={{"mnozstvi",{{"","20"}}}};sparse.user_parameter_labels.clear();
            workspace.add_assembly(sparse,directory/"sparse.asmz");
            auto sparse_drawing=zima::drawing::DrawingDocument::create_default();
            sparse_drawing.add_data_source({sparse.document_id,"sparse.asmz",sparse.name});
            workspace.add_drawing(sparse_drawing,directory/"sparse.drwz");
            window.edit_workspace_document(sparse_drawing.document_id);window.load_title_block_for_test(library);
            edit->trigger();flush();d=window.findChild<QDialog*>("drawingTitleBlockProperties");require(d,"Sparse title dialog missing");
            separator=d->findChild<QWidget*>("titleBlockValuesSeparator");require(separator,"Sparse title separator missing");
            require(editor_y(d,"titleBlockField:ASSEMBLY_QUANTITY")<separator->mapTo(d,QPoint{}).y()&&
                editor_y(d,"titleBlockField:NAME")>separator->mapTo(d,QPoint{}).y(),"Missing source name was grouped with existing parameters");
            const auto sparse_revision=workspace.open_assembly(sparse.document_id)->session.revision();
            const auto drawing_revision=workspace.open_drawing(sparse_drawing.document_id)->revision();
            d->findChild<QLineEdit*>("titleBlockField:NAME")->setText("Discard on tab switch");
            window.hide();flush();window.show();flush();
            require(!window.findChild<QDialog*>("drawingTitleBlockProperties")&&
                workspace.open_assembly(sparse.document_id)->session.revision()==sparse_revision&&
                workspace.open_drawing(sparse_drawing.document_id)->revision()==drawing_revision,
                "Leaving the Drawing workspace retained title properties or committed pending edits");
            sparse.user_parameter_order.insert(sparse.user_parameter_order.begin(),"name");
            sparse.user_parameters["name"]="New cylinder name";sparse.user_parameter_values["name"][""]="New cylinder name";
            sparse.user_parameter_labels["name"]["cs"]="nazev";
            const auto published_name=window.title_field_text_for_test("NAME");
            workspace.open_assembly(sparse.document_id)->session.commit(sparse);
            window.edit_workspace_document(sparse_drawing.document_id);
            require(window.title_field_text_for_test("NAME")==published_name,
                "Reactivating a Drawing implicitly updated its title block");
            auto* update_title=window.findChild<QAction*>("regenerateDrawingViewAction");
            require(update_title&&update_title->isEnabled(),"A Drawing with only a title block cannot regenerate");
            update_title->trigger();flush();
            require(workspace.open_drawing(sparse_drawing.document_id)->revision()==drawing_revision,
                "Refreshing title-block metadata created a Drawing edit");
            require(window.title_field_text_for_test("NAME")==std::optional<std::string>{"New cylinder name"},"Unsaved source parameter did not reach the title block");
            edit->trigger();flush();d=window.findChild<QDialog*>("drawingTitleBlockProperties");require(d,"Updated title dialog missing");
            separator=d->findChild<QWidget*>("titleBlockValuesSeparator");require(separator,"Updated title separator missing");
            require(editor_y(d,"titleBlockField:NAME")<editor_y(d,"titleBlockField:ASSEMBLY_QUANTITY")&&
                editor_y(d,"titleBlockField:ASSEMBLY_QUANTITY")<separator->mapTo(d,QPoint{}).y(),"New source name did not adopt source order above the rule");
            d->findChild<QLineEdit*>("titleBlockField:NAME")->setText("Discard between drawings");
            window.edit_workspace_document(assembly_drawing.document_id);flush();
            require(!window.findChild<QDialog*>("drawingTitleBlockProperties")&&
                workspace.open_assembly(sparse.document_id)->session.document().user_parameters.at("name")=="New cylinder name",
                "Switching Drawing documents retained or committed title properties");
        }
        {
        // A tilted foreground face can have a smaller mean depth and must
        // still cover the flat face at the near end, in either input order.
        zima::drawing::DrawingView depth_view;
        zima::drawing::ProjectedTriangle tilted,flat;
        tilted.points=flat.points={zima::drawing::Point2{0,0},{10,0},{0,10}};
        tilted.vertex_depths={10,-10,-10};tilted.light=1;
        flat.vertex_depths={0,0,0};flat.light=0.5;
        depth_view.projected_triangles={tilted,flat};
        const auto depth_image=zima::app::drawing_shaded_fill(depth_view,QRectF(0,0,10,10),10);
        require(qRed(depth_image.pixel(5,94))==185&&qRed(depth_image.pixel(60,89))==92,
            "Shaded fill used triangle mean depth instead of local visibility");
        zima::test::edit_published(depth_view.projected_triangles,[&](auto& values){std::reverse(values.begin(),values.end());});
        require(zima::app::drawing_shaded_fill(depth_view,QRectF(0,0,10,10),10)==depth_image,
            "Shaded visibility depends on triangle ordering");
        // Export the same persisted view styles to a physical-size multipage PDF.
        auto print_document=zima::drawing::DrawingDocument::create_default();
        auto& print_sheet=print_document.sheets.front();
        print_sheet.thick_line_mm=0.5;print_sheet.thin_line_mm=0.25;
        for(int i=0;i<4;++i) {
            const auto pen=std::array{zima::drawing::DrawingPen::White,zima::drawing::DrawingPen::Red,zima::drawing::DrawingPen::Yellow,zima::drawing::DrawingPen::Green}[i];
            print_sheet.title_block_lines.push_back({{130,78.0-i*6},{80,78.0-i*6},pen});
        }
        zima::kernel::OcctKernel print_kernel;
        const auto bodies=print_kernel.evaluate_history({{"print-cylinder",zima::test::CircularExtrusion{10,20},zima::kernel::BooleanOperation::Add}});
        const auto& cylinder=bodies.back().mesh;
        auto print_source=zima::document::PartDocument::create_default();
        workspace.add_part(print_source,bodies);
        const auto outline=zima::drawing::project_edges(cylinder,zima::drawing::ViewOrientation::Front);
        int generators=0;
        for(const auto& edge:outline)if(edge.silhouette&&!edge.hidden)for(std::size_t i=1;i<edge.points.size();++i)
            if(std::abs(edge.points[i].y-edge.points[i-1].y)>19.9)++generators;
        require(generators==2,"Calculated cylinder lost its two silhouette generators");
        for(const double y:{0.0,20.0})for(int sample=-99;sample<=99;++sample) {
            const double x=sample/10.0;
            const bool covered=std::ranges::any_of(outline,[&](const auto& edge) {
                if(edge.hidden)return false;
                for(std::size_t i=1;i<edge.points.size();++i)if(std::abs(edge.points[i-1].y-y)<1e-6&&std::abs(edge.points[i].y-y)<1e-6&&
                    x>=std::min(edge.points[i-1].x,edge.points[i].x)-1e-6&&x<=std::max(edge.points[i-1].x,edge.points[i].x)+1e-6)return true;
                return false;
            });
            require(covered,"Calculated cylinder rim contains visible gaps");
        }
        for(int i=0;i<4;++i) {
            auto view=zima::drawing::DrawingDocument::create_view(print_source.document_id, {},cylinder,
                i==0?zima::drawing::ViewOrientation::Front:zima::drawing::ViewOrientation::Isometric);
            view.display_style=static_cast<zima::drawing::DisplayStyle>(i);
            view.x=i%2?60:150;view.y=i<2?220:120;view.scale=2;
            view.show_caption=true;view.name=std::array{"Visible", "Hidden dashed", "Shaded + edges", "Shaded"}[i];
            print_sheet.views.push_back(view);
        }
        const auto box=print_kernel.evaluate_history({{"tangent-box",zima::test::ProfilePrism{30,25,20},zima::kernel::BooleanOperation::Add}});
        const auto selected_edge=std::ranges::find_if(box.back().mesh.edges,[](const auto& edge){return edge.reference.valid()&&!edge.parameter_seam;});
        require(selected_edge!=box.back().mesh.edges.end(),"Box has no fillet selection");
        const auto rounded=print_kernel.evaluate_history({
            {"tangent-box",zima::test::ProfilePrism{30,25,20},zima::kernel::BooleanOperation::Add},
            {"tangent-fillet",zima::kernel::FilletRequest{{selected_edge->reference},3},zima::kernel::BooleanOperation::Add}});
        auto rounded_source=zima::document::PartDocument::create_default();workspace.add_part(rounded_source,rounded);
        auto tangent_view=zima::drawing::DrawingDocument::create_view(rounded_source.document_id, {},rounded.back().mesh,zima::drawing::ViewOrientation::Isometric);
        require(std::ranges::any_of(tangent_view.projected_edges,[](const auto& edge){return edge.tangent;}),"Actual OCCT fillet lost tangent boundary classification");
        const auto box_edges=zima::drawing::project_edges(box.back().mesh,zima::drawing::ViewOrientation::Isometric);
        require(std::ranges::none_of(box_edges,[](const auto& edge){return edge.tangent;}),"Sharp box edges were classified as tangent");
        for(int i=0;i<3;++i) {
            auto view=tangent_view;view.id="tangent-example-"+std::to_string(i);view.x=165-65*i;view.y=33;view.scale=0.8;
            view.tangent_edge_style=static_cast<zima::drawing::TangentEdgeStyle>(i);view.display_style=zima::drawing::DisplayStyle::HiddenEdges;
            view.show_caption=true;view.name=std::array{"Tangent thick","Tangent thin","Tangent off"}[i];print_sheet.views.push_back(view);
        }
        auto second_sheet=print_sheet;second_sheet.id="print-second";second_sheet.format=zima::drawing::SheetFormat::A3;
        for(auto& view:second_sheet.views)view.id+="-second-sheet";
        second_sheet.views[1].hidden_edge_style=zima::drawing::HiddenEdgeStyle::Gray;second_sheet.views[1].name="Hidden gray";
        print_document.sheets.push_back(second_sheet);
        workspace.add_drawing(print_document);window.edit_workspace_document(print_document.document_id);flush();
        window.export_pdf(directory/"view-styles.pdf");
        require(std::filesystem::file_size(directory/"view-styles.pdf")>1000,"PDF output is empty");
        print_document.save(directory/"view-styles.drwz");
        const auto reopened=zima::drawing::DrawingDocument::load(directory/"view-styles.drwz");
        require(reopened.sheets.size()==2&&reopened.sheets[1].views[1].hidden_edge_style==zima::drawing::HiddenEdgeStyle::Gray&&
            reopened.sheets[0].views[3].display_style==zima::drawing::DisplayStyle::Shaded&&reopened.sheets[0].thick_line_mm==0.5,
            "Drawing view/print settings did not persist");
        window.grab().save(QString::fromStdString((directory/"view-styles.png").string()));
        }
        {
            auto source=zima::document::PartDocument::create_default();auto box=zima::test::rectangular_feature(source,{100,80,50});source.history={box};
            zima::document::BodyHistoryGraph graph;const auto body=graph.create_body("Source");graph.insert({zima::document::PartHistoryKind::Feature,box.id});graph.activate({});source.set_body_history(graph);
            zima::kernel::OcctKernel kernel;const auto calculated=kernel.evaluate_history(source.kernel_operations());
            const auto source_path=directory/"linked-source.prtz";source.save(source_path,calculated);workspace.add_part(source,calculated,source_path);
            auto drawing=zima::drawing::DrawingDocument::create_default();drawing.source_document_id=source.document_id;drawing.source_path=source_path;
            for(int i=0;i<2;++i) {
                if(i) {auto sheet=zima::drawing::DrawingDocument::create_default().sheets.front();drawing.sheets.push_back(sheet);}
                for(int j=0;j<2;++j)drawing.sheets[i].views.push_back(zima::drawing::DrawingDocument::create_view(source.document_id,source_path,calculated.back().mesh,static_cast<zima::drawing::ViewOrientation>(j)));
            }
            workspace.add_drawing(drawing);window.edit_workspace_document(drawing.document_id);window.select_view({});flush();
            auto* regenerate=window.findChild<QAction*>("regenerateDrawingViewAction");require(regenerate&&regenerate->isEnabled(),"Drawing regeneration requires a selected view");
            auto* part=workspace.open_part(source.document_id);auto deleted=part->session.document();deleted.erase_history_object(body);part->session.commit(deleted,{});
            regenerate->trigger();flush();
            for(const auto& sheet:window.document_for_test().sheets)for(const auto& view:sheet.views)
                require(view.projected_edges.empty()&&view.projected_triangles.empty(),"Regenerate retained deleted geometry or used the stale saved Part");
            part->session.undo();regenerate->trigger();flush();
            for(const auto& sheet:window.document_for_test().sheets)for(const auto& view:sheet.views)
                require(!view.projected_triangles.empty(),"Undo source followed by Regenerate did not restore all linked views");
        }
        {
            // Regeneration pulls changed cuts from memory, but derives camera
            // orientation only from the view's projection tree, never the cut.
            auto source=zima::document::PartDocument::create_default();auto box=zima::test::rectangular_feature(source,{100,80,50});source.history={box};
            zima::document::BodyHistoryGraph graph;static_cast<void>(graph.create_body("Projection source"));graph.insert({zima::document::PartHistoryKind::Feature,box.id});graph.activate({});source.set_body_history(graph);
            zima::kernel::OcctKernel kernel;const auto calculated=kernel.evaluate_history(source.kernel_operations());
            auto section=zima::document::create_section();static_cast<void>(section.sketch.add_segment(-20,0,20,0.185847));source.sections={section};
            const auto source_path=directory/"projection-source.prtz";source.save(source_path,calculated);workspace.add_part(source,calculated,source_path);auto fixture=zima::drawing::DrawingDocument::create_default();fixture.sheets.clear();
            for(const auto method:{zima::drawing::ProjectionMethod::FirstAngle,zima::drawing::ProjectionMethod::ThirdAngle}) {
                auto sheet=zima::drawing::DrawingDocument::create_default().sheets.front();sheet.projection_method=method;
                auto root=zima::drawing::DrawingDocument::create_view(source.document_id,source_path,calculated.back().mesh,zima::drawing::ViewOrientation::Front);root.section_id=section.id;root.section_snapshot=section;root.crop=zima::drawing::ViewCrop{zima::drawing::ViewCropShape::Ellipse,{0,0},{{10,6}}};
                auto child=zima::drawing::DrawingDocument::create_view(source.document_id,source_path,calculated.back().mesh,zima::drawing::ViewOrientation::Isometric);child.parent_view_id=root.id;child.projection_direction=zima::drawing::ProjectionDirection::Left;
                auto nested=zima::drawing::DrawingDocument::create_view(source.document_id,source_path,calculated.back().mesh,zima::drawing::ViewOrientation::Isometric);nested.parent_view_id=child.id;nested.projection_direction=zima::drawing::ProjectionDirection::Top;
                sheet.views={nested,child,root};fixture.sheets.push_back(sheet);
            }
            workspace.add_drawing(fixture);window.edit_workspace_document(fixture.document_id);flush();
            const auto stale_camera=fixture.sheets.front().views.front().camera;
            require(window.document_for_test().sheets.front().views.front().camera.depth==stale_camera.depth,"Activation implicitly regenerated a projection camera");
            auto* opened=workspace.open_part(source.document_id);auto changed=opened->session.document();changed.sections.front().sketch.points.back().y=6;opened->session.commit(changed,calculated);
            const auto source_revision=opened->session.revision();action("regenerateDrawingViewAction")->trigger();flush();
            for(const auto& sheet:window.document_for_test().sheets) {
                const auto& root=sheet.views.back();const auto front=zima::drawing::standard_camera(zima::drawing::ViewOrientation::Front);
                require(root.camera.horizontal==front.horizontal&&root.camera.vertical==front.vertical&&root.camera.depth==front.depth,"Changed Section tilted the primary view");
                require(root.section_snapshot->sketch.points.back().y==6,"Regenerate missed the unsaved cut change");
                require(root.crop&&root.crop->points.front().x==10&&root.crop->points.front().y==6,"Section regeneration lost its local crop");
                for(const auto& view:sheet.views)if(!view.parent_view_id.empty()) {
                    const auto* parent=window.document_for_test().find_view(view.parent_view_id);const auto expected=zima::drawing::projected_camera(parent->camera,view.projection_direction,sheet.projection_method);
                    require(view.camera.horizontal==expected.horizontal&&view.camera.vertical==expected.vertical&&view.camera.depth==expected.depth,"Regenerate did not update nested projection cameras parent-first");
                    const auto& a=parent->camera.depth;const auto& b=view.camera.depth;require(std::abs(a.x*b.x+a.y*b.y+a.z*b.z)<1e-12,"Projected view is not perpendicular to its parent");
                    const auto edges=zima::drawing::project_edges(calculated.back().mesh,expected);
                    auto output=view;zima::drawing::prepare_output_view(output);
                    require(output.projected_edges.size()==edges.size()&&!edges.empty()&&output.projected_edges.front().points==edges.front().points,"Projected geometry uses a stale camera");
                }
            }
            require(opened->session.revision()==source_revision,"Drawing regeneration modified the source Part");
            window.document_for_test().save(directory/"section-independent-camera.drwz");
            const auto reopened=zima::drawing::DrawingDocument::load(directory/"section-independent-camera.drwz");
            require(reopened.sheets.front().views.back().camera.depth==zima::drawing::standard_camera(zima::drawing::ViewOrientation::Front).depth,"Fixed Section camera did not survive reopening");
        }
        {
            // A right-hand projected view must offer its cutting trace even
            // when both endpoints of the Section sketch project to one point.
            zima::kernel::OcctKernel kernel;const auto box=kernel.evaluate_history({{"side-trace-box",zima::test::ProfilePrism{30,20,40},zima::kernel::BooleanOperation::Add}});
            auto fixture=zima::drawing::DrawingDocument::create_default();auto root=zima::drawing::DrawingDocument::create_view(part.document_id,"source.prtz",box.back().mesh,zima::drawing::ViewOrientation::Front);root.x=150;root.y=150;
            auto side=zima::drawing::DrawingDocument::create_view(part.document_id,"source.prtz",box.back().mesh,zima::drawing::ViewOrientation::Left);side.parent_view_id=root.id;side.projection_direction=zima::drawing::ProjectionDirection::Right;side.x=65;side.y=150;
            side.camera=zima::drawing::projected_camera(root.camera,side.projection_direction,fixture.sheets.front().projection_method);side.projected_edges=zima::drawing::project_edges(box.back().mesh,side.camera);side.projected_triangles=zima::drawing::project_triangles(box.back().mesh,side.camera);
            auto section=zima::document::create_section();static_cast<void>(section.sketch.add_segment(-10,0,10,0));side.section_markers={section};fixture.sheets.front().views={root,side};workspace.add_drawing(fixture);window.edit_workspace_document(fixture.document_id);flush();
            const auto point=window.annotation_handle_for_test(section.id);require(point.has_value(),"Side projected trace has no visible manipulation handle");
            mouse(canvas,QEvent::MouseButtonPress,*point,Qt::LeftButton,Qt::LeftButton);mouse(canvas,QEvent::MouseMove,*point+QPointF(0,20),Qt::NoButton,Qt::LeftButton);require(canvas->property("annotationSnapActive").toBool(),"Section end guide snap feedback missing");mouse(canvas,QEvent::MouseButtonRelease,*point+QPointF(0,20),Qt::LeftButton,Qt::NoButton);
            const auto moved=window.annotation_handle_for_test(section.id);require(moved&&std::abs(moved->x()-point->x())<1e-6&&std::abs(moved->y()-point->y()-20)<=6.01,"Side trace snap changed its direction or exceeded tolerance");
            {
                workspace.activate(fixture.document_id);workspace.display_top_level(fixture.document_id);
                auto label_directory=std::filesystem::current_path();zima::command_host::Host host(workspace,kernel,label_directory);
                const auto run=[&](const char* name,zima::commands::Json args=zima::commands::Json::object()) {
                    auto result=host.execute({{"command",name},{"arguments",std::move(args)}});if(!result.ok)throw std::runtime_error(std::string(name)+": "+result.code+": "+result.message);return result.data;
                };
                const auto offsets=window.document_for_test().find_view(side.id)->section_marker_offsets.at(section.id);
                require(run("drawing.view.labels.get",{{"view",side.id}}).at("markers")[0].at("offsets_mm")==zima::commands::Json(offsets),"CLI query lost the GUI Section drag");
                run("drawing.view.labels.set",{{"view",side.id},{"values",{{"markers",zima::commands::Json::array({{{"section",section.id},{"offsets_mm",{offsets[0]+5,offsets[1]}}}})}}}});
                window.edit_workspace_document(fixture.document_id);flush();const auto changed=window.annotation_handle_for_test(section.id);
                require(changed&&std::abs(QLineF(*changed,*moved).length()-5*window.sheet_rectangle_for_test().height()/fixture.sheets.front().height_mm())<1e-6,"CLI Section offset did not move the visible handle by five paper millimetres");
                run("undo");window.edit_workspace_document(fixture.document_id);flush();require(QLineF(*window.annotation_handle_for_test(section.id),*moved).length()<1e-6,"CLI Section Undo lost the GUI drag");
                run("redo");window.edit_workspace_document(fixture.document_id);flush();require(QLineF(*window.annotation_handle_for_test(section.id),*changed).length()<1e-6,"CLI Section Redo lost its handle");
                run("undo");window.edit_workspace_document(fixture.document_id);flush();
            }
            window.document_for_test().save(directory/"side-trace.drwz");window.export_pdf(directory/"side-trace.pdf");window.grab().save(QString::fromStdString((directory/"side-trace.png").string()));
            require(zima::drawing::DrawingDocument::load(directory/"side-trace.drwz").find_view(side.id)->section_marker_offsets.contains(section.id),"Side trace position did not persist");
        }
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_SECTION_CAMERA_DRAWING")) {
            // Explicit diagnostic: repair only the selected drawing view's old
            // section-driven camera in a new output copy; never change its Part.
            const auto path=std::filesystem::path(qEnvironmentVariable("ZIMA_VERIFY_SECTION_CAMERA_DRAWING").toStdString());
            auto drawing=zima::drawing::DrawingDocument::load(path);
            std::vector<zima::kernel::BodyResult> calculated;auto source=zima::document::PartDocument::load(drawing.source_path,&calculated);
            require(!calculated.empty(),"Section camera fixture has no calculated Part");
            for(auto& sheet:drawing.sheets)for(auto& view:sheet.views)if(view.parent_view_id.empty()&&!view.section_id.empty())view.camera=zima::drawing::standard_camera(view.orientation);
            workspace.add_part(source,calculated,drawing.source_path);workspace.add_drawing(drawing,path);window.edit_workspace_document(drawing.document_id);window.select_view({});flush();
            action("regenerateDrawingViewAction")->trigger();flush();
            for(const auto& sheet:window.document_for_test().sheets)for(const auto& view:sheet.views) {
                if(view.parent_view_id.empty()&&!view.section_id.empty())require(view.camera.depth==zima::drawing::standard_camera(view.orientation).depth,"Saved Section camera was not restored");
                if(!view.parent_view_id.empty()) {const auto* parent=window.document_for_test().find_view(view.parent_view_id);const auto expected=zima::drawing::projected_camera(parent->camera,view.projection_direction,sheet.projection_method);require(view.camera.horizontal==expected.horizontal&&view.camera.vertical==expected.vertical&&view.camera.depth==expected.depth,"Saved projected view retained its Section tilt");}
            }
            window.document_for_test().save(directory/"section-camera-fixed.drwz");window.export_pdf(directory/"section-camera-fixed.pdf");window.grab().save(QString::fromStdString((directory/"section-camera-fixed.png").string()));
            std::cout<<"Saved Section camera restored in output copy, source Part unchanged\n";
            // Every field opens the same complete table, including cells inside
            // the BOM rectangle and the ordinary NAME field outside it.
            std::set<QString> title_editors;
            const auto complete_table=[&](QDialog* props){
                std::set<QString> names;for(auto* editor:props->findChildren<QLineEdit*>())if(editor->objectName().startsWith("titleBlockField:"))names.insert(editor->objectName());
                require(names.contains("titleBlockField:NAME")&&names.contains("titleBlockField:DRAWN_BY")&&names.contains("titleBlockField:parameter:Polotovar")&&names.contains("titleBlockField:parameter:Norma")&&names.contains("titleBlockField:parameter:Verze"),"Title-block table is incomplete");
                if(title_editors.empty())title_editors=names;else require(names==title_editors,"Clicked field changed the title-block editor contents");
            };
            const auto name_center=window.title_field_center_for_test("NAME");require(name_center.has_value(),"User title block has no ordinary NAME field");
            click(canvas,*name_center);mouse(canvas,QEvent::MouseButtonDblClick,*name_center,Qt::LeftButton,Qt::LeftButton);flush();
            auto* name_props=window.findChild<QDialog*>("drawingTitleBlockProperties");require(name_props,"Cannot open ordinary title-block NAME");complete_table(name_props);
            auto* name_editor=name_props->findChild<QLineEdit*>("titleBlockField:NAME");require(name_editor&&name_editor->selectedText()==name_editor->text(),"Ordinary NAME field was not focused");
            name_props->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();
            // Exercise the user's exact cells without writing the source file.
            for(const auto& [token,key,value]:std::vector<std::tuple<std::string,std::string,std::string>>{
                    {"Polotovar","stock","40X50-459"},{"Název","name","TEST TŘMEN"},{"Norma","standard","TEST STANDARD"},{"Verze","revision","01"}}){
                zima::drawing::TitleBlockContext context;
                const auto layout=zima::drawing::title_block_layout(window.document_for_test().sheets.front(),context);
                const auto contains_token=[&](const auto& entry){const auto tokens=zima::drawing::title_block_tokens(entry.second.expression);return std::ranges::find(tokens,token)!=tokens.end();};
                auto selected=std::ranges::find_if(layout.edit_targets,[&](const auto& entry){return entry.second.bom_row&&contains_token(entry);});
                if(selected==layout.edit_targets.end())selected=std::ranges::find_if(layout.edit_targets,contains_token);
                require(selected!=layout.edit_targets.end(),"User title-block parameter has no target");
                const auto center=window.title_field_center_for_test(selected->first);require(center.has_value(),"User title-block parameter has no hit region");
                click(canvas,*center);mouse(canvas,QEvent::MouseButtonDblClick,*center,Qt::LeftButton,Qt::LeftButton);flush();
                auto* props=window.findChild<QDialog*>("drawingTitleBlockProperties");require(props,"Cannot edit user's title-block field");
                complete_table(props);
                const auto editor_id=token=="Název"?std::string("titleBlockField:NAME"):"titleBlockField:parameter:"+token;
                auto* field=props->findChild<QLineEdit*>(QString::fromStdString(editor_id));
                require(field&&!field->isReadOnly(),"User's parameter remains read-only");
                require(field->selectedText()==field->text(),"Clicked parameter was not focused in the complete table");
                const auto revision=workspace.open_part(source.document_id)->session.revision();field->setText("DISCARD");props->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();
                require(workspace.open_part(source.document_id)->session.revision()==revision,"Title field Cancel modified source");
                action("editDrawingTitleBlockAction")->trigger();flush();props=window.findChild<QDialog*>("drawingTitleBlockProperties");field=props->findChild<QLineEdit*>(QString::fromStdString(editor_id));
                require(field,"Field cannot be reopened");field->setText(QString::fromStdString(value));props->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
                require(workspace.open_part(source.document_id)->session.document().user_parameter_values.at(key).at("")==value,"User title cell did not update source Parameters");
            }
            require(workspace.open_part(source.document_id)->session.document().user_parameters.at("mass")==source.user_parameters.at("mass"),"Title block edit changed calculated mass");
        }
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_LINKED_DRAWING")) {
            const auto path=std::filesystem::path(qEnvironmentVariable("ZIMA_VERIFY_LINKED_DRAWING").toStdString());
            auto drawing=zima::drawing::DrawingDocument::load(path);
            std::vector<zima::kernel::BodyResult> calculated;auto part=zima::document::PartDocument::load(drawing.source_path,&calculated);
            require(part.body_history.bodies().size()==1&&!calculated.empty(),"Linked fixture must contain one surviving calculated body");
            auto graph=part.body_history;auto body=graph.bodies().front();body.visible=true;graph.update_body(body);graph.activate({});part.set_body_history(graph);
            workspace.add_part(part,calculated,drawing.source_path);workspace.add_drawing(drawing,path);window.edit_workspace_document(drawing.document_id);window.select_view({});flush();
            window.findChild<QAction*>("regenerateDrawingViewAction")->trigger();flush();
            for(const auto& sheet:window.document_for_test().sheets)for(const auto& view:sheet.views)
                require(view.projected_triangles.size()==calculated.back().mesh.triangles.size()/3,"Linked fixture did not refresh every view from its current Part");
            require(!workspace.open_part(part.document_id)->session.body_context_mesh().triangles.empty(),"Surviving fixture body is still invisible");
            part.save(directory/"linked-source-fixed.prtz",calculated);
            window.document_for_test().save(directory/"linked-drawing-fixed.drwz");
            window.export_pdf(directory/"linked-drawing-fixed.pdf");
            window.grab().save(QString::fromStdString((directory/"linked-drawing-fixed.png").string()));
            std::cout<<"Linked fixture refreshed from "<<drawing.source_path<<'\n';
        }
        {
            auto fixture=zima::drawing::DrawingDocument::create_default();auto v=zima::drawing::DrawingDocument::create_view(part.document_id,"source.prtz",cache.mesh,zima::drawing::ViewOrientation::Front);
            v.measurement_geometry=zima::drawing::share_measurement_geometry({{},{{{"profile","vertex:bottom",""},{0,0,-20}},{{"profile","vertex:top",""},{0,0,20}}}});
            auto d=zima::drawing::make_drawing_dimension(v.id);d.id="handle-dimension";
            d.attachments={{zima::drawing::DimensionAttachmentKind::Point,v.measurement_geometry->points[0].source},{zima::drawing::DimensionAttachmentKind::Point,v.measurement_geometry->points[1].source}};
            // Keep the label inside the dimension span so the drag tests free
            // movement, without triggering automatic outside-label clearance.
            zima::drawing::place_drawing_dimension(v,d,0,{0,0});
            fixture.sheets.front().views={v};fixture.sheets.front().dimensions={d};workspace.add_drawing(fixture);window.edit_workspace_document(fixture.document_id);flush();
            const auto point=window.annotation_handle_for_test(d.id,0,true);require(point.has_value(),"Dimension has no manipulation point");
            mouse(canvas,QEvent::MouseMove,*point,Qt::NoButton,Qt::NoButton);click(canvas,*point);
            const auto selected_image=canvas->grab().toImage();const auto handle_pixel=(*point*selected_image.devicePixelRatio()).toPoint();
            const auto purple=selected_image.pixelColor(handle_pixel);require(purple.red()>150&&purple.blue()>200&&purple.green()<150,"Dimension handle is not purple");
            // A vertical normal-view dimension has upright text along the vertical support line, to its left.
            // Scan the glyphs immediately left of the handle, excluding the
            // support line. Thin antialiased text need not contain full RGB.
            int green_pixels=0;const auto ratio=selected_image.devicePixelRatio();
            for(int y=-int(20*ratio);y<int(20*ratio);++y)
                for(int x=-int(20*ratio);x<-int(3*ratio);++x) {
                    const auto pixel=selected_image.pixelColor(handle_pixel+QPoint(x,y));
                    // The fixture has a black background. Recover the
                    // coverage of azure ink, including antialiased glyphs
                    // that never reach half coverage on this font backend.
                    const double coverage=pixel.blue()/255.;
                    if(pixel.red()<10&&coverage>=.15&&std::abs(pixel.green()-209*coverage)<5)++green_pixels;
                }
            const bool green_dimension=green_pixels>2;
            if(!green_dimension){
                selected_image.save(QDir::tempPath()+"/zima-drawing-selected-dimension.png");
                std::cerr<<"Selected dimension handle "<<handle_pixel.x()<<','<<handle_pixel.y()<<" DPR "<<ratio<<" azure pixels "<<green_pixels<<'\n';
            }
            require(green_dimension,"Selected dimension text is not azure");
            mouse(canvas,QEvent::MouseButtonPress,*point,Qt::LeftButton,Qt::LeftButton);mouse(canvas,QEvent::MouseMove,*point+QPointF(30,20),Qt::NoButton,Qt::LeftButton);mouse(canvas,QEvent::MouseButtonRelease,*point+QPointF(30,20),Qt::LeftButton,Qt::NoButton);
            const auto moved=window.annotation_handle_for_test(d.id,0,true);require(moved&&std::abs(moved->x()-point->x()-30)<1e-6&&std::abs(moved->y()-point->y()-20)<1e-6,"Dimension handle moved opposite to the mouse");
        }
        {
            auto fixture=zima::drawing::DrawingDocument::create_default();auto root=zima::drawing::DrawingDocument::create_view(part.document_id,"source.prtz",cache.mesh,zima::drawing::ViewOrientation::Front);root.x=100;root.y=145;
            auto child=zima::drawing::DrawingDocument::create_view(part.document_id,"source.prtz",cache.mesh);child.parent_view_id=root.id;child.projection_direction=zima::drawing::ProjectionDirection::Right;child.x=40;child.y=145;
            fixture.sheets.front().views={root,child};workspace.add_drawing(fixture);window.edit_workspace_document(fixture.document_id);window.select_view(root.id);action("editDrawingViewAction")->trigger();flush();
            const auto start=*window.view_rectangle_center_for_test(root.id);
            const auto drag=[&](QPointF from,QPointF delta){mouse(canvas,QEvent::MouseButtonPress,from,Qt::LeftButton,Qt::LeftButton);mouse(canvas,QEvent::MouseMove,from+delta,Qt::NoButton,Qt::LeftButton);mouse(canvas,QEvent::MouseButtonRelease,from+delta,Qt::LeftButton,Qt::NoButton);};
            drag(start,{40,-10});auto* props=dialog();require(props,"Dragging preview closed its properties");
            const double x=props->findChild<QDoubleSpinBox*>("drawingViewX")->value(),y=props->findChild<QDoubleSpinBox*>("drawingViewY")->value();
            require(window.document_for_test().find_view(root.id)->x==root.x,"Live preview committed before OK");
            props->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            require(window.document_for_test().find_view(root.id)->x==x&&window.document_for_test().find_view(root.id)->y==y,"OK did not save the dragged preview");
            const auto child_before=*window.document_for_test().find_view(child.id);require(std::abs(child_before.x-child.x-(x-root.x))<1e-9&&std::abs(child_before.y-y)<1e-9,"Committed preview left its projected child behind");
            window.select_view(child.id);action("editDrawingViewAction")->trigger();flush();drag(*window.view_rectangle_center_for_test(child.id),{30,25});props=dialog();
            require(std::abs(props->findChild<QDoubleSpinBox*>("drawingViewY")->value()-y)<.001&&props->findChild<QDoubleSpinBox*>("drawingViewX")->value()!=child_before.x,"Projected preview escaped its alignment ray or did not move");
            props->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();
            require(window.document_for_test().find_view(child.id)->x==child_before.x&&window.document_for_test().find_view(child.id)->y==child_before.y,"Projected preview Cancel changed its saved position");
        }
        {
            const auto library=std::filesystem::current_path()/"config/symbols/general/ZE-GENERAL-EDGES-ISO13715.symz";
            const auto definition=zima::symbols::Definition::load(library);
            zima::sketcher::SymbolInstance symbol;symbol.id="independent-edges";symbol.definition=definition.serialized();symbol.variant=definition.default_variant;symbol.x=100;symbol.y=140;
            auto fixture=zima::drawing::DrawingDocument::create_default();fixture.sheets.front().title_block_symbols={symbol};
            auto copy=symbol;copy.id="second-edges";copy.y=100;fixture.sheets.front().title_block_symbols.push_back(copy);
            workspace.add_drawing(fixture);window.edit_workspace_document(fixture.document_id);flush();
            const auto open_symbol=[&] {
                const auto center=window.title_field_center_for_test("symbol:"+symbol.id);require(center.has_value(),"Symbol has no common drawing hit region");
                click(canvas,*center);mouse(canvas,QEvent::MouseButtonDblClick,*center,Qt::LeftButton,Qt::LeftButton);flush();
                auto* dialog=window.findChild<QDialog*>("symbolPropertiesDialog");require(dialog,"Drawing symbol cannot open shared properties");return dialog;
            };
            for(const QString language:{"cs","en","de","fr","ru"}) {
                QTemporaryDir translated;QSettings config(translated.filePath("config.ini"),QSettings::IniFormat);config.setValue("Application/Language",language);config.sync();
                const auto settings=zima::app::ApplicationSettings::load(translated.path());
                zima::app::apply_application_translations(*qApp,settings);
                auto* dialog=open_symbol();auto* variants=dialog->findChild<QComboBox*>("symbolVariant");
                require(variants->currentText()==settings.qt_translations.value("Vnější a vnitřní hrany"),"Factory symbol variant label is not translated");
                variants->setCurrentIndex(variants->findData("external_exceptions"));flush();
                require(!dialog->findChild<QComboBox*>("symbolField:Internal edges")->isVisible()&&!dialog->findChild<QComboBox*>("symbolField:Exception")->isVisible(),"Hidden symbol fields remained editable");
                dialog->reject();flush();
            }
            zima::app::apply_application_translations(*qApp,zima::app::ApplicationSettings::load());
            auto* props=open_symbol();
            require(!props->findChild<QCheckBox*>("symbolOverride:External edges"),"Symbol field still requires an override checkbox");
            require(props->findChild<QComboBox*>("symbolField:External edges")->isEnabled(),"Symbol field is not immediately editable");
            props->findChild<QComboBox*>("symbolField:External edges")->setCurrentText("-0.8");
            props->reject();flush();require(window.document_for_test().sheets.front().title_block_symbols.front()==symbol,"Symbol Cancel changed drawing");
            props=open_symbol();
            props->findChild<QComboBox*>("symbolField:External edges")->setCurrentText("-0.8");
            window.grab().save(QString::fromStdString((std::filesystem::current_path()/"build/drawing-symbol-properties.png").string()));
            props->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            const auto& edited=window.document_for_test().sheets.front().title_block_symbols;
            require(edited.front().text_values.at("External edges")=="-0.8"&&edited.back()==copy,"Editing one symbol changed another instance");
            require(zima::symbols::Definition::load(library).serialized()==definition.serialized(),"Drawing symbol edit modified library");
            const auto path=directory/"independent-symbols.drwz";window.document_for_test().save(path);
            require(zima::drawing::DrawingDocument::load(path).sheets.front().title_block_symbols==edited,"Edited symbol values did not survive reopen");
            require(workspace.open_drawing(fixture.document_id)->undo(),"Symbol edit has no Undo");
            window.edit_workspace_document(fixture.document_id);flush();
            require(window.document_for_test().sheets.front().title_block_symbols.front()==symbol,"Symbol Undo did not restore original values");
            require(workspace.open_drawing(fixture.document_id)->redo(),"Symbol edit has no Redo");
            window.edit_workspace_document(fixture.document_id);flush();
            require(window.document_for_test().sheets.front().title_block_symbols.front().text_values.at("External edges")=="-0.8","Symbol Redo lost edited value");
            action("removeDrawingTitleBlockAction")->trigger();flush();
            require(window.document_for_test().sheets.front().title_block_symbols.empty(),"Removing title block left its symbols behind");
        }
        {
            auto fixture=zima::drawing::DrawingDocument::create_default();
            // Printed text must honor the configured physical pen widths.
            auto& weight_sheet=fixture.sheets.front();
            weight_sheet.thick_line_mm=.5;weight_sheet.thin_line_mm=.25;
            zima::drawing::TemplateText weight_text;weight_text.text="I";weight_text.height=5;
            weight_text.font=zima::drawing_render::drawing_font_family().toStdString();weight_text.flipped=true;
            weight_text.position={160,97};weight_text.pen=zima::drawing::DrawingPen::White;
            weight_sheet.title_block_texts={weight_text};weight_text.position.x=150;weight_text.pen=zima::drawing::DrawingPen::Green;weight_sheet.title_block_texts.push_back(weight_text);
            zima::drawing_render::SheetRenderer weight_renderer;weight_renderer.set_render_sheet(&weight_sheet);
            QImage weights(1000,500,QImage::Format_ARGB32);weights.fill(Qt::white);
            {QPainter p(&weights);weight_renderer.paint_sheet(p,40,{-1800,-7600},true);}
            const auto saved_ui_font=qApp->font();auto heavier_ui_font=saved_ui_font;heavier_ui_font.setWeight(QFont::DemiBold);qApp->setFont(heavier_ui_font);
            QImage heavier_ui_output(weights.size(),weights.format());heavier_ui_output.fill(Qt::white);
            {QPainter p(&heavier_ui_output);weight_renderer.paint_sheet(p,40,{-1800,-7600},true);}
            qApp->setFont(saved_ui_font);
            require(heavier_ui_output==weights,"Application font weight changed Drawing output");
            const auto pixels=[&](int first,int last){int count=0;for(int x=first;x<last;++x)if(weights.pixelColor(x,300).red()<128)++count;return count;};
            require(std::abs(pixels(100,400)-20)<=2,"White PDF text does not follow 0.5 mm pen");
            require(std::abs(pixels(500,800)-10)<=2,"Green PDF text does not follow 0.25 mm pen");
            weights.save("build/pdf-text-weights.png");
            zima::drawing_render::export_pdf(fixture,directory/"text-pen-widths.pdf",{},nullptr,true);
            weight_sheet.title_block_texts.clear();
            zima::drawing::TitleBlockField empty;empty.id="EMPTY";empty.position={105,160};empty.height=5;empty.editable=true;empty.anchor_position=true;
            fixture.sheets.front().title_block_fields={empty};workspace.add_drawing(fixture);window.edit_workspace_document(fixture.document_id);flush();
            const auto center=window.title_field_center_for_test(empty.id);require(center.has_value(),"Empty text has no hit region");
            const auto image=canvas->grab().toImage();const auto pixel=(*center*image.devicePixelRatio()).toPoint();bool dash_visible=false;
            for(int y=-5;y<=5;++y)for(int x=-8;x<=8;++x){const auto c=image.pixelColor(pixel+QPoint(x,y));dash_visible|=c.green()>140&&c.red()<140&&c.blue()<120;}
            require(dash_visible,"Empty text placeholder is not visible");
            click(canvas,*center);mouse(canvas,QEvent::MouseButtonDblClick,*center,Qt::LeftButton,Qt::LeftButton);flush();
            auto* props=window.findChild<QDialog*>("drawingTitleBlockProperties");require(props,"Empty text cannot open its editor");
            auto* field=props->findChild<QLineEdit*>("titleBlockField:EMPTY");require(field&&field->text().isEmpty(),"Placeholder leaked into the text value");
            field->setText("Filled");props->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            require(window.document_for_test().sheets.front().title_block_fields.front().value=="Filled","Empty text could not be filled");
            action("editDrawingTitleBlockAction")->trigger();flush();props=window.findChild<QDialog*>("drawingTitleBlockProperties");props->findChild<QLineEdit*>("titleBlockField:EMPTY")->clear();props->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            window.document_for_test().save(directory/"empty-text.drwz");window.export_pdf(directory/"empty-text.pdf");
            require(zima::drawing::DrawingDocument::load(directory/"empty-text.drwz").sheets.front().title_block_fields.front().value.empty(),"Empty text did not persist as empty");
            window.grab().save(QString::fromStdString((directory/"empty-text.png").string()));
        }
        {
            auto fixture=zima::drawing::DrawingDocument::create_default();workspace.add_drawing(fixture);window.edit_workspace_document(fixture.document_id);flush();
            auto* toolbar=window.findChild<QToolBar*>("drawingToolbar");require(toolbar->actions().indexOf(action("drawingTextAction"))==toolbar->actions().indexOf(action("drawingChainDimensionAction"))+1,"Text is not below Chain dimension");
            const auto text_dialog=[&](){for(auto* d:window.findChildren<QDialog*>("drawingTextProperties"))if(d->isVisible())return d;return static_cast<QDialog*>(nullptr);};
            const auto position=canvas->rect().center();
            action("drawingTextAction")->trigger();flush();auto* props=text_dialog();require(props&&(props->windowFlags()&Qt::WindowType_Mask)==Qt::SubWindow,"Text does not use shared internal properties");
            auto* editor=props->findChild<QPlainTextEdit*>("sketchTextValue");require(editor&&editor->height()>=220,"Multiline editor is too small");editor->setPlainText("Hydraulic manifold\nDeburr all ports");click(canvas,position);
            require(window.document_for_test().sheets.front().texts.empty(),"Text preview committed before OK");props->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();require(window.document_for_test().sheets.front().texts.empty(),"Text Cancel persisted text");
            action("drawingTextAction")->trigger();flush();props=text_dialog();props->findChild<QPlainTextEdit*>("sketchTextValue")->setPlainText("Hydraulic manifold\nDeburr all ports");click(canvas,position);
            mouse(canvas,QEvent::MouseButtonPress,position,Qt::MiddleButton,Qt::MiddleButton);mouse(canvas,QEvent::MouseButtonRelease,position,Qt::MiddleButton,Qt::NoButton);require(text_dialog(),"Short middle click committed text");
            mouse(canvas,QEvent::MouseButtonDblClick,position,Qt::MiddleButton,Qt::MiddleButton);mouse(canvas,QEvent::MouseButtonRelease,position,Qt::MiddleButton,Qt::NoButton);flush();
            require(!text_dialog()&&window.document_for_test().sheets.front().texts.size()==1,"Middle double-click did not commit text");
            auto text=window.document_for_test().sheets.front().texts.front();auto center=window.title_field_center_for_test("text:"+text.id);require(center.has_value(),"Multiline text has no common hit region");
            click(canvas,*center);mouse(canvas,QEvent::MouseMove,QPointF(10,10),Qt::NoButton,Qt::NoButton);
            mouse(canvas,QEvent::MouseButtonPress,*center,Qt::LeftButton,Qt::LeftButton);mouse(canvas,QEvent::MouseMove,*center+QPointF(35,20),Qt::NoButton,Qt::LeftButton);mouse(canvas,QEvent::MouseButtonRelease,*center+QPointF(35,20),Qt::LeftButton,Qt::NoButton);
            const auto moved=window.document_for_test().sheets.front().texts.front();require(moved.presentation.position.x<text.presentation.position.x&&moved.presentation.position.y<text.presentation.position.y,"Text drag did not follow the cursor");
            require(zima::workspace::step_document_history(workspace,fixture.document_id,zima::workspace::HistoryDirection::Undo),"Text drag has no Undo");window.edit_workspace_document(fixture.document_id);flush();require(window.document_for_test().sheets.front().texts.front().presentation.position.x==text.presentation.position.x,"Text drag Undo did not restore position");
            center=window.title_field_center_for_test("text:"+text.id);click(canvas,*center);mouse(canvas,QEvent::MouseButtonDblClick,*center,Qt::LeftButton,Qt::LeftButton);flush();props=text_dialog();require(props,"Double-click did not edit text");props->findChild<QPlainTextEdit*>("sketchTextValue")->setPlainText("Hydraulic manifold\nDeburr all ports\nClean before assembly");props->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            window.document_for_test().save(directory/"multiline-text.drwz");window.export_pdf(directory/"multiline-text.pdf");window.export_dxf(directory/"multiline-text.dxf");window.export_jpg(directory/"multiline-text.jpg");
            const auto reopened=zima::drawing::DrawingDocument::load(directory/"multiline-text.drwz");require(reopened.sheets.front().texts.front().presentation.text=="Hydraulic manifold\nDeburr all ports\nClean before assembly","Multiline text did not round-trip");
            std::ifstream file(directory/"multiline-text.dxf");const std::string dxf((std::istreambuf_iterator<char>(file)),{});require(dxf.find("Hydraulic manifold")!=std::string::npos&&dxf.find("Deburr all ports")!=std::string::npos&&dxf.find("Clean before assembly")!=std::string::npos,"DXF lost real text lines");
            window.grab().save(QString::fromStdString((directory/"multiline-text.png").string()));
            center=window.title_field_center_for_test("text:"+text.id);click(canvas,*center);QKeyEvent key(QEvent::KeyPress,Qt::Key_Delete,Qt::NoModifier);QApplication::sendEvent(canvas,&key);flush();require(window.document_for_test().sheets.front().texts.empty(),"Selected text cannot be deleted");
        }
        {
            auto fixture=zima::drawing::DrawingDocument::create_default();auto view=original;
            view.x=65;view.y=60;view.show_caption=true;fixture.sheets.front().views={view};
            zima::drawing::DrawingText first;first.id="multi-first";first.presentation.text="First selection";first.presentation.position={200,160};
            auto second=first;second.id="multi-second";second.presentation.text="Second selection";second.presentation.position={200,130};
            fixture.sheets.front().texts={first,second};workspace.add_drawing(fixture);window.edit_workspace_document(fixture.document_id);flush();
            const auto a=*window.title_field_center_for_test("text:"+first.id),b=*window.title_field_center_for_test("text:"+second.id);
            const auto ctrl_click=[&](QPointF point){
                QMouseEvent press(QEvent::MouseButtonPress,point,QPointF(canvas->mapToGlobal(point.toPoint())),Qt::LeftButton,Qt::LeftButton,Qt::ControlModifier);
                QApplication::sendEvent(canvas,&press);mouse(canvas,QEvent::MouseButtonRelease,point,Qt::LeftButton,Qt::NoButton);flush();
            };
            click(canvas,a);ctrl_click(b);require(canvas->property("drawingSelectionCount").toInt()==2,"Ctrl did not add text to drawing selection");
            ctrl_click(a);require(canvas->property("drawingSelectionCount").toInt()==1,"Ctrl did not toggle selected text off");ctrl_click(a);
            QContextMenuEvent menu_event(QContextMenuEvent::Mouse,b.toPoint(),canvas->mapToGlobal(b.toPoint()));QApplication::sendEvent(canvas,&menu_event);
            auto* menu=canvas->findChild<QMenu*>("drawingSelectionContextMenu");require(menu,"Mixed selection context menu missing");
            auto* remove=menu->findChild<QAction*>("drawingDeleteSelectionAction");require(remove,"Selection Delete action missing");remove->trigger();menu->close();flush();
            require(window.document_for_test().sheets.front().texts.empty()&&window.document_for_test().sheets.front().views.size()==1,"Multi-delete removed wrong entities");
            require(zima::workspace::step_document_history(workspace,fixture.document_id,zima::workspace::HistoryDirection::Undo),"Multi-delete has no Undo");window.edit_workspace_document(fixture.document_id);flush();
            require(window.document_for_test().sheets.front().texts.size()==2,"One Undo did not restore complete selection");
            click(canvas,a);ctrl_click(*window.view_rectangle_center_for_test(view.id));
            require(canvas->property("drawingSelectionCount").toInt()==1,"View joined an annotation selection");
            QKeyEvent key(QEvent::KeyPress,Qt::Key_Delete,Qt::NoModifier);QApplication::sendEvent(canvas,&key);flush();
            require(window.document_for_test().sheets.front().views.size()==1&&window.document_for_test().sheets.front().texts.size()==2,"Individual View Delete changed annotations");
            click(canvas,*window.view_rectangle_center_for_test(view.id));
            QApplication::sendEvent(canvas,&key);flush();
            require(window.document_for_test().sheets.front().views.size()==1&&window.document_for_test().sheets.front().texts.size()==2,"Delete must preserve an individually selected view");
            require(canvas->property("drawingSelectionCount").toInt()==1,"Ignored view Delete must preserve selection");
            ctrl_click(a);
            require(canvas->property("drawingSelectionCount").toInt()==1,"Text selection retained a View");
            QContextMenuEvent mixed_menu_event(QContextMenuEvent::Mouse,a.toPoint(),canvas->mapToGlobal(a.toPoint()));QApplication::sendEvent(canvas,&mixed_menu_event);
            menu=qobject_cast<QMenu*>(QApplication::activePopupWidget());require(menu,"Single text context menu missing");
            remove=nullptr;for(auto* entry:menu->actions())if(entry->text()==QObject::tr("Odstranit"))remove=entry;
            require(remove,"Text Delete action missing");remove->trigger();menu->close();flush();
            require(window.document_for_test().sheets.front().views.size()==1&&window.document_for_test().sheets.front().texts.size()==1,"Context Delete must preserve views and remove selected text");
            require(zima::workspace::step_document_history(workspace,fixture.document_id,zima::workspace::HistoryDirection::Undo),"Mixed context delete has no Undo");window.edit_workspace_document(fixture.document_id);flush();
            click(canvas,a);click(canvas,QPointF(2,2));QApplication::sendEvent(canvas,&key);flush();require(window.document_for_test().sheets.front().texts.size()==2,"Empty click retained stale drawing selection");
            auto annotations=fixture;annotations.document_id+="-annotations";
            auto& annotated=annotations.sheets.front().views.front();annotated.model_annotations.clear();
            for(int i=0;i<3;++i){zima::drawing::ModelAnnotation item;item.source={part.document_id,"selection-owner","selection-"+std::to_string(i),{}};item.visible=true;
                item.kind=i==0?zima::drawing::ModelAnnotationKind::Axis:i==1?zima::drawing::ModelAnnotationKind::Construction:zima::drawing::ModelAnnotationKind::Dimension;
                item.curves={{{-15.,50.+i*15},{15.,50.+i*15}}};item.text_anchor={0,50.+i*15};annotated.model_annotations.push_back(item);}
            workspace.add_drawing(annotations);window.edit_workspace_document(annotations.document_id);flush();canvas->grab();
            for(int i=0;i<3;++i){const auto handle=window.model_annotation_handle_for_test(annotated.model_annotations[i].source,0,annotated.id);require(handle.has_value(),"Model annotation has no selection hit");if(i==0)click(canvas,*handle);else ctrl_click(*handle);}
            require(canvas->property("drawingSelectionCount").toInt()==3,"Mixed axis/construction/dimension selection failed");
            QApplication::sendEvent(canvas,&key);flush();
            require(std::ranges::none_of(window.document_for_test().sheets.front().views.front().model_annotations,[](const auto& a){return a.visible;}),"Model annotations were not all hidden by Delete");
            require(zima::workspace::step_document_history(workspace,annotations.document_id,zima::workspace::HistoryDirection::Undo),"Annotation deletion has no Undo");window.edit_workspace_document(annotations.document_id);flush();
            require(std::ranges::all_of(window.document_for_test().sheets.front().views.front().model_annotations,[](const auto& a){return a.visible;}),"One Undo did not restore all model annotations");

        }
        {
            auto fixture=zima::drawing::DrawingDocument::create_default();auto view=original;view.x=145;view.y=150;view.show_caption=false;view.model_annotations.clear();fixture.sheets.front().views={view};
            workspace.add_drawing(fixture);window.edit_workspace_document(fixture.document_id);flush();
            const auto curves=zima::drawing::projected_measurement_curves(view);require(!curves.empty()&&!curves.front().points.empty(),"Crop fixture has no selectable geometry");
            const auto point=curves.front().points.front();const auto bounds=window.sheet_rectangle_for_test();const double zoom=bounds.height()/fixture.sheets.front().height_mm();
            const QPointF anchor(bounds.right()-view.x*zoom+point.x*view.scale*zoom,bounds.bottom()-view.y*zoom-point.y*view.scale*zoom);
            const auto open_crop_properties=[&](){window.select_view_for_test(view.id);action("editDrawingViewAction")->trigger();flush();auto* props=window.findChild<QDialog*>("drawingViewProperties");require(props,"Crop properties missing");return props;};
            for(int shape=0;shape<3;++shape){
                auto* props=open_crop_properties();auto* crop_action=props->findChild<QAction*>(QString("drawingCropMode%1").arg(shape));require(crop_action,"Crop shape action missing");crop_action->trigger();flush();require(!props->isVisible(),"Crop opened another properties window instead of using the canvas");
                mouse(canvas,QEvent::MouseMove,anchor,Qt::NoButton,Qt::NoButton);click(canvas,anchor);
                if(shape<2){mouse(canvas,QEvent::MouseMove,anchor+QPointF(40,25),Qt::NoButton,Qt::NoButton);click(canvas,anchor+QPointF(40,25));}
                else {for(const auto& delta:{QPointF(-35,-25),QPointF(40,-25),QPointF(40,30),QPointF(-35,30)})click(canvas,anchor+delta);QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);QApplication::sendEvent(canvas,&enter);flush();}
                require(props->isVisible(),"Crop boundary did not return to the existing properties window");
                const auto before=window.document_for_test().find_view(view.id)->crop;require(!before||int(before->shape)!=shape,"Crop changed document before OK");
                props->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
                const auto& committed=window.document_for_test().find_view(view.id)->crop;require(committed&&int(committed->shape)==shape,"Crop shape did not commit");
                window.document_for_test().save(directory/"crop.drwz");auto reopened=zima::drawing::DrawingDocument::load(directory/"crop.drwz");require(reopened.find_view(view.id)->crop&&reopened.find_view(view.id)->crop->points==committed->points,"Crop boundary did not round-trip");
            }
            {
                auto sheet=zima::drawing::DrawingDocument::create_default().sheets.front();sheet.frame_lines.clear();sheet.frame_texts.clear();sheet.frame_circles.clear();sheet.title_block_fields.clear();
                zima::drawing::DrawingView test_view;test_view.id="clip-pixels";test_view.x=sheet.width_mm()-50;test_view.y=sheet.height_mm()-50;
                zima::drawing::ProjectedEdge edge;edge.points={{-20,0},{20,0}};test_view.projected_edges={edge};test_view.crop=zima::drawing::ViewCrop{zima::drawing::ViewCropShape::Circle,{0,0},{{5,5}}};sheet.views={test_view};
                zima::drawing_render::SheetRenderer renderer;renderer.set_render_sheet(&sheet);QImage image(200,200,QImage::Format_ARGB32);image.fill(Qt::white);{QPainter painter(&image);renderer.paint_sheet(painter,2,{},true);}
                require(image.pixelColor(130,100)==QColor(Qt::white)&&image.pixelColor(100,100).red()<128,"Print renderer did not clip the projected edge");
            }
            const auto printed_crop=window.render_sheet_for_test(true);require(!printed_crop.isNull(),"Cropped view did not render for printing");
            auto* props=open_crop_properties();props->findChild<QAction*>("drawingCropMode3")->trigger();flush();
            const auto saved=*window.document_for_test().find_view(view.id)->crop;const auto grip=saved.points.front();
            const QPointF location(bounds.right()-view.x*zoom+grip.x*view.scale*zoom,bounds.bottom()-view.y*zoom-grip.y*view.scale*zoom);
            mouse(canvas,QEvent::MouseButtonPress,location,Qt::LeftButton,Qt::LeftButton);mouse(canvas,QEvent::MouseMove,location+QPointF(12,0),Qt::NoButton,Qt::LeftButton);mouse(canvas,QEvent::MouseButtonRelease,location+QPointF(12,0),Qt::LeftButton,Qt::NoButton);
            QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);QApplication::sendEvent(canvas,&enter);flush();props->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();require(window.document_for_test().find_view(view.id)->crop->points==saved.points,"Crop edit Cancel changed stored boundary");
            window.export_pdf(directory/"crop.pdf");window.export_dxf(directory/"crop.dxf");window.export_jpg(directory/"crop.jpg");
            props=open_crop_properties();props->findChild<QAction*>("drawingRemoveCrop")->trigger();props->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();require(!window.document_for_test().find_view(view.id)->crop,"Removing crop did not restore the full view");
            require(zima::workspace::step_document_history(workspace,fixture.document_id,zima::workspace::HistoryDirection::Undo),"Crop removal has no Undo");window.edit_workspace_document(fixture.document_id);flush();require(window.document_for_test().find_view(view.id)->crop.has_value(),"Undo did not restore crop");
        }
        {
            std::optional<zima::sketcher::SketchText> preview,committed;
            zima::sketcher::SketchText initial;initial.value.clear();initial.height=2.5;initial.color=zima::sketcher::SketchTextColor::Green;
            auto* props=new zima::app::SketchTextPropertiesDialog(initial,{},[&](auto p){preview=p;},[&](auto p){committed=p;},&window,true,true);
            props->show();props->set_preview_anchor(20,30);flush();
            require(props->needs_anchor()&&preview&&preview->value.empty()&&preview->anchor_x==20,"Empty text does not preview at cursor");
            props->set_preview_anchor(25,35);require(preview->anchor_x==25,"Text placement preview does not follow cursor");
            props->set_anchor(25,35);props->set_preview_anchor(80,90);
            require(!props->needs_anchor()&&preview->anchor_x==25&&preview->anchor_y==35,"Placed text still follows cursor");
            auto* editor=props->findChild<QPlainTextEdit*>("sketchTextValue");
            auto* symbols=props->findChild<QToolButton*>("drawingTextSymbols");require(symbols&&symbols->menu(),"Text symbols missing");
            editor->setPlainText("AB");auto cursor=editor->textCursor();cursor.setPosition(1);editor->setTextCursor(cursor);
            symbols->menu()->actions().front()->trigger();require(editor->toPlainText()==QStringLiteral("A⌀B"),"Symbol was not inserted at text cursor");
            editor->clear();props->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            require(committed&&committed->value.empty()&&committed->height==2.5,"Empty placed text cannot be confirmed");
            auto fixture=zima::drawing::DrawingDocument::create_default();workspace.add_drawing(fixture);window.edit_workspace_document(fixture.document_id);flush();
            action("drawingTextAction")->trigger();flush();
            props=dynamic_cast<zima::app::SketchTextPropertiesDialog*>(window.findChild<QDialog*>("drawingTextProperties"));
            require(props&&props->findChild<QDoubleSpinBox*>("sketchTextHeight")->value()==2.5&&props->findChild<QComboBox*>("sketchTextColor")->currentData().toInt()==int(zima::sketcher::SketchTextColor::Green),"New drawing text has incorrect defaults");
            click(canvas,canvas->rect().center());mouse(canvas,QEvent::MouseMove,{10,10},Qt::NoButton,Qt::NoButton);
            window.grab().save(QString::fromStdString((directory/"drawing-text-properties.png").string()));
            props->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            require(window.document_for_test().sheets.front().texts.size()==1,"Canvas could not place empty drawing text");
            const auto text=window.document_for_test().sheets.front().texts.front();require(text.presentation.text.empty()&&window.title_field_center_for_test("text:"+text.id),"Empty text has no selectable dash");
            window.document_for_test().save(directory/"empty-free-text.drwz");
            require(zima::drawing::DrawingDocument::load(directory/"empty-free-text.drwz").sheets.front().texts.front().presentation.text.empty(),"Empty drawing text did not persist");
        }
        {
            auto fixture=zima::drawing::DrawingDocument::create_default();
            zima::drawing::TitleBlockField date;date.id="DATE";date.editable=true;date.value="old";date.action_settings={{"kind","today"},{"date_format","yyyy-MM-dd"}};
            auto list=date;list.id="LIST";list.value="A";list.action_settings={{"kind","list"},{"choices","[\"A\",\"B\"]"},{"allow_custom","no"}};
            auto custom=list;custom.id="CUSTOM";custom.action_settings["allow_custom"]="yes";
            fixture.sheets.front().title_block_fields={date,list,custom};workspace.add_drawing(fixture);window.edit_workspace_document(fixture.document_id);flush();
            for(bool accept:{false,true}) {
                action("editDrawingTitleBlockAction")->trigger();flush();auto* props=window.findChild<QDialog*>("drawingTitleBlockProperties");require(props,"Action dialog missing");
                auto* today=props->findChild<QPushButton*>("titleBlockToday:DATE");auto* value=props->findChild<QLineEdit*>("titleBlockField:DATE");auto* choices=props->findChild<QComboBox*>("titleBlockChoices:LIST");auto* editable=props->findChild<QComboBox*>("titleBlockChoices:CUSTOM");
                require(today&&value&&choices&&editable&&!choices->isEditable()&&editable->isEditable(),"Field action widgets are incorrect");require(value->text()=="old","Date changed without clicking");
                today->click();require(value->text()==QDate::currentDate().toString("yyyy-MM-dd"),"Today action used wrong date format");choices->setCurrentText("B");editable->setEditText("Custom");
                require(props->width()>=std::min(window.width(),3*props->minimumSizeHint().width()/2),"Title value dialog did not use the reduced width");
                window.grab().save(QString::fromStdString((directory/"title-field-actions.png").string()));
                props->findChild<QDialogButtonBox*>()->button(accept?QDialogButtonBox::Ok:QDialogButtonBox::Cancel)->click();flush();
                const auto& fields=window.document_for_test().sheets.front().title_block_fields;
                require(fields[0].value==(accept?QDate::currentDate().toString("yyyy-MM-dd").toStdString():"old")&&fields[1].value==(accept?"B":"A")&&fields[2].value==(accept?"Custom":"A"),"Field actions broke OK/Cancel");
            }
            window.document_for_test().save(directory/"title-field-actions.drwz");
            const auto reopened=zima::drawing::DrawingDocument::load(directory/"title-field-actions.drwz");require(reopened.sheets.front().title_block_fields[1].action_settings==list.action_settings,"Field action did not persist");
            require(workspace.open_drawing(fixture.document_id)->undo(),"Title action Undo missing");
        }
        {
            const auto saved_settings=zima::app::ApplicationSettings::load();QTemporaryDir language_directory;
            const auto catalogs=std::filesystem::path(__FILE__).parent_path().parent_path().parent_path()/"config/localization";
            for(const auto* language:{"cs","en","de","fr","ru"}) {
                QSettings config(language_directory.filePath("config.ini"),QSettings::IniFormat);config.setValue("Application/Language",language);config.setValue("Paths/Localization",QString::fromStdString(catalogs.generic_string()));config.sync();
                const auto settings=zima::app::ApplicationSettings::load(language_directory.path());zima::app::apply_application_translations(*qApp,settings);
                auto initial=zima::sketcher::Sketch::create_text();initial.modeling_geometry=false;
                std::map<std::string,std::string> accepted;int commits=0;zima::app::SketchTextPropertiesDialog* props=nullptr;
                props=new zima::app::SketchTextPropertiesDialog(initial,std::array{0.,0.},[](auto){},[&](auto){accepted=props->field_action();++commits;},&window,true,false,std::map<std::string,std::string>{});props->show();flush();
                auto* action=props->findChild<QComboBox*>("textFieldAction");require(action&&action->itemText(1)==settings.qt_translations.value("Dnešní datum")&&action->itemText(2)==settings.qt_translations.value("Výběr ze seznamu"),"Text actions did not follow language switch");
                action->setCurrentIndex(2);auto* list=props->findChild<QPlainTextEdit*>("textFieldChoices");require(list->isVisible()&&!props->findChild<QComboBox*>("textFieldDateFormat")->isVisible(),"Action options show irrelevant settings");
                flush();require(props->findChild<QCheckBox*>("textFieldAllowCustom")->y()>=list->y()+list->height(),"List options overlap the custom-value checkbox");
                list->setPlainText("A\nB");props->findChild<QCheckBox*>("textFieldAllowCustom")->setChecked(false);
                props->grab().save(QString("build/text-field-action-%1.png").arg(language));props->buttons()->button(QDialogButtonBox::Ok)->click();flush();
                require(commits==1&&accepted.at("kind")=="list"&&accepted.at("allow_custom")=="no"&&accepted.at("choices")=="[\"A\",\"B\"]","Text property action was not committed");
                auto factory=zima::drawing::DrawingDocument::create_default();
                const auto title_path=catalogs.parent_path().parent_path()/"tests/fixtures/drawing-library"/("ZE-TITLE-BLOCK-"+QString(language).toUpper().toStdString()+".tblz");
                zima::drawing::load_title_block_template(factory.sheets.front(),title_path);
                workspace.add_drawing(factory);window.edit_workspace_document(factory.document_id);flush();
                window.findChild<QAction*>("editDrawingTitleBlockAction")->trigger();flush();
                auto* title_dialog=window.findChild<QDialog*>("drawingTitleBlockProperties");require(title_dialog,"Factory title dialog missing");
                auto* tolerances=title_dialog->findChild<QComboBox*>("titleBlockChoices:ACCURACY");
                require(tolerances&&tolerances->isEditable()&&tolerances->count()==4&&tolerances->currentText()=="ISO 2768-m","Factory tolerance list/default missing");
                auto* gps=title_dialog->findChild<QLineEdit*>("titleBlockField:TOLERANCING");require(gps&&gps->text()=="ISO 8015:2011","Factory GPS standard is not a local title field");
                tolerances->setCurrentText("ISO 2768-f");title_dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
                const auto& fields=window.document_for_test().sheets.front().title_block_fields;
                const auto tolerance=std::ranges::find(fields,"ACCURACY",&zima::drawing::TitleBlockField::id);
                require(tolerance!=fields.end()&&tolerance->value=="ISO 2768-f"&&!tolerance->write_back&&zima::drawing::title_block_tokens(tolerance->expression).empty(),"Factory tolerance choice was not saved locally");
            }
            zima::app::apply_application_translations(*qApp,saved_settings);
        }
        {
            auto symbol=zima::drawing::DrawingDocument::create_default();zima::drawing::load_title_block_template(symbol.sheets.front(),"tests/fixtures/drawing-library/ZE-TITLE-BLOCK-CS.tblz");
            require(symbol.sheets.front().dimensions.empty(),"Template Sketch dimensions leaked into Drawing");
            zima::drawing_render::SheetRenderer renderer;renderer.set_render_sheet(&symbol.sheets.front());QImage proof(360,200,QImage::Format_ARGB32_Premultiplied);proof.fill(Qt::white);QPainter painter(&proof);
            renderer.paint_sheet(painter,30,{-4600,-7530},true);painter.end();proof.save("build/projection-symbol-proof.png");
            QImage title_proof(1200,420,QImage::Format_ARGB32_Premultiplied);title_proof.fill(Qt::black);QPainter title_painter(&title_proof);
            renderer.paint_sheet(title_painter,6,{-60,-1372},false);title_painter.end();title_proof.save("build/title-symbol-colors-proof.png");
            zima::drawing_render::export_pdf(symbol,directory/"projection-symbol.pdf",{},nullptr,true);
            zima::drawing_render::export_dxf(symbol,symbol.sheets.front().id,directory/"projection-symbol.dxf",{},nullptr,true);
        }
        require(modal_error.isEmpty(),modal_error.toUtf8().constData());
        std::cout<<"Drawing placement, rectangular selection, projection, Cancel, MMB, persistence and global paths passed\n";
        return 0;
    } catch(const std::exception& error) { std::cerr<<error.what()<<'\n'; return 1; }
}

int verify_drawing_breaks_ui() {
    using namespace zima;
    try {
        QMainWindow owner;owner.resize(1200,900);owner.show();flush();
        auto sheet=drawing::DrawingDocument::create_default().sheets.front();drawing::DrawingView view;
        view.id="rod-view";view.source_document_id="rod";view.scale=.2;view.camera={{1,0,0},{0,1,0},{0,0,-1}};
        drawing::ProjectedEdge outline;outline.source={"rod","outline",""};outline.points={{0,0},{1000,0},{1000,80},{0,80},{0,0}};view.projected_edges={outline};
        drawing::ModelAnnotation annotation;annotation.source={"rod","rod","length",""};annotation.visible=true;
        kernel::ViewerDimension dimension;dimension.kind=kernel::ViewerDimensionKind::Linear;dimension.witness_first={0,0,0};dimension.witness_second={1000,0,0};dimension.line_first={0,-40,0};dimension.line_second={1000,-40,0};dimension.plane_normal={0,0,1};dimension.value=1000;dimension.label_position=kernel::Vec3{500,-40,0};annotation.model_dimension=dimension;view.model_annotations={annotation};
        sheet.views={view};std::vector<drawing::ViewBreak> accepted;int commits=0;
        app::DrawingBreakEditor editor(&owner,sheet,view,[&](auto b,bool){accepted=std::move(b);++commits;});editor.show();flush();
        auto* canvas=dynamic_cast<app::BreakEditorCanvas*>(editor.findChild<QWidget*>("drawingBreakCanvas"));require(canvas,"Break canvas missing");canvas->grab();flush();
        auto* table=editor.findChild<QTableWidget*>("drawingBreakTable");
        std::cout<<"Break initial dimensions: editor "<<editor.width()<<'x'<<editor.height()
                 <<", canvas "<<canvas->width()<<'x'<<canvas->height()<<", table "<<table->height()<<std::endl;
        require(std::abs(double(canvas->width())/canvas->height()-297./210.)<.03,"Break preview does not start with an A4 landscape aspect");
        const auto canvas_height=canvas->height(),table_height=table->height();
        editor.resize(editor.width(),editor.height()-60);flush();
        require(canvas->height()==canvas_height-60&&table->height()==table_height&&table->rowHeight(0)==34,"Break editor resize did not allocate height to its preview");
        const int bottom_gap=editor.buttons()->mapTo(&editor,QPoint{}).y()-table->mapTo(&editor,QPoint(0,table->height())).y();
        require(bottom_gap>=0&&bottom_gap<60,"Break editor leaves unused space above OK");
        editor.resize(editor.width(),editor.height()+60);flush();canvas->grab();
        require(table->rowCount()==1&&!editor.findChild<QPushButton*>("drawingBreakAdd")&&!editor.findChild<QPushButton*>("drawingBreakRemove")&&!editor.findChild<QComboBox*>("drawingBreakPreviewMode"),"Break editor retained obsolete controls");
        const auto arm=[&](int row,int column){click(table->viewport(),table->visualItemRect(table->item(row,column)).center());};
        arm(0,2);require(static_cast<ui::ReferenceCellItem*>(table->item(0,2))->is_active_input()&&!static_cast<ui::ReferenceCellItem*>(table->item(0,3))->is_active_input(),"Break input ownership must belong only to first position");
        const auto pointer=canvas->screen({200,40});mouse(canvas,QEvent::MouseMove,pointer,Qt::NoButton,Qt::NoButton);
        const auto offer=canvas->grab().toImage();const auto pixel=offer.pixelColor((pointer*offer.devicePixelRatio()).toPoint());
        require(pixel.green()>150&&pixel.red()<80&&pixel.blue()>180,"Pending break boundary has no azure point under cursor");
        click(canvas,pointer);require(canvas->view().breaks.empty()&&!editor.buttons()->button(QDialogButtonBox::Ok)->isEnabled(),"Partial break was committed or accepted");
        arm(0,3);mouse(canvas,QEvent::MouseButtonPress,canvas->rect().center(),Qt::MiddleButton,Qt::MiddleButton);mouse(canvas,QEvent::MouseButtonRelease,canvas->rect().center(),Qt::MiddleButton,Qt::NoButton);
        require(!canvas->picking&&!static_cast<ui::ReferenceCellItem*>(table->item(0,3))->is_active_input()&&canvas->draft_first.has_value(),"Short MMB must end boundary entry without deleting first position");
        arm(0,3);click(canvas,canvas->screen({200,40}));
        require(canvas->view().breaks.empty()&&canvas->picking&&!editor.findChild<QLabel*>("drawingBreakError")->text().isEmpty(),"Coincident boundaries must remain pending with a validation message");
        click(canvas,canvas->screen({800,40}));
        require(table->rowCount()==2&&sheet.views.front().breaks.empty()&&commits==0,"Completed break must append one empty row without mutating source sheet");
        require(canvas->view().breaks.front().gap==2&&qobject_cast<QDoubleSpinBox*>(table->cellWidget(1,6))->value()==2,"New break paper gap must default to 2 mm");
        require(table->cellWidget(0,0)->findChild<QPushButton*>()->isVisible()&&!table->cellWidget(1,0)->findChild<QPushButton*>()->isVisible(),"Completed row must have remove button and empty row a green arrow");
        canvas->grab();
        const auto anchor=canvas->screen({350,60});const auto anchored_model=canvas->model(anchor);
        QWheelEvent zoom(anchor,canvas->mapToGlobal(anchor.toPoint()),QPoint{},QPoint{0,120},Qt::NoButton,Qt::NoModifier,Qt::NoScrollPhase,false);
        QApplication::sendEvent(canvas,&zoom);canvas->grab();
        const auto after_zoom=canvas->model(anchor);
        require(std::hypot(after_zoom.x-anchored_model.x,after_zoom.y-anchored_model.y)<1e-6,"Break zoom did not preserve the point under the cursor");
        canvas->fit();canvas->grab();
        const auto drag=[&](QPointF a,QPointF b){mouse(canvas,QEvent::MouseButtonPress,a,Qt::LeftButton,Qt::LeftButton);mouse(canvas,QEvent::MouseMove,b,Qt::NoButton,Qt::LeftButton);mouse(canvas,QEvent::MouseButtonRelease,b,Qt::LeftButton,Qt::NoButton);canvas->grab();};
        drag(canvas->screen({200,40}),canvas->screen({180,40}));
        require(std::abs(canvas->view().breaks.front().start-180)<1e-6&&std::abs(canvas->view().breaks.front().length-620)<1e-6,"Dragging first break endpoint did not keep second endpoint fixed");
        drag(canvas->screen({800,40}),canvas->screen({820,40}));
        require(std::abs(canvas->view().breaks.front().length-640)<1e-6,"Dragging second break endpoint failed");
        drag(canvas->screen({500,40}),canvas->screen({520,40}));
        require(std::abs(canvas->view().breaks.front().start-200)<1e-6&&std::abs(canvas->view().breaks.front().length-640)<1e-6,"Dragging break segment changed its length");
        auto* start=qobject_cast<QDoubleSpinBox*>(table->cellWidget(0,4));auto* length=qobject_cast<QDoubleSpinBox*>(table->cellWidget(0,5));start->setValue(150);length->setValue(650);flush();
        require(canvas->view().breaks.front().start==150&&canvas->view().breaks.front().length==650,"Numeric break dimensions ignored");
        canvas->grab();const auto length_label=canvas->screen({475,40})+QPointF(0,35);
        mouse(canvas,QEvent::MouseButtonDblClick,length_label,Qt::LeftButton,Qt::LeftButton);flush();
        auto* number=canvas->findChild<QLineEdit*>("inlineDimensionValueEdit");require(number,"Double-click did not edit break dimension");number->setText("600+50");
        QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);QApplication::sendEvent(number,&enter);flush();require(commits==0&&editor.isVisible()&&canvas->view().breaks.front().length==650,"Inline break expression committed dialog or changed value");
        canvas->result=true;canvas->fit();flush();editor.grab().save("build/drawing-break-result.png");
        require(sheet.views.front().projected_edges.front().points==outline.points,"Result preview mutated source geometry");
        const auto before=app::model_annotation_layout(view,annotation,{});auto broken=view;broken.breaks=canvas->view().breaks;
        const auto after=app::model_annotation_layout(broken,annotation,{});
        require(!after.curves.empty()&&after.handles.at("arrow_second").x()<before.handles.at("arrow_second").x()-100,"Show/Erase length did not follow shortened geometry");
        require(drawing::project_model_annotation(broken,annotation).value==1000,"Show/Erase value was shortened");
        canvas->result=false;canvas->fit();flush();editor.grab().save("build/drawing-break-editor.png");
        mouse(canvas,QEvent::MouseButtonPress,canvas->rect().center(),Qt::MiddleButton,Qt::MiddleButton);mouse(canvas,QEvent::MouseButtonRelease,canvas->rect().center(),Qt::MiddleButton,Qt::NoButton);
        require(editor.isVisible()&&commits==0,"Short MMB committed break editor");
        mouse(canvas,QEvent::MouseButtonDblClick,canvas->rect().center(),Qt::MiddleButton,Qt::MiddleButton);flush();require(commits==1&&accepted.size()==1,"Break editor MMB OK did not commit once");
        QTemporaryDir exports;auto document=drawing::DrawingDocument::create_default();document.sheets.front()=sheet;document.sheets.front().views.front()=broken;
        const auto folder=std::filesystem::path(exports.path().toStdString());
        workspace::Workspace source_models;auto source=document::PartDocument::create_default();source.document_id="rod";source_models.add_part(source,{},{});document.source_document_id="rod";
        require(drawing_render::export_pdf(document,folder/"break.pdf",{},&source_models)>0,"Broken view PDF failed");
        require(drawing_render::export_dxf(document,document.sheets.front().id,folder/"break.dxf",{},&source_models)>0,"Broken view DXF failed");
        view.breaks=accepted;app::DrawingBreakEditor cancelled(&owner,sheet,view,[&](auto,bool){++commits;});cancelled.show();flush();
        auto* second=cancelled.findChild<QTableWidget*>("drawingBreakTable");qobject_cast<QDoubleSpinBox*>(second->cellWidget(0,5))->setValue(300);
        second->cellWidget(0,0)->findChild<QPushButton*>()->click();flush();require(second->rowCount()==1,"Removing break must retain the empty input row");
        auto* vertical_canvas=dynamic_cast<app::BreakEditorCanvas*>(cancelled.findChild<QWidget*>("drawingBreakCanvas"));vertical_canvas->grab();
        qobject_cast<QComboBox*>(second->cellWidget(0,1))->setCurrentIndex(1);
        click(second->viewport(),second->visualItemRect(second->item(0,3)).center());click(vertical_canvas,vertical_canvas->screen({400,60}));
        click(second->viewport(),second->visualItemRect(second->item(0,2)).center());click(vertical_canvas,vertical_canvas->screen({400,10}));
        require(vertical_canvas->view().breaks.size()==1&&vertical_canvas->view().breaks[0].vertical&&std::abs(vertical_canvas->view().breaks[0].start-10)<1e-6&&std::abs(vertical_canvas->view().breaks[0].length-50)<1e-6,"Vertical boundaries must support entering second position first");
        cancelled.buttons()->button(QDialogButtonBox::Cancel)->click();flush();require(commits==1&&view.breaks.front().length==650,"Cancel changed existing break");
        auto projected=view;projected.id="projected-rod";projected.parent_view_id=view.id;
        projected.projection_direction=drawing::ProjectionDirection::Top;projected.inherit_parent_breaks=true;
        projected.camera=drawing::projected_camera(view.camera,projected.projection_direction,drawing::ProjectionMethod::FirstAngle);
        projected.breaks.clear();int inherited_commits=0;bool committed_inheritance=true;
        for(bool accept:{false,true}) {
            app::DrawingBreakEditor inherited(&owner,sheet,projected,[&](auto breaks,bool follow){++inherited_commits;accepted=std::move(breaks);committed_inheritance=follow;},&view);
            inherited.show();flush();
            auto* checkbox=inherited.findChild<QCheckBox*>("drawingBreakInherit");
            auto* inherited_table=inherited.findChild<QTableWidget*>("drawingBreakTable");
            auto* inherited_canvas=dynamic_cast<app::BreakEditorCanvas*>(inherited.findChild<QWidget*>("drawingBreakCanvas"));
            require(checkbox&&checkbox->isChecked()&&!inherited_table->isEnabled()&&!inherited_canvas->editable&&inherited_canvas->view().breaks==view.breaks,
                "Projected break inheritance is missing or editable while linked");
            checkbox->click();flush();
            require(inherited_table->isEnabled()&&inherited_canvas->editable&&inherited_canvas->view().breaks==view.breaks,"Disabling inheritance lost the current cuts");
            qobject_cast<QDoubleSpinBox*>(inherited_table->cellWidget(0,5))->setValue(500);flush();
            checkbox->click();flush();require(inherited_canvas->view().breaks==view.breaks,"Re-enabling inheritance retained independent cuts");
            checkbox->click();flush();qobject_cast<QDoubleSpinBox*>(inherited_table->cellWidget(0,5))->setValue(600);flush();
            inherited.buttons()->button(accept?QDialogButtonBox::Ok:QDialogButtonBox::Cancel)->click();flush();
            require(inherited_commits==int(accept)&&view.breaks.front().length==650,"Inheritance Cancel or editing changed its parent");
        }
        require(!committed_inheritance&&accepted.front().length==600,"Break editor did not commit independent cuts and inheritance state together");
        const auto saved_settings=app::ApplicationSettings::load();
        QTemporaryDir language_directory;
        const auto catalogs=std::filesystem::path(__FILE__).parent_path().parent_path().parent_path()/"config/localization";
        for(const auto* language:{"cs","en","de","fr","ru"}) {
            QSettings config(language_directory.filePath("config.ini"),QSettings::IniFormat);
            config.setValue("Application/Language",language);config.setValue("Paths/Localization",QString::fromStdString(catalogs.generic_string()));config.sync();
            const auto settings=app::ApplicationSettings::load(language_directory.path());app::apply_application_translations(*qApp,settings);
            app::DrawingBreakEditor translated(&owner,sheet,projected,[](auto,bool){},&view);translated.show();flush();
            auto* localized=translated.findChild<QTableWidget*>("drawingBreakTable");
            require(localized->horizontalHeaderItem(2)->text()==settings.qt_translations.value("První poloha")&&localized->horizontalHeaderItem(3)->text()==settings.qt_translations.value("Druhá poloha"),"Break position headers did not follow language change");
            require(translated.findChild<QCheckBox*>("drawingBreakInherit")->text()==settings.qt_translations.value("Převzít přerušení z rodiče"),"Break inheritance did not translate");
            for(const auto* theme:{"light","dark","light"}) {
                auto appearance=settings;appearance.theme=theme;app::apply_application_appearance(*qApp,appearance);flush();
                translated.grab().save(QString("build/drawing-break-editor-%1-%2.png").arg(language,theme));
            }
            translated.reject();flush();
        }
        app::apply_application_translations(*qApp,saved_settings);
        std::cout<<"Break editor placement, numeric dimensions, isolated preview, Show/Erase true length, OK and Cancel passed\n";return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}

int verify_drawing_details_ui() {
    using namespace zima;
    try {
        for(auto shape:{drawing::ViewCropShape::Circle,drawing::ViewCropShape::Ellipse,drawing::ViewCropShape::Spline}) {
            const drawing::ViewCrop crop{shape,{0,0},shape==drawing::ViewCropShape::Spline?
                std::vector<drawing::Point2>{{-8,-4},{8,-4},{8,4},{-8,4}}:std::vector<drawing::Point2>{{10,shape==drawing::ViewCropShape::Circle?10.:5.}}};
            const auto bounds=drawing::crop_bounds(crop);const auto rendered=drawing_render::crop_path(crop).boundingRect();
            require(std::abs(bounds[0].x-rendered.left())<1e-9&&std::abs(bounds[0].y-rendered.top())<1e-9&&
                std::abs(bounds[1].x-rendered.right())<1e-9&&std::abs(bounds[1].y-rendered.bottom())<1e-9,"Detail dimension frame differs from its rendered crop");
        }
        {
            drawing::DrawingSheet sheet;drawing::DrawingView view;view.id="outside-detail-dimension";view.detail_view=true;view.scale=2;
            view.x=sheet.width_mm()-25;view.y=sheet.height_mm()-25;view.camera.horizontal={1,0,0};view.camera.vertical={0,1,0};view.camera.depth={0,0,1};
            view.crop=drawing::ViewCrop{drawing::ViewCropShape::Circle,{0,0},{{5,5}}};
            drawing::ModelAnnotation item;item.source={"part","feature","length",{}};item.visible=true;
            kernel::ViewerDimension dimension;dimension.reference={"feature","length",{}};dimension.value=4;dimension.plane_normal={0,0,1};
            dimension.witness_first=dimension.line_first={-2,0,0};dimension.witness_second=dimension.line_second={2,0,0};
            item.model_dimension=dimension;item.model_layout.envelope_offset=3;view.model_annotations={item};sheet.views={view};
            drawing_render::SheetRenderer renderer;renderer.set_render_sheet(&sheet);
            for(bool printing:{false,true}) {
                QImage image(200,200,QImage::Format_ARGB32);const QColor background=printing?Qt::white:Qt::black;image.fill(background);
                {QPainter painter(&image);renderer.paint_sheet(painter,4,{},printing);}
                bool ink=false;for(int y=35;y<=37;++y)for(int x=96;x<=104;++x)ink|=image.pixelColor(x,y)!=background;
                require(ink,"Detail dimension line outside crop is clipped from display or printing");
                image.save(printing?"build/detail-dimension-print.png":"build/detail-dimension-canvas.png");
            }
        }
        {
            auto sheet=drawing::DrawingDocument::create_default().sheets.front();
            sheet.frame_lines.clear();sheet.frame_texts.clear();sheet.frame_circles.clear();sheet.title_block_fields.clear();
            sheet.title_block_lines.clear();sheet.title_block_texts.clear();sheet.title_block_circles.clear();sheet.title_block_symbols.clear();sheet.title_block_images.clear();sheet.repeat_regions.clear();
            drawing::DrawingView view;view.id="cylinder-axis-no-dot";view.show_caption=false;
            view.x=sheet.width_mm()-30;view.y=sheet.height_mm()-30;
            view.camera.horizontal={1,0,0};view.camera.vertical={0,1,0};view.camera.depth={0,0,1};
            drawing::ModelAnnotation axis;axis.kind=drawing::ModelAnnotationKind::Axis;axis.visible=true;
            axis.source={"part","cylinder-axis:entity","axis",""};
            axis.model_axis=std::array<kernel::Vec3,2>{{{-5,0,0},{5,0,0}}};
            const auto layout=app::model_annotation_layout(view,axis,{});
            require(layout.curves.size()==1&&layout.centers.size()==1,"Drawing axis lost its analytic center or line");
            view.model_annotations={axis};sheet.views={view};
            drawing_render::SheetRenderer renderer;renderer.set_render_sheet(&sheet);
            for(bool printing:{false,true}) {
                QImage image(400,400,QImage::Format_ARGB32);const QColor background=printing?Qt::white:Qt::black;image.fill(background);
                {QPainter painter(&image);renderer.paint_sheet(painter,20,{-400,-400},printing);}
                image.save(printing?"build/drawing-axis-print-no-dot.png":"build/drawing-axis-canvas-no-dot.png");
                require(image.pixelColor(200,205)==background,"Drawing axis still paints a center dot");
                bool stroke=false;for(int x=80;x<320;++x)stroke|=image.pixelColor(x,200)!=background;
                require(stroke,"Removing the axis dot also removed its line");
            }
            axis.model_axis=std::array<kernel::Vec3,2>{{{0,0,-5},{0,0,5}}};
            const auto end_on=app::model_annotation_layout(view,axis,{});
            require(end_on.curves.size()==4&&end_on.centers.size()==1,"End-on axis lost its cross or analytic center");
        }
        // Local hatch limits have a printable boundary over material only.
        // They must leave ordinary edges intact and affect only their section.
        {
            auto sheet=drawing::DrawingDocument::create_default().sheets.front();
            sheet.frame_lines.clear();sheet.frame_texts.clear();sheet.frame_circles.clear();sheet.title_block_fields.clear();
            drawing::DrawingView view;view.id="hatch-boundary";view.section_id="section";view.show_caption=false;
            view.x=sheet.width_mm()-25;view.y=sheet.height_mm()-25;
            drawing::ProjectedTriangle a,b;a.points={drawing::Point2{-10,-10},{10,-10},{10,10}};b.points={drawing::Point2{-10,-10},{10,10},{-10,10}};view.projected_triangles={a,b};
            drawing::ProjectedEdge edge;edge.points={{-10,8},{10,8}};zima::test::edit_published(view.projected_edges,[&](auto& values){values.push_back(edge);});
            edge.hatch=true;edge.points={{-10,7},{10,7}};zima::test::edit_published(view.projected_edges,[&](auto& values){values.push_back(edge);});
            view.section_hatch_crops["section"]={drawing::ViewCropShape::Ellipse,{0,0},{{15,5}}};sheet.views={view};
            zima::drawing_render::SheetRenderer renderer;renderer.set_render_sheet(&sheet);
            const auto render=[&](bool printing){QImage image(200,200,QImage::Format_ARGB32);image.fill(printing?Qt::white:Qt::black);QPainter painter(&image);renderer.paint_sheet(painter,4,{},printing);return image;};
            const auto has_ink=[](const QImage& image,int x,int y,bool printing){for(int dy=-1;dy<=1;++dy)for(int dx=-1;dx<=1;++dx){const auto value=image.pixelColor(x+dx,y+dy).red();if(printing?value<220:value>35)return true;}return false;};
            for(bool printing:{false,true}){
                const auto image=render(printing);
                require(has_ink(image,100,80,printing),"Local hatch boundary is missing over material");
                require(!has_ink(image,160,100,printing),"Local hatch boundary extends outside material");
                require(has_ink(image,100,68,printing)&&!has_ink(image,100,72,printing),"Hatch limit clipped ordinary geometry or retained outside hatch strokes");
            }
            sheet.views.front().crop=drawing::ViewCrop{drawing::ViewCropShape::Circle,{0,0},{{3,3}}};
            require(!has_ink(render(true),100,80,true),"Local hatch boundary escaped the view crop");
            sheet.views.front().crop.reset();sheet.views.front().section_id="other";
            require(!has_ink(render(true),100,80,true),"Local hatch boundary leaked into another section");
        }
        QTemporaryDir temporary;
        workspace::Workspace live;auto part=document::PartDocument::create_default();
        kernel::BodyResult cache;cache.mesh.edges={{{{-30,0,-20},{30,0,-20}},{"box","bottom",{}}},{{{30,0,-20},{30,0,20}},{"box","right",{}}},{{{30,0,20},{-30,0,20}},{"box","top",{}}},{{{-30,0,20},{-30,0,-20}},{"box","left",{}}}};
        cache.mesh.edges.push_back({{{-30,0,-20},{30,0,20}},{"box","detail-diagonal",{}}});
        cache.mesh.vertices={{-30,0,-20},{30,0,-20},{30,0,20},{-30,0,20}};cache.mesh.triangles={0,1,2,0,2,3};
        auto section=document::create_section();static_cast<void>(section.sketch.add_segment(-50,0,50,0));part.sections.push_back(section);
        live.add_part(part,{cache});
        auto document=drawing::DrawingDocument::create_default();
        auto source=drawing::DrawingDocument::create_view(part.document_id,{},cache.mesh);source.x=105;source.y=180;
        drawing::ModelAnnotation source_dimension;source_dimension.source={part.document_id,"box","dimension:detail-fixture",{}};
        source_dimension.value=8;source_dimension.text="8";source_dimension.visible=true;source_dimension.plane_normal={0,-1,0};
        source_dimension.curves={{{-4,0},{4,0}}};source_dimension.paper_handles["text"]={0,12};
        kernel::ViewerDimension measured;measured.reference={"box","dimension:detail-fixture",{}};
        measured.value=8;measured.witness_first=measured.line_first={-4,0,0};measured.witness_second=measured.line_second={4,0,0};measured.plane_normal={0,-1,0};
        source_dimension.model_dimension=measured;source_dimension.model_layout.envelope_offset=8;
        source_dimension.model_envelope.include({-30,-10,-20});source_dimension.model_envelope.include({30,10,20});
        source.model_annotations.push_back(source_dimension);
        document.sheets.front().views.push_back(source);live.add_drawing(document);
        app::DrawingWindow window(&live,false);window.edit_workspace_document(document.document_id);window.resize(1200,850);window.show();flush();
        auto* canvas=window.findChild<QWidget*>("drawingCanvas");
        struct PlacementMouseTrace final:QObject {
            std::vector<std::pair<QPointF,bool>> moves;
            bool eventFilter(QObject*,QEvent* event) override {
                if(event->type()==QEvent::MouseMove)
                    moves.emplace_back(static_cast<QMouseEvent*>(event)->position(),event->spontaneous());
                return false;
            }
        } placement_mouse;
        canvas->installEventFilter(&placement_mouse);
        const auto action=[&](const char* name){auto* a=window.findChild<QAction*>(name);require(a,"Detail action missing");return a;};
        const auto dialog=[&]{return window.findChild<QDialog*>("drawingDetailProperties");};
        QString detail_instruction;window.set_status_handler([&](const QString& message){detail_instruction=message;});
        const auto count=[&]{return window.document_for_test().sheets.front().views.size();};
        const auto source_center=*window.view_rectangle_center_for_test(source.id);
        for(int shape=0;shape<3;++shape) {
            action("insertDrawingDetailAction")->trigger();flush();auto* d=dialog();require(d,"Insert Detail did not open properties");
            require((d->windowFlags()&Qt::WindowType_Mask)==Qt::SubWindow,"Detail uses a native floating dialog");
            d->findChild<QComboBox*>("detailShape")->setCurrentIndex(shape);
            d->findChild<QDoubleSpinBox*>("detailScale")->setValue(shape==0?1.5:shape==1?3:2);
            d->findChild<QTableWidget*>("detailSource")->cellClicked(0,2);flush();
            require(detail_instruction==QObject::tr("Vybrat bod v pohledu"),"Detail source prompt did not reach the helper");
            click(canvas,source_center);
            require(!d->isVisible(),"Region input did not own the canvas");
            require(detail_instruction==QObject::tr(shape==2?"Zadejte body spline. Kliknutím na první bod nebo Enter hranici uzavřete.":"Kliknutím určete velikost hranice. Esc zruší."),"Detail boundary prompt did not reach the helper");
            if(shape==2) {
                for(auto delta:{QPointF(-35,-25),QPointF(35,-25),QPointF(35,25),QPointF(-35,25)})click(canvas,source_center+delta);
                QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);QApplication::sendEvent(canvas,&enter);flush();
            } else click(canvas,source_center+QPointF(35,25));
            require(detail_instruction==QObject::tr("Vložit pohled: klikněte na místo na listu. Esc zruší vložení."),"Detail placement prompt did not reach the helper");
            const auto pending=static_cast<app::DrawingDetailDialog*>(d)->values();
            // Opening the internal properties window can finish a pending
            // layout resize. Read the actual current canvas scale afterward.
            const double detail_canvas_zoom=(window.view_rectangle_for_test(source.id)->width()-16)/60;
            const auto crop_scale=detail_canvas_zoom*pending.scale;
            mouse(canvas,QEvent::MouseMove,{-10000,-10000},Qt::NoButton,Qt::NoButton);
            const auto background=canvas->grab().toImage();
            const auto calculations=kernel::body_calculation_count.load();
            for(const auto destination:{source_center+QPointF(180,140),source_center+QPointF(210,160)}) {
                placement_mouse.moves.clear();
                mouse(canvas,QEvent::MouseMove,destination,Qt::NoButton,Qt::NoButton);
                const auto preview=canvas->grab().toImage();
                const auto crop=drawing_render::crop_screen_path(pending,
                    destination-QPointF(pending.crop->anchor.x*crop_scale,-pending.crop->anchor.y*crop_scale),crop_scale);
                const auto expected=crop.boundingRect().adjusted(-8,-8,8,8);
                const auto frame=window.view_rectangle_for_test(pending.id);
                if(frame)std::cout<<"Detail placement shape "<<shape<<" zoom "<<detail_canvas_zoom<<" scale "<<pending.scale
                    <<" actual "<<frame->left()<<","<<frame->top()<<","<<frame->width()<<","<<frame->height()
                    <<" expected "<<expected.left()<<","<<expected.top()<<","<<expected.width()<<","<<expected.height()<<'\n';
                const bool matching_frame=frame&&std::abs(frame->left()-expected.left())<1e-6&&
                    std::abs(frame->top()-expected.top())<1e-6&&
                    std::abs(frame->width()-expected.width())<1e-6&&
                    std::abs(frame->height()-expected.height())<1e-6;
                if(!matching_frame) {
                    preview.save("build/drawing-detail-placement-failure.png");
                    const auto cursor=canvas->mapFromGlobal(QCursor::pos());
                    std::cerr<<"Detail placement cursor "<<cursor.x()<<','<<cursor.y()<<'\n';
                    for(const auto& [position,spontaneous]:placement_mouse.moves)
                        std::cerr<<"Detail placement mouse "<<position.x()<<','<<position.y()
                            <<" spontaneous="<<spontaneous<<'\n';
                }
                require(matching_frame,"Moving detail frame differs from the requested crop position or size");
                QPainterPathStroker margin;margin.setWidth(3);
                const auto allowed=crop.united(margin.createStroke(crop));
                const auto ratio=preview.devicePixelRatio();int inside=0,outside=0;
                const auto area=QRectF(destination-QPointF(140,110),QSizeF(280,220));
                for(int y=0;y<preview.height();++y)for(int x=0;x<preview.width();++x) {
                    const QPointF point((x+.5)/ratio,(y+.5)/ratio);
                    if(!area.contains(point))continue;
                    const auto pixel=preview.pixelColor(x,y),previous=background.pixelColor(x,y);
                    // The azure frame is intentional. Test the actual white
                    // geometry against the independently positioned crop.
                    if(pixel.red()<160||std::abs(pixel.red()-pixel.green())>12||
                            std::abs(pixel.red()-pixel.blue())>12||std::abs(pixel.red()-previous.red())<40)continue;
                    if(allowed.contains(point))++inside;else ++outside;
                }
                preview.save(QString("build/drawing-detail-placement-%1.png").arg(shape));
                require(inside>10,"Moving detail preview lost geometry inside its crop");
                require(outside==0,"Moving detail preview still draws source geometry outside its crop");
                const auto source_area=window.view_rectangle_for_test(source.id)->adjusted(7,7,-7,-7);
                int source_ink=0;
                for(int y=0;y<preview.height();++y)for(int x=0;x<preview.width();++x) {
                    if(!source_area.contains(QPointF((x+.5)/ratio,(y+.5)/ratio)))continue;
                    const auto c=preview.pixelColor(x,y);
                    source_ink+=c.red()>150&&std::abs(c.red()-c.green())<12&&std::abs(c.red()-c.blue())<12;
                }
                if(source_ink<20) {
                    if(auto* surface=canvas->findChild<QOpenGLWidget*>("drawingGpuSurface"))surface->grabFramebuffer().save("build/drawing-detail-source-framebuffer.png");
                    window.render_sheet_for_test(false).save("build/drawing-detail-source-render.png");
                    throw std::runtime_error("Moving detail hid the unchanged parent view");
                }
                require(count()==1,"Moving detail committed before placement confirmation");
                require(kernel::body_calculation_count.load()==calculations,"Moving detail recalculated source material");
            }
            click(canvas,source_center+QPointF(180,140));flush();
            require(detail_instruction.isEmpty(),"Completed detail input retained its helper prompt");
            require(d->isVisible()&&d->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->isEnabled(),"Detail cannot commit after region and placement");
            require(count()==1,"Detail preview committed before OK");
            d->findChild<QCheckBox*>("detailShowBoundary")->setChecked(false);
            if(shape<2){d->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();require(count()==1,"Cancel persisted a detail");}
            else {d->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();require(count()==2&&!dialog(),"Detail OK failed");}
        }
        const auto detail=window.document_for_test().sheets.front().views.back();
        require(detail.detail_view&&detail.name=="X"&&detail.parent_view_id==source.id&&!detail.show_detail_boundary&&detail.show_detail_label,"Detail metadata is incorrect");
        require(detail.projected_edges.size()==source.projected_edges.size(),"Detail lost parent geometry");
        require(detail.description_rows[1].visible,"New detail lost its visible scale description");
        require(detail.model_annotations.size()==1&&!detail.model_annotations.front().visible&&detail.model_annotations.front().paper_handles.empty(),
            "Detail creation copied visible parent dimensions");
        for(bool accept:{false,true}) {
            window.select_view_for_test(detail.id);action("editDrawingViewAction")->trigger();flush();auto* properties=dialog();
            auto* offset=properties->findChild<QDoubleSpinBox*>("drawingGuideOffset");auto* spacing=properties->findChild<QDoubleSpinBox*>("drawingGuideSpacing");
            auto* number=properties->findChild<QSpinBox*>("drawingGuideCount");auto* shown=properties->findChild<QCheckBox*>("drawingDimensionGuides");
            require(offset&&spacing&&number&&shown,"Detail lacks shared dimension guide controls");
            offset->setValue(5);spacing->setValue(3);number->setValue(2);shown->setChecked(true);
            properties->findChild<QDialogButtonBox*>()->button(accept?QDialogButtonBox::Ok:QDialogButtonBox::Cancel)->click();flush();
            const auto* own=window.document_for_test().find_view(detail.id);
            require(own->dimension_guide_offset==(accept?5:8)&&own->dimension_guide_count==(accept?2:4)&&own->show_dimension_guides==accept,"Detail guide OK/Cancel failed");
            require(window.document_for_test().find_view(source.id)->dimension_guide_offset==8,"Detail guides changed parent settings");
        }
        live.open_drawing(document.document_id)->undo();window.edit_workspace_document(document.document_id);flush();
        require(window.document_for_test().find_view(detail.id)->dimension_guide_offset==8,"Detail guide Undo failed");
        live.open_drawing(document.document_id)->redo();window.edit_workspace_document(document.document_id);flush();
        require(window.document_for_test().find_view(detail.id)->dimension_guide_offset==5,"Detail guide Redo failed");
        const auto detail_revision=live.open_drawing(document.document_id)->revision();
        window.select_view_for_test(detail.id);action("editDrawingViewAction")->trigger();flush();require(dialog(),"Detail description properties missing");
        require(dialog()->findChild<QTableWidget*>("drawingViewDescriptions"),"Detail does not share ordinary description controls");
        dialog()->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        require(live.open_drawing(document.document_id)->revision()==detail_revision,"Unchanged detail descriptions created an Undo transaction");
        {
            auto precise=detail;precise.scale=.123456789;precise.crop->anchor={3,4};
            auto* fields=new app::DrawingDetailDialog(precise,&window);
            auto* table=fields->findChild<QTableWidget*>("drawingViewDescriptions");
            qobject_cast<QLineEdit*>(table->cellWidget(2,3))->setText("PRECISION NOTE");
            qobject_cast<QCheckBox*>(table->cellWidget(2,1))->setChecked(true);
            require(fields->values().scale==precise.scale&&fields->values().x==precise.x&&fields->values().y==precise.y,
                "Editing a detail description rounded its scale or moved its geometry");
            fields->reject();flush();
        }
        const auto path=std::filesystem::u8path(temporary.filePath("detail.drwz").toStdString());window.document_for_test().save(path);
        const auto reopened=drawing::DrawingDocument::load(path);
        require(reopened.sheets.front().views.back().detail_view&&reopened.sheets.front().views.back().crop->shape==drawing::ViewCropShape::Spline,"Detail save/reopen failed");
        window.select_view_for_test(detail.id);action("editDrawingViewAction")->trigger();flush();
        require(dialog(),"Edit Detail uses a different or missing properties dialog");
        dialog()->findChild<QLineEdit*>("detailName")->setText("Y");
        dialog()->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();
        require(window.document_for_test().sheets.front().views.back().name=="X","Cancel changed detail name");
        live.open_drawing(document.document_id)->undo();
        live.open_drawing(document.document_id)->undo();window.edit_workspace_document(document.document_id);flush();require(count()==1,"Detail creation Undo failed");
        live.open_drawing(document.document_id)->redo();window.edit_workspace_document(document.document_id);flush();require(count()==2,"Detail creation Redo failed");
        live.open_drawing(document.document_id)->redo();window.edit_workspace_document(document.document_id);flush();
        for(bool accept:{false,true}) {
            window.select_view_for_test(detail.id);action("drawingShowEraseAction")->trigger();flush();
            auto* all=window.findChild<QPushButton*>("showEraseAll");require(all,"Detail cannot open Show/Erase");
            QDialog* show_erase=nullptr;for(auto* owner=all->parentWidget();owner&&!show_erase;owner=owner->parentWidget())show_erase=qobject_cast<QDialog*>(owner);
            require(show_erase,"Detail Show/Erase is outside properties");all->click();flush();
            show_erase->findChild<QDialogButtonBox*>()->button(accept?QDialogButtonBox::Ok:QDialogButtonBox::Cancel)->click();flush();
            require(window.document_for_test().find_view(detail.id)->model_annotations.front().visible==accept,"Detail dimension Show/Erase or Cancel failed");
            require(window.document_for_test().find_view(source.id)->model_annotations==source.model_annotations,"Detail dimension editing changed the parent");
        }
        live.open_drawing(document.document_id)->undo();window.edit_workspace_document(document.document_id);flush();
        require(!window.document_for_test().find_view(detail.id)->model_annotations.front().visible,"Detail dimension Undo failed");
        live.open_drawing(document.document_id)->redo();window.edit_workspace_document(document.document_id);flush();
        require(window.document_for_test().find_view(detail.id)->model_annotations.front().visible,"Detail dimension Redo failed");
        window.document_for_test().save(path);
        require(drawing::DrawingDocument::load(path).find_view(detail.id)->model_annotations.front().visible,"Detail-owned dimension did not reopen");
        for(int edit=0;edit<3;++edit) {
            canvas->grab();flush();const auto grip=window.model_annotation_handle_for_test(source_dimension.source,1,detail.id);
            require(grip.has_value(),"Detail dimension outside crop has no grip");
            const auto target=*grip+QPointF(0,-35);
            mouse(canvas,QEvent::MouseButtonPress,*grip,Qt::LeftButton,Qt::LeftButton);
            mouse(canvas,QEvent::MouseMove,target,Qt::NoButton,Qt::LeftButton);
            mouse(canvas,QEvent::MouseButtonRelease,target,Qt::LeftButton,Qt::NoButton);canvas->grab();flush();
            const auto moved=window.model_annotation_handle_for_test(source_dimension.source,1,detail.id);
            require(moved&&QLineF(*moved,*grip).length()>10,"Detail dimension cannot move outside its crop");
            require(window.document_for_test().find_view(source.id)->model_annotations==source.model_annotations,"Detail dimension drag changed parent");
        }
        window.document_for_test().save(path);const auto framed=drawing::DrawingDocument::load(path);
        require(framed.find_view(detail.id)->dimension_guide_offset==5&&framed.find_view(detail.id)->model_annotations==window.document_for_test().find_view(detail.id)->model_annotations,"Detail frame/placement did not reopen");
        canvas->grab();flush();
        auto handle=window.detail_label_handle_for_test(detail.id);require(handle.has_value(),"Detail reference label has no movable grip");
        const auto drag=[&](QPointF from,QPointF to,bool cancel){
            mouse(canvas,QEvent::MouseButtonPress,from,Qt::LeftButton,Qt::LeftButton);
            mouse(canvas,QEvent::MouseMove,to,Qt::NoButton,Qt::LeftButton);
            if(cancel){QKeyEvent escape(QEvent::KeyPress,Qt::Key_Escape,Qt::NoModifier);QApplication::sendEvent(canvas,&escape);flush();}
            mouse(canvas,QEvent::MouseButtonRelease,to,Qt::LeftButton,Qt::NoButton);canvas->grab();flush();
        };
        drag(*handle,*handle+QPointF(55,-35),true);
        require(!window.document_for_test().find_view(detail.id)->detail_label_position,"Escape committed detail label movement");
        handle=window.detail_label_handle_for_test(detail.id);
        drag(*handle,*handle+QPointF(55,-35),false);
        const auto position=window.document_for_test().find_view(detail.id)->detail_label_position;
        require(position.has_value()&&QLineF(*window.detail_label_handle_for_test(detail.id),*handle).length()>20,"Detail reference label did not move");
        live.open_drawing(document.document_id)->undo();window.edit_workspace_document(document.document_id);flush();
        require(!window.document_for_test().find_view(detail.id)->detail_label_position,"Detail label movement Undo failed");
        live.open_drawing(document.document_id)->redo();window.edit_workspace_document(document.document_id);flush();
        require(window.document_for_test().find_view(detail.id)->detail_label_position==position,"Detail label movement Redo failed");
        window.document_for_test().save(path);
        require(drawing::DrawingDocument::load(path).find_view(detail.id)->detail_label_position==position,"Detail label position failed to persist");
        const auto yellow=[](const QImage& image){int pixels=0;for(int y=0;y<image.height();++y)for(int x=0;x<image.width();++x){const auto p=image.pixelColor(x,y);pixels+=p.red()>180&&p.green()>140&&p.blue()<100;}return pixels;};
        window.select_view_for_test({});mouse(canvas,QEvent::MouseMove,QPointF(5,5),Qt::NoButton,Qt::NoButton);flush();
        require(yellow(window.render_sheet_for_test(false))>10,"Detail reference lines must be yellow on screen");
        window.grab().save("build/drawing-detail-proof.png");
        // A hatch boundary is owned by this Drawing view; removing it is a
        // pending property edit until OK and never mutates the source Section.
        auto pending=window.document_for_test();pending.find_view(source.id)->section_hatch_crops[section.id]={drawing::ViewCropShape::Circle,{0,0},{{5,5}}};
        live.open_drawing(document.document_id)->commit(pending);window.edit_workspace_document(document.document_id);flush();
        for(bool accept:{false,true}) {
            window.select_view_for_test(source.id);action("editDrawingViewAction")->trigger();flush();
            auto* button=window.findChild<QPushButton*>("drawingHatchCrop_"+QString::fromStdString(section.id));require(button&&button->menu(),"Section table lacks hatch region action");
            QDialog* properties=nullptr;for(auto* owner=button->parentWidget();owner&&!properties;owner=owner->parentWidget())properties=qobject_cast<QDialog*>(owner);
            require(properties,"Hatch action is outside properties");
            button->menu()->actions().back()->trigger();flush();
            require(window.document_for_test().find_view(source.id)->section_hatch_crops.size()==1,"Hatch edit committed before OK");
            properties->findChild<QDialogButtonBox*>()->button(accept?QDialogButtonBox::Ok:QDialogButtonBox::Cancel)->click();flush();
            require(window.document_for_test().find_view(source.id)->section_hatch_crops.size()==(accept?0:1),"Hatch OK/Cancel transaction failed");
            require(live.open_part(part.document_id)->session.document().sections.front().id==section.id,"Drawing hatch edit changed source Section");
        }
        std::cout<<"Detail circle/ellipse/spline input, transient preview, OK/Cancel, editing, persistence and Undo/Redo passed\n";return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
