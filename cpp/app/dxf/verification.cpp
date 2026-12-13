#include "verification.hpp"
#include "drawing.hpp"
#include "editor.hpp"
#include "../assembly_workspace_window.hpp"

#include <QAction>
#include <QApplication>
#include <QDoubleSpinBox>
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
        const auto capture=qEnvironmentVariable("ZIMA_VERIFY_DXF_CAPTURE");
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
