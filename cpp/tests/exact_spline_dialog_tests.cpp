#include "../app/sketch_offset_dialog.hpp"
#include "../app/sketch_tangent_dialog.hpp"
#include "../app/import_options_dialog.hpp"
#include "../app/export_options_dialog.hpp"
#include <QTemporaryDir>
#include <QFileDialog>
#include <QFile>
#include <QLabel>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTranslator>
#include "../app/sketch_bspline_properties_dialog.hpp"
#include <QApplication>
#include <zima/sketcher/sketch.hpp>
#include <QDialogButtonBox>
#include <QPushButton>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QCheckBox>
#include <iostream>
#include <set>
#include <stdexcept>
class ImportCatalog final:public QTranslator {
public:
 QJsonObject messages;
 QString translate(const char*,const char* source,const char*,int) const override {
  return messages.value(QString::fromUtf8(source)).toString();
 }
 bool isEmpty() const override{return messages.isEmpty();}
};
int main(int argc,char** argv){QApplication app(argc,argv);try{
 QWidget owner;owner.resize(1000,800);
 const std::vector<std::array<double,2>> original{{0.1234567890123,0.0000000123},{0.1234567890123,0.0000000123},{1.1234567890123,0.0000000123}};
 for(bool linked:{false,true}) {
  bool committed=false;
  auto* dialog=new zima::app::SketchBSplinePropertiesDialog(2,false,original,
    [&](unsigned degree,bool closed,const auto& points){
      if(degree!=2 || closed || points!=original)throw std::runtime_error("Dialog rounded exact curve poles");
      committed=true;
    },&owner);
  dialog->set_exact_geometry(linked);
  if(dialog->findChild<QSpinBox*>("bsplineDegree")->isEnabled() ||
     dialog->findChild<QCheckBox*>("bsplineClosed")->isEnabled())throw std::runtime_error("Exact parameterization is editable");
  for(auto* field:dialog->findChildren<QDoubleSpinBox*>())
    if(field->isReadOnly()!=linked)throw std::runtime_error("Incorrect linked curve editing state");
  dialog->buttons()->button(QDialogButtonBox::Ok)->click();
  if(!committed)throw std::runtime_error("Exact spline dialog did not confirm unchanged curve");
 }
 auto sketch=zima::sketcher::Sketch::create_default();
 const std::vector<std::array<double,2>> native_points{{0,0},{3,8},{7,-3},{10,0}};
 const auto spline_id=sketch.add_bspline(native_points,3);const auto pole_ids=sketch.bsplines.front().control_point_ids;
 bool spline_committed=false;
 auto* spline_dialog=new zima::app::SketchBSplinePropertiesDialog(3,false,native_points,
   [&](unsigned degree,bool closed,const auto& values){sketch.edit_bspline_properties(spline_id,degree,closed,values);spline_committed=true;},&owner);
 const auto fields=spline_dialog->findChildren<QDoubleSpinBox*>();
 if(fields.size()!=8)throw std::runtime_error("Spline property coordinates missing");
 fields[3]->setValue(10);spline_dialog->buttons()->button(QDialogButtonBox::Ok)->click();
 if(!spline_committed || sketch.find_point(pole_ids[1])->y!=10 || sketch.bsplines.front().control_point_ids!=pole_ids)
   throw std::runtime_error("Spline Properties did not use the shared identity-preserving edit");
 owner.show();
 {
   const auto before=sketch.serialized();
   auto* d=new zima::app::SketchBSplinePropertiesDialog(3,false,{{0,0},{3,10},{7,-3},{10,0}},
      [](auto,auto,const auto&){throw std::runtime_error("Canceled preview committed");},&owner);
   d->set_preview(sketch,sketch.bsplines.front());d->show();app.processEvents();
   auto* a=d->findChild<QDoubleSpinBox*>("poleAngle");
   auto* l=d->findChild<QDoubleSpinBox*>("poleLength");
   if(!a||!l||!a->isVisible())throw std::runtime_error("Missing end polygon controls");
   a->setValue(90);l->setValue(4);
   if(std::abs(d->findChild<QDoubleSpinBox*>("splineX1")->value())>1.e-7||
      std::abs(d->findChild<QDoubleSpinBox*>("splineY1")->value()-4.)>1.e-7)
      throw std::runtime_error("B-spline end vector did not move its pole");
   d->buttons()->button(QDialogButtonBox::Cancel)->click();app.processEvents();
   if(before!=sketch.serialized())throw std::runtime_error("Polygon draft leaked");
 }
 const auto formula=zima::app::wankel_equation();
 auto equationSketch=zima::sketcher::Sketch::create_default();
 std::string equationId;
 const auto commitEquation=[&](const auto& e){equationId=zima::sketcher::set_equation(equationSketch,equationId,e);};
 QTemporaryDir libraryDir;
 auto* create=new zima::app::EquationCurveDialog(&owner,formula,commitEquation,false,{},libraryDir.path());
 create->show();app.processEvents();
 for(const char* key:{"equationLoad","equationSave"}){
    bool correct=false;
    QTimer::singleShot(100,create,[&]{
        if(auto* chooser=qobject_cast<QFileDialog*>(QApplication::activeModalWidget())){
            correct=chooser->directory().canonicalPath()==QDir(libraryDir.path()).canonicalPath();
            chooser->reject();
        }
    });
    create->findChild<QPushButton*>(key)->click();
    if(!correct||!equationId.empty())throw std::runtime_error("Wrong equation directory or Cancel changed sketch");
 }
 const auto path=libraryDir.filePath("curve.txt");
 auto* library=create->findChild<QComboBox*>("equationLibrary");
 if(!library||library->count()<13)throw std::runtime_error("No equation library");
 std::set<QByteArray> examples;
 for(int i=library->count()-1;i>=0;--i) {
    library->activated(i);
    if(!create->save_equation(path))throw std::runtime_error("Example did not fit");
    QFile saved(path);
    if(!saved.open(QIODevice::ReadOnly))throw std::runtime_error("Missing equation file");
    const auto bytes=saved.readAll();saved.close();
    QFile starter(QDir(QFileInfo(QString::fromUtf8(__FILE__)).absolutePath()).filePath(
       "../../config/sketch-equations/"+library->itemText(i)+".txt"));
    if(!starter.open(QIODevice::ReadOnly)||starter.readAll().replace("\r\n","\n")!=bytes)
        throw std::runtime_error("Starter file differs from built-in example");
    if(!examples.insert(bytes).second)throw std::runtime_error("Duplicate or unusable library example "+std::to_string(i));
    auto crlf=bytes;crlf.replace("\n","\r\n");
    const auto parsed=zima::app::parse_curve_equation(crlf);
    if(!parsed||zima::app::curve_equation_text(*parsed)!=bytes)throw std::runtime_error("CRLF round trip");
    const auto curve=zima::sketcher::equation_geometry(*parsed);
    if((curve.poles.front()==curve.poles.back())!=(i==0||i==5||i==6||i==7||i==9))
        throw std::runtime_error("Wrong open or closed topology");
    if(i>=8) {
        if(!create->grab().save(QString("example-%1.png").arg(i)))throw std::runtime_error("Missing profile preview");
        for(int j=0;j<=96;++j) {
            const double u=j/96.;
            const auto p=zima::kernel::bspline_value(curve,u);
            const auto near=[&](double x,double y){
                if(!(std::abs(x-y)<1.e-8)) {
                    std::cerr<<i<<' '<<j<<" error "<<x-y<<'\n';
                    throw std::runtime_error("Curve library equation mismatch");
                }
            };
            switch(i) {
            case 8: near(p.x,120*u-60);near(p.y,55*(std::cosh(p.x/55)-1));break;
            case 9: near(std::pow(p.x/55,4)+std::pow(p.y/32,4),1.);break;
            case 10:
                near(p.x,100*u-25);
                if(j==0)near(p.y,25.);
                if(j==24)near(p.y,10.);
                if(j==96)near(p.y,45.);
                if(j>0) {
                    const auto prev=zima::kernel::bspline_value(curve,(j-1)/96.);
                    if(j<=24?p.y>=prev.y:p.y<=prev.y)throw std::runtime_error("Extra throat");
                }
                break;
            case 11:
                near(p.y,100*u-50);
                near(std::hypot(p.x-45,p.y),p.x+45);break;
            case 12: {
                near(p.y,80*u-40);
                const double sag=p.x-1.e-6*std::pow(p.y,4);
                near(sag,110-std::sqrt(110.*110-2*p.y*p.y));break;
            }
            }
        }
    }
    const auto x=create->findChild<QLineEdit*>("equationX")->text();
    create->findChild<QLineEdit*>("equationX")->setText("0");
    if(!create->load_equation(path)||create->findChild<QLineEdit*>("equationX")->text()!=x)
        throw std::runtime_error("File did not restore equation");
    if(!create->save_equation(path)||!saved.open(QIODevice::ReadOnly)||saved.readAll()!=bytes)
        throw std::runtime_error("Curve equation changed during a text round trip");
    saved.close();
    QFile malformed(path);
    if(!malformed.open(QIODevice::WriteOnly))throw std::runtime_error("Cannot write test equation");
    malformed.write("x(t) = 2");malformed.close();
    if(create->load_equation(path)||create->findChild<QLineEdit*>("equationX")->text()!=x||!equationId.empty())
        throw std::runtime_error("Bad equation changed the draft or committed it");
 }
 library->activated(0);app.processEvents();
 if(!create->grab().save("curve-library.png"))throw std::runtime_error("Missing equation preview");
 create->findChild<QLineEdit*>("equationEnd")->setText("0");
 create->buttons()->button(QDialogButtonBox::Ok)->click();
 if(!create->isVisible()||!equationId.empty())throw std::runtime_error("Invalid equation confirmed");
 create->findChild<QLineEdit*>("equationEnd")->setText("2*pi");
 create->buttons()->button(QDialogButtonBox::Ok)->click();app.processEvents();
 if(equationId.empty()||equationSketch.bsplines.front().equation!=formula)
    throw std::runtime_error("Equation dialog lost its authored expression");
 auto* edit=new zima::app::EquationCurveDialog(&owner,formula,commitEquation);
 edit->show();app.processEvents();
 edit->findChild<QPlainTextEdit*>("equationParameters")->setPlainText("radius=88\necc=10");
 edit->buttons()->button(QDialogButtonBox::Cancel)->click();app.processEvents();
 if(equationSketch.bsplines.front().equation!=formula)throw std::runtime_error("Equation cancel changed parameters");
 auto fit=zima::sketcher::Sketch::create_default();
 const auto fid=fit.add_bspline({{0,0},{6,0},{12,0},{18,0}},3,false,false,0.,true);
 const auto key=fit.bsplines.front().control_point_ids[1];
 const auto commitTangent=[&](auto v){zima::sketcher::set_spline_handle(fit,fid,key,v);};
 zima::viewer::MeshView view(&owner);
 view.resize(680,520);
 owner.show();view.show();app.processEvents();
 zima::viewer::MeshView::SplineMarkers markers;
 for(const auto& id:fit.bsplines.front().control_point_ids)markers.fit_points.push_back("point:"+id);
 view.set_active_sketch_owner(fit.id,false,std::move(markers));
 view.set_mesh(fit.viewer_mesh());
 auto camera=view.camera_state();
 camera[0]=1;camera[1]=camera[2]=camera[3]=0;view.set_camera_state(camera);
 view.fit_all();
 const auto openTangent=[&] {
    view.set_mesh(fit.viewer_mesh(),false);
    auto* dialog=new zima::app::SketchTangentDialog(&owner,fit,fit.bsplines.front(),key,commitTangent,view);
    dialog->show();app.processEvents();return dialog;
 };
 for(int side:{1,-1}) {
    auto* d=openTangent();
    if(d->findChild<QWidget*>("splinePreview"))throw std::runtime_error("Tangent editor still owns a miniature");
    auto* canvas=&view;
    const auto grips=view.tangent_grip_positions();
    if(!grips[0]||!grips[1])throw std::runtime_error("Tangent grips missing from the View");
    const auto from=*grips[side>0?1:0];
    const auto mouse=[&](QEvent::Type type,QPointF p,Qt::MouseButton button,Qt::MouseButtons buttons){
        QMouseEvent event(type,p,canvas->mapToGlobal(p),button,buttons,Qt::NoModifier);
        QApplication::sendEvent(canvas,&event);
    };
    mouse(QEvent::MouseButtonPress,from,Qt::LeftButton,Qt::LeftButton);
    mouse(QEvent::MouseButtonRelease,from,Qt::LeftButton,Qt::NoButton);
    if(!d->findChild<QCheckBox*>()->isChecked())throw std::runtime_error("Click switched tangent to manual");
    mouse(QEvent::MouseButtonPress,from,Qt::LeftButton,Qt::LeftButton);
    mouse(QEvent::MouseMove,from+QPointF(0,-20),Qt::NoButton,Qt::LeftButton);
    mouse(QEvent::MouseButtonRelease,from+QPointF(0,-36),Qt::LeftButton,Qt::NoButton);
    if(!fit.bsplines.front().handles.empty())throw std::runtime_error("Tangent draft leaked");
    const auto updated=view.tangent_grip_positions();
    if(!updated[0]||!updated[1]||QLineF(*updated[side>0?1:0],from+QPointF(0,-36)).length()>.02||
       QLineF(*updated[0]+*updated[1],*grips[0]+*grips[1]).length()>.02)
        throw std::runtime_error("View tangent did not follow the cursor or moved its center");
    if(!view.grabFramebuffer().save("tangent-view.png"))throw std::runtime_error("No tangent frame");
    d->buttons()->button(QDialogButtonBox::Ok)->click();app.processEvents();
    if(view.tangent_grip_positions()[0])throw std::runtime_error("Grip survived OK");
    if(fit.bsplines.front().handles.at(key)[1]*side<=0)throw std::runtime_error("Tangent drag direction reversed");
    d=openTangent();
    d->findChild<QCheckBox*>()->setChecked(true);
    d->buttons()->button(QDialogButtonBox::Ok)->click();app.processEvents();
    if(!fit.bsplines.front().handles.empty())throw std::runtime_error("Automatic tangent reset failed");
 }
 auto* discard=openTangent();
 discard->findChild<QDoubleSpinBox*>("tangentAngle")->setValue(-37.);
 discard->reject();app.processEvents();
 if(!fit.bsplines.front().handles.empty()||view.tangent_grip_positions()[1])
    throw std::runtime_error("Tangent Cancel left a draft");
 auto* numeric=openTangent();
 numeric->findChild<QDoubleSpinBox*>("tangentAngle")->setValue(90);
 numeric->findChild<QDoubleSpinBox*>("tangentLength")->setValue(3);
 numeric->buttons()->button(QDialogButtonBox::Ok)->click();app.processEvents();
 const auto manual=fit.bsplines.front().handles.at(key);
 if(std::hypot(manual[0],manual[1]-3.)>1e-9)throw std::runtime_error("Tangent numeric direction or length");
 {
    using Kind=zima::viewer::CandidateKind;
    zima::viewer::MeshView::SplineMarkers controls;
    const auto curve="bspline:"+spline_id;
    auto& polygon=controls.polygons.emplace_back(curve).points;
    for(const auto& id:pole_ids)polygon.push_back("point:"+id);
    view.set_active_sketch_owner(sketch.id,false,std::move(controls));
    view.set_mesh(sketch.viewer_mesh());view.fit_all();
    view.set_selection_contract({Kind::SketchCurve,Kind::SketchPoint});
    const auto pixels=[&](bool selected,const char* name) {
        app.processEvents();
        const auto img=view.grabFramebuffer();
        if(!img.save(name))throw std::runtime_error("Missing control polygon frame");
        int orange=0,blue=0;
        for(int y=0;y<img.height();++y)for(int x=0;x<img.width();++x) {
            const auto c=img.pixelColor(x,y);
            if(c==QColor("#ed922d"))++orange;
            if(c.blue()>145&&c.blue()-c.red()>60&&c.green()>c.red()+30&&c.blue()>c.green()+20)++blue;
        }
        std::cout<<name<<" orange "<<orange<<" blue "<<blue<<std::endl;
        if(orange<30||selected!=(blue>50))throw std::runtime_error("Incorrect B-spline markers or control polygon");
    };
    pixels(false,"poles-idle.png");
    view.confirm_reference(sketch.id,curve,{},Kind::SketchCurve);
    pixels(true,"poles-curve.png");
    view.clear_selection();
    view.confirm_reference(sketch.id,"point:"+pole_ids[1],{},Kind::SketchPoint);
    pixels(true,"poles-point.png");
    view.clear_selection();
    view.set_editing_control_polygon(curve);
    pixels(true,"poles-edit.png");
    const auto originalPalette=view.palette();
    for(bool light:{true,false,true}) {
        auto palette=originalPalette;
        palette.setColor(QPalette::Window,light?Qt::white:Qt::black);
        palette.setColor(QPalette::Base,light?Qt::white:Qt::black);
        palette.setColor(QPalette::Text,light?Qt::black:Qt::white);
        view.setPalette(palette);
        pixels(true,light?"poles-light.png":"poles-dark.png");
    }
    view.setPalette(originalPalette);
    view.set_editing_control_polygon({});
    pixels(false,"poles-cleared.png");
 }
 bool offset_committed=false;
 auto* offset=new zima::app::SketchOffsetDialog({},[&](auto value,bool free){
  if(value.source_id!="own-curve"||value.distance!=2.5||!value.flipped||free)throw std::runtime_error("Wrong offset parameters");offset_committed=true;
 },&owner);
 offset->set_source("own-curve");offset->findChild<QDoubleSpinBox*>("sketchOffsetDistance")->setValue(2.5);
 offset->findChild<QPushButton*>("sketchOffsetFlip")->click();
 owner.show();offset->show();app.processEvents();
 if(!(offset->windowFlags()&Qt::SubWindow))throw std::runtime_error("Offset must stay an internal properties window");
 if(!offset->grab().save("sketch-offset-dialog.png"))throw std::runtime_error("Cannot capture offset dialog");
 offset->buttons()->button(QDialogButtonBox::Ok)->click();
 if(!offset_committed)throw std::runtime_error("Offset OK did not commit");
 bool offset_cancel_commit=false;
 auto* canceled_offset=new zima::app::SketchOffsetDialog({},[&](auto,bool){offset_cancel_commit=true;},&owner);
 canceled_offset->buttons()->button(QDialogButtonBox::Cancel)->click();
 if(offset_cancel_commit)throw std::runtime_error("Offset Cancel committed");
 QTemporaryDir temp;
 QFile source(temp.path()+"/sample.stp");
 if(!source.open(QIODevice::WriteOnly))throw std::runtime_error("Cannot create metadata fixture");
 source.write("ISO-10303-21;HEADER;FILE_SCHEMA(('AUTOMOTIVE_DESIGN'));ENDSEC;");source.close();
 for(const auto& file:QStringList{"part.neu","part.NEU.12","solid.FCStd"}) {
  const bool neutral=file.startsWith("part");
  zima::app::ImportOptionsDialog dialog(temp.filePath(file),0.125,&owner,false,true);
  auto* history=dialog.findChild<QCheckBox*>("importRecoverHistory");
  auto* precision=dialog.findChild<QDoubleSpinBox*>("importMeshDeflection");
  if(!history || !dialog.recover_history() || !precision || precision->isEnabled())
   throw std::runtime_error("Editable import defaults");
  history->click();
  if(dialog.recover_history() || !precision->isEnabled())throw std::runtime_error("Saved shape deflection unavailable");
  if(dialog.findChild<QLabel*>("importFormat")->text()!=(neutral?"Pro/E NEU":"FreeCAD") ||
     dialog.findChild<QLabel*>("importFileName")->text()!=file ||
     dialog.findChild<QCheckBox*>("importAllowInvalidStepGeometry") ||
     dialog.findChild<QCheckBox*>("importDirectComponents"))
    throw std::runtime_error("Neutral or FreeCAD import settings");
 }
 auto* settings=new zima::app::ImportOptionsDialog(source.fileName(),0.1,&owner);
 if(settings->insert_components_directly() || settings->findChild<QCheckBox*>("importDirectComponents"))
  throw std::runtime_error("Part import exposed Assembly insertion settings");
 if(settings->mesh_deflection()!=1.0 || settings->findChild<QLabel*>("importFileName")->text()!="sample.stp" ||
    settings->findChild<QLabel*>("importSchema")->text()!="AUTOMOTIVE_DESIGN")throw std::runtime_error("Import metadata/default missing");
 owner.show();settings->show();app.processEvents();
 if(!settings->grab().save("import-options-dialog.png"))throw std::runtime_error("Cannot capture import dialog");
 auto* choice=settings->findChild<QDoubleSpinBox*>("importMeshDeflection");
 choice->setValue(0.1);
 if(settings->mesh_deflection()!=0.1)throw std::runtime_error("Fine STEP override rejected");
 choice->setValue(2.5);
 bool accepted=false;QObject::connect(settings,&QDialog::accepted,[&]{accepted=true;});
 settings->buttons()->button(QDialogButtonBox::Ok)->click();
 if(!accepted || settings->mesh_deflection()!=2.5)throw std::runtime_error("Coarse import value rejected");
 auto* coarse=new zima::app::ImportOptionsDialog(temp.path()+"/sample.STEP",10.0,&owner,true);
 if(coarse->mesh_deflection()!=10.0)throw std::runtime_error("Coarser STEP template default lost");
 auto* iges=new zima::app::ImportOptionsDialog(temp.path()+"/sample.IGES",0.1,&owner);
 if(iges->mesh_deflection()!=0.1)throw std::runtime_error("IGES template default changed");
 auto* canceled=new zima::app::ImportOptionsDialog(source.fileName(),0.1,&owner);
 bool imported=false;QObject::connect(canceled,&QDialog::accepted,[&]{imported=true;});
 canceled->buttons()->button(QDialogButtonBox::Cancel)->click();
 if(imported)throw std::runtime_error("Cancel accepted import settings");
 for(bool confirm:{false,true}) {
  auto* assembly_settings=new zima::app::ImportOptionsDialog(source.fileName(),0.1,&owner,true);
  auto* direct=assembly_settings->findChild<QCheckBox*>("importDirectComponents");
  if(!direct || direct->isChecked() || assembly_settings->insert_components_directly())
   throw std::runtime_error("Direct Assembly insertion must default to unchecked");
  direct->setChecked(true);bool insertion_accepted=false;
  QObject::connect(assembly_settings,&QDialog::accepted,[&]{insertion_accepted=true;});
  assembly_settings->buttons()->button(confirm?QDialogButtonBox::Ok:QDialogButtonBox::Cancel)->click();
  if(insertion_accepted!=confirm || !assembly_settings->insert_components_directly())
   throw std::runtime_error("Direct Assembly insertion lost its setting or committed on Cancel");
 }
 for(const auto* language:{"cs","en","de","fr","ru","it","pl"}) {
  QFile catalog(QDir(QFileInfo(QString::fromUtf8(__FILE__)).absolutePath()).filePath(
   QString("../../config/localization/%1.qt.json").arg(language)));
  if(!catalog.open(QIODevice::ReadOnly))throw std::runtime_error("Missing import UI catalog");
  ImportCatalog translator;translator.messages=QJsonDocument::fromJson(catalog.readAll()).object();
  app.installTranslator(&translator);
  auto* curveDialog=new zima::app::EquationCurveDialog(&owner,formula,commitEquation,true);
  auto* list=curveDialog->findChild<QComboBox*>("equationLibrary");
  if(!list||list->placeholderText()!=translator.messages.value("Curve library").toString()||
     list->itemText(0)!=translator.messages.value("Wankel housing").toString())
      throw std::runtime_error("Library not localized");
  for(auto label:{"Save equation…","Load equation…"}) {
      const auto translated=translator.messages.value(label).toString();
      if(translated.isEmpty()||!std::ranges::any_of(curveDialog->findChildren<QPushButton*>(),
          [&](auto* b){return b->text()==translated;}))throw std::runtime_error("File action not localized");
  }
  auto* tangentDialog=openTangent();
  for(auto [dialog,title]:std::initializer_list<std::pair<QDialog*,QString>>{
        {curveDialog,"Curve by equation"},{tangentDialog,"Edit tangent"}}) {
      dialog->show();app.processEvents();
      const auto translated=translator.messages.value(title).toString();
      if(translated.isEmpty()||!std::ranges::any_of(dialog->findChildren<QLabel*>(),[&](auto* l){return l->text()==translated;}))
          throw std::runtime_error("Missing localized spline properties title");
      dialog->reject();
  }
  zima::app::ImportOptionsDialog neutral(temp.filePath("part.neu"),0.1,&owner,false,true);
  auto* recovery=neutral.findChild<QCheckBox*>("importRecoverHistory");
  if(!recovery || recovery->text()!=translator.messages.value("Recover editable features and sketches").toString() ||
     recovery->toolTip()!=translator.messages.value("If the reconstructed shape differs from the original, import the saved solid without history. Native features use the Part display precision.").toString() ||
     recovery->text().isEmpty() || recovery->toolTip().isEmpty())throw std::runtime_error("History option localization");
  auto* localized=new zima::app::ImportOptionsDialog(source.fileName(),0.1,&owner,true);
  auto* direct=localized->findChild<QCheckBox*>("importDirectComponents");
  if(!direct || direct->text()!=translator.messages.value("Vložit komponenty přímo do sestavy").toString() ||
     direct->toolTip()!=translator.messages.value("Přeskočí nadřazenou importovanou sestavu. Vnitřní hierarchie podsestav zůstane zachovaná.").toString() ||
     direct->text().isEmpty() || direct->toolTip().isEmpty())throw std::runtime_error("Import option is not localized");
  localized->show();app.processEvents();
  if(!localized->grab().save(QString("import-direct-%1.png").arg(language)))throw std::runtime_error("Cannot capture localized import options");
  localized->buttons()->button(QDialogButtonBox::Cancel)->click();
  app.removeTranslator(&translator);
 }
 auto* exported=new zima::app::ExportOptionsDialog(temp.path()+"/assembly.step",&owner);
 if(exported->include_skeletons() ||
    exported->findChild<QLabel*>("exportFileName")->text()!="assembly.step" ||
    exported->findChild<QLabel*>("exportFormat")->text()!="STEP")
   throw std::runtime_error("Assembly export defaults or metadata are wrong");
 auto* include_skeleton=exported->findChild<QCheckBox*>("exportIncludeSkeleton");
 include_skeleton->setChecked(true);
 bool export_accepted=false;QObject::connect(exported,&QDialog::accepted,[&]{export_accepted=true;});
 exported->buttons()->button(QDialogButtonBox::Ok)->click();
 if(!export_accepted||!exported->include_skeletons())
   throw std::runtime_error("Assembly Skeleton export option was not accepted");
 std::cout<<"Exact spline dialog retains precision and linked ownership\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
