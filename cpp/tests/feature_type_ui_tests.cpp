#include "primitive_properties_dialog.hpp"
#include "application_settings.hpp"
#include "feature_naming.hpp"
#include "projection_parameter_panel.hpp"
#include "feature_limit_table.hpp"
#include "feature_limit_diagnostic.hpp"
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QStyleOptionViewItem>
#include <QFormLayout>
#include <filesystem>
#include <QPushButton>
#include <QLineEdit>
#include <QMouseEvent>
#include <QCursor>
#include <QSurfaceFormat>
#include <QDir>
#include <zima/viewer/mesh_view.hpp>
#include <zima/viewer/view_theme.hpp>
#include "../common/interaction_colors.hpp"
#include <QApplication>
#include <QComboBox>
#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QGroupBox>
#include <QLayout>
#include <QLabel>
#include <QScrollArea>
#include <QScrollBar>
#include <QDialogButtonBox>
#include <QElapsedTimer>
#include <QThread>
#include <QToolButton>
#include <iostream>
#include <QAbstractItemView>
#include "feature_icons_ui_verification.inc"
#include "rotation_axis_controls_verification.inc"
static void verify_projection_panel(QApplication& application,QWidget& parent) {
    using namespace zima;
    const auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    auto authored=document::PartDocument::create_feature_container("projection-panel-sketch");
    authored.feature.type=document::FeatureType::Projection;
    app::PrimitivePropertiesDialog dialog(authored,false,true,[](auto){},&parent);
    dialog.show();application.processEvents();
    auto* panel=dialog.projection_panel();check(panel&&panel->isVisible(),"Shared Feature omitted Projection panel");
    int previews=0;dialog.set_preview_callback([&](const auto&){++previews;});
    panel->begin_entry(app::ProjectionParameterPanel::Pick::Target,0);
    document::ExtrusionParameters::EndTarget target;target.reference={"target","face",{}};
    check(panel->set_target(target),"Projection panel rejected a valid target");
    auto* output=dialog.findChild<QComboBox*>("projectionOutput");output->setCurrentIndex(2);
    panel->begin_entry(app::ProjectionParameterPanel::Pick::Region,0);check(panel->set_region(target.reference,{1,2,3}),"Projection panel rejected a region");
    panel->begin_entry(app::ProjectionParameterPanel::Pick::Target,0);
    check(panel->set_target(target)&&panel->parameters().regions.size()==1,"Selecting the same target discarded its region");
    output->setCurrentIndex(0);output->setCurrentIndex(2);
    check(panel->parameters().regions.size()==1,"Output mode switch lost retained region choice");
    panel->begin_entry(app::ProjectionParameterPanel::Pick::Target,1);
    check(!panel->set_target(target)&&panel->parameters().targets.size()==1,"Duplicate target was accepted");
    auto* targets=dialog.findChild<QTableWidget*>("projectionTargets");
    targets->cellWidget(0,3)->findChild<QToolButton*>()->click();
    const auto before=dialog.pending_value();previews=0;
    const auto root=std::filesystem::path(__FILE__).parent_path().parent_path().parent_path()/"config/localization";
    for(const auto* language:{"cs","en","de","fr","ru"}) {
        QFile file(QString::fromStdString((root/(std::string(language)+".qt.json")).generic_string()));
        check(file.open(QIODevice::ReadOnly),"Cannot read Projection language catalog");
        app::ApplicationSettings settings;settings.language=language;
        const auto messages=QJsonDocument::fromJson(file.readAll()).object();
        for(auto it=messages.begin();it!=messages.end();++it)settings.qt_translations[it.key()]=it.value().toString();
        app::apply_application_translations(application,settings);application.processEvents();
        for(const auto* theme:{"light","dark"}) {
            settings.theme=theme;app::apply_application_appearance(application,settings);application.processEvents();
            check(targets->horizontalHeaderItem(2)->text()==QObject::tr("Cílové plochy"),"Projection target header did not translate");
            check(!dialog.findChild<QComboBox*>("projectionDirection")&&!dialog.findChild<QCheckBox*>("projectionReverse"),"Projection still exposes manual direction controls");
            check(dialog.findChild<QLabel*>("projectionNotice")->text()==QObject::tr("Promítá se kolmo ke skicové rovině na nejbližší vybranou plochu. Pořadí ploch výsledek nemění."),"Automatic Projection notice did not translate");
            check(panel->active_pick()==app::ProjectionParameterPanel::Pick::Target&&panel->inspected_faces().size()==1,"Projection language/theme lost reference state");
            dialog.resize(dialog.width()+20,dialog.height()+20);application.processEvents();
            check(targets->columnWidth(1)==34&&targets->columnWidth(3)==34,"Projection reference controls stretched");
            dialog.grab().save(QDir::tempPath()+"/zima-projection-"+language+"-"+theme+".png");
        }
    }
    check(previews==0&&dialog.pending_value().feature==before.feature,"Translation/theme calculated or changed Projection");
    const auto flush=[&]{for(int i=0;i<5;++i)application.processEvents();};
    auto* regions=dialog.findChild<QTableWidget*>("projectionRegions");
    auto* scroll=dialog.findChild<QScrollArea*>("featureParametersScroll");
    const auto visible_row=[&](QTableWidget* table) {
        const QRect row(table->viewport()->mapTo(scroll->viewport(),table->visualItemRect(table->item(0,2)).topLeft()),
            table->visualItemRect(table->item(0,2)).size());
        return scroll->viewport()->rect().contains(row);
    };
    for(int height:{900,1000,1200}) {
        parent.resize(1600,height);output->setCurrentIndex(0);flush();output->setCurrentIndex(2);flush();
        scroll->verticalScrollBar()->setValue(0);flush();
        check(visible_row(targets)&&visible_row(regions),"Projection target/region entry is hidden at normal window height");
        const int field_top=output->mapTo(&dialog,QPoint()).y();
        dialog.resize(dialog.width(),dialog.height()+60);flush();
        check(output->mapTo(&dialog,QPoint()).y()==field_top,"Growing Projection lists displaced upper controls");
        check(targets->rowHeight(0)==34&&regions->rowHeight(0)==34,"Projection resize stretched reference rows");
    }
    parent.resize(1600,1000);
    dialog.reject();app::apply_application_translations(application,app::ApplicationSettings{});
    std::cout<<"Projection panel: targets, regions, duplicate prevention, five languages and two themes passed\n";
}
static void verify_projection_rendering(QApplication& application,QWidget& parent) {
    using namespace zima;
    const auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    const auto flush=[&]{QElapsedTimer timer;timer.start();while(timer.elapsed()<70){application.processEvents();QThread::msleep(2);}};
    viewer::MeshView view(&parent);view.setGeometry(0,0,800,600);view.show();
    QCursor::setPos(parent.mapToGlobal(QPoint{parent.width()-10,parent.height()-10}));
    kernel::ViewerMesh mesh;
    kernel::ViewerEdge result;result.reference={"projection","projection:curve:fixture",{}};
    result.points={{5,-10,0},{25,-10,0},{25,10,0},{5,10,0}};mesh.edges.push_back(result);
    mesh.points.push_back({{5,-10,0},{"projection","projection:point:fixture",{}},{},true});
    mesh.original_references.edges=mesh.edges;mesh.original_references.points=mesh.points;
    auto source=result;source.reference.semantic_key="projection:preview:source:fixture";
    for(auto& p:source.points)p.x-=35;
    source.color=result.color="#FFFFFF";
    view.set_mesh(mesh);auto camera=view.camera_state();camera[0]=1;camera[1]=camera[2]=camera[3]=0;
    camera[7]=10;view.set_camera_state(camera);
    view.set_transient_edges({source,result});view.fit_all();flush();
    const auto project=[&](kernel::Vec3 p){
        const auto a=view.ray_at({0,0}),b=view.ray_at({double(view.width()),double(view.height())});
        check(a&&b,"Projection renderer has no camera");
        return QPointF((p.x-a->first.x)/(b->first.x-a->first.x)*view.width(),
            (p.y-a->first.y)/(b->first.y-a->first.y)*view.height());
    };
    const auto has_color=[&](const QImage& image,kernel::Vec3 point,QColor expected){
        const auto at=(project(point)*image.devicePixelRatio()).toPoint();
        const auto background=image.pixelColor(at+QPoint(0,6));
        for(int y=at.y()-3;y<=at.y()+3;++y)for(int x=at.x()-3;x<=at.x()+3;++x) {
            if(!image.rect().contains(x,y))continue;const auto pixel=image.pixelColor(x,y);
            if(std::abs(pixel.red()-expected.red())<15&&std::abs(pixel.green()-expected.green())<15&&std::abs(pixel.blue()-expected.blue())<15)return true;
            // A one-pixel GL line at 150% DPI may cover only 75% of a
            // framebuffer pixel. Verify its color against the local background
            // instead of requiring an opaque sample or thickening the product.
            if(expected==interaction::selected) {
                const std::array<double,3> delta{double(expected.red()-background.red()),double(expected.green()-background.green()),double(expected.blue()-background.blue())};
                const std::array<double,3> sample{double(pixel.red()-background.red()),double(pixel.green()-background.green()),double(pixel.blue()-background.blue())};
                double norm=0.,dot=0.;for(int i=0;i<3;++i){norm+=delta[i]*delta[i];dot+=delta[i]*sample[i];}
                const double coverage=norm>0.?dot/norm:0.;bool matches=coverage>=.25&&coverage<=1.05;
                for(int i=0;i<3;++i)matches&=std::abs(sample[i]-coverage*delta[i])<12.;
                if(matches)return true;
            }
        }
        return false;
    };
    for(const auto* theme:{"dark","light"}) {
        app::ApplicationSettings settings;settings.theme=theme;app::apply_application_appearance(application,settings);flush();
        const auto foreground=viewer::view_theme(application.palette()).foreground;
        view.clear_selection();view.set_transient_edges({});flush();
        check(has_color(view.grabFramebuffer(),mesh.points.front().position,foreground),"Projected endpoint does not match theme foreground");
        view.set_transient_edges({source,result});
        view.set_transient_model_points({{{-30,-10,0},{"projection","projection:preview:source:point:fixture",{}},{},true}});flush();
        const auto preview=view.grabFramebuffer();
        for(const auto point:{kernel::Vec3{-20,-10,0},kernel::Vec3{15,-10,0},kernel::Vec3{-30,-10,0}})
            check(has_color(preview,point,foreground),"Projection source/result preview is not theme-aware");
        preview.save(QDir::tempPath()+"/zima-projection-preview-"+theme+".png");
        view.set_transient_edges({});
        view.set_container_preview_provider([source,result](const auto&,const auto&){return std::vector{source,result};},[](const auto&,const auto&){return true;});
        view.confirm_container("projection");flush();const auto selected=view.grabFramebuffer();
        check(view.confirmed_candidate().has_value(),"Projection fixture has no native container candidate");
        std::cout<<"Projection selected "<<theme<<" vertices="<<view.property("gpuSourceWireVertexCount").toInt()
            <<" source="<<has_color(selected,{-20,-10,0},interaction::selected)<<" result="<<has_color(selected,{15,-10,0},interaction::selected)<<'\n';
        for(const auto point:{kernel::Vec3{-20,-10,0},kernel::Vec3{15,-10,0}})
            check(has_color(selected,point,interaction::selected),"Projection selection omitted source or result wire");
        selected.save(QDir::tempPath()+"/zima-projection-selected-"+theme+".png");
    }
    view.clear_selection();view.set_selection_contract({viewer::CandidateKind::Vertex});flush();
    const auto candidates=view.selection_candidates_at(project(mesh.points.front().position));
    check(std::ranges::any_of(candidates,[](const auto& c){return c.semantic_key=="projection:point:fixture";}),
        "Projected endpoint lost its reference candidate");
    std::cout<<"Projection rendering: source/result curves and points, two themes, complete selected wire and endpoint picking passed\n";
}
static void verify_curve_stroke_width(QApplication& application,QWidget& parent) {
    using namespace zima;
    const auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    const auto flush=[&]{QElapsedTimer timer;timer.start();while(timer.elapsed()<60){application.processEvents();QThread::msleep(2);}};
    viewer::MeshView view(&parent);view.setGeometry(0,0,800,600);view.show();
    QCursor::setPos(parent.mapToGlobal(QPoint{parent.width()-10,parent.height()-10}));
    auto camera=view.camera_state();camera[0]=1;camera[1]=camera[2]=camera[3]=0;camera[7]=10;view.set_camera_state(camera);
    // Measure integrated framebuffer coverage across the middle of the same
    // horizontal stroke. This catches physical-pixel GL fallbacks at high DPI
    // without confusing antialiasing with a different logical pen width.
    const auto width=[&](const QImage& image,QColor color) {
        const auto a=view.ray_at({0,0}),b=view.ray_at({double(view.width()),double(view.height())});
        check(a&&b,"Curve width fixture has no camera");
        const double row=(0-a->first.y)/(b->first.y-a->first.y)*view.height()*image.devicePixelRatio();
        double total=0;int columns=0;
        for(int x=image.width()/2-30;x<image.width()/2+30;++x) {
            const auto bg=image.pixelColor(x,int(std::round(row))+8);
            const std::array<double,3> delta{double(color.red()-bg.red()),double(color.green()-bg.green()),double(color.blue()-bg.blue())};
            double norm=0;for(auto d:delta)norm+=d*d;
            for(int y=int(std::round(row))-6;y<=int(std::round(row))+6;++y) {
                const auto pixel=image.pixelColor(x,y);
                const double dot=(pixel.red()-bg.red())*delta[0]+(pixel.green()-bg.green())*delta[1]+(pixel.blue()-bg.blue())*delta[2];
                total+=std::clamp(dot/norm,0.,1.);
            }
            ++columns;
        }
        return total/columns/image.devicePixelRatio();
    };
    for(const auto* theme:{"dark","light"}) {
        app::ApplicationSettings settings;settings.theme=theme;app::apply_application_appearance(application,settings);flush();
        const auto foreground=viewer::view_theme(application.palette()).foreground;
        for(const auto* key:{"segment:fixture","curve:segment:fixture","projection:curve:fixture","wrap:sketch:7:fixture:curve:1:a"}) {
            kernel::ViewerEdge edge;edge.reference={"curve",key,{}};edge.display_owner_id="curve";
            edge.overlay=!std::string_view(key).starts_with("projection:");edge.points={{-20,0,0},{20,0,0}};
            kernel::ViewerMesh mesh;mesh.edges={edge};mesh.original_references.edges=mesh.edges;
            view.clear_selection();view.set_transient_edges({});view.set_mesh(mesh);view.fit_all();flush();
            const double normal=width(view.grabFramebuffer(),foreground);
            view.set_transient_edges({edge});flush();const double preview=width(view.grabFramebuffer(),interaction::selected);
            view.set_transient_edges({});
            view.set_container_preview_provider([edge](const auto&,const auto&){return std::vector{edge};},[](const auto&,const auto&){return true;});
            view.confirm_container("curve");flush();const double selected=width(view.grabFramebuffer(),interaction::selected);
            view.clear_selection();view.set_selection_contract({viewer::CandidateKind::Container});
            const QPointF at(view.width()/2.,view.height()/2.);
            QMouseEvent move(QEvent::MouseMove,at,QPointF(view.mapToGlobal(at.toPoint())),Qt::NoButton,Qt::NoButton,Qt::NoModifier);
            QApplication::sendEvent(&view,&move);flush();
            check(view.hovered_candidate()&&view.hovered_candidate()->owner_id=="curve","Curve width fixture was not actually hovered");
            const double hover=width(view.grabFramebuffer(),interaction::hover);
            std::cout<<"Curve width "<<theme<<' '<<key<<" DPR="<<view.devicePixelRatioF()<<" normal="<<normal<<" preview="<<preview<<" selected="<<selected<<" hover="<<hover<<'\n';
            check(std::abs(normal-2.)<.3&&std::abs(preview-normal)<.3&&std::abs(selected-normal)<.3&&std::abs(hover-normal)<.3,
                "Authored curve changes width between normal, preview and selection");
        }
    }
}
static void verify_limit_localization(QApplication& application,QWidget& parent) {
    using namespace zima;
    const auto check=[](bool ok,const char* text){if(!ok)throw std::runtime_error(text);};
    auto authored=document::PartDocument::create_feature_container("localized-limits");
    authored.feature.sides[0].extrusion_extent=document::EndCondition::UpTo;
    for(const auto* owner:{"source-a","source-b"}) {
        document::ExtrusionParameters::EndTarget target;target.reference={owner,"plane",{}};target.label=owner;
        authored.feature.sides[0].targets.push_back(target);
    }
    auto failure=kernel::OrderedUpToFailure::AmbiguousAdjacency;
    app::PrimitivePropertiesDialog dialog(authored,false,true,[&](auto){throw kernel::OrderedUpToError(failure,0,1);},&parent);
    dialog.show();application.processEvents();
    auto* limits=static_cast<app::FeatureLimitTable*>(dialog.findChild<QWidget*>("featureSideLimits0"));
    limits->begin_entry(1);
    auto* eye=limits->table()->cellWidget(0,6)->findChild<QToolButton*>();eye->click();
    const auto before=dialog.pending_value();int previews=0;dialog.set_preview_callback([&](const auto&){++previews;});
    previews=0;
    const auto palette=application.palette();
    const auto root=std::filesystem::path(__FILE__).parent_path().parent_path().parent_path()/"config/localization";
    for(const auto* language:{"cs","en","de","fr","ru"}) {
        QFile file(QString::fromStdString((root/(std::string(language)+".qt.json")).generic_string()));
        check(file.open(QIODevice::ReadOnly),"Cannot read the ordered-limit translation catalog");
        app::ApplicationSettings settings;settings.language=language;
        const auto messages=QJsonDocument::fromJson(file.readAll()).object();
        for(auto item=messages.begin();item!=messages.end();++item)settings.qt_translations[item.key()]=item.value().toString();
        app::apply_application_translations(application,settings);application.processEvents();
        for(const auto* theme:{"light","dark"}) {
            settings.theme=theme;app::apply_application_appearance(application,settings);application.processEvents();
            check(limits->findChild<QPushButton*>("featureLimitDown")->text()==QObject::tr("Dolů"),"Live language change missed the target ordering controls");
            check(limits->active_row()==1&&dialog.highlighted_reference_entries().size()==1,"Language/theme change lost entry or inspection identity");
            check(dialog.findChild<QLabel*>("featureUpToDraftNotice")->text()==QObject::tr(
                "Exact preview"),"Draft preview notice did not follow the live language");
            auto* correction=dialog.findChild<QDoubleSpinBox*>("featureSideCorrection0");
            auto* correction_row=correction->parentWidget();
            auto* form=qobject_cast<QFormLayout*>(correction_row->parentWidget()->layout());
            auto* label=form?qobject_cast<QLabel*>(form->labelForField(correction_row)):nullptr;
            check(label&&label->text()==QObject::tr("Korekce"),
                "Correction label did not follow the live language");
            for(int row:{0,1}) {
                QImage cell(240,36,QImage::Format_ARGB32_Premultiplied);cell.fill(application.palette().color(QPalette::Base));
                QPainter painter(&cell);QStyleOptionViewItem option;option.rect=cell.rect();
                option.palette=application.palette();option.font=limits->table()->font();option.state=QStyle::State_Enabled;
                option.widget=limits->table();limits->table()->itemDelegate()->paint(&painter,option,limits->table()->model()->index(row,3));painter.end();
                check(row==0?cell.pixelColor(230,18)==QColor("#00D1FF"):cell.pixelColor(1,18)==QColor("#4DD811"),
                    "Reference inspection/input colors violate the shared azure/green contract");
            }
            for(const auto code:{kernel::OrderedUpToFailure::InvalidInput,kernel::OrderedUpToFailure::AmbiguousAdjacency,
                    kernel::OrderedUpToFailure::AmbiguousRetainedPatch,kernel::OrderedUpToFailure::EmptyPatch,
                    kernel::OrderedUpToFailure::DisconnectedChain,kernel::OrderedUpToFailure::SelfIntersection}) {
                failure=code;dialog.buttons()->button(QDialogButtonBox::Ok)->click();application.processEvents();
                const auto expected=app::feature_limit_diagnostic(kernel::OrderedUpToError(code,0,1));
                const auto actual=dialog.findChild<QLabel*>("featureValidationError")->text();
                check(actual==expected&&actual.contains('1')&&actual.contains('2')&&!actual.contains("%1"),
                    "Rejected limit did not show localized affected rows and reason");
            }
            for(auto* ancestor=limits->parentWidget();ancestor;ancestor=ancestor->parentWidget())
                if(auto* scroll=qobject_cast<QScrollArea*>(ancestor))scroll->ensureWidgetVisible(limits);
            application.processEvents();application.processEvents();
            check(dialog.findChild<QScrollArea*>("featureParametersScroll")->horizontalScrollBar()->maximum()==0,
                "Feature target columns overflow a sufficiently wide parent View");
            dialog.grab().save(QDir::tempPath()+"/zima-ordered-limits-"+language+"-"+theme+".png");
        }
    }
    check(previews==0&&dialog.pending_value().feature==before.feature,"Language/theme changes calculated or altered a Feature draft");
    dialog.reject();app::apply_application_translations(application,app::ApplicationSettings{});application.setPalette(palette);
    std::cout<<"Ordered Up To: five languages, two themes, live state preservation and six localized row diagnostics passed"<<std::endl;
}
static void verify_ordered_limits(QApplication& application,QWidget& parent) {
    using namespace zima;
    const auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    const auto flush=[&]{QElapsedTimer timer;timer.start();while(timer.elapsed()<50){application.processEvents();QThread::msleep(2);}};
    auto authored=document::PartDocument::create_feature_container("ordered-ui-sketch");
    authored.feature.sides[0].extrusion_extent=document::EndCondition::UpTo;
    authored.feature.sides[0].up_to.length_correction=-0.;
    authored.feature.sides[0].up_to.angle_correction_degrees=7.123456789;
    int commits=0,picks=0,inspections=0,previews=0;
    app::PrimitivePropertiesDialog dialog(authored,true,true,[&](auto){++commits;},&parent);
    dialog.set_reference_highlights_changed_callback([&]{++inspections;});
    dialog.set_preview_callback([&](const auto&){++previews;});
    dialog.show();flush();
    check(dialog.prepare_feature_up_to_target(-1,1)==
            app::FeatureUpToTargetDecision::DirectionChanged&&
            dialog.pending_value().feature.reversed_sides,
        "Opposite Up-to target did not reverse the Feature direction");
    check(dialog.prepare_feature_up_to_target(1,-1)==
            app::FeatureUpToTargetDecision::DirectionChanged&&
            !dialog.pending_value().feature.reversed_sides,
        "Forward Up-to target did not restore the Feature direction");
    dialog.set_extrusion_target({"source-a","plane",{}},{0,0,12},{0,0,1},"source-a");
    dialog.findChild<QComboBox*>("featureSideMode1")->setCurrentIndex(1);flush();
    dialog.findChild<QComboBox*>("featureSideEnd1")->setCurrentIndex(1);flush();
    auto* reverse_limits=static_cast<app::FeatureLimitTable*>(dialog.findChild<QWidget*>("featureSideLimits1"));
    reverse_limits->begin_entry(0);
    check(dialog.prepare_feature_up_to_target(1,1)==
            app::FeatureUpToTargetDecision::SameSideConflict&&
            !dialog.pending_value().feature.reversed_sides,
        "Second Up-to side accepted a target in the first side's half-space");
    check(dialog.prepare_feature_up_to_target(-1,1)==
            app::FeatureUpToTargetDecision::Accepted&&
            !dialog.pending_value().feature.reversed_sides,
        "Second Up-to side changed the shared Feature direction");

    auto sheet_cut=document::PartDocument::create_extrusion_container(
        "sheet-cut-direction-sketch");
    sheet_cut.extrusion.sheet_cut=true;
    sheet_cut.combine_mode=document::CombineMode::Subtract;
    sheet_cut.extrusion.end_condition_forward=document::EndCondition::UpTo;
    app::PrimitivePropertiesDialog sheet_cut_dialog(sheet_cut,true,true,
        [&](auto){++commits;},&parent);
    sheet_cut_dialog.set_preview_callback([&](const auto&){++previews;});
    sheet_cut_dialog.show();flush();
    const int sheet_previews=previews;
    check(sheet_cut_dialog.prepare_feature_up_to_target(-1,std::nullopt)==
            app::FeatureUpToTargetDecision::DirectionChanged&&
            sheet_cut_dialog.pending_value().extrusion.direction==
                document::ExtrusionDirection::Reverse&&
            previews==sheet_previews,
        "Opposite Sheet Cut Up-to target did not reverse without an incomplete preview");
    check(sheet_cut_dialog.prepare_feature_up_to_target(1,std::nullopt)==
            app::FeatureUpToTargetDecision::DirectionChanged&&
            sheet_cut_dialog.pending_value().extrusion.direction==
                document::ExtrusionDirection::Forward,
        "Forward Sheet Cut Up-to target did not restore the extrusion direction");
    sheet_cut_dialog.set_extrusion_target(
        {"sheet-cut-target","face",{}},{0,0,10},{0,0,1},
        "sheet-cut-target");
    auto* sheet_extent=sheet_cut_dialog.findChild<QComboBox*>(
        "extrusionExtentMode");
    auto* sheet_reverse_end=sheet_cut_dialog.findChild<QComboBox*>(
        "extrusionReverseEndCondition");
    sheet_extent->setCurrentIndex(sheet_extent->findData("two_sides"));
    sheet_reverse_end->setCurrentIndex(sheet_reverse_end->findData("up_to"));
    flush();
    check(sheet_cut_dialog.prepare_feature_up_to_target(1,1)==
            app::FeatureUpToTargetDecision::SameSideConflict&&
            sheet_cut_dialog.pending_value().extrusion.direction==
                document::ExtrusionDirection::Forward,
        "Second Sheet Cut Up-to side accepted the first side's half-space");
    check(sheet_cut_dialog.prepare_feature_up_to_target(-1,1)==
            app::FeatureUpToTargetDecision::Accepted&&
            sheet_cut_dialog.pending_value().extrusion.direction==
                document::ExtrusionDirection::Forward,
        "Second Sheet Cut Up-to side changed the shared direction");
    sheet_cut_dialog.reject();
    dialog.findChild<QComboBox*>("featureSideMode1")->setCurrentIndex(0);flush();
    auto* limits=static_cast<app::FeatureLimitTable*>(dialog.findChild<QWidget*>("featureSideLimits0"));
    limits->begin_entry(0);
    dialog.set_extrusion_target_request([&]{++picks;});
    auto* table=limits->table();
    const auto click=[&](QWidget* widget,QPoint point){
        for(const auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
            QMouseEvent event(type,QPointF(point),QPointF(widget->mapToGlobal(point)),Qt::LeftButton,
                type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
            QApplication::sendEvent(widget,&event);
        }
        flush();
    };
    const auto field=[&](int row){
        table->scrollToItem(table->item(row,3));
        for(auto* ancestor=table->parentWidget();ancestor;ancestor=ancestor->parentWidget())
            if(auto* area=qobject_cast<QScrollArea*>(ancestor))area->ensureWidgetVisible(table);
        flush();click(table->viewport(),table->visualItemRect(table->item(row,3)).center());
        if(limits->active_row()!=static_cast<std::size_t>(row)) {
            dialog.grab().save(QDir::tempPath()+"/zima-ordered-entry-failure.png");
            const auto box=table->visualItemRect(table->item(row,3));
            std::cerr<<"Entry row="<<row<<" rect="<<box.x()<<','<<box.y()<<','<<box.width()<<','<<box.height()
                <<" viewport="<<table->viewport()->width()<<'x'<<table->viewport()->height()<<" active="
                <<(limits->active_row()?int(*limits->active_row()):-1)<<'\n';
        }
    };
    const auto assign=[&](const char* owner){dialog.set_extrusion_target({owner,"plane",{}},{0,0,12},{0,0,1},owner);flush();};
    check(table->isVisible()&&table->rowCount()>=3,"Ordered Up To table is absent or shorter than three rows");
    check(std::signbit(dialog.pending_value().feature.sides[0].up_to.length_correction),"Opening the table lost signed zero");
    for(int row=0;row<3;++row) {
        field(row);check(limits->active_row()==row,"Reference field did not arm the selected row");
        check(!dialog.allows_point_end_target()&&dialog.allows_face_end_target(),"A face target did not retain face-only entry");
        assign(row==0?"source-a":row==1?"source-b":"source-c");
    }
    check(picks==3&&dialog.pending_value().feature.sides[0].targets.size()==3,"Appending references replaced an earlier row");
    auto* eye=table->cellWidget(0,6)->findChild<QToolButton*>();
    click(eye,eye->rect().center());
    check(dialog.highlighted_reference_entries().size()==1,"Eye did not inspect the exact reference");
    const auto before_entry=previews;
    field(1);check(dialog.highlighted_reference_entries().size()==1,"Arming another row cleared independent inspection");
    check(previews==before_entry,"Reference entry calculated a new preview");
    const auto before_rejected=dialog.pending_value();bool rejected=false;
    try {assign("source-a");}catch(const std::invalid_argument&){rejected=true;}
    check(rejected&&dialog.pending_value().feature==before_rejected.feature&&limits->active_row()==1,
        "Duplicate reference rejection changed the draft or ended input");
    assign("source-d");check(dialog.pending_value().feature.sides[0].targets[1].reference.owner_id=="source-d",
        "Replacing a middle row changed another reference");
    // Ordering owns one checkbox, independently of field input and inspection.
    table->item(0,0)->setCheckState(Qt::Checked);flush();
    auto* down=limits->findChild<QPushButton*>("featureLimitDown");
    check(down->isEnabled(),"Selected row cannot move down");click(down,down->rect().center());
    check(dialog.pending_value().feature.sides[0].targets[1].reference.owner_id=="source-a"&&
        table->item(1,0)->checkState()==Qt::Checked&&dialog.highlighted_reference_entries().size()==1,
        "Reordering lost the selected or inspected reference identity");
    auto* choose=table->cellWidget(1,4)->findChild<QComboBox*>();choose->setCurrentIndex(2);flush();
    const auto graph=dialog.pending_value().feature.sides[0];
    check(graph.up_to.retained_side(graph.targets[1].reference,graph.targets[0].reference)==false,
        "Retained patch selection is not attached to its directed source pair");
    dialog.finish_extrusion_target_entry(true);check(dialog.highlighted_reference_entries().empty(),"Ending input retained temporary inspection");
    for(const double correction:{-2.5,0.,3.25}) {
        check(dialog.set_inline_parameter_value("side0_up_to_length_correction",correction),"Length correction is not editable");
        check(dialog.pending_value().feature.sides[0].up_to.length_correction==correction,"Length correction was altered");
    }
    auto* mode=dialog.findChild<QComboBox*>("featureSideMode0");mode->setCurrentIndex(2);flush();
    dialog.findChild<QComboBox*>("featureSideEnd0")->setCurrentIndex(2);flush();
    check(dialog.pending_value().feature.sides[0].up_to.angle_correction_degrees==7.123456789,
        "Switching operation rounded the authored angular correction");
    check(dialog.set_inline_parameter_value("side0_up_to_angle_correction",-4.5),"Angular correction is not editable");
    mode->setCurrentIndex(1);flush();
    check(dialog.pending_value().feature.sides[0].up_to.length_correction==3.25&&
        dialog.pending_value().feature.sides[0].up_to.angle_correction_degrees==-4.5,"Switching operations lost independent corrections");
    auto* type=dialog.findChild<QComboBox*>("featureType");type->setCurrentIndex(1);flush();
    dialog.set_extrusion_target({"axis-source","plane",{}},{0,0,20},{0,0,1},"axis-source");
    const auto single=dialog.pending_value().feature.sides[0];
    check(single.targets.size()==1&&single.up_to.retained_patches.empty()&&!single.up_to.primary_cap_source,
        "Replacing an Axis's single limit retained obsolete multi-face adjacency");
    type->setCurrentIndex(4);flush();
    check(dialog.pending_value().feature.sides[0].up_to.length_correction==3.25&&
        dialog.pending_value().feature.sides[0].up_to.angle_correction_degrees==-4.5,"Axis transition lost inactive Modeling corrections");
    check(commits==0&&inspections>0,"Draft interaction committed a document transaction");
    dialog.reject();check(commits==0&&authored.feature.sides[0].targets.empty(),"Cancel changed the source definition");
    app::PrimitivePropertiesDialog point_dialog(authored,true,true,[&](auto){++commits;},&parent);
    point_dialog.show();flush();
    auto* point_limits=static_cast<app::FeatureLimitTable*>(point_dialog.findChild<QWidget*>("featureSideLimits0"));
    check(point_limits,"Point limit table missing");point_limits->begin_entry(0);
    check(point_dialog.allows_point_end_target()&&point_dialog.allows_face_end_target(),"Empty Up To did not offer both target kinds");
    const auto clear_point_limit=[&] {
        auto* remove=point_limits->table()->cellWidget(0,2)->findChild<QPushButton*>();
        check(remove,"Up To clear control missing");click(remove,remove->rect().center());
        check(point_dialog.pending_value().feature.sides[0].targets.empty()&&
            point_dialog.allows_point_end_target()&&point_dialog.allows_face_end_target(),"Clearing the last target did not unlock its kind");
    };
    for(const auto key:{"point:segment-end","point"}) {
        point_dialog.set_extrusion_target({"stop",key,{}},{12,8,7},{0,0,1},"Stop",document::EndTargetKind::Point);flush();
        point_limits->begin_entry(0);
        check(point_dialog.allows_point_end_target()&&!point_dialog.allows_face_end_target(),"A point target did not retain point-only entry");
        point_limits->begin_entry(1);
        check(point_limits->active_row()==0&&!(point_limits->table()->item(1,3)->flags()&Qt::ItemIsEnabled),"Point mode allowed an additional target row");
        const auto before=point_dialog.pending_value();bool rejected_kind=false;
        try {point_dialog.set_extrusion_target({"plane","plane",{}},{0,0,9},{0,0,1});}
        catch(const std::invalid_argument&){rejected_kind=true;}
        check(rejected_kind&&point_dialog.pending_value()==before,"Replacing a point with a face changed the locked draft");
        point_dialog.set_extrusion_target({"replacement",key,{}},{10,4,9},{0,0,1},"Replacement",document::EndTargetKind::Point);
        check(point_dialog.pending_value().feature.sides[0].targets.size()==1,"Point replacement appended another target");
        clear_point_limit();
        point_dialog.set_extrusion_target({"plane","plane",{}},{0,0,9},{0,0,1});point_limits->begin_entry(0);
        check(!point_dialog.allows_point_end_target()&&point_dialog.allows_face_end_target(),"A face target offered point replacement");
        const auto face_before=point_dialog.pending_value();rejected_kind=false;
        try {point_dialog.set_extrusion_target({"stop",key,{}},{0,0,7},{0,0,1},"Stop",document::EndTargetKind::Point);}
        catch(const std::invalid_argument&){rejected_kind=true;}
        check(rejected_kind&&point_dialog.pending_value()==face_before,"Replacing a face with a point changed the locked draft");
        clear_point_limit();
    }
    point_dialog.reject();check(commits==0,"Point target draft created a transaction");
    std::cout<<"Ordered Up To: append/replace/reorder/retained sides/inspection/corrections/Cancel passed"<<std::endl;
}
static void verify_rendering(QApplication& application,QWidget& parent) {
    using namespace zima;
    viewer::MeshView view(&parent);view.setGeometry(0,0,800,600);view.show();
    const auto flush=[&] {QElapsedTimer timer;timer.start();while(timer.elapsed()<60){application.processEvents();QThread::msleep(2);}};
    const auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    QCursor::setPos(parent.mapToGlobal(QPoint(parent.width()-10,parent.height()-10)));
    view.set_mesh({});flush();const auto background=view.grabFramebuffer();
    for(const auto type:{document::FeatureType::Axis,document::FeatureType::Plane,document::FeatureType::Modeling,document::FeatureType::Point}) {
        auto part=document::PartDocument::create_default();auto sketch=sketcher::Sketch::create_default();
        auto feature=document::PartDocument::create_feature_container(sketch.id);
        feature.name="";feature.feature.type=type;feature.feature.show_point=true;
        sketch.owner_container_id=feature.id;
        sketch.plane=type==document::FeatureType::Axis?sketcher::SketchPlane::XZ:sketcher::SketchPlane::XY;
        sketch.plane_auto=false;part.history={feature};part.sketches={sketch};part.resolve_constructions();
        auto mesh=part.feature_result_mesh(feature);
        if(type==document::FeatureType::Plane) {
            // A later coincident datum must not paint over the selected plane.
            auto other=mesh.edges.front();other.reference.owner_id="coincident-plane";
            other.display_owner_id="coincident-plane";mesh.edges.push_back(other);
        }
        view.clear_selection();view.set_mesh(std::move(mesh));
        auto camera=view.camera_state();camera[0]=1;camera[1]=camera[2]=camera[3]=0;
        // Match a normal Part camera: its Origin initializes a readable
        // screen-constant datum scale before any standalone Feature is added.
        camera[7]=10;
        view.set_camera_state(camera);view.fit_all();flush();
        const auto project=[&](kernel::Vec3 p) {
            const auto a=view.ray_at({0,0}),b=view.ray_at({double(view.width()),double(view.height())});
            check(a&&b,"Feature renderer has no camera ray");
            return QPointF((p.x-a->first.x)/(b->first.x-a->first.x)*view.width(),
                (p.y-a->first.y)/(b->first.y-a->first.y)*view.height());
        };
        const auto colored=[&](const QImage& image,const QColor& color,bool exclude_points) {
            int count=0;const double ratio=image.devicePixelRatio();
            for(int y=0;y<image.height();++y)for(int x=0;x<image.width();++x) {
                const auto c=image.pixelColor(x,y);
                // At DPR 1 a 1.5 px datum can cover only fractions of pixels.
                // Compare its blended colour against the empty framebuffer,
                // rather than requiring an almost fully covered pixel.
                const auto bg=background.pixelColor(x,y);
                const std::array<double,3> delta{double(color.red()-bg.red()),double(color.green()-bg.green()),double(color.blue()-bg.blue())};
                const std::array<double,3> actual{double(c.red()-bg.red()),double(c.green()-bg.green()),double(c.blue()-bg.blue())};
                double dot=0,norm=0;for(int i=0;i<3;++i){dot+=actual[i]*delta[i];norm+=delta[i]*delta[i];}
                const double coverage=norm>1?dot/norm:0;
                if(coverage<.25||coverage>1.1)continue;
                if(std::abs(actual[0]-coverage*delta[0])>10||std::abs(actual[1]-coverage*delta[1])>10||std::abs(actual[2]-coverage*delta[2])>10)continue;
                if(exclude_points&&std::ranges::any_of(view.mesh().points,[&](const auto& p) {
                    const auto at=project(p.position)*ratio;return std::abs(x-at.x())<12*ratio&&std::abs(y-at.y())<12*ratio;
                }))continue;
                ++count;
            }
            return count;
        };
        const auto idle=view.grabFramebuffer();
        idle.save(QDir::tempPath()+"/zima-feature-idle-"+QString::number(int(type))+".png");
        std::cout<<"Render type "<<int(type)<<" axes="<<view.mesh().axes.size()<<" wire pixels="<<colored(idle,interaction::axis,true)<<std::endl;
        if(type==document::FeatureType::Axis||type==document::FeatureType::Plane)
            check(colored(idle,interaction::axis,true)>30,"Feature axis/plane has no visible idle wire");
        if(type==document::FeatureType::Modeling)
            check(colored(idle,interaction::axis,false)>0,"Enabled Modeling origin dot is not visible while idle");
        if(type==document::FeatureType::Modeling) {
            for(bool point:{false,true})for(bool text:{false,true}) {
                auto changed=feature;changed.name="Visible name";
                changed.feature.show_point=point;changed.feature.show_text=text;
                view.set_mesh(part.feature_result_mesh(changed));flush();
                check((colored(view.grabFramebuffer(),interaction::axis,false)>0)==(point||text),
                    "Idle Feature visibility switches do not control rendering");
            }
            view.set_mesh(part.feature_result_mesh(feature));flush();
        }
        if(type==document::FeatureType::Axis) {
            auto authored=feature;
            authored.feature.show_point=authored.feature.show_text=false;
            view.clear_selection();view.set_selection_contract({});view.set_mesh(part.feature_result_mesh(authored));flush();
            check(colored(view.grabFramebuffer(),interaction::axis,true)>30&&
                    view.mesh().axes.size()==1&&view.mesh().original_references.axes.size()==1,
                "Authored Feature Axis is not visible in 3D");
            view.set_mesh(part.feature_result_mesh(feature));view.set_selection_contract({viewer::CandidateKind::Container});flush();
            const auto at=project({0,20,0});const auto candidates=view.selection_candidates_at(at);
            check(std::ranges::any_of(candidates,[&](const auto& c){return c.kind==viewer::CandidateKind::Container&&c.owner_id==feature.id;}),
                "Axis line does not offer its Feature container");
            QMouseEvent event(QEvent::MouseMove,at,QPointF(view.mapToGlobal(at.toPoint())),Qt::NoButton,Qt::NoButton,Qt::NoModifier);
            QApplication::sendEvent(&view,&event);flush();
            check(colored(view.grabFramebuffer(),interaction::hover,true)>30,"Hovered Axis does not highlight its line");
        }
        view.confirm_container(feature.id);flush();
        check(view.confirmed_candidate()&&view.confirmed_candidate()->owner_id==feature.id,"Tree cannot confirm a datum Feature");
        const auto selected=view.grabFramebuffer();
        check(colored(selected,interaction::selected,type==document::FeatureType::Axis||type==document::FeatureType::Plane)>10,
            "Selected Feature has no highlighted wire/origin");
        selected.save(QDir::tempPath()+"/zima-feature-render-"+QString::number(int(type))+".png");
        view.clear_selection();flush();
    }
}
int main(int argc,char** argv) {
    QSurfaceFormat format;format.setRenderableType(QSurfaceFormat::OpenGL);format.setVersion(3,3);
    format.setProfile(QSurfaceFormat::CoreProfile);format.setDepthBufferSize(24);format.setSamples(4);
    QSurfaceFormat::setDefaultFormat(format);
    QApplication application(argc,argv);
    QWidget parent;if(qEnvironmentVariableIsSet("ZIMA_VERIFY_HIDDEN_WINDOWS"))parent.setAttribute(Qt::WA_DontShowOnScreen);
    parent.resize(1600,1000);parent.show();
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_ROTATION_AXIS_CONTROLS_ONLY")) {
        try {verify_rotation_axis_controls(application,parent);return 0;}
        catch(const std::exception& error){std::cerr<<error.what()<<std::endl;return 1;}
    }
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_FEATURE_ICONS_ONLY")) {
        try {verify_feature_icons(application,parent);return 0;}
        catch(const std::exception& error){std::cerr<<error.what()<<std::endl;return 1;}
    }
    auto feature=zima::document::PartDocument::create_feature_container("fixture-sketch");
    auto part=zima::document::PartDocument::create_default();
    feature.name=zima::app::next_feature_name(part,feature.feature.type,feature.id);
    feature.feature.automatic_name=feature.name;
    feature.feature.sides[0].draft_angle_degrees=5.123456789;
    feature.feature.sides[1].draft_angle_degrees=-3.987654321;
    zima::app::PrimitivePropertiesDialog dialog(feature,true,true,[](auto){},&parent);
    dialog.set_feature_name_provider([&](auto type){return zima::app::next_feature_name(part,type,feature.id);});
    dialog.show();
    const auto flush=[&] {QElapsedTimer timer;timer.start();while(timer.elapsed()<50){application.processEvents();QThread::msleep(2);}};
    auto* type=dialog.findChild<QComboBox*>("featureType");
    try {
        flush();
        auto* point_display=dialog.findChild<QCheckBox*>("featureShowPoint");
        auto* text_display=dialog.findChild<QCheckBox*>("featureShowText");
        auto* origin_axis=dialog.findChild<QCheckBox*>("featureOriginAxis");
        auto* centroid_axis=dialog.findChild<QCheckBox*>("featureCentroidAxis");
        if(point_display||text_display||!origin_axis||!centroid_axis||
           std::abs(origin_axis->geometry().center().y()-
               centroid_axis->geometry().center().y())>2||
           !(type->geometry().right()<origin_axis->geometry().left()&&
             origin_axis->geometry().right()<centroid_axis->geometry().left()))
            throw std::runtime_error("Feature Point/Text switches remain visible or the shared type row is invalid");
        type->setCurrentIndex(1);flush();
        auto* axis_direction=dialog.findChild<QComboBox*>("featureAxisDirection");
        auto* profile_plane=dialog.findChild<QComboBox*>("featureProfilePlane");
        auto* axis_selector=dialog.findChild<QWidget*>("featureAxisDirectionSelector");
        if(!axis_direction||axis_direction->isVisible()||!axis_selector||
           !axis_selector->isVisible()||profile_plane->isVisible()||
           axis_direction->count()!=4||axis_direction->itemText(0)!="X"||
           axis_direction->itemText(1)!="Y"||axis_direction->itemText(2)!="Z")
            throw std::runtime_error("Feature Axis has no direct local X/Y/Z direction choice");
        type->setCurrentIndex(4);flush();
        type->setCurrentIndex(1);flush();
        type->setCurrentIndex(static_cast<int>(feature.feature.type));flush();
        auto* initial_scroll=dialog.findChild<QScrollArea*>("propertiesContentScrollArea");
        if(initial_scroll->verticalScrollBar()->maximum()>0&&dialog.height()<parent.height()-30)
            throw std::runtime_error("Initial Feature properties unnecessarily hide fields: height="+
                std::to_string(dialog.height())+" overflow="+std::to_string(initial_scroll->verticalScrollBar()->maximum()));
        if(dialog.pending_value().feature.sides!=feature.feature.sides)
            throw std::runtime_error("Opening Feature properties rounded an authored side parameter");
        const auto initial_type=type->currentIndex();type->setCurrentIndex(4);flush();
        QCursor::setPos(parent.mapToGlobal(QPoint(5,parent.height()-5)));flush();
        auto* result_group=dialog.findChild<QGroupBox*>("featureResultGroup");
        auto* add=dialog.findChild<QPushButton*>("featureAdd");
        auto* subtract=dialog.findChild<QPushButton*>("featureSubtract");
        const auto result_rect=result_group->geometry(),add_rect=add->geometry(),subtract_rect=subtract->geometry();
        const auto dialog_rect=dialog.geometry();
        const auto initial_parameters=dialog.pending_value().feature;
        for(int pass=0;pass<3;++pass)for(auto* button:{subtract,add}) {
            const auto icon_key=button->icon().cacheKey();
            QCursor::setPos(button->mapToGlobal(button->rect().center()));flush();
            QEnterEvent enter(button->rect().center(),button->rect().center(),button->mapToGlobal(button->rect().center()));
            QApplication::sendEvent(button,&enter);flush();
            if(button->icon().cacheKey()!=icon_key)
                throw std::runtime_error("Operation hover replaces its unchanged icon and invalidates layout");
            if(result_group->geometry()!=result_rect||add->geometry()!=add_rect||subtract->geometry()!=subtract_rect||dialog.geometry()!=dialog_rect)
                throw std::runtime_error("Hovering a Feature operation changes the parameter block geometry");
            QCursor::setPos(parent.mapToGlobal(QPoint(5,parent.height()-5)));flush();
            if(result_group->geometry()!=result_rect||dialog.pending_value().feature!=initial_parameters)
                throw std::runtime_error("Leaving a Feature operation changes geometry or parameters");
        }
        type->setCurrentIndex(initial_type);flush();
        auto* first=dialog.findChild<QComboBox*>("featureSideMode0");
        auto* second=dialog.findChild<QComboBox*>("featureSideMode1");
        auto* first_end=dialog.findChild<QComboBox*>("featureSideEnd0");
        auto* second_end=dialog.findChild<QComboBox*>("featureSideEnd1");
        auto* first_angle=dialog.findChild<QDoubleSpinBox*>("featureSideValue0");
        auto* second_angle=dialog.findChild<QDoubleSpinBox*>("featureSideValue1");
        {
        const auto original_palette=application.palette();
        for(const auto& theme:{QStringLiteral("light"),QStringLiteral("dark"),QStringLiteral("light")}) {
        zima::app::ApplicationSettings appearance;appearance.theme=theme;
        zima::app::apply_application_appearance(application,appearance);
        zima::app::PrimitivePropertiesDialog probe(feature,true,true,[](auto){},&parent);
        probe.show();flush();
        auto* probe_mode=probe.findChild<QComboBox*>("featureSideMode0");
        auto* probe_end=probe.findChild<QComboBox*>("featureSideEnd0");
        // The fixed-size inspection eye must fit its reference row after a
        // compact operation becomes an Extrusion, including a short viewport.
        for(const int available_height:{1400,720}) {
            parent.resize(1600,available_height);
            for(const int operation:{2,1,3,1}) {
                probe_mode->setCurrentIndex(operation);flush();
                probe_end->setCurrentIndex(operation==2?2:1);flush();
                if(operation==3)continue;
                auto* area=probe.findChild<QScrollArea*>("featureParametersScroll");
                if(area->verticalScrollBar()->maximum()>0&&probe.height()<parent.height()-30)
                    throw std::runtime_error("Feature operation change leaves unused height while scrolling its rows");
                for(auto* eye:probe.findChildren<QToolButton*>("referenceInspectionButton")) {
                    if(!eye->isVisible())continue;
                    auto* row=eye->parentWidget();
                    std::cout<<"UpTo eye="<<eye->width()<<'x'<<eye->height()
                        <<" row="<<row->width()<<'x'<<row->height()
                        <<" dialog="<<probe.height()<<std::endl;
                    if(eye->size()!=QSize(30,30)||!row->rect().contains(eye->geometry()))
                        throw std::runtime_error("Feature UpTo inspection eye is clipped by its reference row");
                    // A short View legitimately needs scrolling. Its complete
                    // fixed-size row must remain reachable in both viewports.
                    for(auto* ancestor=row;ancestor;ancestor=ancestor->parentWidget())
                        if(auto* area=qobject_cast<QScrollArea*>(ancestor))area->ensureWidgetVisible(eye);
                    flush();
                    for(auto* ancestor=row->parentWidget();ancestor&&!qobject_cast<QScrollArea*>(ancestor);ancestor=ancestor->parentWidget()) {
                        const QRect bounds(eye->mapTo(ancestor,QPoint()),eye->size());
                        if(!ancestor->rect().contains(bounds)) {
                            probe.grab().save(QDir::tempPath()+"/zima-up-to-eye-clipping.png");
                            std::cout<<"clip="<<ancestor->objectName().toStdString()
                                <<" bounds="<<bounds.x()<<','<<bounds.y()<<','<<bounds.width()<<','<<bounds.height()
                                <<" ancestor="<<ancestor->width()<<'x'<<ancestor->height()<<std::endl;
                            throw std::runtime_error("Feature UpTo inspection eye is clipped by "+ancestor->objectName().toStdString());
                        }
                    }
                }
            }
        }
        parent.resize(1600,1000);flush();
        }
        application.setPalette(original_palette);
        }
        const auto verify_rotation=[&](bool ok){if(!ok)throw std::runtime_error("Feature rotation controls allow overlap or change an extrusion");};
        first->setCurrentIndex(2);second->setCurrentIndex(2);
        first_angle->setValue(300);verify_rotation(second_angle->value()==60);
        second_angle->setValue(200);verify_rotation(first_angle->value()==160);
        second_end->setCurrentIndex(1);verify_rotation(first->currentIndex()==0);
        first->setCurrentIndex(1);verify_rotation(second->currentIndex()==2&&second_end->currentIndex()==1);
        first->setCurrentIndex(2);first_end->setCurrentIndex(0);first_angle->setValue(90);
        auto* symmetry=dialog.findChild<QCheckBox*>("featureSymmetric");symmetry->setChecked(true);
        first_angle->setValue(250);verify_rotation(first_angle->value()==180);
        first_end->setCurrentIndex(1);verify_rotation(!symmetry->isChecked()&&second->currentIndex()==0);
        first->setCurrentIndex(1);first_end->setCurrentIndex(0);
        if(dialog.pending_value().feature.sides[0].draft_angle_degrees!=feature.feature.sides[0].draft_angle_degrees||
           dialog.pending_value().feature.sides[1].draft_angle_degrees!=feature.feature.sides[1].draft_angle_degrees)
            throw std::runtime_error("Switching side operations changed stored draft angles");
        auto* first_draft=dialog.findChild<QDoubleSpinBox*>("featureSideDraft0");
        auto* second_draft=dialog.findChild<QDoubleSpinBox*>("featureSideDraft1");
        if(!first_draft||!second_draft)throw std::runtime_error("Missing Feature draft fields");
        first_draft->setValue(-7.5);second_draft->setValue(2.25);
        for(int pass=0;pass<3;++pass)for(int i=0;i<5;++i) {
            type->setCurrentIndex(i);flush();
            const auto* origin_toggle=dialog.findChild<QCheckBox*>("featureOriginAxis");
            if(dialog.findChild<QCheckBox*>("featureShowPoint")||
               dialog.findChild<QCheckBox*>("featureShowText")||
               type->geometry().right()>=origin_toggle->geometry().left())
                throw std::runtime_error("Removed Feature visibility switches remain or type controls overlap");
            if(pass==0&&i==4)dialog.grab().save(QDir::tempPath()+"/zima-feature-visibility-properties.png");
            const auto pending=dialog.pending_value();
            if(pending.feature.sides[0].draft_angle_degrees!=-7.5||pending.feature.sides[1].draft_angle_degrees!=2.25)
                throw std::runtime_error("Type switch lost independently authored draft angles");
            if(pending.name!=zima::app::next_feature_name(part,pending.feature.type,feature.id)||
                pending.feature.automatic_name!=pending.name)throw std::runtime_error("Type switch lost automatic naming");
            if(i>=3) {
                auto* plane=dialog.findChild<QGroupBox*>("featurePlaneGroup");
                auto* sketch=dialog.findChild<QGroupBox*>("featureSketchGroup");
                if(plane->geometry().right()>=sketch->geometry().left() || plane->y()!=sketch->y())
                    throw std::runtime_error("Sketch button is not beside the Plane section");
            }
            auto* scroll=dialog.findChild<QScrollArea*>("featureParametersScroll");
            if(i==4&&scroll->verticalScrollBar()->maximum()>0&&
                dialog.height()-scroll->mapTo(&dialog,QPoint(0,scroll->height())).y()>dialog.buttons()->height()+dialog.findChild<QLabel*>("featureValidationError")->height()+4*dialog.layout()->spacing()+dialog.layout()->contentsMargins().bottom())
                throw std::runtime_error("Unused dialog space hides Feature parameters behind a scrollbar: height="+std::to_string(dialog.height())+" scrollBottom="+std::to_string(scroll->mapTo(&dialog,QPoint(0,scroll->height())).y())+" buttons="+std::to_string(dialog.buttons()->height())+" scroll="+std::to_string(scroll->height())+" maximum="+std::to_string(scroll->maximumHeight())+" minimum="+std::to_string(scroll->minimumHeight()));
            for(const auto* name:{"featureProfilePlane","featureProfilePlaneSelector","featureAxisDirectionSelector","featureProfileOffset","featureSideValue0","featureSideValue1","featureThinSide","featureSideDraft0","featureSideDraft1"}) {
                auto* field=dialog.findChild<QWidget*>(name);
                const bool draft_field=QString(name).startsWith("featureSideDraft");
                const bool shown=draft_field?i==4&&(QString(name).endsWith('0')?first:second)->currentIndex()==1:
                    QString(name)=="featureThinSide"?i==4:
                    QString(name)=="featureAxisDirectionSelector"?i==1:
                    QString(name)=="featureProfilePlane"?false:
                    QString(name)=="featureProfilePlaneSelector"?i!=0&&i!=1:
                    QString(name)=="featureProfileOffset"?i!=0:(i==1||i==4);
                if(field->isVisible()!=shown)throw std::runtime_error(
                    std::string("Wrong Feature field visibility: ")+name+
                    " type="+std::to_string(i)+" expected="+
                    std::to_string(shown)+" actual="+
                    std::to_string(field->isVisible()));
                if(shown) {
                    const auto* container=field->parentWidget();
                    std::cout<<i<<' '<<name<<" height="<<field->height()<<" hint="<<field->minimumSizeHint().height()
                        <<" group="<<container->height()<<" groupHint="<<container->minimumSizeHint().height()
                        <<" dialog="<<dialog.height()<<" dialogHint="<<dialog.minimumSizeHint().height()<<std::endl;
                    if(field->height()<field->minimumSizeHint().height()||!container->rect().contains(field->geometry()))
                        throw std::runtime_error("Feature controls are clipped after switching type");
                }
            }
        }
        auto* name=dialog.findChild<QLineEdit*>("featureName");
        type->setCurrentIndex(1);flush();
        const auto check_axis=[&](bool ok){if(!ok)throw std::runtime_error("Ordinary Feature Axis end controls are inconsistent");};
        check_axis(first_end->isVisible()&&second_end->isVisible()&&
            dialog.findChild<QGroupBox*>("featurePlaneGroup")->isVisible()&&
            axis_selector->isVisible()&&
            !dialog.findChild<QComboBox*>("featureProfilePlane")->isVisible()&&
            dialog.findChild<QDoubleSpinBox*>("featureProfileOffset")->isVisible());
        for(auto* ending:{first_end,second_end}) {
            ending->setCurrentIndex(1);flush();
            const std::size_t side=ending==first_end?0:1;
            check_axis(dialog.pending_value().feature.sides[side].extrusion_extent==zima::document::EndCondition::UpTo);
            ending->setCurrentIndex(2);flush();
            check_axis(!dialog.pending_value().feature.sides[side].axis_enabled);
            ending->setCurrentIndex(0);flush();
            check_axis(dialog.pending_value().feature.sides[side].length>0);
        }
        name->setText("My reference");type->setCurrentIndex(1);flush();
        if(dialog.pending_value().name!="My reference"||!dialog.pending_value().feature.automatic_name.empty())
            throw std::runtime_error("Type switch overwrote a custom name");
        part.history.push_back(feature);part.history.back().name=zima::app::feature_name_prefix(zima::document::FeatureType::Axis).toStdString()+" 01";
        if(zima::app::next_feature_name(part,zima::document::FeatureType::Axis,"")!=
            zima::app::feature_name_prefix(zima::document::FeatureType::Axis).toStdString()+" 02")
            throw std::runtime_error("Automatic name collides with an existing object");
    dialog.hide();verify_ordered_limits(application,parent);verify_limit_localization(application,parent);verify_projection_panel(application,parent);verify_rendering(application,parent);verify_projection_rendering(application,parent);verify_curve_stroke_width(application,parent);
    }catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}
    return 0;
}
