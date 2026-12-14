#include "verification.hpp"
#include "drawing.hpp"
#include "editor.hpp"
#include "../assembly_workspace_window.hpp"

#include <QAction>
#include <QApplication>
#include <QDoubleSpinBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QLineEdit>
#include <QMessageBox>
#include <QMenu>
#include <QSpinBox>
#include <QTableWidget>
#include <QTreeWidget>
#include <QThread>
#include <QElapsedTimer>
#include <QLabel>
#include <zima/ui/reference_cell.hpp>
#include <QMouseEvent>
#include <QPushButton>
#include <QRadioButton>
#include <QSettings>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolButton>
#include <iostream>

namespace zima::app {
int verify_dxf(QApplication& application) {
    using namespace dxf;
    const auto check=[](bool pass,const char* what){if(!pass)throw std::runtime_error(what);};
    const auto flush=[&]{
        application.processEvents();
        QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
        application.processEvents();
    };
    try {
        QTemporaryDir directory;
        check(directory.isValid(),"temporary workspace");
        QSettings config(directory.filePath("config.ini"),QSettings::IniFormat);
        config.setValue("Application/Language","cs");
        config.setValue("Application/Theme","dark");
        config.setValue("Paths/WorkingDirectory",directory.path());
        config.setValue("Paths/Templates",qEnvironmentVariable("ZIMA_VERIFY_START_TEMPLATE_DIRECTORY",
            QDir::current().absoluteFilePath("config/templates")));
        config.setValue("Paths/Formats",QDir(config.value("Paths/Templates").toString()).absoluteFilePath("../formats"));
        config.setValue("Paths/Symbols",QDir(config.value("Paths/Templates").toString()).absoluteFilePath("../symbols"));
        config.sync();
        QTimer dialogs;
        QObject::connect(&dialogs,&QTimer::timeout,[]{
            if(auto* box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget())){
                std::cerr<<box->text().toStdString()<<'\n';
                box->reject();
            }
        });
        dialogs.start(100);
        AssemblyWorkspaceWindow window(directory.path());
        window.resize(1366,850);
        window.show();
        flush();
        auto* create=window.findChild<QAction*>("newDocumentAction");
        check(create,"New action");
        create->trigger();
        flush();
        auto* dialog=window.findChild<QDialog*>("newDocumentDialog");
        check(dialog,"New dialog");
        auto* name=dialog->findChild<QLineEdit*>("newDocumentFileName");
        check(name,"New name");
        name->setText("laser");
        bool found=false;
        for(auto* radio:dialog->findChildren<QRadioButton*>())
            if(radio->property("documentType").toString()=="dxf"){
                radio->setChecked(true);
                found=true;
            }
        check(found,"DXF option");
        dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
        flush();
        auto* page=dynamic_cast<DxfEditor*>(window.findChild<QWidget*>("dxfEditor"));
        check(page&&page->isVisibleTo(&window)&&page->dirty(),"active DXF page");
        auto* canvas=page->findChild<QWidget*>("dxfCanvas");
        auto* entry=page->findChild<QLineEdit*>("dxfCoordinates");
        check(canvas&&entry&&!QFileInfo::exists(page->file()),"DXF controls and deferred creation");
        const auto tool=[&](QString id){
            auto* action=page->findChild<QToolButton*>("dxf"+id);
            check(action&&action->isEnabled(),"missing DXF tool");
            action->click();
            flush();
        };
        const auto point=[&](QString text){
            entry->setText(text);
            QMetaObject::invokeMethod(entry,"returnPressed");
            check(entry->text().isEmpty(),"coordinate rejected");
        };
        const auto read=[&]{
            check(page->save()&&!page->dirty(),"save");
            QFile f(page->file());
            Drawing result;
            check(f.open(QIODevice::ReadOnly)&&result.read(f.readAll()),"read back");
            return result;
        };
        const auto key=[&](int code){
            QKeyEvent e(QEvent::KeyPress,code,Qt::NoModifier);
            application.sendEvent(canvas,&e);
        };
        const auto mouse=[&](QPointF a,QPointF b){
            const auto zoom=.85*std::min(canvas->width()/300.,canvas->height()/200.);
            const auto screen=[&](QPointF p){
                return QPointF(canvas->width()*.5,canvas->height()*.5)+QPointF(p.x()-125,80-p.y())*zoom;
            };
            for(auto type:{QEvent::MouseButtonPress,QEvent::MouseMove,QEvent::MouseButtonRelease}){
                const auto p=screen(type==QEvent::MouseButtonPress?a:b);
                QMouseEvent event(type,p,canvas->mapToGlobal(p),
                    type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,
                    type==QEvent::MouseButtonRelease?Qt::NoButton:Qt::LeftButton,Qt::NoModifier);
                application.sendEvent(canvas,&event);
            }
            flush();
        };
        const auto confirmTool=[&](QString name){
            auto* dialog=window.findChild<QDialog*>("dxf"+name+"Dialog");
            check(dialog,"command options");
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            if(window.findChild<QDialog*>("dxf"+name+"Dialog"))
                throw std::runtime_error(("command confirmation: "+name).toStdString());
        };
        page->fit();
        tool("Line");
        mouse({25,25},{25,25});
        mouse({100,25},{100,25});confirmTool("Line");
        tool("Select");
        mouse({55,25},{55,25});
        mouse({100,25},{135,25});
        auto* save=window.findChild<QAction*>("saveDocumentAction");
        check(save&&save->isEnabled(),"global Save");
        save->trigger();
        check(!page->dirty(),"Save dispatch");
        auto line=read();
        check(line.shapes.size()==1&&length(line.shapes.first().points[1]-QPointF(135,25))<1.e-7,"endpoint drag");
        mouse({80,25},{80,50});
        check(length(read().shapes.first().points[0]-QPointF(25,50))<1.e-7,"midpoint drag");
        key(Qt::Key_Delete);
        check(page->dirty()&&page->canUndo(),"Delete");
        window.findChild<QAction*>("undoAction")->trigger();
        check(!page->dirty()&&page->canRedo(),"undo to clean revision");
        window.findChild<QAction*>("redoAction")->trigger();
        check(read().shapes.empty(),"redo Delete");
        const auto capture=qEnvironmentVariable("ZIMA_VERIFY_DXF_CAPTURE");
        auto* ortho=page->findChild<QToolButton*>("dxfOrtho");
        auto* snaps=page->findChild<QToolButton*>("dxfSnap");
        check(ortho&&snaps&&canvas->cursor().shape()==Qt::ArrowCursor,"arrow and snap controls");
        const auto click=[&](QPointF p){mouse(p,p);};
        const auto contextAction=[&](QPointF p,QString name){
            const auto zoom=.85*std::min(canvas->width()/300.,canvas->height()/200.);
            const QPointF at=QPointF(canvas->width()*.5,canvas->height()*.5)+QPointF(p.x()-125,80-p.y())*zoom;
            QMouseEvent event(QEvent::MouseButtonPress,at,canvas->mapToGlobal(at),
                Qt::RightButton,Qt::RightButton,Qt::NoModifier);
            application.sendEvent(canvas,&event);flush();
            auto* menu=canvas->findChild<QMenu*>("dxfEntityMenu");check(menu,"context menu");
            auto* action=menu->findChild<QAction*>("dxf"+name);check(action,"missing context action");
            menu->close();action->trigger();flush();
        };
        const auto openProperties=[&](QPointF p){
            const auto zoom=.85*std::min(canvas->width()/300.,canvas->height()/200.);
            const QPointF at=QPointF(canvas->width()*.5,canvas->height()*.5)+QPointF(p.x()-125,80-p.y())*zoom;
            QMouseEvent event(QEvent::MouseButtonDblClick,at,canvas->mapToGlobal(at),
                Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
            application.sendEvent(canvas,&event);flush();
            auto* dialog=window.findChild<QDialog*>("dxfDimensionDialog");
            check(dialog,"dimension properties");return dialog;
        };
        const auto accept=[&](QDialog* dialog){
            check(dialog,"properties");
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        };
        const auto settings=read();
        check(settings.layers.value("THICK").weight==50&&settings.layers.value("THIN").weight==25&&
            settings.layers.value("HEAVY").weight==70&&settings.layers.value("CONSTRUCTION").weight==13&&
            settings.layers.value("HIDDEN").lineType=="DASHED"&&settings.layers.value("CENTER").lineType=="CENTER","layer pens");
        auto* menu=page->findChild<QToolButton*>("dxfLayers")->menu();
        QMetaObject::invokeMethod(menu,"aboutToShow");
        auto* weight=menu->findChild<QComboBox*>("dxfWeight_THICK");
        check(weight&&weight->isEnabled()&&weight->currentData()==50,"pen width control");
        weight->setCurrentIndex(weight->findData(35));
        QMetaObject::invokeMethod(weight,"activated",Q_ARG(int,weight->currentIndex()));
        check(read().layers.value("THICK").weight==35,"save layer pen");
        page->undo();check(read().layers.value("THICK").weight==50,"undo layer pen");
        tool("Line");point("10;20");
        auto* lineDialog=window.findChild<QDialog*>("dxfLineDialog");
        auto* table=lineDialog->findChild<QTableWidget*>("dxfCommandReferences");
        check(table&&static_cast<ui::ReferenceCellItem*>(table->item(1,3))->is_active_input(),"endpoint entry");
        lineDialog->findChild<QDoubleSpinBox*>("dxfEndX")->setValue(40);
        lineDialog->findChild<QDoubleSpinBox*>("dxfEndY")->setValue(60);
        check(lineDialog->findChild<QDoubleSpinBox*>("dxfLength")->value()==50.,"numeric endpoint length");
        if(!capture.isEmpty())check(window.grab().save(capture+".line.png"),"capture line");
        confirmTool("Line");
        check(read().shapes.last().points.last()==QPointF(40,60),"numeric endpoint");
        page->undo();
        tool("Circle");point("30;30");
        auto* circleDialog=window.findChild<QDialog*>("dxfCircleDialog");
        circleDialog->findChild<QDoubleSpinBox*>("dxfDiameter")->setValue(20);
        check(circleDialog->findChild<QDoubleSpinBox*>("dxfLength")->value()==10,"diameter to radius");
        confirmTool("Circle");check(read().shapes.last().radius==10.,"numeric diameter");page->undo();
        ortho->setChecked(true);snaps->setChecked(true);
        tool("Rectangle");click({.1,.1});click({120,80});confirmTool("Rectangle");
        auto rect=read();
        check(rect.shapes.size()==1&&rect.shapes.first().closed&&
            length(rect.shapes.first().points[0])<1.e-7&&length(rect.shapes.first().points[2]-QPointF(120,80))<1.e-7,"rectangle with ortho and origin");
        tool("Line");click({37,.2});click({37.15,79.8});confirmTool("Line");
        auto snapped=read();
        check(snapped.shapes.size()==2&&length(snapped.shapes.last().points[0]-QPointF(37,0))<1.e-7&&
            length(snapped.shapes.last().points[1]-QPointF(37,80))<1.e-7,"snap to segment interiors");
        ortho->setChecked(false);
        tool("Line");click({84,44});click({84.3,.1});confirmTool("Line");
        check(length(read().shapes.last().points[1]-QPointF(84,0))<1.e-7,"perpendicular foot");
        tool("Circle");click({88,59});click({88.4,79.7});confirmTool("Circle");
        check(std::abs(read().shapes.last().radius-21)<1.e-7,"tangent circle");
        page->undo();page->undo();page->undo();
        tool("Offset");window.findChild<QDoubleSpinBox*>("dxfOffsetDistance")->setValue(5.);
        click({50,0});click({50,15});confirmTool("Offset");
        auto offset=read();
        check(offset.shapes.size()==2&&length(offset.shapes.last().points[0]-QPointF(5,5))<1.e-7&&
            length(offset.shapes.last().points[2]-QPointF(115,75))<1.e-7,"inside offset");
        check(!offsetShape(rect.shapes.first(),50),"collapsed offset");
        page->undo();page->redo();check(read().shapes.size()==2,"redo offset");page->undo();
        tool("Rotate");click({50,0});click({.1,.1});
        auto* rotation=window.findChild<QDialog*>("dxfRotationDialog");
        check(rotation,"rotation dialog");
        rotation->findChild<QDoubleSpinBox*>("dxfAngle")->setValue(90);
        accept(rotation);
        check(length(read().shapes.first().points[1]-QPointF(0,120))<1.e-7,"rotation around origin");
        page->undo();
        tool("Select");click({45,0});tool("Rotate");point("0;0");
        rotation=window.findChild<QDialog*>("dxfRotationDialog");
        check(rotation,"rotation from selection");
        rotation->findChild<QDoubleSpinBox*>("dxfAngle")->setValue(-45.);
        rotation->reject();flush();
        check(read().shapes==rect.shapes,"cancel rotation");
        tool("Dimension");point("0;80");point("0;0");point("-12;40");
        auto vertical=read();
        const auto label=dimensionParts(vertical.shapes.last()).last();
        check(std::abs(label.start-90)<1.e-7&&label.points[0].x()<-12,"vertical label orientation");
        tool("Select");click({-12,25});mouse({0,80},{10,70});
        const auto edited=read();
        check(edited.shapes.first().points==rect.shapes.first().points&&
            length(edited.shapes.last().points[0]-QPointF(10,70))<1.e-7,"independent witness grip");
        page->undo();
        mouse({-12,80},{-20,84});
        check(std::abs(dimensionLine(read().shapes.last()).first.x()+20)<1.e-7,"arrow grip offset");page->undo();
        mouse(label.points[0],{-22,95});
        check(std::abs(read().shapes.last().textShift+55.)<1.e-7,"label beyond witnesses");
        contextAction({-12,80},"FlipOne");
        check(read().shapes.last().arrowFlips==1,"flip one arrow");
        contextAction({-12,25},"FlipBoth");
        check(read().shapes.last().arrowFlips==2,"flip both arrows");
        if(!capture.isEmpty())check(QFile::copy(page->file(),capture+".shifted.dxf"),"shifted label");
        contextAction({-12,25},"Explode");const auto exploded=read();
        check(exploded.shapes.last().kind==Kind::Text&&std::count_if(exploded.shapes.cbegin(),exploded.shapes.cend(),
            [](const auto& s){return s.kind==Kind::Triangle;})==2,"exploded arrows and label");
        page->undo();page->redo();page->undo();
        check(read().shapes.last().arrowFlips==2,"undo explosion");
        page->undo();page->undo();page->undo();
        auto* props=openProperties({-12,25});
        read();
        accept(props);
        check(!page->dirty(),"unchanged dimension");
        props=openProperties({-12,25});
        props->findChild<QDoubleSpinBox*>("dxfStyleScale")->setValue(2.);
        props->findChild<QDoubleSpinBox*>("dxfValueScale")->setValue(.5);
        props->findChild<QLineEdit*>("sketchDimensionPrefix")->setText("⌀");
        props->findChild<QComboBox*>("sketchDimensionToleranceMode")->setCurrentIndex(1);
        props->findChild<QLineEdit*>("sketchSymmetricTolerance")->setText("0.1");
        accept(props);
        auto modified=read();
        const auto styled=dimensionParts(modified.shapes.last()).last();
        check(styled.radius==label.radius*2&&styled.name.contains("⌀40")&&styled.name.contains("±0,1"),"scales and tolerance");
        if(!capture.isEmpty())check(QFile::copy(page->file(),capture+".dimension.dxf"),"dimension fixture");
        props=openProperties({-12,25});
        props->findChild<QLineEdit*>("sketchDimensionDisplayText")->setText("REF");
        accept(props);check(dimensionParts(read().shapes.last()).last().name=="REF","label override");
        page->undo();page->undo();page->undo();
        tool("AddStyle");
        auto* createStyle=window.findChild<QDialog*>("dxfDimensionDialog");
        check(createStyle,"dimension style");
        createStyle->findChild<QComboBox*>("dxfStyleName")->setEditText("DETAIL 2-1");
        createStyle->findChild<QDoubleSpinBox*>("dxfValueScale")->setValue(.5);
        accept(createStyle);
        tool("Dimension");
        for(auto q:{"60;120","150;40","50;40"}){point("0;0");point("120;80");point(q);}
        auto projected=read();
        check(projected.styles.contains("DETAIL 2-1")&&projected.shapes.size()==4,"style and dimensions");
        const auto all=projected.shapes.values();
        check(all[1].dimensionAngle==0.&&all[2].dimensionAngle==90.&&!all[3].dimensionAngle&&
            all[2].style.valueScale==.5&&all[3].style.name=="DETAIL 2-1","automatic direction and named style");
        if(!capture.isEmpty())check(QFile::copy(page->file(),capture+".styles.dxf"),"style fixture");
        page->undo();page->undo();page->undo();page->undo();page->undo();
        check(read().shapes.empty(),"restore clean drawing");
        point("TEXT");flush();
        check(page->findChild<QToolButton*>("dxfLayers")->text()=="TEXT","text layer in toolbar");
        page->findChild<QLineEdit*>("dxfTextValue")->setText("Příčník Ø12");
        point("45;20");check(read().shapes.last().name=="Příčník Ø12"&&read().shapes.last().layer=="TEXT","Unicode text");
        page->undo();
        tool("Frame");point("210;0");
        auto frame=read();
        check(frame.shapes.size()==1&&frame.shapes.last().name=="ZE-FRAME-A4"&&
            frame.expand(frame.shapes.last()).size()>10,"native A4 frame");
        tool("Title");
        page->findChild<QLineEdit*>("dxfFieldnazev")->setText("Příčník");
        page->findChild<QLineEdit*>("dxfFielddocument.file_stem.&verze")->setText("DXF-014");
        point("210;0");auto sheet=read();
        check(sheet.shapes.size()==2&&sheet.shapes.last().name=="ZE-TITLE-CS","native title");
        auto content=sheet.expand(sheet.shapes.last());
        const auto contains=[&](QString label){return std::any_of(content.cbegin(),content.cend(),[&](const Shape& s){return s.name==label;});};
        check(contains("Příčník")&&contains("DXF-014")&&contains("1:1"),"populated title");
        check(std::any_of(content.cbegin(),content.cend(),[](const Shape& s){return s.kind==Kind::Spline;}),"native SVG logo");
        page->fit();flush();
        if(!capture.isEmpty()){
            check(window.grab().save(capture+".frame.png"),"capture frame");
            check(QFile::copy(page->file(),capture+".frame.dxf"),"frame fixture");
        }
        page->undo();page->redo();check(read().shapes.size()==2,"redo title");
        page->undo();page->undo();
        check(read().shapes.empty(),"undo frame");
        // Exercise every factory family without allowing a previous preview to
        // supply the next insertion. The paper origin stays fixed when scaled.
        auto* selector=page->findChild<QComboBox*>("dxfFormat");
        auto* scale=page->findChild<QDoubleSpinBox*>("dxfPaperScale");
        for(const auto& format:QStringList{"A4","A3","A2","A1","A0"}){
            tool("Frame");selector->setCurrentText(format);scale->setValue(2.);
            point("0;0");const auto file=read();
            check(file.shapes.size()==1&&file.shapes.first().name=="ZE-FRAME-"+format&&file.shapes.first().radius==2.,
                "scaled frame family");
            const auto expanded=file.expand(file.shapes.first());
            check(std::all_of(expanded.cbegin(),expanded.cend(),[](const Shape& s){
                return std::all_of(s.points.cbegin(),s.points.cend(),[](QPointF p){return p.x()<1.e-6&&p.y()>-1.e-6;});
            }),"frame anchor and orientation");
            page->undo();
        }
        auto* languages=page->findChild<QComboBox*>("dxfTitleLanguage");
        for(const auto& locale:QStringList{"CS","EN","DE","FR","RU","PL","IT"}){
            tool("Title");languages->setCurrentText(locale);point("0;0");
            const auto doc=read();
            check(doc.shapes.size()==1&&doc.shapes.first().name=="ZE-TITLE-"+locale&&doc.shapes.first().radius==2.,
                "localized title family");
            const auto members=doc.expand(doc.shapes.first());
            for(auto expected:{"DXF-014","A0","Příčník"})check(
                std::any_of(members.cbegin(),members.cend(),[&](const Shape& s){return s.name==QString::fromUtf8(expected);}),
                "title block values and format");
            page->undo();
        }
        scale->setValue(1.);
        languages->setCurrentText("CS");
        selector->setCurrentText("A4");
        auto* ratio=page->findChild<QComboBox*>("dxfSheetScale");
        auto* outline=page->findChild<QToolButton*>("dxfShowFormat");
        auto setRatio=[&](QString text){
            ratio->setEditText(text);QMetaObject::invokeMethod(ratio->lineEdit(),"editingFinished");flush();
        };
        setRatio("1:2");outline->click();flush();check(scale->value()==2.,"paper scale");
        auto* scaleLabel=page->findChild<QLineEdit*>("dxfFieldsheet.scale");
        scaleLabel->setText("1:2 (A4)");
        setRatio("1:2");setRatio("1:0");
        check(scaleLabel->text()=="1:2 (A4)"&&ratio->currentText()=="1:2","independent title text and sheet scale");
        scaleLabel->setText("1:2");
        check(read().shapes.empty(),"paper guide must not become geometry");
        tool("Frame");point("0;0");tool("Title");point("0;0");
        tool("Rectangle");point("-320;260");point("-100;420");confirmTool("Rectangle");
        tool("Circle");point("-180;340");point("35");confirmTool("Circle");
        auto* patterns=page->findChild<QComboBox*>("dxfHatchStyles");patterns->setCurrentIndex(2);
        tool("Hatch");
        auto* hatch=window.findChild<QDialog*>("dxfHatchDialog");
        check(hatch&&hatch->findChild<QComboBox*>("dxfHatchPattern")->currentIndex()==2,"shared hatch pattern");
        point("-300;320");confirmTool("Hatch");
        const auto shaded=read();
        const auto& ink=shaded.shapes.last();
        check(ink.kind==Kind::Hatch&&ink.hatch&&ink.hatch->loops.size()==2&&ink.radius==6.,"hatch hole");
        const auto strokes=ink.outline();
        for(int i=1;i<strokes.elementCount();i+=2){
            const QPointF a=strokes.elementAt(i-1),b=strokes.elementAt(i),v=b-a;
            const auto t=std::clamp(QPointF::dotProduct(QPointF(-180,340)-a,v)/QPointF::dotProduct(v,v),0.,1.);
            check(length(a+t*v-QPointF(-180,340))>=35.-1.e-6,"hatching crossed a hole");
        }
        page->undo();page->redo();
        tool("Balloon");point("-100;420");point("-55;472");
        auto* balloon=window.findChild<QDialog*>("dxfBalloonDialog");
        check(balloon&&balloon->findChild<QDoubleSpinBox*>("dxfBalloonScale")->value()==2.,"scaled position");
        balloon->findChild<QSpinBox*>("dxfItemNumber")->setValue(12);
        confirmTool("Balloon");
        const auto numbered=read();check(numbered.expand(numbered.shapes.last()).last().name=="12","balloon text");
        tool("Balloon");balloon=window.findChild<QDialog*>("dxfBalloonDialog");
        check(balloon->findChild<QSpinBox*>("dxfItemNumber")->value()==13,"next balloon");balloon->reject();flush();
        tool("Dimension");point("-320;420");point("-100;420");point("-210;462");
        check(read().shapes.last().style.scale==2.,"sheet scale did not reach dimension");
        tool("Select");page->fit();flush();
        if(!capture.isEmpty()){
            check(window.grab().save(capture+".sheet.png"),"capture sheet");
            check(QFile::copy(page->file(),capture+".sheet.dxf"),"sheet fixture");
            // A local override for the next block must not rescale the printed sheet.
            scale->setValue(3.);
            check(page->exportPdf(capture+".sheet.pdf"),"print sheet");
            selector->setCurrentText("A3");setRatio("2:1");
            check(page->exportPdf(capture+".a3.pdf"),"print landscape");
        }
        for(int i=0;i<7;++i)page->undo();
        check(read().shapes.empty(),"undo sheet contents");
        outline->click();setRatio("1:1");

        page->fit();
        tool("Polyline");
        for(auto p:{"20;15","230;15","245;30","245;115","230;130","20;130","5;115","5;30","20;15"})point(p);
        tool("Rectangle");point("72;48");point("@106;49");confirmTool("Rectangle");
        for(auto p:{"31;40","31;105","219;40","219;105"}){tool("Circle");point(p);point("9");confirmTool("Circle");}
        tool("Dimension");point("5;115");point("245;115");point("245;150");
        tool("Select");mouse({40,40},{40,40});
        auto d=read();
        check(d.shapes.size()==7&&d.current=="CUT"&&d.shapes.last().kind==Kind::Dimension&&
              d.shapes.last().layer=="DIM"&&d.shapes.first().closed,"layers, contour, dimension");
        if(!capture.isEmpty()){
            check(window.grab().save(capture),"capture");
            check(QFile::copy(page->file(),capture+".plate.dxf"),"plate");
        }
        tool("Mirror");point("120;0");point("120;150");confirmTool("Mirror");
        auto mirror=read();
        check(mirror.shapes.size()==8&&length(mirror.shapes.last().points[0]-QPointF(209,40))<1.e-7,"mirror");
        page->undo();
        mouse({40,40},{40,40});
        tool("Scale");
        window.findChild<QDoubleSpinBox*>("dxfFactor")->setValue(2.);
        point("31;40");confirmTool("Scale");
        auto scaled=read();
        check(std::count_if(scaled.shapes.cbegin(),scaled.shapes.cend(),[](const auto& s){
            return s.kind==Kind::Circle&&std::abs(s.radius-18)<1.e-7;
        })==1,"scale");
        page->undo();
        mouse({40,40},{40,40});
        tool("Array");point("0;0");point("40;0");confirmTool("Array");
        auto array=read();
        check(array.shapes.size()==8&&length(array.shapes.last().points[0]-QPointF(71,40))<1.e-7,"array");
        page->undo();check(read().shapes.size()==7,"before block placement");
        mouse({40,40},{40,40});
        tool("Insert");
        auto* createBlock=window.findChild<QDialog*>("dxfBlockDialog");
        check(createBlock&&createBlock->findChild<QLineEdit*>("dxfBlockName"),"create block in browser");
        createBlock->findChild<QLineEdit*>("dxfBlockName")->setText("hole");
        createBlock->findChild<QPushButton*>("dxfMakeBlock")->click();flush();
        point("45;65");
        check(!page->dirty(),"block committed before angle");
        point("@10;0");
        auto result=read();
        check(result.blocks.contains("hole")&&result.shapes.size()==8&&
              result.expand(result.shapes.last()).size()==1,"create and insert block");
        tool("Select");contextAction({63,74},"Explode");
        check(read().shapes.last().kind==Kind::Circle,"explode block");page->undo();
        tool("Arc");point("190;65");point("200;75");point("210;65");
        tool("Spline");point("80;25");point("90;40");point("130;20");point("150;35");key(Qt::Key_Return);
        auto final=read();
        check(final.shapes.size()==10&&final.shapes.last().kind==Kind::Spline&&
              length(final.shapes.last().at(1)-QPointF(150,35))<1.e-7,"arc and spline persistence");
        if(!capture.isEmpty())check(QFile::copy(page->file(),capture+".dxf"),"export fixture");
        // Named blocks and model space share the component browser. Check actual
        // placement, not just the drawing parsed by the preview.
        point("I");flush();
        auto* picker=window.findChild<QDialog*>("dxfBlockDialog");
        check(picker&&picker->findChild<QWidget*>("fileManagerTab"),"block browser");
        const auto chooseBlock=[&](QComboBox* box,int index){
            check(box&&index>=0&&index<box->count(),"block list");
            box->setCurrentIndex(index);QMetaObject::invokeMethod(box,"activated",Q_ARG(int,index));flush();
        };
        auto* local=picker->findChild<QComboBox*>("dxfBlocks");
        check(local,"local block combo");chooseBlock(local,local->findText("hole"));
        accept(picker);
        point("10;20");point("10;20");
        check(!page->dirty(),"repeated insertion point must not commit");
        point("-90");
        const auto rotated=read();
        check(rotated.shapes.size()==11&&rotated.shapes.last().start==-90.&&
              length(rotated.expand(rotated.shapes.last()).first().points[0]-QPointF(19,11))<1.e-6,"rotate around local block base");
        page->undo();check(read().shapes.size()==10,"undo local insert");
        const auto symbolFile=QStringLiteral("ZE-PROJECTION-METHOD.dxf");
        const auto selectFile=[&](const QString& name){
            auto* dialog=window.findChild<QDialog*>("dxfBlockDialog");
            check(dialog,"DXF picker missing");
            auto* table=dialog->findChild<QTreeWidget*>("fileManagerFiles");
            check(table&&table->selectionMode()==QAbstractItemView::SingleSelection,"browser table");
            QTreeWidgetItem* item{};
            for(int i=0;i<table->topLevelItemCount();++i){
                auto* row=table->topLevelItem(i);
                if(row->isHidden()||row->data(0,Qt::UserRole+3).toBool())continue;
                check(row->text(0).endsWith(".dxf",Qt::CaseInsensitive),"non-DXF file in block picker");
                if(row->text(0)==name)item=row;
            }
            check(item,"DXF not shown");table->setCurrentItem(item);
            auto* box=dialog->findChild<QComboBox*>("dxfSourceBlocks");
            QElapsedTimer timer;timer.start();
            while(!box->count()&&timer.elapsed()<4000){flush();QThread::msleep(5);}
            check(box->count()>0,"external blocks");
            return box;
        };
        tool("Insert");picker=window.findChild<QDialog*>("dxfBlockDialog");
        auto* library=picker->findChild<QPushButton*>("dxfSymbolLibrary");
        check(library,"factory DXF folder missing");library->click();flush();
        auto* variants=selectFile(symbolFile);
        check(variants->count()==3,"projection variants and model space");
        const auto key3="ZE-PROJECTION-METHOD-THIRD_ANGLE";
        chooseBlock(variants,variants->findData(key3));
        check(!picker->findChild<QLabel*>("dxfBlockPreview")->pixmap().isNull(),"symbol preview");
        if(!capture.isEmpty())check(window.grab().save(capture+".picker.png"),"capture picker");
        accept(picker);
        setRatio("1:2");point("50;50");point("50;75");
        const auto symbol=read();const auto reference=symbol.shapes.last();
        check(reference.name==key3&&reference.start==90.&&reference.radius==2.&&reference.points.first()==QPointF(50,50)&&
            symbol.expand(reference).size()>4&&symbol.blocks.contains(key3),"named variant, angle and scale");
        page->undo();
        const auto removed=read();check(!removed.blocks.contains(key3)&&removed.shapes.size()==10,"undo block definition");
        page->redo();check(read().shapes.last()==reference,"redo block reference");page->undo();setRatio("1:1");
        check(read().shapes.size()==10,"undo symbol");
        tool("Insert");picker=window.findChild<QDialog*>("dxfBlockDialog");
        selectFile(QFileInfo(page->file()).fileName());accept(picker);
        point("0;0");key(Qt::Key_Escape);
        check(!page->dirty()&&read().shapes.size()==10,"cancel after base point");
        tool("Insert");picker=window.findChild<QDialog*>("dxfBlockDialog");
        selectFile(QFileInfo(page->file()).fileName());accept(picker);
        point("10;20");point("30");
        const auto model=read();
        const auto modelParts=model.expand(model.shapes.last());
        int expectedCount=0;for(const auto& item:final.shapes)expectedCount+=int(final.expand(item).size());
        check(model.shapes.last().kind==Kind::Block&&model.shapes.last().start==30.&&
            modelParts.size()==expectedCount,"insert complete model including nested block");
        const auto insertedHole=std::find_if(modelParts.cbegin(),modelParts.cend(),[](const Shape& part){
            return part.kind==Kind::Circle&&length(part.points.first()-QPointF(10+54*std::sqrt(.75)-37,20+27+74*std::sqrt(.75)))<1.e-6;
        });
        check(insertedHole!=modelParts.cend(),"nested block transform");
        if(!capture.isEmpty())check(QFile::copy(page->file(),capture+".nested.dxf"),"nested block fixture");
        page->undo();check(read().shapes.size()==10,"undo external model");
        tool("Insert");picker=window.findChild<QDialog*>("dxfBlockDialog");picker->reject();flush();
        check(!page->dirty(),"picker Cancel changed document");
        point("l");flush();point("1;2");point("@20;0");confirmTool("Line");
        check(read().shapes.last().points.last()==QPointF(21,2),"command and relative endpoint");
        page->undo();entry->setText("draft");
        const auto recall=[&](int k){
            QKeyEvent e(QEvent::KeyPress,k,Qt::NoModifier);application.sendEvent(entry,&e);
        };
        recall(Qt::Key_Up);check(entry->text()=="@20;0","last command history");
        recall(Qt::Key_Up);check(entry->text()=="1;2","previous command history");
        recall(Qt::Key_Down);recall(Qt::Key_Down);check(entry->text()=="draft","restore unfinished command");
        entry->clear();
        point("circle");flush();point("1;1");point("3");confirmTool("Circle");
        check(read().shapes.last().radius==3.,"command line radius");page->undo();
        point(page->findChild<QToolButton*>("dxfLine")->text());flush();key(Qt::Key_Escape);flush();
        Shape circle{Kind::Circle,{{0,0}}};
        circle.radius=5;
        check(!offsetShape(circle,-5)&&offsetShape(circle,2)->radius==7.,"circle offsets");
        const auto arc=through({3,0},{0,3},{-3,0});
        check(arc&&length(offsetShape(*arc,-1)->at(.5)-QPointF(0,2))<1.e-7,"arc offset");
        const Shape line45{Kind::Line,{{0,0},{10,10}}};
        check(length(offsetShape(line45,std::sqrt(2.))->points.first()-QPointF(-1,1))<1.e-7,"line offset");
        auto split=trim(circle,{0,5},{{Kind::Line,{{-10,0},{10,0}}}});
        check(split&&split->size()==1&&length(split->first().at(.5)-QPointF(0,-5))<1.e-7,"analytic trim");
        for(int end:{0,1,2}){
            auto& dim=d.shapes.last();
            dim.style={4.,3.,end,4};
            Drawing restored;
            check(restored.read(d.write())&&restored.shapes.last().kind==Kind::Dimension,"reload dimension");
            const auto style=restored.shapes.last().style;
            check(style.end==end&&style.precision==4&&std::abs(style.arrow-3)<1.e-7&&style.text==4.,"dimension style");
        }
        const QByteArray opaque="0\nELLIPSE\n8\n0\n10\n1\n20\n1\n";
        const QByteArray extra="1001\nACAD\n1000\nfixture\n";
        Drawing legacy;
        check(legacy.read("0\nSECTION\n2\nENTITIES\n0\nLINE\n8\n0\n6\nCENTER\n10\n1\n20\n1\n11\n2\n21\n2\n"+
              extra+opaque+"0\nENDSEC\n0\nEOF\n")&&legacy.unhandled==1,"foreign record");
        legacy.shapes.first().points[0]={3,5};
        auto bytes=legacy.write();
        check(bytes.contains(opaque)&&bytes.contains(extra)&&bytes.contains("6\nCENTER\n"),"preserve metadata");
        std::cerr<<"DXF verification passed\n";
        return 0;
    } catch(const std::exception& e) {
        std::cerr<<"DXF verification failed: "<<e.what()<<'\n';
        return 1;
    }
}
}
