#include <zima/viewer/mesh_view.hpp>
#include <zima/drawing/drawing_document.hpp>
#include <zima/drawing_render/sheet_renderer.hpp>
#include <zima/drawing_render/pdf_export.hpp>
#include <zima/drawing_render/dxf_export.hpp>
#include <zima/workspace/native_documents.hpp>
#include <zima/drawing/view_orientation.hpp>
#include "../app/drawing_depth_view.hpp"
#include <QApplication>
#include <QEventLoop>
#include <QTimer>
#include <QVariantAnimation>
#include <QQuaternion>
#include <filesystem>
#include <iostream>
#include <cmath>

using namespace zima;
namespace {
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
double distance(kernel::Vec3 a,kernel::Vec3 b){return std::hypot(a.x-b.x,a.y-b.y,a.z-b.z);}
void wait_for_camera(viewer::MeshView& model) {
    // The first window paint can consume part of the animation's startup time.
    QEventLoop loop;
    QTimer timeout;
    timeout.setSingleShot(true);
    QObject::connect(&timeout,&QTimer::timeout,&loop,&QEventLoop::quit);
    timeout.start(5000);
    for(auto* animation:model.findChildren<QVariantAnimation*>(Qt::FindDirectChildrenOnly)) {
        if(animation->state()!=QAbstractAnimation::Running)continue;
        QObject::connect(animation,&QVariantAnimation::finished,&loop,&QEventLoop::quit);
        loop.exec();
        check(timeout.isActive(),"Viewer camera animation did not finish");
    }
    QApplication::processEvents();
}
drawing::ProjectionCamera viewer_camera(const viewer::MeshView& view) {
    const auto state=view.camera_state();
    const auto q=QQuaternion(state[0],state[1],state[2],state[3]).normalized().conjugated();
    const auto axis=[&](QVector3D v){auto p=q.rotatedVector(v);return kernel::Vec3{p.x(),p.y(),p.z()};};
    return {axis({1,0,0}),axis({0,1,0}),axis({0,0,1})};
}
kernel::ViewerMesh marker_fixture(const drawing::ProjectionCamera& camera) {
    const auto point=[&](double x,double y,double z){const auto h=camera.horizontal,v=camera.vertical,d=camera.depth;
        return kernel::Vec3{x*h.x+y*v.x+z*d.x,x*h.y+y*v.y+z*d.y,x*h.z+y*v.z+z*d.z};};
    kernel::ViewerMesh mesh;
    mesh.vertices={point(-20,-20,0),point(20,-20,0),point(20,20,0),point(-20,20,0)};
    mesh.triangles={0,1,2,0,2,3};mesh.triangle_references={{"panel","front",{}},{"panel","front",{}}};
    // An asymmetric L in front of the opaque panel, a line behind it.
    mesh.edges.push_back({{point(-12,10,3),point(-12,3,3),point(-3,3,3)},{"marker","front",{}}});
    mesh.edges.push_back({{point(3,-6,-3),point(12,-6,-3)},{"marker","back",{}}});
    return mesh;
}
bool front_visible(const std::vector<drawing::ProjectedEdge>& edges) {
    bool front=false,back=false;
    for(const auto& edge:edges)if(!edge.hidden&&edge.source.owner_id=="marker"){
        front|=edge.source.semantic_key=="front";back|=edge.source.semantic_key=="back";
    }
    return front&&!back;
}
drawing::ProjectionCamera quarter_turn(const drawing::ProjectionCamera& camera,double right,double up) {
    // Independent world-space Rodrigues rotation about the screen-tangent axis.
    auto axis=kernel::dimension_unit(kernel::dimension_sub(
        kernel::dimension_scale(camera.vertical,right),kernel::dimension_scale(camera.horizontal,up)));
    const auto turn=[&](kernel::Vec3 p){return kernel::dimension_add(kernel::dimension_cross(axis,p),
        kernel::dimension_scale(axis,kernel::dimension_dot(axis,p)));};
    return {turn(camera.horizontal),turn(camera.vertical),turn(camera.depth)};
}
void check_frame(const drawing::ProjectionCamera& actual,const drawing::ProjectionCamera& expected) {
    check(distance(actual.horizontal,expected.horizontal)<2e-6&&distance(actual.vertical,expected.vertical)<2e-6&&
        distance(actual.depth,expected.depth)<2e-6,"Projected camera is not the expected rigid world rotation");
    check(distance(kernel::dimension_cross(actual.horizontal,actual.vertical),actual.depth)<2e-6,
        "Projection has reversed handedness");
}
QImage sheet_image(const drawing::DrawingSheet& sheet,bool printing) {
    QImage image(int(sheet.width_mm()*3),int(sheet.height_mm()*3),QImage::Format_ARGB32);
    image.fill(printing?Qt::white:Qt::black);QPainter painter(&image);
    drawing_render::SheetRenderer renderer;renderer.set_render_sheet(&sheet);renderer.paint_sheet(painter,3,{},printing);
    return image;
}
}
int main(int argc,char** argv) {
    QApplication app(argc,argv);
    try {
        if(argc==4&&std::string_view(argv[1])=="--render-saved-drawing") {
            const auto source=std::filesystem::absolute(argv[2]);
            const auto output=std::filesystem::absolute(argv[3]);
            std::filesystem::create_directories(output);
            auto document=drawing::DrawingDocument::load(source);
            workspace::Workspace live;
            workspace::insert_native_document(live,workspace::read_native_document(source));
            for(std::size_t index=0;index<document.sheets.size();++index) {
                const auto& sheet=document.sheets[index];
                check(sheet_image(sheet,true).save(QString::fromStdString(
                    (output/(std::to_string(index)+"-saved.png")).string())),"Cannot capture saved Drawing");
            }
            drawing_render::export_pdf(document,output/"saved.pdf",{},&live,true);
            std::cout<<"Saved Drawing captured and exported without authoring edits\n";
            return 0;
        }
        const auto output=std::filesystem::absolute(argc>1?argv[1]:"build/verification/drawing-handedness");
        std::filesystem::create_directories(output);
        viewer::MeshView model;model.resize(720,640);model.show();
        workspace::Workspace live;
        std::string native_id;
        std::optional<kernel::ViewerMesh> native;
        if(argc>2) {
            const auto id=workspace::insert_native_document(live,workspace::read_native_document(std::filesystem::absolute(argv[2])));
            native_id=id;
            const auto* part=live.open_part(id);check(part&&!part->session.calculated_boundaries().empty(),"Missing native Part geometry");
            const auto& bodies=part->session.calculated_boundaries().back().body_outputs;
            check(bodies.size()==1,"Handedness fixture expects one Body");native=bodies.begin()->second.get().mesh;
            native->points.clear();native->axes.clear();native->dimensions.clear();
        }
        const std::array views{std::pair{drawing::ViewOrientation::Front,viewer::StandardView::Front},
            std::pair{drawing::ViewOrientation::Back,viewer::StandardView::Back},
            std::pair{drawing::ViewOrientation::Left,viewer::StandardView::Left},
            std::pair{drawing::ViewOrientation::Right,viewer::StandardView::Right},
            std::pair{drawing::ViewOrientation::Top,viewer::StandardView::Top},
            std::pair{drawing::ViewOrientation::Bottom,viewer::StandardView::Bottom},
            std::pair{drawing::ViewOrientation::Isometric,viewer::StandardView::Isometric}};
        unsigned failed=0;
        for(const auto [orientation,standard]:views) {
            model.set_standard_view(standard);wait_for_camera(model);const auto expected=viewer_camera(model);
            const auto actual=drawing::standard_camera(orientation);const auto mesh=marker_fixture(expected);
            model.set_mesh(mesh);model.fit_all();model.set_display_mode(viewer::DisplayMode::HiddenEdges);app.processEvents();
            const auto name=std::to_string(int(orientation));
            check(model.grabFramebuffer().save(QString::fromStdString((output/(name+"-model.png")).string())),"Missing model frame");
            drawing::DrawingView view;view.id=name;view.source_document_id="asymmetric-marker-fixture";
            view.camera=actual;view.display_style=drawing::DisplayStyle::VisibleEdges;
            drawing::prepare_interactive_view(view,std::make_shared<const kernel::ViewerMesh>(mesh));
            const auto image=app::drawing_depth_view().render(view,{-22,-22,44,44},10,10,Qt::white,Qt::gray,2,1);
            check(!image.isNull()&&image.save(QString::fromStdString((output/(name+"-drawing.png")).string())),"Missing drawing frame");
            const auto h=distance(actual.horizontal,expected.horizontal),v=distance(actual.vertical,expected.vertical),d=distance(actual.depth,expected.depth);
            const bool visibility=front_visible(drawing::project_edges(mesh,actual));
            std::cout<<"orientation="<<name<<" horizontal="<<h<<" vertical="<<v<<" depth="<<d<<" front-visible="<<visibility<<'\n';
            if(h>2e-6||v>2e-6||d>2e-6||!visibility)++failed;
            if(failed)continue;
            const auto ink=[&](int row,int begin,int end){unsigned count=0;for(int y=row-2;y<=row+2;++y)
                for(int x=begin;x<end;++x)if(qAlpha(image.pixel(x,y)))++count;return count;};
            check(ink(190,105,185)>60&&ink(280,255,335)==0,"GPU drawing is mirrored or exposes the rear marker");
            for(const auto method:{drawing::ProjectionMethod::FirstAngle,drawing::ProjectionMethod::ThirdAngle})
                for(int direction=1;direction<=8;++direction) {
                    const double angle=(direction-1)*std::acos(-1.)/4;
                    const double sign=method==drawing::ProjectionMethod::FirstAngle?-1:1;
                    const auto child=drawing::projected_camera(actual,static_cast<drawing::ProjectionDirection>(direction),method);
                    const auto expected_child=quarter_turn(expected,sign*std::cos(angle),sign*std::sin(angle));
                    check_frame(child,expected_child);
                    check(front_visible(drawing::project_edges(marker_fixture(expected_child),child)),"Derived view changed occlusion side");
                }
            auto doc=drawing::DrawingDocument::create_default();view.x=100;view.y=150;view.scale=1;
            doc.sheets.front().views={view};
            const auto file=output/(name+".drwz");doc.save(file);
            const auto reopened=drawing::DrawingDocument::load(file);
            const auto& saved_view=reopened.sheets.front().views.front();
            check(saved_view.camera==actual&&saved_view.projected_edges==view.projected_edges&&
                std::ranges::equal(saved_view.projected_triangles,view.projected_triangles,[](const auto& a,const auto& b){
                    return a.points==b.points&&a.vertex_depths==b.vertex_depths&&a.source==b.source;
                }),"Save/reopen changed orientation or depth geometry");
            workspace::DrawingState state(doc);auto changed=doc;changed.sheets.front().views.front().camera=drawing::rotated_camera(actual,17,-23,31);
            state.commit(changed);check(state.undo()&&state.document().sheets.front().views.front().camera==actual,"Undo changed the original camera");
            check(state.redo()&&state.document().sheets.front().views.front().camera==changed.sheets.front().views.front().camera,"Redo lost edited camera");
            for(bool printing:{false,true}) {
                drawing::prepare_output_view(doc.sheets.front().views.front());
                const auto paper=sheet_image(doc.sheets.front(),printing);
                const auto ink_at=[&](int row,int begin,int end){unsigned count=0;for(int y=row-1;y<=row+1;++y)for(int x=begin;x<end;++x) {
                    const int gray=qGray(paper.pixel(x,y));if(printing?gray<224:gray>32)++count;}return count;};
                paper.save(QString::fromStdString((output/(name+(printing?"-print.png":"-sheet.png"))).string()));
                std::cout<<"paper orientation="<<name<<" printing="<<printing<<" front="<<ink_at(432,296,319)<<" back="<<ink_at(459,341,364)<<'\n';
                check(ink_at(432,296,319)>15&&ink_at(459,341,364)==0,"Paper/print transform mirrored the marker or exposed its rear");
            }
            if(native) {
                model.set_mesh(*native);model.fit_all();app.processEvents();
                model.grabFramebuffer().save(QString::fromStdString((output/(name+"-native-model.png")).string()));
                auto native_view=drawing::DrawingDocument::create_view(native_id,std::filesystem::absolute(argv[2]),*native,orientation);
                native_view.x=100;native_view.y=150;native_view.scale=.7;
                doc.sheets.front().views={native_view};
                sheet_image(doc.sheets.front(),false).save(QString::fromStdString((output/(name+"-native-sheet.png")).string()));
                drawing_render::export_pdf(doc,output/(name+"-native.pdf"),{},&live,true);
                drawing_render::export_dxf(doc,doc.sheets.front().id,output/(name+"-native.dxf"),{},&live,true);
            }
        }
        app::destroy_drawing_depth_view();
        check(failed==0,"Drawing cameras disagree with the actual model viewer or expose the back marker");
        std::cout<<"Seven viewer cameras, GPU/paper/print markers, 112 derived views, native persistence and Undo/Redo passed\n";return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
