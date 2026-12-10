#include <zima/kernel/surface_texture.hpp>
#include <zima/document/document_session.hpp>
#include <QDoubleSpinBox>
#include <QDir>
#include <QTranslator>
#include <QGroupBox>
#include <QFile>
#include <nlohmann/json.hpp>

void surface_texture_contract() {
  const auto image=document::make_surface_image(2,2,{255,0,0, 0,255,0, 0,0,255, 255,255,255});
  require(image==document::make_surface_image(2,2,image->rgb),"Identical image pixels were duplicated");
  kernel::SurfaceStyle style{"#FFFFFF",.8,0};style.texture.emplace();style.texture->image=image;
  style.texture->size_mm={100,200};
  const auto close=[](double a,double b){require(std::abs(a-b)<1e-10,"Texture equation mismatch");};
  auto rows=kernel::texture_uv_rows(*style.texture);close(rows[0][0],.01);close(rows[1][1],.005);
  const auto red=kernel::sample_surface_texture(*image,.25,.25);
  require(red==std::array<double,3>{1,0,0},"Texture texel centre does not agree with image row convention");
  require(kernel::sample_surface_texture(*image,-.75,2.25)==red,"Texture repeat failed at negative coordinates");
  auto rotated=style;rotated.texture->rotation_degrees=90;
  rows=kernel::texture_uv_rows(*rotated.texture);close(rows[0][1],.01);close(rows[1][0],-.005);
  for(unsigned plane=0;plane<3;++plane) {
    auto projected=style;projected.texture->plane=plane;rows=kernel::texture_uv_rows(*projected.texture);
    close(rows[0][plane==2?1:0],.01);close(rows[1][plane==0?1:2],.005);
  }
  // Scene point (30,50,0) belongs to source point (10,20,0) after a
  // 90-degree occurrence rotation and translation (50,40,0).
  const auto placed=kernel::surface_style_in_frame(style,{0,1,0,-40,-1,0,0,50,0,0,1,0});
  rows=kernel::texture_uv_rows(*placed.texture);
  close(rows[0][0]*30+rows[0][1]*50+rows[0][3],.1);
  close(rows[1][0]*30+rows[1][1]*50+rows[1][3],.1);
  kernel::Appearance a;a.body=style;a.bodies["body"]=style;
  a.groups.push_back({"face","Textured face","body",style,{"feature::cap"}});
  const auto serialized=document::serialize_appearance(a);
  auto json=nlohmann::json::parse(serialized);
  require(json.at("images").size()==1,"Native appearance duplicates image payload per assignment");
  auto loaded=document::deserialize_appearance(serialized);
  require(loaded==a&&loaded.body.texture->image==image&&loaded.groups[0].style.texture->image==image,"Texture native roundtrip/sharing");
  const auto reject=[&](auto bad){bool rejected=false;try{static_cast<void>(document::deserialize_appearance(bad.dump()));}catch(...){rejected=true;}require(rejected,"Invalid texture accepted");};
  auto bad=json;bad["body"]["texture"]["size_mm"][0]=0;reject(bad);
  bad=json;bad["body"]["texture"]["image"]="missing";reject(bad);
  bad=json;bad["images"].begin().value()["width"]=3000;reject(bad);
  bad=json;bad["images"].begin().value()["sha256"]="wrong";reject(bad);
  bad=json;bad["images"].begin().value()["rgb_zlib_base64"]="AAAA";reject(bad);
  QTemporaryDir directory;auto part=document::PartDocument::create_default();part.appearance=a;
  const auto path=(directory.path()+"/texture.prtz").toStdString();part.save(path);
  require(document::PartDocument::load(path).appearance==a,"Part lost self-contained texture");
  // Drop the only decoded owner before readback, proving the native file can
  // reconstruct its image without either the palette folder or an intern hit.
  std::weak_ptr<const kernel::SurfaceImage> released;
  std::string cold_digest;
  const auto cold_path=(directory.path()+"/isolated-texture.prtz").toStdString();
  {
    auto isolated=document::PartDocument::create_default();isolated.appearance.body.texture.emplace();
    isolated.appearance.body.texture->image=document::make_surface_image(1,1,{17,39,61});
    released=isolated.appearance.body.texture->image;cold_digest=isolated.appearance.body.texture->image->digest;
    isolated.save(cold_path);
  }
  require(released.expired(),"Cold image fixture still has an owning cache");
  const auto isolated=document::PartDocument::load(cold_path);
  require(isolated.appearance.body.texture->image->rgb==std::vector<std::uint8_t>{17,39,61}&&
      isolated.appearance.body.texture->image->digest==cold_digest,"Cold native image decode failed");
  document::DocumentSession session(part);auto changed=part;changed.appearance.body=rotated;
  session.commit_metadata(changed);require(session.undo()&&session.document().appearance==a,"Texture Undo");
  require(session.redo()&&session.document().appearance.body==rotated,"Texture Redo");
  const std::vector<kernel::NamedStyle> palette{{"texture-test","OSB","Textury",style}};
  require(document::deserialize_palette(document::serialize_palette(palette))==palette,"Custom texture palette roundtrip");

  kernel::ViewerMesh mesh;mesh.vertices={{-100,-100,0},{100,-100,0},{100,100,0},{-100,100,0}};
  mesh.triangles={0,1,2,0,2,3};mesh.triangle_references={{"feature","cap",{}},{"feature","cap",{}}};
  viewer::MeshView view;view.resize(420,420);view.show();view.set_mesh(mesh);view.set_display_mode(viewer::DisplayMode::Shaded);
  view.set_candidate_filter([](const auto&){return false;});
  view.set_standard_view(viewer::StandardView::Top);view.set_body_surface_styles(style);
  // Preserve the production 850 ms animation; compare settled cameras.
  for(int frame=0;frame<4;++frame)render();
  require(view.property("surfaceTextureUploadCount").toULongLong()==1,"Surface image was not uploaded exactly once");
  const auto original=view.grabFramebuffer();const auto uploads=view.property("gpuMeshUploadCount");
  view.set_body_surface_styles(rotated);render();require(view.grabFramebuffer()!=original,"Texture rotation did not change rendering");
  view.set_body_surface_styles(style);render();require(view.grabFramebuffer()==original,"Texture mapping was not reversible");
  require(view.property("surfaceTextureUploadCount").toULongLong()==1&&view.property("gpuMeshUploadCount")==uploads,"Style edit reuploaded image/geometry");
  view.set_standard_view(viewer::StandardView::Isometric);render();view.set_standard_view(viewer::StandardView::Top);render();
  require(view.property("surfaceTextureUploadCount").toULongLong()==1,"Camera movement uploaded the texture again");

  QWidget owner;owner.resize(1000,900);owner.show();kernel::Appearance pending=a;int commits=0;
  app::AppearanceDialog dialog(a,"body",palette,[&](const auto& value){pending=value;},
      [&](const auto&,const auto&){++commits;},[](const auto&){},&owner);
  dialog.show();render();
  dialog.findChild<QDoubleSpinBox*>("textureWidth")->setValue(80);
  dialog.findChild<QDoubleSpinBox*>("textureRotation")->setValue(45);
  require(pending.bodies.at("body").texture->size_mm[0]==80&&pending.bodies.at("body").texture->rotation_degrees==45,"Texture controls did not update draft");
  dialog.reject();require(pending==a&&commits==0,"Texture Cancel committed or failed to restore draft");
  const auto evidence=qEnvironmentVariable("ZIMA_TEXTURE_EVIDENCE");
  if(!evidence.isEmpty()){QDir().mkpath(evidence);original.save(evidence+"/checker-view.png");}
  const auto factory=std::filesystem::path(__FILE__).parent_path().parent_path().parent_path()/"config";
  QElapsedTimer palette_timer;palette_timer.start();
  const auto presets=app::texture_surface_palette(QString::fromStdString((factory/"textures").generic_string()));
  require(presets.size()==7,"Factory texture palette incomplete");
  std::cout<<"Seven factory textures prepared in "<<palette_timer.elapsed()<<" ms\n";
  palette_timer.restart();
  const auto cached_presets=app::texture_surface_palette(QString::fromStdString((factory/"textures").generic_string()));
  for(std::size_t i=0;i<presets.size();++i)require(cached_presets.at(i).style.texture->image==presets[i].style.texture->image,
      "Unchanged factory texture was decoded again");
  std::cout<<"Seven factory textures reused in "<<palette_timer.elapsed()<<" ms\n";
  const auto& tread=presets.at(5).style;
  require(presets.at(4).id=="texture-carbon"&&presets.at(5).id=="texture-teardrop"&&presets.at(6).id=="texture-quintet"&&
      presets.at(6).style.texture->size_mm==std::array<double,2>{60,60}&&
      presets.at(4).style.texture->size_mm==std::array<double,2>{40,40}&&
      tread.texture->size_mm==std::array<double,2>{60,60},"Industrial texture repeat defaults missing");
  // Compare factory alpha against the color-map neutral element independently.
  // Original PNG alpha remains in the library; native documents embed RGB.
  for(const auto index:{5u,6u}) {
  const auto& tread=presets.at(index).style;
  QImage overlay(QString::fromStdString((factory/(index==5?"textures/teardrop.png":"textures/quintet.png")).generic_string()));
  require(!overlay.isNull()&&overlay.hasAlphaChannel(),"Tread overlay lost its source transparency");
  std::size_t clear_pixels=0,detail_pixels=0;
  for(int y=0;y<overlay.height();++y)for(int x=0;x<overlay.width();++x) {
    const auto pixel=overlay.pixelColor(x,y);const auto offset=(std::size_t(y)*overlay.width()+x)*3;
    for(unsigned channel=0;channel<3;++channel) {
      const auto component=channel==0?pixel.red():channel==1?pixel.green():pixel.blue();
      const double expected=(component*pixel.alpha()+255.*(255-pixel.alpha()))/255.;
      require(std::abs(tread.texture->image->rgb[offset+channel]-expected)<=1.1,"Factory alpha changed the base color multiplier");
    }
    if(pixel.alpha()==0)++clear_pixels;else if(pixel.alpha()>128)++detail_pixels;
  }
  require(clear_pixels>std::size_t(overlay.width())*overlay.height()/2&&detail_pixels>1000,
      "Tread overlay lacks transparent background or visible marks");
  }
  for(const auto& preset:presets) {
    auto tiled=preset.style;tiled.texture->size_mm={100,100};
    view.set_standard_view(viewer::StandardView::Top);view.set_body_surface_styles(tiled);
    for(int frame=0;frame<4;++frame)render();
    if(!evidence.isEmpty())view.grabFramebuffer().save(evidence+"/"+QString::fromStdString(preset.id)+"-view.png");
  }
  for(const auto index:{5u,6u})for(const auto* color:{"#B9C2CC","#C63828","#2869B3"}) {
    auto tinted=presets.at(index).style;tinted.color=color;tinted.roughness=.4;
    view.set_body_surface_styles(tinted);render();
    if(!evidence.isEmpty())view.grabFramebuffer().save(evidence+"/"+QString::fromStdString(presets.at(index).id)+"-"+QString::fromLatin1(color+1)+".png");
    auto saved=document::PartDocument::create_default();saved.appearance.body=tinted;
    saved.save(path);require(document::PartDocument::load(path).appearance.body==tinted,
        "Industrial texture color or physical mapping lost after save/reopen");
  }
  // The reported imported plate has a constant X face. Verify YZ projection
  // against an independent coordinate permutation, on the same settled View.
  auto yz=mesh;yz.vertices={{-520,-8,42},{-520,418,42},{-520,418,398},{-520,-8,398}};
  view.set_mesh(yz);view.set_standard_view(viewer::StandardView::Right);view.fit_all();
  for(int frame=0;frame<4;++frame)render();
  for(const auto index:{5u,6u}) {
    auto mapped=presets.at(index).style;mapped.color="#B9C2CC";mapped.texture->plane=2;
    view.set_body_surface_styles(mapped);render();const auto correct=view.grabFramebuffer();
    const auto publication=view.base_mesh_revision(),gpu=view.property("gpuMeshUploadCount").toULongLong();
    auto independent=mapped;independent.texture->plane=0;
    independent.texture->frame={0,1,0,0,0,0,1,0,1,0,0,0};
    view.set_body_surface_styles(independent);render();
    require(view.grabFramebuffer()==correct,"YZ tread mapping disagrees with independently permuted coordinates");
    auto wrong=mapped;wrong.texture->plane=0;view.set_body_surface_styles(wrong);render();
    require(view.grabFramebuffer()!=correct,"Wrong plate projection did not change the texture");
    view.set_body_surface_styles(mapped);render();
    require(view.base_mesh_revision()==publication&&view.property("gpuMeshUploadCount").toULongLong()==gpu,
        "Projection changes rebuilt plate geometry");
    if(!evidence.isEmpty())correct.save(evidence+"/"+QString::fromStdString(presets.at(index).id)+"-yz.png");
  }
  class Catalog final:public QTranslator {
  public:
    nlohmann::json values;
    bool isEmpty() const override{return false;}
    QString translate(const char*,const char* source,const char*,int) const override {
      const auto found=values.find(source);return found==values.end()?QString{}:QString::fromStdString(found->get<std::string>());
    }
  };
  for(const auto* language:{"cs","en","de","fr","ru"}) {
    QFile file(QString::fromStdString((factory/"localization"/(std::string(language)+".qt.json")).generic_string()));
    require(file.open(QIODevice::ReadOnly),"Texture translation catalogue missing");
    Catalog catalogue;catalogue.values=nlohmann::json::parse(file.readAll().toStdString());
    QCoreApplication::installTranslator(&catalogue);
    auto colored=a;colored.bodies.at("body").color="#C63828";
    colored.bodies.at("body").roughness=.27;colored.bodies.at("body").metallic=.61;
    kernel::Appearance localized_preview=colored;
    app::AppearanceDialog localized(colored,"body",presets,[&](const auto& draft){localized_preview=draft;},
        [](const auto&,const auto&){},[](const auto&){},&owner,false,presets.size());
    localized.setAttribute(Qt::WA_DeleteOnClose,false);localized.show();
    auto* categories=localized.findChild<QComboBox*>("appearanceCategory");
    const auto index=categories->findData("Textury");require(index>=0,"Texture category is missing");
    categories->setCurrentIndex(index);render();
    require(categories->currentText().toStdString()==catalogue.values.at("Textury").get<std::string>(),"Texture category is untranslated");
    auto* tiles=localized.findChild<QListWidget*>("appearancePalette");require(tiles->count()==7,"Texture swatches missing");
    require(tiles->item(4)->text().toStdString()==catalogue.values.at("Carbon weave").get<std::string>()&&
        tiles->item(5)->text().toStdString()==catalogue.values.at("Teardrop tread").get<std::string>()&&
        tiles->item(6)->text().toStdString()==catalogue.values.at("Five-bar tread").get<std::string>(),"Industrial texture names are untranslated");
    const auto click=[&](int row) {
    tiles->scrollToItem(tiles->item(row));QApplication::processEvents();
    const auto position=tiles->visualItemRect(tiles->item(row)).center();
    QMouseEvent press(QEvent::MouseButtonPress,position,tiles->viewport()->mapToGlobal(position),Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
    QMouseEvent release(QEvent::MouseButtonRelease,position,tiles->viewport()->mapToGlobal(position),Qt::LeftButton,Qt::NoButton,Qt::NoModifier);
    QApplication::sendEvent(tiles->viewport(),&press);QApplication::sendEvent(tiles->viewport(),&release);render();
    };
    for(const int index:{5,6}) {
    auto expected=localized.pending().bodies.at("body");
    click(index);
    expected.texture=presets.at(index).style.texture;
    require(localized.pending().bodies.at("body")==expected,"Selecting tread changed the authored color or finish");
    const auto saved_palette=document::deserialize_palette(document::serialize_palette({{"custom-tread","Red tread","Custom",expected}}));
    require(saved_palette.front().style==expected,"Custom tread style lost its color or pattern");
    auto* gloss=localized.findChild<QSlider*>("appearanceGloss");gloss->setValue(50);render();
    require(localized.pending().bodies.at("body").color==expected.color&&
        localized.pending().bodies.at("body").texture==expected.texture,"Editing the finish removed the tread pattern");
    if(!evidence.isEmpty())localized.grab().save(evidence+"/"+QString::fromStdString(presets.at(index).id)+"-dialog-"+language+".png");
    localized.findChild<QPushButton*>("removeTexture")->click();render();
    require(!localized.pending().bodies.at("body").texture&&localized.pending().bodies.at("body").color==expected.color,
        "Removing tread changed the base color");
    click(4);require(localized.pending().bodies.at("body")==presets.at(4).style,"Carbon preset not applied");
    }
    click(0);
    require(localized.pending().bodies.at("body").texture->image==presets[0].style.texture->image,"Clicking a texture swatch did not assign its image");
    const auto* remove=localized.findChild<QPushButton*>("removeTexture");
    require(remove&&remove->isVisible()&&remove->text().toStdString()==catalogue.values.at("Odebrat texturu").get<std::string>(),"Texture editor is missing or untranslated");
    if(!evidence.isEmpty())localized.grab().save(evidence+"/appearance-"+language+".png");
    localized.reject();require(localized_preview==colored,"Industrial texture Cancel did not restore the appearance");
    QCoreApplication::removeTranslator(&catalogue);
  }
  std::cout<<"Texture: mapping/repeat/planes/frame, one embedded payload, corruption rejection, Part save/reopen, Undo/Redo, GUI Cancel, stable GPU uploads passed\n";
}
