#include "../app/sketch_offset_dialog.hpp"
#include "../app/sketch_tangent_dialog.hpp"
#include "../app/import_options_dialog.hpp"
#include "../app/export_options_dialog.hpp"
#include <QTemporaryDir>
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
 auto* create=new zima::app::EquationCurveDialog(&owner,formula,commitEquation);
 create->show();app.processEvents();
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
 const auto openTangent=[&] {
    auto* dialog=new zima::app::SketchTangentDialog(&owner,fit,fit.bsplines.front(),key,commitTangent);
    dialog->show();app.processEvents();return dialog;
 };
 for(int side:{1,-1}) {
    auto* d=openTangent();
    auto* canvas=d->findChild<QWidget*>("splinePreview");
    const auto image=canvas->grab().toImage();
    const auto purple=QColor("#b779e9");
    QPoint hit(-1,-1);
    for(int y=0;y<image.height()&&hit.x()<0;++y)for(int x=0;x<image.width();++x) {
        const int col=side>0?image.width()-x-1:x;
        if(image.pixelColor(col,y)==purple){hit=QPoint(col,y);break;}
    }
    if(hit.x()<0)throw std::runtime_error("Tangent handle absent");
    const auto from=QPointF(hit)/image.devicePixelRatio();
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
    d->buttons()->button(QDialogButtonBox::Ok)->click();app.processEvents();
    if(fit.bsplines.front().handles.at(key)[1]*side<=0)throw std::runtime_error("Tangent drag direction reversed");
    d=openTangent();
    d->findChild<QCheckBox*>()->setChecked(true);
    d->buttons()->button(QDialogButtonBox::Ok)->click();app.processEvents();
    if(!fit.bsplines.front().handles.empty())throw std::runtime_error("Automatic tangent reset failed");
 }
 auto* numeric=openTangent();
 numeric->findChild<QDoubleSpinBox*>("tangentAngle")->setValue(90);
 numeric->findChild<QDoubleSpinBox*>("tangentLength")->setValue(3);
 numeric->buttons()->button(QDialogButtonBox::Ok)->click();app.processEvents();
 const auto manual=fit.bsplines.front().handles.at(key);
 if(std::hypot(manual[0],manual[1]-3.)>1e-9)throw std::runtime_error("Tangent numeric direction or length");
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
