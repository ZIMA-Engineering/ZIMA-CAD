#include "appearance_dialog.hpp"
#include <QTableWidget>
#include <zima/document/component_source.hpp>
#include <QApplication>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QElapsedTimer>
#include <QLineEdit>
#include <QListWidget>
#include <QMouseEvent>
#include <QPushButton>
#include <QSlider>
#include <QSpinBox>
#include <QTemporaryDir>
#include <QThread>
#include <QVariantAnimation>
#include <iostream>
#include <algorithm>
#include <set>
#include <zima/assembly/assembly_document.hpp>
#include <zima/document/part_document.hpp>
#include <zima/document/object_annotation_frames.hpp>
#include <zima/kernel/pattern_geometry.hpp>
#include <zima/kernel/axis_display.hpp>
#include <zima/kernel/appearance_resolution.hpp>
using namespace zima;
void require(bool ok, const char *message) {
  if (!ok)
    throw std::runtime_error(message);
}
void render() {
  QElapsedTimer t;
  t.start();
  while (t.elapsed() < 250) {
    QApplication::processEvents();
    QThread::msleep(5);
  }
}
void mirrored_appearance() {
  kernel::Appearance appearance;
  appearance.bodies["source-body"]={"#E53935",.32,.7};
  appearance.owner_bodies={{"source","source-body"},{"mirror","mirror-body"},{"nested","nested-body"}};
  appearance.groups.push_back({"white","White face","source-body",{"#ECEFF1",.1,.2},{"source::cap"}});
  const kernel::FaceReference face{"mirror",kernel::mirror_source_key("source","cap"),{}};
  const kernel::FaceReference other{"mirror",kernel::mirror_source_key("source","side"),{}};
  require(*kernel::copied_face_style(appearance,face)==appearance.groups.front().style,"Mirror lost its source face finish");
  require(*kernel::copied_face_style(appearance,other)==appearance.bodies.at("source-body"),"Mirror lost its source Body finish");
  const kernel::FaceReference nested{"nested",kernel::mirror_source_key("mirror",face.semantic_key),{}};
  require(*kernel::copied_face_style(appearance,nested)==appearance.groups.front().style,"Nested Mirror lost face ancestry");
  appearance.groups.front().style.color="#2277CC";
  require(kernel::copied_face_style(appearance,nested)->color=="#2277CC","Mirror retained stale source colors");
  appearance.bodies["mirror-body"]={"#CCAA22",.5,0};
  require(*kernel::copied_face_style(appearance,face)==appearance.bodies.at("mirror-body"),"Explicit Mirror appearance does not override inheritance");
  appearance.groups.push_back({"override","Override","mirror-body",{"#226644",.2,.4},{face.owner_id+"::"+face.semantic_key}});
  require(*kernel::copied_face_style(appearance,face)==appearance.groups.back().style,"Explicit Mirror face style lost precedence");
  const auto roundtrip=document::deserialize_appearance(document::serialize_appearance(appearance));
  require(*kernel::copied_face_style(roundtrip,face)==appearance.groups.back().style,"Mirror colors lost native persistence");
  std::cout<<"Mirror source Body/face finish, nested copies, changed source, explicit overrides and persistence passed\n";
}
void mirrored_view_presentation() {
  kernel::ViewerMesh source;
  source.vertices={{-2,-1,0},{2,-1,0},{0,2,0}};source.triangles={0,1,2};
  source.triangle_references={{"source","cap",{}}};
  for(int i=0;i<3;++i) {
    kernel::ViewerEdge edge;edge.points={source.vertices[i],source.vertices[(i+1)%3]};
    edge.reference={"source","edge:"+std::to_string(i),{}};source.edges.push_back(edge);
    kernel::ViewerPoint point;point.position=source.vertices[i];point.reference={"source","vertex:"+std::to_string(i),{}};
    point.always_visible=false;point.display_owner_id="source";source.points.push_back(point);
  }
  source.original_references={source.vertices,source.triangles,source.triangle_references,source.edges,source.points,{}};
  const auto copied=kernel::mirrored_viewer_mesh(source,{{0,0,0},{1,0,0}},"mirror");
  viewer::MeshView view;view.resize(600,450);view.show();
  view.set_candidate_filter([](const auto&){return false;});view.set_mesh(copied);view.set_standard_view(viewer::StandardView::Top);
  view.set_body_surface_styles({}, {},{{"\x1fsource",{"#E53935",.35,.6}}},{{"\x1fsource\x1f" "cap",{"#ECEFF1",.1,.2}}});
  for(int i=0;i<4;++i)render();const auto inherited=view.grabFramebuffer();
  view.set_body_surface_styles({}, {},{{"\x1fmirror",{"#ECEFF1",.1,.2}}});render();
  require(inherited==view.grabFramebuffer(),"Mirror View does not inherit source face color and finish");
  view.set_body_surface_styles({}, {},{{"\x1fsource",{"#E53935",.35,.6}}});render();const auto inherited_body=view.grabFramebuffer();
  view.set_body_surface_styles({}, {},{{"\x1fmirror",{"#E53935",.35,.6}}});render();
  require(inherited_body==view.grabFramebuffer()&&inherited_body!=inherited,"Mirror View does not inherit source Body color and finish");
  view.set_container_preview_provider([&](const auto&,const auto&){return copied.edges;},[](const auto&,const auto&){return true;});
  for(const bool component:{false,true}) {
    const auto select=[&] {
      if(component)view.confirm_container_component_wire("mirror","body",copied.edges,{});
      else view.confirm_container("mirror");
      render();
    };
    view.set_mesh(copied,false);select();const auto with_points=view.grabFramebuffer();
    auto without=copied;without.points.clear();without.original_references.points.clear();
    view.set_mesh(without,false);select();
    require(with_points==view.grabFramebuffer(),"Whole Mirror selection exposed its topology points");
    require(with_points!=inherited_body,"Whole Mirror selection has no wire feedback");
  }
  std::cout<<"Mirror View face/Body appearance and whole-container selection without topology points passed\n";
}
void copied_axis_presentation() {
  kernel::ViewerMesh source;
  source.axes.push_back({{0,0,0},{1,0,0},12,{"source","axis:primary",{}}});
  source.axes.push_back({{0,4,0},{1,0,0},12,{"source","centerline:from:centroid:profile",{}}});
  kernel::ViewerEdge curve;curve.reference={"source","centerline:from:centroid:curve",{}};
  curve.construction=curve.overlay=curve.dash_dot=true;
  curve.points={{-5,-4,0},{0,-2,0},{5,-4,0}};source.edges.push_back(curve);
  for(const int operation:{0,1,2,3,4}) {
    kernel::PatternRequest pattern;pattern.linear[0].count=2;pattern.linear[0].spacing=20;
    auto copied=operation==0?kernel::mirrored_viewer_mesh(source,{{10,0,0},{1,0,0}},"copy"):
      operation==1?kernel::pattern_copy_mesh(source,pattern,1,"copy"):
      kernel::scaled_body_mesh(source,2,{-20,0,0},"copy");
    if(operation==3)copied=kernel::mirrored_viewer_mesh(copied,{{20,0,0},{1,0,0}},"nested");
    if(operation==4)copied=kernel::scaled_body_mesh(kernel::pattern_copy_mesh(copied,pattern,1,"nested"),.5,{20,0,0},"final");
    auto control=copied;
    for(auto& axis:control.axes) {std::string storage;axis.reference.semantic_key=kernel::construction_source_key(axis.reference.semantic_key,storage);}
    for(auto& edge:control.edges) {std::string storage;edge.reference.semantic_key=kernel::construction_source_key(edge.reference.semantic_key,storage);}
    viewer::MeshView view;view.resize(600,450);view.set_candidate_filter([](const auto&){return false;});view.show();view.set_standard_view(viewer::StandardView::Top);
    view.fit_points({{10,-10,0},{30,10,0}});
    // Standard views animate for 850 ms; compare only the settled camera.
    for(int frame=0;frame<4;++frame)render();
    view.set_mesh(control,false);render();const auto expected=view.grabFramebuffer();
    view.set_mesh(copied,false);render();
    if(view.grabFramebuffer()!=expected) {
      expected.save("pattern-axis-expected.png");view.grabFramebuffer().save("pattern-axis-actual.png");
      std::cerr<<"Copied presentation operation="<<operation<<'\n';
      throw std::runtime_error("Copied construction presentation differs from its source types");
    }
    view.set_reference_visibility(viewer::ReferenceVisibility::Axes,false);render();
    require(view.grabFramebuffer()!=expected,"Copied construction axes ignore visibility");
    view.set_reference_visibility(viewer::ReferenceVisibility::Axes,true);render();
    require(view.grabFramebuffer()==expected,"Copied axes do not restore after visibility toggle");
  }
  std::cout<<"Scale/Pattern/Mirror axes and curved centerlines: identical presentation and visibility toggles passed\n";
}
void coincident_transparent_surface() {
  kernel::ViewerMesh opaque;
  opaque.vertices={{-2,-2,0},{2,-2,0},{2,2,0},{-2,2,0},{0,0,0}};
  opaque.triangles={0,1,2,0,2,3};
  opaque.triangle_references={{"target","face",{}},{"target","face",{}}};
  auto together=opaque;
  together.triangles.insert(together.triangles.end(),{0,1,4,1,2,4,2,3,4,3,0,4});
  for(int i=0;i<4;++i)together.triangle_references.push_back({"stock","face",{}});
  viewer::MeshView view;view.resize(600,450);view.show();
  view.set_candidate_filter([](const auto&){return false;});
  view.set_display_mode(viewer::DisplayMode::Shaded);
  view.set_body_surface_styles({"#CC4422",.5,0},{},{{"\x1f" "stock",{"#402244CC",.5,0}}});
  for(const auto orientation:{viewer::StandardView::Top,viewer::StandardView::Isometric}) {
    view.set_mesh(opaque);view.set_standard_view(orientation);
    for(int frame=0;frame<4;++frame)render();
    const auto expected=view.grabFramebuffer();
    view.set_mesh(together,false);render();
    require(expected==view.grabFramebuffer(),"Coincident transparent stock fights opaque target pixels");
    // Distinct foreground material must still blend, not disappear with ties.
    auto nearer=together;
    for(const auto& p:opaque.vertices)nearer.vertices.push_back({p.x,p.y,p.z+.1});
    for(std::size_t i=opaque.triangles.size();i<nearer.triangles.size();++i)nearer.triangles[i]+=5;
    view.set_mesh(nearer,false);render();
    require(expected!=view.grabFramebuffer(),"Nearer transparent stock was hidden");
    std::reverse(together.triangle_references.begin(),together.triangle_references.end());
    std::rotate(together.triangles.begin(),together.triangles.begin()+6,together.triangles.end());
    view.set_mesh(together,false);render();
    require(expected==view.grabFramebuffer(),"Coincident stock presentation depends on mesh order");
    together=opaque;together.triangles.insert(together.triangles.end(),{0,1,4,1,2,4,2,3,4,3,0,4});
    for(int i=0;i<4;++i)together.triangle_references.push_back({"stock","face",{}});
  }
  std::cout<<"Coincident stock/target: opaque pixels retained in top/isometric views and both mesh orders; nearer stock blends\n";
}
#include "editing_sketch_layer_ui.inc"
#include "command_reference_layer_ui.inc"
#include "scene_annotation_layer_ui.inc"
#include "retained_scene_exchange_ui.inc"
#include "surface_texture_contract.inc"
int main(int argc, char **argv) {
  QApplication app(argc, argv);
  try {
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_TEXTURES_ONLY")){surface_texture_contract();return 0;}
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_SCENE_ANNOTATION_LAYER_ONLY")) {
        scene_annotation_layer(app);return 0;
    }
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_COMMAND_REFERENCE_LAYER_ONLY")) {
        command_reference_layer(app);return 0;
    }
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_EDITING_SKETCH_LAYER_ONLY")) {
        editing_sketch_layer(app);return 0;
    }
    mirrored_appearance();
    surface_texture_contract();
    mirrored_view_presentation();
    coincident_transparent_surface();
    copied_axis_presentation();
    retained_scene_exchange();
    kernel::Appearance a;
    a.body = {"#4DC57D5C", .12, 1};
    a.bodies["body"] = {"#225FC2", .3, 0};
    a.owner_bodies["result"] = "body";
    a.groups.push_back({"group",
                        "Polished faces",
                        "body",
                        {"#C1C5C8", .1, 1},
                        {"result::cap"}});
    require(document::deserialize_appearance(
                document::serialize_appearance(a)) == a,
            "Appearance roundtrip");
    auto bad = a;
    bad.groups.push_back(
        {"other", "Duplicate face", "body", {}, {"result::cap"}});
    bool rejected = false;
    try {
      document::validate_appearance(bad);
    } catch (...) {
      rejected = true;
    }
    require(rejected, "Multiple groups claimed one face");
    auto palette = document::default_surface_palette();
    const auto skeleton=std::find_if(palette.begin(),palette.end(),[](const auto& color){return color.id=="skeleton";});
    require(skeleton!=palette.end() && QColor(QString::fromStdString(skeleton->style.color)).alpha()==77,"Skeleton palette transparency");
    require(palette.size() >= 26, "Missing existing colors or materials");
    std::set<std::string> ral_codes;
    for(const auto& swatch:palette)if(swatch.category=="RAL") {
      require(ral_codes.insert(swatch.name).second,"Duplicate RAL code");
      require(swatch.style.metallic==0&&QColor(QString::fromStdString(swatch.style.color)).isValid(),"Invalid RAL paint style");
    }
    require(ral_codes.size()==23&&ral_codes.contains("RAL 1016")&&ral_codes.contains("RAL 3024"),"Incomplete selected RAL palette");
    require(document::deserialize_palette(
                document::serialize_palette(palette)) == palette,
            "Palette roundtrip");
    kernel::ViewerMesh result;
    result.vertices={{-1,-1,0},{1,-1,0},{0,1,0}};
    result.triangles={0,1,2};
    result.triangle_references={{"result","cap","instance"}};
    auto references=result;
    references.triangle_references={{"original","cap","instance"}};
    const auto ordinary=viewer::ordered_viewer_candidates(result,references,{0,0,2},{0,0,-1},.01);
    const auto painting=viewer::ordered_viewer_candidates(result,references,{0,0,2},{0,0,-1},.01,true);
    auto final_face=[](const auto& c){return c.kind==viewer::CandidateKind::Face&&c.geometry==viewer::CandidateGeometry::Display;};
    require(std::none_of(ordinary.begin(),ordinary.end(),final_face)&&std::any_of(painting.begin(),painting.end(),final_face),"Appearance must explicitly offer final occurrence faces");
    QTemporaryDir dir;
    auto part = document::PartDocument::create_default();
    part.appearance = a;
    part.save((dir.path() + "/appearance.prtz").toStdString());
    require(document::PartDocument::load(
                (dir.path() + "/appearance.prtz").toStdString())
                    .appearance == a,
            "Part persistence");
    assembly::AssemblyDocument assembly;
    assembly::PartOccurrence occurrence;
    occurrence.occurrence_id = "instance";
    occurrence.name = "Part";
    occurrence.source_document_id=part.document_id;
    occurrence.source_path="appearance.prtz";
    occurrence.appearance = a;
    occurrence.appearance_override = a;
    assembly.components.push_back(occurrence);
    assembly.save((dir.path() + "/appearance.asmz").toStdString());
    auto loaded = assembly::AssemblyDocument::load(
        (dir.path() + "/appearance.asmz").toStdString());
    require(loaded.components.at(0).appearance == document::component_appearance(part) &&
                loaded.components.at(0).appearance_override == a,
            "Occurrence persistence");
    QWidget owner;
    owner.resize(1100, 850);
    owner.show();
    QWidget view(&owner);
    view.setGeometry(0, 0, 200, 200);
    view.show();
    int commits = 0;
    kernel::Appearance preview;
    std::vector<kernel::NamedStyle> saved;
    app::AppearanceDialog dialog(
        {}, "body", palette, [&](const auto &p) { preview = p; },
        [&](const auto &p, const auto &colors) {
          ++commits;
          preview = p;
          saved = colors;
        },
        [](const auto &) {}, &owner,false,palette.size());
    dialog.show();
    render();
    auto* categories=dialog.findChild<QComboBox*>("appearanceCategory");
    auto* swatches=dialog.findChild<QListWidget*>("appearancePalette");
    require(categories&&swatches,"Missing appearance category controls");
    categories->setCurrentIndex(categories->findData(QString::fromUtf8("Plasty")));render();
    for(const auto& [id,alpha,rgb]:{std::tuple{"plastic-clear",51,0xffffffu},std::tuple{"plastic-smoked",128,0u}}) {
      const auto item=std::ranges::find(palette,id,&kernel::NamedStyle::id);
      require(item!=palette.end(),"Transparent plastic preset missing");
      auto* row=swatches->findItems(QString::fromStdString(item->name),Qt::MatchExactly).value(0);
      require(row,"Transparent plastic preset is not shown in Plastics");
      const auto pixel=swatches->visualItemRect(row).center();
      for(const auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
        QMouseEvent event(type,pixel,swatches->viewport()->mapToGlobal(pixel),Qt::LeftButton,
          type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
        QApplication::sendEvent(swatches->viewport(),&event);
      }
      const auto style=preview.bodies.at("body");const QColor color(QString::fromStdString(style.color));
      require(color.alpha()==alpha&&(color.rgb()&0xffffffu)==rgb&&style.metallic==0&&commits==0,
        "Transparent plastic did not preview its tint and opacity");
      auto native=document::PartDocument::create_default();native.appearance=preview;
      require(document::PartDocument::from_serialized(native.serialized()).appearance==preview,
        "Native document lost transparent plastic appearance");
    }
    categories->setCurrentIndex(categories->findData("RAL"));render();
    require(swatches->count()==23,"RAL category does not filter its swatches");
    auto* ral=swatches->item(0);const auto local=swatches->visualItemRect(ral).center();
    require(ral->icon().pixmap(44,QIcon::Normal).toImage()==ral->icon().pixmap(44,QIcon::Selected).toImage(),"Selecting a paint swatch recolors its preview icon");
    const auto global=swatches->viewport()->mapToGlobal(local);
    QMouseEvent press(QEvent::MouseButtonPress,QPointF(local),QPointF(global),Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
    QMouseEvent release(QEvent::MouseButtonRelease,QPointF(local),QPointF(global),Qt::LeftButton,Qt::NoButton,Qt::NoModifier);
    QApplication::sendEvent(swatches->viewport(),&press);QApplication::sendEvent(swatches->viewport(),&release);
    require(preview.bodies.at("body").color=="#E6D2B5"&&commits==0,"RAL selection did not preview without committing");
    require(dialog.grab().save("appearance-ral-dialog.png"),"RAL screenshot failed");
    auto click = [&](const char *name) {
      auto *b = dialog.findChild<QPushButton *>(name);
      require(b, "Missing control");
      b->click();
    };
    auto* groups=dialog.findChild<QTableWidget*>("appearanceGroups");
    const auto arm_new_group=[&] {
      auto* cell=groups->item(groups->rowCount()-1,4);groups->scrollToItem(cell);render();
      const auto at=groups->visualItemRect(cell).center();
      for(const auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
        QMouseEvent event(type,at,groups->viewport()->mapToGlobal(at),Qt::LeftButton,type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
        QApplication::sendEvent(groups->viewport(),&event);
      }
    };
    arm_new_group();require(dialog.pending().groups.empty(),"Empty reference entry created a group");
    viewer::ViewerCandidate face{
        viewer::CandidateKind::Face,       0, 0, "result", "cap", {},
        viewer::CandidateGeometry::Display};
    dialog.select_face(face);
    require(dialog.pending().groups.size()==1,"Reference field did not arm new group entry");
    require(dialog.pending().groups.at(0).faces.size() == 1,
            "Result face assignment");
    arm_new_group();
    dialog.select_face(face);
    require(dialog.pending().groups.at(0).faces.empty() &&
                dialog.pending().groups.at(1).faces.size() == 1,
            "Move face to second group");
    dialog.end_entry();
    face.semantic_key = "side";
    dialog.select_face(face);
    require(dialog.pending().groups.at(1).faces.size() == 1,
            "Disarmed entry accepted a face");
    auto* group_remove=groups->cellWidget(1,1)->findChild<QPushButton*>();require(group_remove,"Group indicator has no clear action");
    group_remove->click();require(dialog.pending().groups.size()==1,"Leading cross did not delete the whole group");
    click("appearanceDefaults");
    require(dialog.pending().groups.empty(), "Reset should remove groups");
    dialog.findChild<QLineEdit *>("appearanceName")->setText("My bronze");
    dialog.findChild<QSlider *>("appearanceMetallic")->setValue(100);
    dialog.findChild<QSlider *>("appearanceGloss")->setValue(88);
    auto* transparency=dialog.findChild<QSlider*>("appearanceTransparency");
    auto* percent=dialog.findChild<QSpinBox*>("appearanceTransparencyValue");
    require(transparency && percent,"Missing transparency controls");
    percent->setValue(70);
    require(transparency->value()==70 && QColor(QString::fromStdString(preview.bodies.at("body").color)).alpha()==77,"Transparency preview or slider synchronization");
    click("appearanceAddColor");
    auto* update_color=dialog.findChild<QPushButton*>("appearanceUpdateColor");
    auto* remove_color=dialog.findChild<QPushButton*>("appearanceRemoveColor");
    require(update_color->isEnabled()&&remove_color->isEnabled(),"New custom colour is not editable");
    dialog.findChild<QLineEdit*>("appearanceName")->setText("My bronze revised");
    click("appearanceUpdateColor");
    require(swatches->currentItem()&&swatches->currentItem()->text()=="My bronze revised","Custom colour update was not retained");
    const auto kept=dialog.pending();click("appearanceRemoveColor");
    require(dialog.pending()==kept&&!remove_color->isEnabled(),"Palette deletion changed the assigned appearance");
    click("appearanceAddColor");
    require(commits == 0, "Palette committed before OK");
    render();
    require(dialog.grab().save("appearance-dialog.png"), "Screenshot failed");
    auto *sphere =
        dynamic_cast<viewer::MeshView *>(dialog.findChild<QWidget *>("appearanceSpherePreview"));
    require(sphere && sphere->isValid(), "OpenGL sphere unavailable");
    sphere->set_body_surface_styles({"#AD7945", .8, 0});
    render();
    auto matte = sphere->grabFramebuffer();
    sphere->set_body_surface_styles({"#AD7945", .1, 1});
    render();
    auto metal = sphere->grabFramebuffer();
    require(!matte.isNull() && matte != metal,
            "Material shader did not change pixels");
    matte.save("appearance-matte.png");
    metal.save("appearance-metal.png");
    kernel::ViewerMesh layers;
    layers.vertices={{-2,-2,0},{2,-2,0},{0,2,0},{-2,-2,1},{2,-2,1},{0,2,1}};
    layers.triangles={0,1,2,3,4,5};
    layers.triangle_references={{"rear","face",{}},{"front","face",{}}};
    sphere->set_standard_view(viewer::StandardView::Top);
    sphere->set_mesh(layers);
    sphere->set_body_surface_styles({"#FFFFFF",.5,0},{},{{"\x1f" "rear",{"#802244CC",.5,0}},{"\x1f" "front",{"#80CC4422",.5,0}}});
    for(int frame=0;frame<4;++frame)render();
    const auto ordered=sphere->grabFramebuffer();
    layers.triangles={3,4,5,0,1,2};
    std::reverse(layers.triangle_references.begin(),layers.triangle_references.end());
    sphere->set_mesh(layers,false);render();
    require(ordered==sphere->grabFramebuffer(),"Transparent rendering depends on mesh order");
    sphere->set_body_surface_styles({"#FFFFFF",.5,0},{},{{"\x1f" "rear",{"#2244CC",.5,0}},{"\x1f" "front",{"#00CC4422",.5,0}}});
    render();const auto invisible_front=sphere->grabFramebuffer();
    layers.triangles={0,1,2};layers.triangle_references={{"rear","face",{}}};
    sphere->set_mesh(layers,false);render();
    require(invisible_front==sphere->grabFramebuffer(),"Fully transparent surface occludes opaque geometry");
    // Fill transparency must not change which native edges are occluded.
    layers.triangles={0,1,2,3,4,5};
    layers.triangle_references={{"rear","face",{}},{"front","face",{}}};
    layers.edges={{{{-.5,0,0},{.5,0,0}},{"rear","edge",{}}},
                  {{{-.5,-.4,1},{.5,-.4,1}},{"front","edge",{}}}};
    sphere->set_mesh(layers,false);sphere->set_edge_color_override(QColor(255,0,255));
    const auto edge_pixels=[](const QImage& image){
        std::size_t count{};for(int y=0;y<image.height();++y)for(int x=0;x<image.width();++x){
            const auto c=image.pixelColor(x,y);if(c.red()>180&&c.blue()>180&&c.green()<80)++count;
        }return count;
    };
    std::map<viewer::DisplayMode,QImage> opaque_modes;
    for(const int alpha:{255,77,0}) {
        const auto color=QColor(90,110,140,alpha).name(QColor::HexArgb).toStdString();
        sphere->set_body_surface_styles({color,.5,0});
        for(const auto mode:{viewer::DisplayMode::Wire,viewer::DisplayMode::HiddenEdges,
                viewer::DisplayMode::NoHiddenEdges,viewer::DisplayMode::ShadedWithEdges}) {
            sphere->set_display_mode(mode);render();const auto image=sphere->grabFramebuffer();
            if(alpha==255)opaque_modes.emplace(mode,image);
            else if(mode!=viewer::DisplayMode::ShadedWithEdges)
                require(image==opaque_modes.at(mode),"Surface alpha changed an edge-only display mode");
            else require(edge_pixels(image)==edge_pixels(opaque_modes.at(mode)),"Transparent shaded fill exposed rear edges");
        }
    }
    require(edge_pixels(opaque_modes.at(viewer::DisplayMode::Wire))>
            edge_pixels(opaque_modes.at(viewer::DisplayMode::NoHiddenEdges))*1.5,
        "No-hidden mode did not occlude the rear test edge");
    require(edge_pixels(opaque_modes.at(viewer::DisplayMode::NoHiddenEdges))>5,
        "No-hidden mode removed the visible front edge");
    opaque_modes.at(viewer::DisplayMode::NoHiddenEdges).save("appearance-visible-edges.png");
    sphere->set_edge_color_override({});sphere->set_display_mode(viewer::DisplayMode::Shaded);
    if(const auto source=qEnvironmentVariable("ZIMA_VERIFY_TRANSPARENT_PART_FILE");!source.isEmpty()) {
        std::vector<kernel::BodyResult> boundaries;
        const auto part=document::PartDocument::load(std::filesystem::path(source.toStdWString()),&boundaries);
        require(!boundaries.empty()&&!boundaries.back().mesh.triangles.empty(),"Supplied transparent Part has no cached faces");
        viewer::MeshView actual;actual.resize(1000,800);actual.show();
        actual.set_mesh(boundaries.back().mesh);actual.set_standard_view(viewer::StandardView::Isometric);
        for(auto* animation:actual.findChildren<QVariantAnimation*>())animation->setCurrentTime(animation->duration());
        actual.set_body_surface_styles(part.appearance.body);
        actual.set_display_mode(viewer::DisplayMode::NoHiddenEdges);render();
        const auto transparent=actual.grabFramebuffer();transparent.save("supplied-part-visible-edges.png");
        auto opaque=part.appearance.body;const QColor color(QString::fromStdString(opaque.color));
        opaque.color=QColor(color.red(),color.green(),color.blue(),255).name(QColor::HexArgb).toStdString();
        actual.set_body_surface_styles(opaque);render();
        require(transparent==actual.grabFramebuffer(),"Supplied Part transparency changed visible edges");
        actual.set_display_mode(viewer::DisplayMode::Wire);render();
        require(transparent!=actual.grabFramebuffer(),"Supplied Part still shows every hidden edge");
        std::cout<<"Supplied transparent Part: native cached faces, alpha-independent visible edges and distinct wire mode passed\n";
    }
    QMouseEvent shortclick(QEvent::MouseButtonRelease, QPointF(20, 20),
                           QPointF(view.mapToGlobal(QPoint(20, 20))),
                           Qt::MiddleButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(&view, &shortclick);
    require(commits == 0, "Short MMB committed");
    QMouseEvent dbl(QEvent::MouseButtonDblClick, QPointF(20, 20),
                    QPointF(view.mapToGlobal(QPoint(20, 20))), Qt::MiddleButton,
                    Qt::MiddleButton, Qt::NoModifier);
    QApplication::sendEvent(&view, &dbl);
    // Shared confirmation is queued until mouse dispatch has finished so a
    // commit may safely replace the owning View.
    QApplication::processEvents();
    require(commits == 1 && saved.size() == palette.size() + 1,
            "MMB double click outside dialog did not commit palette");
    require(QColor(QString::fromStdString(saved.back().style.color)).alpha()==77,"Custom palette lost transparency");
    app::AppearanceDialog cancel(
        a, "body", palette, [&](const auto &p) { preview = p; },
        [&](const auto &, const auto &) { ++commits; }, [](const auto &) {},
        &owner,false,palette.size());
    cancel.show();
    cancel.findChild<QSlider *>("appearanceGloss")->setValue(50);
    cancel.findChild<QSpinBox*>("appearanceTransparencyValue")->setValue(100);
    cancel.reject();
    require(preview == a && commits == 1, "Cancel did not restore appearance");
    std::cout << "Appearance persistence, result-face groups, palette "
                 "transaction, MMB and material rendering passed\n";
    return 0;
  } catch (const std::exception &e) {
    std::cerr << e.what() << '\n';
    return 1;
  }
}
