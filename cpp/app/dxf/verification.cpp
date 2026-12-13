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
        page->fit();
        tool("Line");
        mouse({25,25},{25,25});
        mouse({100,25},{100,25});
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
        ortho->setChecked(true);snaps->setChecked(true);
        tool("Rectangle");click({.1,.1});click({120,80});
        auto rect=read();
        check(rect.shapes.size()==1&&rect.shapes.first().closed&&
            length(rect.shapes.first().points[0])<1.e-7&&length(rect.shapes.first().points[2]-QPointF(120,80))<1.e-7,"rectangle with ortho and origin");
        tool("Line");click({37,.2});click({37.15,79.8});
        auto snapped=read();
        check(snapped.shapes.size()==2&&length(snapped.shapes.last().points[0]-QPointF(37,0))<1.e-7&&
            length(snapped.shapes.last().points[1]-QPointF(37,80))<1.e-7,"snap to segment interiors");
        ortho->setChecked(false);
        tool("Line");click({84,44});click({84.3,.1});
        check(length(read().shapes.last().points[1]-QPointF(84,0))<1.e-7,"perpendicular foot");
        tool("Circle");click({88,59});click({88.4,79.7});
        check(std::abs(read().shapes.last().radius-21)<1.e-7,"tangent circle");
        page->undo();page->undo();page->undo();
        tool("Offset");page->findChild<QDoubleSpinBox*>("dxfOffsetDistance")->setValue(5.);
        click({50,0});click({50,15});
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
        tool("Text");page->findChild<QLineEdit*>("dxfTextValue")->setText("Příčník Ø12");
        point("45;20");check(read().shapes.last().name=="Příčník Ø12","Unicode text");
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

        page->fit();
        tool("Polyline");
        for(auto p:{"20;15","230;15","245;30","245;115","230;130","20;130","5;115","5;30","20;15"})point(p);
        tool("Rectangle");point("72;48");point("@106;49");
        tool("Circle");
        for(auto p:{"31;40","31;105","219;40","219;105"}){point(p);point("9");}
        tool("Dimension");point("5;115");point("245;115");point("245;150");
        tool("Select");mouse({40,40},{40,40});
        auto d=read();
        check(d.shapes.size()==7&&d.current=="CUT"&&d.shapes.last().kind==Kind::Dimension&&
              d.shapes.last().layer=="DIM"&&d.shapes.first().closed,"layers, contour, dimension");
        if(!capture.isEmpty()){
            check(window.grab().save(capture),"capture");
            check(QFile::copy(page->file(),capture+".plate.dxf"),"plate");
        }
        tool("Mirror");point("120;0");point("120;150");
        auto mirror=read();
        check(mirror.shapes.size()==8&&length(mirror.shapes.last().points[0]-QPointF(209,40))<1.e-7,"mirror");
        page->undo();
        mouse({40,40},{40,40});
        tool("Scale");
        page->findChild<QDoubleSpinBox*>("dxfFactor")->setValue(2.);
        point("31;40");
        auto scaled=read();
        check(std::count_if(scaled.shapes.cbegin(),scaled.shapes.cend(),[](const auto& s){
            return s.kind==Kind::Circle&&std::abs(s.radius-18)<1.e-7;
        })==1,"scale");
        page->undo();
        mouse({40,40},{40,40});
        tool("Array");point("0;0");point("40;0");
        auto array=read();
        check(array.shapes.size()==8&&length(array.shapes.last().points[0]-QPointF(71,40))<1.e-7,"array");
        page->undo();
        mouse({40,40},{40,40});
        tool("Insert");
        page->findChild<QLineEdit*>("dxfBlockName")->setText("hole");
        page->findChild<QPushButton*>("dxfMakeBlock")->click();
        point("45;65");
        auto result=read();
        check(result.blocks.contains("hole")&&result.shapes.size()==8&&
              result.expand(result.shapes.last()).size()==1,"create and insert block");
        tool("Arc");point("190;65");point("200;75");point("210;65");
        tool("Spline");point("80;25");point("90;40");point("130;20");point("150;35");key(Qt::Key_Return);
        auto final=read();
        check(final.shapes.size()==10&&final.shapes.last().kind==Kind::Spline&&
              length(final.shapes.last().at(1)-QPointF(150,35))<1.e-7,"arc and spline persistence");
        if(!capture.isEmpty())check(QFile::copy(page->file(),capture+".dxf"),"export fixture");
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
