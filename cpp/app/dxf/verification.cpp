#include "verification.hpp"
#include <numbers>
#include "drawing.hpp"
#include "mechanical_blocks.hpp"
#include "template_blocks.hpp"
#include "text_fields.hpp"
#include <QScrollBar>
#include <QRawFont>
#include "editor.hpp"
#include "../application_settings.hpp"
#include "../assembly_workspace_window.hpp"

#include <QAction>
#include <QApplication>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QHeaderView>
#include <QLineEdit>
#include <QMessageBox>
#include <QMenu>
#include <QSpinBox>
#include <QTableWidget>
#include <QTabWidget>
#include <QTreeWidget>
#include <QThread>
#include <QElapsedTimer>
#include <QWheelEvent>
#include <algorithm>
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
        // Developer-only export to a new directory. Never refresh a user's
        // editable templates on startup or overwrite a previous export.
        if(const auto destination=qEnvironmentVariable("ZIMA_VERIFY_DXF_FORMAT_OUTPUT");!destination.isEmpty()){
            check(!QFileInfo::exists(destination)&&QDir().mkpath(destination),"use a new DXF format directory");
            QFile base(QDir(config.value("Paths/Templates").toString()).filePath("START_2D_mm.dxf"));
            check(base.open(QIODevice::ReadOnly),"read blank DXF");
            const auto bytes=base.readAll().replace("\r\n","\n");
            const auto emitFile=[&](const QString& name,const Block& block){
                Drawing sheet;
                check(sheet.read(bytes)&&sheet.shapes.empty()&&sheet.units==4&&!block.members.empty(),"empty millimetre sheet");
                for(auto s:block.members){
                    if(!s.attributeTag.isEmpty()){
                        s.name="{"+s.attributeTag+"}";
                        s.attributeTag.clear();
                    }
                    s.layer=layerForRole(sheet.layers,s.layer);
                    check(!s.layer.isEmpty(),"missing format layer");
                    sheet.shapes.insert(sheet.next++,s);
                }
                auto result=sheet.write();
                if(!block.base.isNull()){
                    // Store the repeat row's independent insertion origin, in
                    // paper coordinates, using the ordinary DXF header.
                    const auto begin=result.indexOf("$INSBASE");
                    const auto end=result.indexOf("ENDSEC",begin);
                    check(begin>=0&&end>begin,"missing insertion base");
                    for(auto [code,value]:{std::pair{10,block.base.x()},std::pair{20,block.base.y()}}){
                        const auto pos=result.indexOf(QByteArray::number(code)+"\n",begin);
                        check(pos>begin&&pos<end,"insertion axis");
                        const auto first=pos+3;
                        result.replace(first,result.indexOf('\n',first)-first,QByteArray::number(value,'g',17));
                    }
                }
                Drawing saved;
                check(saved.read(result)&&saved.completeModel&&saved.shapes.size()==block.members.size()&&
                    length(saved.insertionBase-block.base)<1.e-9,"DXF format round trip");
                QFile file(QDir(destination).filePath(name+".dxf"));
                check(file.open(QIODevice::WriteOnly|QIODevice::NewOnly)&&file.write(result)==result.size()&&file.flush(),"export DXF format");
            };
            const QDir formats(config.value("Paths/Formats").toString());
            for(const auto& size:QStringList{"A4","A3","A2","A1","A0"})
                emitFile("ZE-FRAME-"+size,convertTemplate(formats.filePath("ZE-DRAWING-FRAME.frmz"),"ze-frame-variant-"+size,false).geometry);
            for(const auto& lang:QStringList{"CS","EN","DE","FR","RU","PL","IT"}){
                const auto block=convertTemplate(formats.filePath("ZE-TITLE-BLOCK.tblz"),"ze-title-block-variant-"+lang,true);
                emitFile("ZE-TITLE-"+lang,block.geometry);
                emitFile("ZE-BOM-"+lang,block.row);
            }
            return 0;
        }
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
        if(const auto tables=qEnvironmentVariable("ZIMA_VERIFY_DXF_SECTIONS");!tables.isEmpty()){
            const auto paths=sectionFiles(tables);
            const auto output=qEnvironmentVariable("ZIMA_VERIFY_DXF_SECTION_OUTPUT");
            QMap<QString,QMap<QString,Block>> families;
            QElapsedTimer time;time.start();
            int bad=0;
            for(const auto& path:paths)try{
                const auto block=sectionBlock(path);
                const auto directory=QFileInfo(path).absolutePath();
                auto& group=families[directory];
                check(!group.contains(sectionName(path)),"duplicate section name");
                group.insert(sectionName(path),block);
                QList<QPointF> endpoints;
                for(const auto& edge:block.members)if(edge.kind!=Kind::Circle)
                    endpoints<<edge.at(0)<<edge.at(1);
                for(const auto& point:endpoints)
                    check(std::count_if(endpoints.cbegin(),endpoints.cend(),[&](QPointF p){
                        return length(point-p)<1.e-6;})==2,"open contour");
            }catch(const std::exception& e){
                if(bad++<6)std::cerr<<QFileInfo(path).fileName().toStdString()<<": "<<e.what()<<'\n';
            }
            std::cerr<<"Section blocks="<<paths.size()<<" rejected="<<bad<<" ms="<<time.elapsed()<<'\n';
            check(!paths.empty()&&!bad,"engineering table profiles");
            // Optional factory authoring pass. Only create new files in a
            // staging directory, never write back into the source library.
            if(!output.isEmpty()){
                QFile base(QDir(config.value("Paths/Templates").toString()).filePath("START_2D_mm.dxf"));
                check(base.open(QIODevice::ReadOnly),"section template");
                const auto source=base.readAll();
                for(auto family=families.cbegin();family!=families.cend();++family){
                    Drawing sheet;
                    check(sheet.read(source)&&sheet.canInsertBlock(),"section template block table");
                    double width=0.,height=0.;
                    QMap<QString,QRectF> bounds;
                    for(auto it=family->cbegin();it!=family->cend();++it){
                        auto& box=bounds[it.key()];
                        for(const auto& member:it->members)box|=member.outline(1.).boundingRect().adjusted(-.01,-.01,.01,.01);
                        width=std::max(width,box.width());height=std::max(height,box.height());
                        sheet.blocks.insert(it.key(),it.value());
                    }
                    const auto textHeight=std::max(3.,std::max(width,height)*.031);
                    width=std::max(width,textHeight*27)+textHeight*4;
                    height+=textHeight*5;
                    const int columns=std::max(1,int(std::ceil(std::sqrt(family->size()*height*1.5/width))));
                    const int rows=(int(family->size())+columns-1)/columns;
                    int i=0;
                    for(auto it=family->cbegin();it!=family->cend();++it,++i){
                        const QPointF center((i%columns-columns+.5)*width,(rows-i/columns-.5)*height);
                        const auto box=bounds.value(it.key());
                        Shape ref{Kind::Block,{center+QPointF(0,textHeight)-box.center()}};
                        ref.name=it.key();ref.layer="01-THICK";ref.radius=ref.span=1.;
                        sheet.shapes.insert(sheet.next++,ref);
                        Shape label{Kind::Text,{center-QPointF(0,height*.5-textHeight)}};
                        label.name=it.key();label.layer="05-TEXT";label.radius=textHeight;
                        sheet.shapes.insert(sheet.next++,label);
                    }
                    const auto bytes=sheet.write();
                    Drawing reload;
                    check(reload.read(bytes)&&!reload.unhandled&&reload.shapes.size()==2*family->size(),"section DXF round trip");
                    for(auto it=family->cbegin();it!=family->cend();++it){
                        const auto def=reload.blocks.constFind(it.key());
                        check(def!=reload.blocks.cend()&&def->complete&&def->members.size()==it->members.size(),"section definition");
                        for(int j=0;j<it->members.size();++j){
                            const auto& a=it->members[j];const auto& b=def->members[j];
                            check(a.kind==b.kind,"section curve type");
                            for(double t:{0.,.25,.5,.75,1.})check(length(a.at(t)-b.at(t))<1.e-7,"section curve points");
                        }
                    }
                    const auto relative=QDir(tables).relativeFilePath(family.key());
                    check(!relative.startsWith("..")&&QDir(output).mkpath(relative),"section staging path");
                    QFile out(QDir(output).filePath(relative+"/"+family->firstKey().section('-',0,0)+"-sections.dxf"));
                    check(out.open(QIODevice::WriteOnly|QIODevice::NewOnly)&&out.write(bytes)==bytes.size(),"section staging file");
                }
            }
            return 0;
        }
        if(const auto fixture=qEnvironmentVariable("ZIMA_VERIFY_DXF_FILE");!fixture.isEmpty()){
            const auto source=directory.filePath(QFileInfo(fixture).fileName());
            check(QFile::copy(fixture,source),"Copy DXF fixture");
            const auto loadFixture=[&]{
                Drawing d;QFile f(source);
                check(f.open(QIODevice::ReadOnly)&&d.read(f.readAll())&&!d.shapes.isEmpty(),"Read sample");
                return d;
            };
            const auto before=loadFixture();
            QElapsedTimer timer;timer.start();
            check(window.open_document_path(source),"Open sample DXF");flush();
            auto* page=dynamic_cast<DxfEditor*>(window.findChild<QWidget*>("dxfEditor"));
            check(page&&page->isVisible()&&!page->dirty(),"Sample editor");
            page->fit();flush();
            const auto image=page->grab();
            std::cerr<<"Sample shapes="<<before.shapes.size()<<" layers="<<before.layers.size()
                     <<" dimension pictures="<<before.dimensionPictures.size()<<" unhandled="<<before.unhandled<<" open, fit and paint ms="<<timer.elapsed()<<'\n';
            if(const auto capture=qEnvironmentVariable("ZIMA_VERIFY_DXF_CAPTURE");!capture.isEmpty())
                check(image.save(capture+".png"),"Capture sample");
            auto* canvas=page->findChild<QWidget*>("dxfCanvas");check(canvas,"Sample canvas");
            const auto capture=qEnvironmentVariable("ZIMA_VERIFY_DXF_CAPTURE");
            const auto center=QPointF(canvas->rect().center());
            struct PaintCount final:QObject{
                int count{};
                bool eventFilter(QObject*,QEvent* e)override{count+=e->type()==QEvent::Paint;return false;}
            } paints;
            canvas->installEventFilter(&paints);
            const auto motion=[&](const char* name,auto event){
                constexpr int n=24;
                flush();paints.count=0;
                QList<qint64> times;
                for(int i=0;i<n;++i){
                    timer.restart();event(i);
                    QCoreApplication::sendPostedEvents(nullptr,QEvent::UpdateRequest);
                    times.append(timer.nsecsElapsed());
                }
                std::sort(times.begin(),times.end());
                std::cerr<<name<<" frames="<<paints.count<<" median ms="<<times[n/2]*1.e-6<<" p95 ms="<<times[n-2]*1.e-6<<'\n';
                check(paints.count>=n,"Missing sample frames");
                if(!capture.isEmpty())check(canvas->grab().save(capture+"-"+name+".png"),"Sample capture");
            };
            const auto sendMouse=[&](QEvent::Type type,QPointF p,Qt::MouseButtons buttons){
                QMouseEvent event(type,p,canvas->mapToGlobal(p),type==QEvent::MouseMove?Qt::NoButton:Qt::MiddleButton,buttons,Qt::NoModifier);
                application.sendEvent(canvas,&event);
            };
            sendMouse(QEvent::MouseButtonPress,center,Qt::MiddleButton);
            motion("pan",[&](int i){sendMouse(QEvent::MouseMove,center+QPointF(i*3,i),Qt::MiddleButton);});
            sendMouse(QEvent::MouseButtonRelease,center+QPointF(69,23),Qt::NoButton);
            motion("zoom",[&](int i){
                QWheelEvent wheel(center,canvas->mapToGlobal(center),{},QPoint(0,(i%12<6?120:-120)),
                    Qt::NoButton,Qt::NoModifier,Qt::NoScrollPhase,false);
                application.sendEvent(canvas,&wheel);
            });
            page->fit();flush();
            for(const auto name:{"Measure","Dimension","Trim","Split","Delete","Fillet","Extend"}){
                auto* action=page->findChild<QToolButton*>("dxf"+QString::fromLatin1(name));
                check(action&&action->isEnabled(),"Sample command");
                timer.restart();action->click();flush();
                std::cerr<<name<<" open ms="<<timer.elapsed()<<'\n';
                motion(name,[&](int i){
                    sendMouse(QEvent::MouseMove,center+QPointF((i-12)*12,(i%5)*8),Qt::NoButton);
                });
                page->findChild<QToolButton*>("dxfSelect")->click();flush();
                check(!page->dirty(),"Sample inspection changed document");
            }
            const auto unedited=canvas->grab().toImage();
            auto* draw=page->findChild<QToolButton*>("dxfLine");
            auto* input=page->findChild<QLineEdit*>("dxfCoordinates");
            check(draw&&input,"Sample edit controls");draw->click();flush();
            for(auto p:{"12;12","32;24"}){
                input->setText(p);QMetaObject::invokeMethod(input,"returnPressed");
                check(input->text().isEmpty(),"Sample coordinate");
                if(p==QStringLiteral("12;12"))motion("draw",[&](int i){
                    sendMouse(QEvent::MouseMove,center+QPointF((i-12)*12,(i%5)*8),Qt::NoButton);
                });
            }
            auto* panel=window.findChild<QDialog*>("dxfLineDialog");check(panel,"Sample line dialog");
            timer.restart();panel->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            std::cerr<<"Line commit ms="<<timer.elapsed()<<'\n';
            check(page->dirty()&&page->canUndo(),"Sample edit");
            page->undo();check(!page->dirty()&&page->canRedo(),"Sample undo");
            flush();
            check(canvas->grab().toImage()==unedited,"Sample undo changed drawing presentation");
            page->redo();timer.restart();
            check(page->dirty()&&page->save(),"Sample save");
            const auto after=loadFixture();
            check(after.shapes.size()==before.shapes.size()+1&&after.unhandled==before.unhandled&&
                after.shapes.last().kind==Kind::Line&&after.shapes.last().points==QList<QPointF>{{12,12},{32,24}},
                "Sample round trip");
            check(after.dimensionPictures==before.dimensionPictures,"Sample dimension references changed");
            for(const auto& picture:before.dimensionPictures){
                const auto parts=before.expand(picture);
                check(!parts.empty()&&parts==after.expand(picture),"Sample dimension picture changed");
                for(const auto& part:parts)if(part.kind==Kind::Text)
                    std::cerr<<"Dimension label "<<part.name.toStdString()<<'\n';
            }
            for(auto it=before.shapes.cbegin();it!=before.shapes.cend();++it)
                check(after.shapes.contains(it.key())&&*it==*after.shapes.constFind(it.key()),"Sample geometry changed");
            std::cerr<<"Sample edit, undo, redo passed. Save and reread ms="<<timer.elapsed()<<'\n';
            return 0;
        }
        if(const auto fixture=qEnvironmentVariable("ZIMA_VERIFY_DWG_FILE");!fixture.isEmpty()){
            const auto base=directory.filePath(QString::fromUtf8("Žluťoučký výkres.1"));
            const auto source=base+".DWG";
            check(QFile::copy(fixture,source),"Copy DWG fixture");
            QFile sibling(base+".dxf");
            check(sibling.open(QIODevice::WriteOnly)&&sibling.write("keep")==4,"Existing DXF");
            sibling.close();
            check(window.open_document_path(source),"Open DWG");
            flush();
            auto* page=dynamic_cast<DxfEditor*>(window.findChild<QWidget*>("dxfEditor"));
            check(page&&page->dirty()&&page->isVisible()&&page->file()==base+"-1.dxf"&&
                  !QFileInfo::exists(page->file()),"DWG must open as a new, unsaved DXF");
            check(window.open_document_path(source)&&window.findChildren<QWidget*>("dxfEditor").size()==1,
                  "Duplicate DWG editor");
            check(page->save()&&!page->dirty(),"Save converted DWG");
            QFile saved(page->file()),input(source),original(fixture);
            Drawing verified;
            check(saved.open(QIODevice::ReadOnly)&&verified.read(saved.readAll())&&!verified.shapes.isEmpty(),
                  "Reopen converted DXF");
            check(sibling.open(QIODevice::ReadOnly)&&sibling.readAll()=="keep"&&
                  input.open(QIODevice::ReadOnly)&&original.open(QIODevice::ReadOnly)&&input.readAll()==original.readAll(),
                  "DWG or sibling DXF modified");
            std::cerr<<"DWG shapes="<<verified.shapes.size()<<" layers="<<verified.layers.size()
                     <<" unhandled="<<verified.unhandled<<'\n';
            return 0;
        }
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
        const auto mouse=[&](QPointF a,QPointF b,int flips=0,bool escape=false){
            const auto zoom=.85*std::min(canvas->width()/300.,canvas->height()/200.);
            const auto screen=[&](QPointF p){
                return QPointF(canvas->width()*.5,canvas->height()*.5)+QPointF(p.x()-125,80-p.y())*zoom;
            };
            for(auto type:{QEvent::MouseButtonPress,QEvent::MouseMove,QEvent::MouseButtonRelease}){
                const auto p=screen(type==QEvent::MouseButtonPress?a:b);
                if(type==QEvent::MouseButtonRelease){
                    for(int i=0;i<flips;++i)for(auto button:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}){
                        QMouseEvent right(button,p,canvas->mapToGlobal(p),Qt::RightButton,
                            button==QEvent::MouseButtonPress?Qt::LeftButton|Qt::RightButton:Qt::LeftButton,Qt::NoModifier);
                        application.sendEvent(canvas,&right);
                    }
                    if(escape)key(Qt::Key_Escape);
                }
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
        check(!page->dirty(),"delete preview must stay private");
        confirmTool("Delete");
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
        const auto rightClick=[&](QPointF p,QEvent::Type type=QEvent::MouseButtonPress){
            const auto zoom=.85*std::min(canvas->width()/300.,canvas->height()/200.);
            const QPointF at=QPointF(canvas->width()*.5,canvas->height()*.5)+QPointF(p.x()-125,80-p.y())*zoom;
            QMouseEvent event(type,at,canvas->mapToGlobal(at),
                Qt::RightButton,Qt::RightButton,Qt::NoModifier);
            application.sendEvent(canvas,&event);flush();
        };
        const auto contextAction=[&](QPointF p,QString name){
            rightClick(p);
            auto* menu=canvas->findChild<QMenu*>("dxfEntityMenu");check(menu,"context menu");
            auto* action=menu->findChild<QAction*>("dxf"+name);check(action,"missing context action");
            menu->close();action->trigger();flush();
        };
        const auto openProperties=[&](QPointF p,QString name="dxfDimensionDialog"){
            const auto zoom=.85*std::min(canvas->width()/300.,canvas->height()/200.);
            const QPointF at=QPointF(canvas->width()*.5,canvas->height()*.5)+QPointF(p.x()-125,80-p.y())*zoom;
            QMouseEvent event(QEvent::MouseButtonDblClick,at,canvas->mapToGlobal(at),
                Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
            application.sendEvent(canvas,&event);flush();
            auto* dialog=window.findChild<QDialog*>(name);
            check(dialog,"entity properties");return dialog;
        };
        const auto accept=[&](QDialog* dialog){
            check(dialog,"properties");
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        };
        // Two partly coincident lines. Preview, cycle, cancel, then confirm the lower one.
        for(auto end:{"95;30","120;30"}){
            tool("Line");point("10;30");point(end);confirmTool("Line");
        }
        tool("Select");
        auto* layerButton=page->findChild<QToolButton*>("dxfLayers");
        const auto activeLayer=read().current;
        click({110,30});
        QMetaObject::invokeMethod(layerButton->menu(),"aboutToShow");
        auto* thin=layerButton->menu()->findChild<QPushButton*>("dxfLayer_02-THIN");check(thin,"thin layer");
        thin->click();key(Qt::Key_Escape);flush();
        check(read().current==activeLayer&&layerButton->text()==activeLayer&&activeLayer!="02-THIN","selection independent of current layer");
        auto* status=page->findChild<QLabel*>("dxfStatus");
        for(const auto& toggle:{"dxfVisible_02-THIN","dxfLocked_02-THIN"}){
            QMetaObject::invokeMethod(layerButton->menu(),"aboutToShow");
            auto* control=layerButton->menu()->findChild<QCheckBox*>(toggle);check(control,"layer control");
            control->click();flush();rightClick({40,30});
            auto* context=canvas->findChild<QMenu*>("dxfEntityMenu");
            check(context&&layerButton->text()==activeLayer,"ignore locked or hidden overlap");
            context->close();flush();page->undo();key(Qt::Key_Escape);flush();
        }
        const auto unchanged=canvas->grab().toImage();
        rightClick({40,30});
        check(layerButton->text()=="02-THIN"&&status&&status->text().startsWith("1/2")&&!canvas->findChild<QMenu*>("dxfEntityMenu")&&
            canvas->grab().toImage()!=unchanged&&!page->dirty(),"first overlap preview");
        rightClick({40,30},QEvent::MouseButtonDblClick);
        check(layerButton->text()==activeLayer&&status->text().startsWith("2/2"),"rapid right-click cycle");
        rightClick({40,30});check(status->text().startsWith("1/2"),"overlap wrap");
        key(Qt::Key_Escape);flush();
        check(canvas->grab().toImage()==unchanged&&!page->dirty(),"cancel overlap");
        click({40,30});check(layerButton->text()=="02-THIN","selected layer");
        mouse({0,0},{145,50});check(layerButton->text()==QWidget::tr("Multiple layers"),"mixed layers");
        click({160,50});check(layerButton->text()==activeLayer,"restore drawing layer");
        rightClick({40,30});rightClick({40,30});click({40,30});
        check(!page->dirty()&&layerButton->text()==activeLayer,"confirm without editing");
        if(!capture.isEmpty())check(window.grab().save(capture+".overlap.png"),"overlap capture");
        contextAction({40,30},"DeleteContext");confirmTool("Delete");
        auto remaining=read();
        check(remaining.shapes.size()==1&&remaining.shapes.first().points.last()==QPointF(120,30),"context on lower entity");
        page->undo();page->undo();page->undo();page->undo();
        const auto settings=read();check(settings.shapes.empty(),"remove overlap fixture");
        check(settings.layers.value("01-THICK").weight==50&&settings.layers.value("02-THIN").weight==25&&
            settings.layers.value("07-HEAVY").weight==70&&settings.layers.value("08-CONSTRUCTION").weight==13&&
            settings.dashPatterns.value("DASHED")==QList<double>{2.,1.}&&settings.dashPatterns.value("CENTER")==QList<double>{4.,.75,.5,.75}&&
            settings.layers.value("04-HIDDEN").lineType=="DASHED"&&settings.layers.value("03-CENTER").lineType=="CENTER","layer pens");
        auto* menu=page->findChild<QToolButton*>("dxfLayers")->menu();
        QMetaObject::invokeMethod(menu,"aboutToShow");
        auto* weight=menu->findChild<QComboBox*>("dxfWeight_01-THICK");
        check(weight&&weight->isEnabled()&&weight->currentData()==50,"pen width control");
        weight->setCurrentIndex(weight->findData(35));
        QMetaObject::invokeMethod(weight,"activated",Q_ARG(int,weight->currentIndex()));
        check(read().layers.value("01-THICK").weight==35,"save layer pen");
        page->undo();check(read().layers.value("01-THICK").weight==50,"undo layer pen");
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
        tool("Line");point("10;20");point("40;60");confirmTool("Line");
        contextAction({37,56},"Properties");
        auto* lineEdit=window.findChild<QDialog*>("dxfLineDialog");
        check(lineEdit,"line properties");lineEdit->findChild<QDoubleSpinBox*>("dxfLength")->setValue(25.);
        accept(lineEdit);check(length(read().shapes.first().points[1]-QPointF(25,40))<1.e-6,"edit line length");
        page->undo();
        tool("Align");click({37,56});
        auto* anchor=window.findChild<QComboBox*>("dxfAlignAnchor");
        check(anchor&&anchor->currentIndex()==2,"preserve near end");
        confirmTool("Align");
        check(read().shapes.last().points==QList<QPointF>{{-10,60},{40,60}},"align horizontal");
        page->undo();tool("Align");click({13,24});
        window.findChild<QComboBox*>("dxfAlignAnchor")->setCurrentIndex(1);
        window.findChild<QComboBox*>("dxfAlignDirection")->setCurrentIndex(1);
        confirmTool("Align");
        check(read().shapes.last().points==QList<QPointF>{{25,15},{25,65}},"align vertical midpoint");
        page->undo();page->undo();
        {
            tool("Line");point("30;30");point("130;30");confirmTool("Line");
            tool("Line");point("30;130");point("30;30");confirmTool("Line");
            const auto before=read();
            check(before.shapes.size()==2,"corner sources");
            tool("Measure");click({130,30});click({30,130});
            auto* measuring=window.findChild<QDialog*>("dxfMeasureDialog");
            check(measuring&&!page->findChild<QWidget*>("dxfCommands")->findChild<QToolButton*>("dxfMeasure")&&
                  measuring->findChild<QTableWidget*>("dxfCommandReferences")->rowCount()==2,"measurement above view with two references");
            const auto report=measuring->findChild<QLabel*>("dxfMeasurementResult")->text();
            check(!page->dirty()&&report.contains("141")&&report.contains("ΔX -100")&&report.contains("ΔY 100")&&
                  report.contains("135"),"non-mutating signed two-point measurement with Ortho");
            measuring->findChild<QDoubleSpinBox*>("dxfEndX")->setValue(130.);
            check(measuring->findChild<QLabel*>("dxfMeasurementResult")->text().contains("90")&&!page->dirty(),"edit measured coordinates");
            click({130,30});click({30,130});confirmTool("Measure");
            check(!page->dirty()&&read().shapes.size()==2,"closing measurement keeps drawing intact");
            for(bool round:{true,false}){
                tool(round?"Fillet":"Chamfer");
                auto* size=window.findChild<QDoubleSpinBox*>("dxfCornerSize");
                check(size&&!size->isHidden(),"corner control");
                size->setValue(120);
                click({70,30});click({30,80});
                check(!page->dirty(),"oversize corner changed geometry");
                size->setValue(10);confirmTool(round?"Fillet":"Chamfer");
                auto result=read().shapes.values();
                check(result.size()==3&&result[0].points.first()==QPointF(40,30)&&
                      result[1].points.last()==QPointF(30,40),"trim both segments");
                const auto& join=result.last();
                if(round)check(join.kind==Kind::Arc&&join.points[0]==QPointF(40,40)&&
                    std::abs(join.radius-10)<1.e-9&&std::abs(join.span-90)<1.e-9&&
                    length(join.at(0)-QPointF(30,40))<1.e-8&&length(join.at(1)-QPointF(40,30))<1.e-8,"fillet tangencies");
                else check(join.kind==Kind::Line&&join.points==QList<QPointF>{{40,30},{30,40}},"equal chamfer");
                page->undo();check(read().shapes.size()==2,"corner in one undo");
                page->redo();check(read().shapes.size()==3,"corner redo");page->undo();read();
            }
            tool("Dimension");click({70,30});click({30,80});rightClick({70,70});click({70,70});
            const auto angle=read().shapes.last();
            check(angle.kind==Kind::Dimension&&angle.dimensionKind==DimKind::Angular&&angle.arrowFlips==3&&
                  std::abs(dimensionValue(angle)-90)<1.e-9&&dimensionParts(angle).last().name.contains("°"),"two-line angular dimension and right click");
            const auto reflectedAngle=angle.moved(reflected({0,0},{1,0}));
            check(reflectedAngle.points.first()==QPointF(30,-130)&&
                  length(reflectedAngle.grips()[1]-QPointF(70,-70))<1.e-7,"angular reflection");
            const Shape horizontal{Kind::Line,{{0,0},{80,0}}},diagonal{Kind::Line,{{80,80},{0,0}}};
            for(bool swap:{false,true}){
                const auto& a=swap?diagonal:horizontal;
                const auto& b=swap?horizontal:diagonal;
                const auto acute=angularDimension(a,b,{10,5}),obtuse=angularDimension(a,b,{-10,5});
                check(acute&&obtuse&&std::abs(dimensionValue(*acute)-45)<1.e-9&&
                      std::abs(dimensionValue(*obtuse)-135)<1.e-9,"angular placement sector independent of order");
                const auto corner=makeCorner(a,a.at(.5),b,b.at(.5),5,true);
                check(corner&&std::abs(corner->join.span-135)<1.e-8&&
                    std::abs(corner->join.points[0].y()-5)<1.e-8&&
                    std::abs(corner->join.points[0].x()-5*(1+std::sqrt(2.)))<1.e-8,"oblique fillet center");
            }
            check(!angularDimension(horizontal,horizontal,{0,10})&&
                  !makeCorner(horizontal,{30,0},horizontal,{50,0},3,false),"coincident inputs");
            page->undo();page->undo();page->undo();
            for(bool circle:{true,false}){
                if(circle){tool("Circle");point("100;70");point("140;70");confirmTool("Circle");}
                else{tool("Arc");point("100;70");point("140;70");point("40;70");confirmTool("Arc");}
                if(!circle){
                    const auto savedArc=read();
                    auto* arcEdit=openProperties({100,110},"dxfArcDialog");
                    check(!page->dirty(),"opening an arc changed the document");
                    accept(arcEdit);check(!page->dirty()&&read().shapes==savedArc.shapes,"unchanged arc");
                    arcEdit=openProperties({100,110},"dxfArcDialog");
                    arcEdit->findChild<QDoubleSpinBox*>("dxfLength")->setValue(25.);
                    arcEdit->findChild<QDoubleSpinBox*>("dxfAngle")->setValue(30.);
                    accept(arcEdit);
                    const auto revisedArc=read().shapes.last();
                    check(std::abs(revisedArc.radius-25.)<1.e-7&&std::abs(revisedArc.start-30.)<1.e-7&&
                        std::abs(revisedArc.span-180.)<1.e-7,"arc edit radius and angle");
                    page->undo();
                }
                tool("Measure");click({100,110});
                const auto curveReport=window.findChild<QDialog*>("dxfMeasureDialog")->findChild<QLabel*>("dxfMeasurementResult")->text();
                check(curveReport.contains("40")&&curveReport.contains("80")&&
                      curveReport.contains(circle?"251":"125"),"curve inspection");
                tool("Dimension");click({100,110});rightClick({100,135});click({100,135});
                const auto d=read().shapes.last();
                check(d.kind==Kind::Dimension&&d.dimensionKind==(circle?DimKind::Diameter:DimKind::Radius)&&
                      d.arrowFlips==(circle?3u:2u)&&std::abs(dimensionValue(d)-(circle?80:40))<1.e-8&&
                      dimensionParts(d).last().name.startsWith(circle?"⌀":"R"),"round dimension label, value and arrow state");
                tool("Select");
                click(d.points[0]+(d.points[1]-d.points[0])*.65);
                mouse(d.points[1],{130,110},1);
                const auto turned=read().shapes.last();
                check(turned.arrowFlips==0,"right click while dragging round dimension grip");
                check(length(turned.points[1]-QPointF(124,102))<1.e-7&&
                      length(turned.points[0]-(circle?QPointF(76,38):QPointF(100,70)))<1.e-7&&
                      std::abs(turned.textShift-d.textShift)<1.e-7&&
                      std::abs(dimensionValue(turned)-dimensionValue(d))<1.e-7,"radial arrow grip");
                mouse(turned.points[circle?0:1],circle?QPointF(40,70):QPointF(150,45));
                const auto opposite=read().shapes.last();
                check(length(opposite.points[1]-QPointF(140,70))<1.e-7&&
                      length(opposite.points[0]-(circle?QPointF(60,70):QPointF(100,70)))<1.e-7&&
                      opposite.arrowFlips==turned.arrowFlips,"other diameter end or arc limit");
                page->undo();check(read().shapes.last()==turned,"undo dimension rotation");
                page->redo();check(read().shapes.last()==opposite,"redo dimension rotation");
                page->undo();page->undo();page->undo();page->undo();
            }
            tool("Dimension");point("30;30");point("130;30");rightClick({75,55});click({75,55});
            check(read().shapes.last().arrowFlips==3,"linear arrow flip while placing");
            page->undo();check(read().shapes.isEmpty(),"drawing restored after dimensions");
        }
        tool("Line");point("105;10");point("105;95");confirmTool("Line");
        for(auto y:{"20","40"}){
            tool("Line");point(QString("15;")+y);point(QString("65;")+y);confirmTool("Line");
        }
        tool("Extend");click({105,55});click({62,20});click({62,40});confirmTool("Extend");
        Shape quarter{Kind::Arc,{{0,0}}};quarter.radius=10;quarter.span=90;
        const auto more=extendTo(quarter,{0,10},{Shape{Kind::Line,{{-10,15},{-10,-15}}}});
        check(more&&std::abs(more->span-180.)<1.e-7,"arc extends to tangent boundary");
        Shape poly{Kind::Polyline,{{0,0},{0,10},{10,10}}};
        Shape circleEdge{Kind::Circle,{{30,10}}};circleEdge.radius=5;
        auto longer=extendTo(poly,{10,10},{circleEdge});
        check(longer&&longer->points.last()==QPointF(25,10)&&longer->points[1]==QPointF(0,10),"nearest polyline extension");
        auto extended=read().shapes.values();
        check(extended[1].points.last()==QPointF(105,20)&&extended[2].points.last()==QPointF(105,40),"shared extend boundary");
        for(int i=0;i<4;++i)page->undo();
        tool("Line");point("60;5");point("60;90");confirmTool("Line");
        for(auto y:{"20","40"}){
            tool("Line");point(QString("15;")+y);point(QString("95;")+y);confirmTool("Line");
        }
        const auto uncut=read();
        {
            auto* splitButton=page->findChild<QToolButton*>("dxfSplit");
            check(splitButton&&!splitButton->icon().isNull(),"split icon");
            tool("Split");click({25,20});click({60,20});key(Qt::Key_Escape);flush();
            check(!page->dirty()&&read().shapes==uncut.shapes,"split cancel");
            point("SPLIT");click({25,20});
            auto* splitDialog=window.findChild<QDialog*>("dxfSplitDialog");
            check(splitDialog,"split dialog");
            auto* refs=splitDialog->findChild<QTableWidget*>();
            check(refs&&refs->rowCount()==2,"split reference inputs");
            auto armed=[&](int i){return static_cast<ui::ReferenceCellItem*>(refs->item(i,3))->is_active_input();};
            check(armed(1),"split point follows geometry");
            click({15,20});check(armed(1)&&!page->dirty(),"split endpoint rejected");
            click({60,40});check(armed(1),"split rejects off-curve hit");
            click({60,20});check(!armed(1),"split intersection pick");
            refs->cellWidget(1,1)->findChild<QPushButton*>()->click();
            check(armed(1),"replace split point");
            refs->cellWidget(0,1)->findChild<QPushButton*>()->click();
            check(armed(0),"replace split geometry");
            click({25,40});point("63;40");
            if(!capture.isEmpty())check(splitDialog->grab().save(capture+".split.png"),"capture split");
            confirmTool("Split");
            const auto halves=read().shapes.values();
            check(halves.size()==4&&halves[2].points==QList<QPointF>{{15,40},{63,40}}&&
                halves[3].points==QList<QPointF>{{63,40},{95,40}}&&halves[3].layer==halves[2].layer,"split and reopen");
            page->undo();check(read().shapes==uncut.shapes,"undo both pieces");
            page->redo();check(read().shapes.values()==halves,"redo both pieces");page->undo();
            tool("Split");click({25,20});click({60,20});confirmTool("Split");
            const auto crossing=read().shapes.values();
            check(crossing.size()==4&&length(crossing[1].points.last()-QPointF(60,20))<1.e-7&&
                crossing.last().points.first()==crossing[1].points.last(),"split snapped crossing");
            page->undo();
            check(read().shapes==uncut.shapes,"restore trim fixture after split");
        }
        tool("Trim");click({25,20});key(Qt::Key_Escape);
        check(!page->dirty()&&read().shapes==uncut.shapes,"cancel trim");
        tool("Trim");mouse({25,8},{25,60});confirmTool("Trim");
        auto trimmed=read().shapes.values();
        check(trimmed.size()==3&&trimmed[1].points.first()==QPointF(60,20)&&trimmed[2].points.first()==QPointF(60,40),"trim stroke crosses two pieces");
        page->undo();check(read().shapes==uncut.shapes,"undo trim gesture");
        tool("Trim");click({60,12});confirmTool("Trim");
        auto continuous=read().shapes.values();
        check(continuous.size()==3&&continuous.first().points==QList<QPointF>{{60,20},{60,90}},"retain uncut line across intersections");
        page->undo();
        const auto boundaryField=[&]{
            auto* dialog=window.findChild<QDialog*>("dxfTrimDialog");
            auto* fields=dialog?dialog->findChild<QTableWidget*>("dxfCommandReferences"):nullptr;
            check(fields&&fields->rowCount()==2,"optional trim boundary");
            fields->cellClicked(1,3);
            return fields;
        };
        tool("Trim");
        auto* trimFields=boundaryField();
        click({30,40});
        check(static_cast<ui::ReferenceCellItem*>(trimFields->item(0,3))->is_active_input(),"resume trimming after picking boundary");
        click({60,12});confirmTool("Trim");
        const auto toBoundary=read().shapes.values();
        check(toBoundary.size()==3&&toBoundary.first().points==QList<QPointF>{{60,40},{60,90}}&&
              toBoundary[1]==uncut.shapes.values()[1]&&toBoundary[2]==uncut.shapes.values()[2],
              "trim past intermediate geometry to selected boundary");
        page->undo();page->redo();check(read().shapes.values()==toBoundary,"redo boundary trim");page->undo();
        tool("Trim");click({60,12});boundaryField();click({30,20});boundaryField();click({30,40});
        confirmTool("Trim");check(read().shapes.values()==toBoundary,"replace trim boundary after a pick");page->undo();
        tool("Trim");trimFields=boundaryField();click({30,40});
        auto* clearBoundary=trimFields->cellWidget(1,1)->findChild<QPushButton*>();
        check(clearBoundary,"trim boundary clear");clearBoundary->click();click({60,12});confirmTool("Trim");
        check(read().shapes.values()==continuous,"clear boundary restores adjacent intersections");page->undo();
        tool("Trim");boundaryField();click({60,75});mouse({25,8},{25,60});confirmTool("Trim");
        check(read().shapes.values()==trimmed,"sweep with explicit boundary");page->undo();
        for(int i=0;i<3;++i)page->undo();
        {
            Shape weighted{Kind::Spline,{{10,0},{10,10},{0,10}}};
            weighted.degree=2;weighted.weights={1.,std::sqrt(.5),1.};
            const auto division=[&](const Shape& s,QPointF a,QPointF b){
                auto p=splitPick(s,a,1.e-6),q=splitPick(s,b,1.e-6);
                check(p&&q,"split pick on analytic curve");
                auto result=splitCurve(s,*p,*q);
                check(result.has_value(),"split native intervals");
                return *result;
            };
            const auto rational=division(weighted,weighted.at(.2),weighted.at(.6));
            for(int i=0;i<=10;++i){
                check(length(rational.first.at(i*.1)-weighted.at(.06*i))<1.e-7&&
                    length(rational.second.at(i*.1)-weighted.at(.6+.04*i))<1.e-7,"split weighted spline without refit");
            }
            Shape ellipse{Kind::Ellipse,{{1,2},{13,11}}};ellipse.radius=4;ellipse.span=360;
            Shape disk{Kind::Circle,{{3,7}}};disk.radius=2;
            for(const auto& oval:{disk,ellipse}){
                const auto pair=division(oval,oval.at(.83),oval.at(.23));
                check(std::abs(pair.first.span-144.)<1.e-7&&std::abs(pair.second.span-216.)<1.e-7&&
                    length(pair.first.at(1)-pair.second.at(0))<1.e-7&&length(pair.first.at(0)-pair.second.at(1))<1.e-7,"split wrapped loop");
                const auto arcPair=division(pair.first,pair.first.at(.2),pair.first.at(.7));
                check(length(arcPair.first.at(1)-pair.first.at(.7))<1.e-7,"split partial arc");
            }
            for(double bulge:{-.8,.8}){
                Shape poly{Kind::Polyline,{{0,0},{10,0},{20,0},{20,10}}};poly.bulges={0.,bulge,0.,0.};
                const auto middle=primitives(poly)[1].at(.5);
                const auto halves=division(poly,{2,0},middle);
                check(halves.first.points.size()==3&&halves.second.points.size()==3&&
                    length(halves.first.points.back()-middle)<1.e-7&&
                    std::abs(halves.second.bulges[0]-std::tan(.5*std::atan(bulge)))<1.e-9,"split signed polyline bulge");
                poly.closed=true;
                const auto sides=division(poly,{20,5},{10,0});
                check(!sides.first.closed&&!sides.second.closed&&sides.first.points.size()==4&&
                    sides.second.bulges.first()==bulge,"split closed polyline at vertex");
            }
            Shape arc{Kind::Arc,{{10,0}}};arc.span=150;arc.radius=10;
            const auto contacts=intersections(weighted,arc);
            check(contacts.size()==1&&length(contacts.first()-QPointF(5,std::sqrt(75.)))<1.e-7,"rational spline against bounded arc");
            arc.span=60;check(intersections(arc,weighted).empty(),"respect arc limits");
            const auto section=trimInterval(weighted,.13,.81);
            for(int i=0;i<=24;++i)
                check(length(section.at(i/24.)-weighted.at(.13+.68*i/24.))<1.e-8,"exact rational subcurve");
            Shape cutter{Kind::Spline,{{5,-10},{5,10},{5,15}}};cutter.degree=2;
            check(intersections(weighted,cutter).size()==1&&
                  length(intersections(cutter,weighted).first()-contacts.first())<1.e-7,"spline against spline");
        }
        {
            const auto prior=read().shapes.values();
            const auto confirmEquation=[&](QDialogButtonBox::StandardButton button) {
                tool("Equation");
                auto* dialog=window.findChild<QDialog*>("equationCurveDialog");
                check(dialog&&dialog->isVisible(),"Equation command did not open");
                dialog->findChild<QDialogButtonBox*>()->button(button)->click();flush();
            };
            confirmEquation(QDialogButtonBox::Cancel);
            check(read().shapes.values()==prior,"Equation cancel changed DXF");
            confirmEquation(QDialogButtonBox::Ok);
            const auto after=read().shapes.values();
            check(after.size()==prior.size()+1&&after.last().kind==Kind::Spline,"DXF equation is not a spline");
            for(int i=0;i<=509;++i) {
                const double u=i/509.,t=2.*std::numbers::pi*u;
                const auto exact=QPointF(105.*cos(t)+15.*cos(3*t),105.*sin(t)+15.*sin(3*t));
                check(length(after.last().at(u)-exact)<1.e-7,"Saved DXF equation spline lost accuracy");
            }
            page->undo();check(read().shapes.values()==prior,"Equation undo");
            page->redo();check(read().shapes.values()==after,"Equation redo");page->undo();
        }
        for(const auto* command:{"Spline","Interpolation"}){
            tool(command);point("20;20");point("60;60");point("100;60");point("140;20");key(Qt::Key_Return);
            for(const auto* x:{"50","110"}){
                tool("Line");point(QString(x)+";10");point(QString(x)+";90");confirmTool("Line");
            }
            const auto all=read().shapes.values();
            const auto& original=all.first();
            const auto stops=trimParameters(original,{all[1],all[2]});
            check(stops.size()==4&&std::abs(original.at(stops[1]).x()-50)<1.e-7&&
                  std::abs(original.at(stops[2]).x()-110)<1.e-7,"spline trim parameters");
            tool("Trim");click(original.at(.5));key(Qt::Key_Escape);flush();
            check(read().shapes.values()==all,"cancel spline trim");
            tool("Trim");click(original.at(.5));confirmTool("Trim");
            const auto pieces=read().shapes.values();
            check(pieces.size()==4&&pieces.first().kind==Kind::Spline&&pieces.last().kind==Kind::Spline&&
                  pieces.first().fitPoints.empty()&&pieces.last().fitPoints.empty(),"two editable spline pieces");
            for(int i=0;i<=24;++i){
                const auto t=i/24.;
                check(length(pieces.first().at(t)-original.at(t*stops[1]))<1.e-7&&
                      length(pieces.last().at(t)-original.at(stops[2]+t*(1.-stops[2])))<1.e-7,"retained spline equations after save");
            }
            page->undo();check(read().shapes.values()==all,"undo restores original spline");
            page->redo();check(read().shapes.values()==pieces,"redo both spline pieces");page->undo();
            tool("Trim");boundaryField();click(original.at(.5));click({50,16});confirmTool("Trim");
            check(length(read().shapes.values()[1].points.first()-original.at(stops[1]))<1.e-7,"spline as explicit boundary");
            for(int i=0;i<4;++i)page->undo();
        }
        {
            tool("Line");point("25;30");point("130;30");confirmTool("Line");
            tool("Line");point("60;10");point("60;90");confirmTool("Line");
            tool("Dimension");
            auto* dialog=window.findChild<QDialog*>("dxfDimensionDialog");
            auto* refs=dialog?dialog->findChild<QTableWidget*>("dxfDimensionReferences"):nullptr;
            check(refs&&refs->rowCount()==3&&dialog->findChild<QTabWidget*>()->currentIndex()==0,"dimension reference tab");
            const auto zoom=.85*std::min(canvas->width()/300.,canvas->height()/200.);
            const auto at=QPointF(canvas->width()*.5,canvas->height()*.5)+QPointF(-65,50)*zoom;
            QMouseEvent move(QEvent::MouseMove,at,canvas->mapToGlobal(at),Qt::NoButton,Qt::NoButton,Qt::NoModifier);
            application.sendEvent(canvas,&move);flush();
            const auto image=canvas->grab().toImage();
            const auto green=[&](int x,int y){
                const auto p=((at+QPointF(x,y))*image.devicePixelRatio()).toPoint();
                for(int u=-1;u<=1;++u)for(int v=-1;v<=1;++v){
                    const auto c=image.pixelColor(p.x()+u,p.y()+v);
                    if(c.green()>150&&c.green()>c.blue()+50&&c.green()>c.red()+50)return true;
                }
                return false;
            };
            check(green(0,0)&&green(4,4)&&green(-4,-4)&&green(4,-4)&&green(-4,4)&&!green(0,6),"green intersection cross");
            if(!capture.isEmpty())image.save(capture+"-intersection.png");
            click({60.1,30.1});point("120;30");
            check(refs->item(0,3)->text().contains("60")&&refs->item(1,3)->text().contains("120"),"live dimension witnesses");
            if(!capture.isEmpty())dialog->grab().save(capture+"-dimension.png");
            refs->cellClicked(1,3);point("115;30");
            check(refs->item(1,3)->text().contains("115"),"replace dimension endpoint");
            refs->cellClicked(0,3);point("55;30");
            check(refs->item(0,3)->text().contains("55")&&refs->item(1,3)->text().contains("115"),"retain second witness");
            refs->cellClicked(0,3);refs->cellClicked(1,3);point("45;30");
            check(!refs->item(1,3)->text().contains("115"),"clear both dimension witnesses");
            dialog->reject();flush();
            check(read().shapes.size()==2,"dimension Cancel changed geometry");
            tool("Dimension");click({60.1,30.1});point("120;30");
            dialog=window.findChild<QDialog*>("dxfDimensionDialog");
            dialog->findChild<QLineEdit*>("sketchDimensionPrefix")->setText("REF ");
            point("80;60");
            const auto placed=read().shapes.last();
            check(placed.kind==Kind::Dimension&&placed.dimensionKind==DimKind::Linear&&
                  length(placed.points.front()-QPointF(60,30))<1.e-7&&
                  placed.style.label().prefix=="REF ","dimension starts at intersection and applies entry text");
            for(int i=0;i<3;++i)page->undo();
        }
        {
            check(read().shapes.empty(),"clean before DXF transfer");
            auto shortcut=[&](QWidget* view,int code){
                QKeyEvent e(QEvent::KeyPress,code,Qt::ControlModifier);
                application.sendEvent(view,&e);flush();
            };
            tool("Line");point("10;20");point("130;20");confirmTool("Line");
            tool("Line");point("25;20");point("65;20");confirmTool("Line");
            tool("Select");const auto initial=read().shapes.values();
            shortcut(canvas,Qt::Key_A);
            rightClick({40,20});
            auto* multiple=canvas->findChild<QMenu*>("dxfEntityMenu");
            check(multiple&&!multiple->findChild<QAction*>("dxfProperties"),"multi-selection menu on overlapping lines");
            for(auto name:{"Copy","Move","Mirror","Array","Rotate","Scale","Delete"})
                check(multiple->findChild<QAction*>("dxf"+QString(name)+"Context"),"multi-selection command");
            multiple->close();flush();
            shortcut(canvas,Qt::Key_V);point("25;20");confirmTool("Copy");
            check(!page->dirty()&&read().shapes.values()==initial,"base point only does not edit the source");
            DxfEditor receiver(ApplicationSettings::load(directory.path()),&window);
            check(receiver.load(directory.filePath("receiver.dxf"),true),"create second DXF");
            receiver.resize(page->size());receiver.show();flush();receiver.fit();flush();
            auto* dest=receiver.findChild<QWidget*>("dxfCanvas");
            auto* target=receiver.findChild<QLineEdit*>("dxfCoordinates");
            check(dest&&target&&!receiver.canUndo(),"second DXF ready");
            shortcut(dest,Qt::Key_V);
            check(window.findChild<QDialog*>("dxfCopyDialog"),"Ctrl+V starts Paste in a blank tab");
            QKeyEvent escape(QEvent::KeyPress,Qt::Key_Escape,Qt::NoModifier);
            application.sendEvent(dest,&escape);flush();
            check(!receiver.canUndo(),"cancel paste creates no history");
            const auto v=QPointF(dest->rect().center());
            QMouseEvent menuEvent(QEvent::MouseButtonPress,v,dest->mapToGlobal(v),Qt::RightButton,Qt::RightButton,Qt::NoModifier);
            application.sendEvent(dest,&menuEvent);flush();
            auto* menu=dest->findChild<QMenu*>("dxfEntityMenu");
            auto* insert=menu?menu->findChild<QAction*>("dxfPasteContext"):nullptr;
            check(insert&&insert->isEnabled()&&!menu->findChild<QAction*>("dxfDeleteContext"),"Paste on empty canvas");
            menu->close();insert->trigger();flush();
            auto put=[&](QString xy){
                target->setText(xy);QMetaObject::invokeMethod(target,"returnPressed");confirmTool("Copy");
            };
            put("55;45");
            check(receiver.canUndo()&&receiver.save(),"save pasted selection");
            QFile f(receiver.file());Drawing pasted;
            check(f.open(QIODevice::ReadOnly)&&pasted.read(f.readAll())&&pasted.shapes.size()==2&&
                pasted.shapes.first().points==QList<QPointF>{{40,45},{160,45}}&&
                pasted.shapes.last().points==QList<QPointF>{{55,45},{95,45}},"preserve order and exact reference offset");
            f.close();receiver.undo();check(!receiver.canUndo(),"one undo removes the batch");
            receiver.redo();check(!receiver.dirty(),"one redo restores the batch");
            shortcut(dest,Qt::Key_V);put("25;20");
            check(receiver.dirty(),"repeat paste at original coordinates");
            receiver.undo();receiver.hide();flush();
            page->undo();page->undo();key(Qt::Key_Escape);
        }
        {
            check(read().shapes.empty(),"clean before mechanical blocks");
            auto* drafting=page->findChild<QToolButton*>("dxfDrafting");
            auto* mechanics=page->findChild<QToolButton*>("dxfMechanics");
            auto* fit=page->findChild<QToolButton*>("dxfFit");
            const auto bounds=[page](QWidget* w){return QRect(w->mapTo(page,QPoint()),w->size());};
            check(drafting&&mechanics&&fit&&drafting->isChecked()&&!mechanics->isChecked()&&
                  drafting->isVisibleTo(page)&&mechanics->isVisibleTo(page)&&
                  !drafting->icon().isNull()&&!mechanics->icon().isNull()&&
                  drafting->toolButtonStyle()==Qt::ToolButtonTextBesideIcon&&
                  mechanics->toolButtonStyle()==Qt::ToolButtonTextBesideIcon&&
                  bounds(drafting).left()>bounds(canvas).center().x()&&
                  bounds(drafting).right()<bounds(mechanics).left()&&
                  bounds(mechanics).bottom()<bounds(canvas).top()&&
                  bounds(mechanics).right()>=page->width()-20&&bounds(mechanics).right()<page->width()&&
                  std::abs(bounds(fit).center().y()-bounds(mechanics).center().y())<=2,
                  "DXF mode selectors at top right above canvas");
            const auto view=bounds(canvas);
            tool("Mechanics");
            check(!drafting->isChecked()&&mechanics->isChecked()&&bounds(canvas)==view,"stable mechanics view");
            tool("Gear");
            auto* dialog=window.findChild<QDialog*>("dxfGearDialog");check(dialog,"gear settings");
            auto* count=dialog->findChild<QSpinBox*>("dxfTeeth");
            auto* bore=dialog->findChild<QDoubleSpinBox*>("dxfBore");
            check(count&&bore,"gear fields");count->setValue(24);bore->setValue(10.);
            confirmTool("Gear");check(!page->dirty(),"gear settings inserted a block");
            click({100,70});
            const auto placed=read();
            check(placed.shapes.size()==1&&placed.shapes.first().kind==Kind::Block&&
                length(placed.shapes.first().points[0]-QPointF(100,70))<1.e-7&&
                placed.shapes.first().radius==1.&&page->findChild<QToolButton*>("dxfSelect")->isChecked(),
                "one point gear insertion");
            const auto members=placed.expand(placed.shapes.first());
            check(members.size()==100&&members[96].radius==5.&&members[97].radius==24.,"gear options");
            for(int i=0;i<96;i+=4){
                const auto& right=members[i];const auto& left=members[i+1];
                const auto& root=members[i+2];const auto& tip=members[i+3];
                check(right.kind==Kind::Spline&&left.kind==Kind::Spline&&
                      std::abs(root.radius-21.5)<1.e-7&&std::abs(tip.radius-26.)<1.e-7&&
                      length(right.at(0)-root.at(0))<1.e-7&&length(left.at(0)-root.at(1))<1.e-7&&
                      length(left.at(1)-tip.at(0))<1.e-7&&length(members[(i+4)%96].at(1)-tip.at(1))<1.e-7,
                      "gear root, flank and tip continuity");
            }
            page->undo();check(read().shapes.empty(),"gear undo");page->redo();
            check(read().shapes==placed.shapes,"gear redo");page->undo();read();
            tool("Gear");dialog=window.findChild<QDialog*>("dxfGearDialog");
            dialog->findChild<QCheckBox*>("dxfOutline")->setChecked(false);
            confirmTool("Gear");key(Qt::Key_Escape);flush();check(!page->dirty(),"cancel mechanical block placement");
            const auto closedProfile=[&](const auto& edges){
                QList<QPointF> ends;
                for(const auto& edge:edges){
                    check(edge.kind==Kind::Arc||edge.kind==Kind::Line,"unexpected mechanical edge");
                    ends<<edge.at(0)<<edge.at(1);
                }
                check(!ends.isEmpty(),"empty mechanical section");
                for(auto p:ends)
                    check(std::count_if(ends.cbegin(),ends.cend(),[&](auto q){return length(p-q)<1.e-6;})==2,
                          "open or branched mechanical section");
            };
            for(const auto& chain:document::sprocket::chains)for(unsigned teeth:{9u,20u,160u}){
                SpurOptions o;o.pitch=o.axes=false;
                o.gear.kind=document::gear_geometry::Kind::Sprocket;
                o.gear.chain_size=chain.size;o.gear.teeth=teeth;
                const document::sprocket::Profile g(o.gear);
                const auto block=sprocketBlock(o,g);
                check(block.members.size()==4*teeth,"sprocket section count");
                closedProfile(block.members);
            }
            for(bool hub:{false,true}){
                for(const auto* table:{"din6885-1-maedler","zima-csn-parallel"}){
                    document::MechKeywayParameters p;p.internal=hub;p.table_id=table;
                    document::select_keyway_size(p,30.);
                    const auto block=keywayBlock(p,30.,false);
                    check(std::abs(block.members.last().points[0].y()-(15.+(hub?p.depth:-p.depth)))<1.e-9&&
                          std::abs(block.members[1].points[0].x()+p.width*.5)<1.e-9,"keyway floor and width");
                    closedProfile(block.members);
                }
                for(const auto& catalogue:document::spline_catalogues()){
                    if(document::spline_family(catalogue.id)!=document::SplineFamily::Straight)continue;
                    for(const auto& row:catalogue.rows){
                        document::MechSplineParameters p;
                        p.internal=hub;p.catalogue=catalogue.id;p.row=row.id;p.root_radius=row.root_limit(hub);
                        document::select_spline_size(p);
                        const auto block=straightSplineBlock(p,false);
                        check(block.members.size()==p.teeth*(p.root_radius>0.?6:4),"spline section count");
                        closedProfile(block.members);
                    }
                }
            }
            for(QString name:{"Keyway","StraightSpline","Sprocket"}){
                tool(name);
                auto* settings=window.findChild<QDialog*>("dxf"+name+"Dialog");
                check(settings,"mechanical section dialog");
                settings->findChild<QCheckBox*>("dxfAxes")->setChecked(false);
                if(name=="Sprocket"){
                    settings->findChild<QCheckBox*>("dxfPitch")->setChecked(false);
                    settings->findChild<QComboBox*>("dxfChain")->setCurrentIndex(0);
                    settings->findChild<QSpinBox*>("dxfTeeth")->setValue(17);
                }else{
                    settings->findChild<QComboBox*>("dxfSide")->setCurrentIndex(1);
                    settings->findChild<QDoubleSpinBox*>("dxfAngle")->setValue(35.);
                }
                confirmTool(name);check(!page->dirty(),"mechanics settings changed drawing");
                click({100,70});const auto part=read();
                check(part.shapes.size()==1&&part.shapes.first().kind==Kind::Block&&
                      length(part.shapes.first().points[0]-QPointF(100,70))<1.e-7&&
                      page->findChild<QToolButton*>("dxfSelect")->isChecked(),"mechanical section insertion");
                const auto outline=part.expand(part.shapes.first());
                closedProfile(outline);
                if(name=="Sprocket")check(outline.size()==68,"sprocket tooth option");
                page->undo();check(read().shapes.empty(),"section undo");page->redo();
                check(read().shapes==part.shapes,"section redo");page->undo();read();
            }
            tool("Section");
            auto* sections=window.findChild<QDialog*>("dxfSectionDialog");check(sections,"profile settings");
            auto* type=sections->findChild<QComboBox*>("dxfSectionType");
            auto* size=sections->findChild<QComboBox*>("dxfSectionSize");
            check(type&&size&&type->findText("IPE")>=0,"factory section types");
            type->setCurrentText("IPE");size->setCurrentText("IPE-EN10365-080");
            confirmTool("Section");point("30;90");
            const auto section=read();
            check(section.shapes.size()==1&&section.shapes.first().name=="IPE-EN10365-080"&&
                section.shapes.first().points.first()==QPointF(30,90),"one point profile block");
            const auto edges=section.expand(section.shapes.first());
            check(std::count_if(edges.cbegin(),edges.cend(),[](const Shape& s){return s.kind==Kind::Arc;})==4,
                  "preserve IPE fillets");
            page->undo();tool("Drafting");check(read().shapes.empty(),"profile undo");
            check(drafting->isChecked()&&!mechanics->isChecked()&&bounds(canvas)==view,"stable drafting view");
        }
        tool("Arrow");point("10;20");point("40;60");confirmTool("Arrow");
        const auto arrowFile=read();
        auto arrowParts=arrowFile.expand(arrowFile.shapes.last());
        check(arrowParts.size()==2&&arrowParts[0].kind==Kind::Line&&
            arrowParts[0].points==QList<QPointF>{{10,20},{40,60}}&&arrowParts[1].kind==Kind::Triangle&&
            arrowParts[1].points.first()==QPointF(10,20),"arrow points to first pick");
        {
            const bool wasOrtho=ortho->isChecked();ortho->setChecked(false);
            tool("Select");click({25,40});tool("Copy");point("0;0");point("80;0");confirmTool("Copy");
            key(Qt::Key_Escape);
            click({25,40});mouse({10,20},{22,16});
            const auto shifted=read();
            check(shifted.shapes.size()==2&&shifted.expand(shifted.shapes.first())[0].points==
                  QList<QPointF>{{22,16},{40,60}},"move arrow tip alone");
            click({31,38});mouse({40,60},{52,16});
            const auto edited=read();
            const auto parts=edited.expand(edited.shapes.first());
            check(parts[0].points==QList<QPointF>{{22,16},{52,16}}&&parts[1].points.first()==QPointF(22,16)&&
                  std::abs((parts[1].points[1]+parts[1].points[2]).y()-32.)<1.e-7&&
                  std::abs(length(parts[1].points[1]-parts[1].points[0])-length(arrowParts[1].points[1]-arrowParts[1].points[0]))<1.e-7&&
                  edited.expand(edited.shapes.last())[0].points==QList<QPointF>{{90,20},{120,60}},"arrow tail, head and independent copy");
            page->undo();check(read().shapes==shifted.shapes,"undo arrow grip");page->redo();
            check(read().shapes==edited.shapes,"redo arrow grip");
            page->undo();page->undo();page->undo();ortho->setChecked(wasOrtho);
        }
        page->undo();
        tool("Balloon");point("30;30");point("90;70");confirmTool("Balloon");
        const auto note=read();
        const auto& position=note.shapes.last();
        const auto& members=note.blocks.constFind(position.name)->members;
        check(FontLibrary::positionText(position)&&FontLibrary::positionText(members.last())&&
              FontLibrary::positionFont(canvas->font()).bold()&&!FontLibrary::positionText(members.first())&&
              !FontLibrary::positionText(Shape{Kind::Text,{{}}}),"bold position text after reopening DXF");
        const auto rim=QPointF(90+note.expand(note.shapes.last()).first().radius,70);
        auto* noteBox=openProperties(rim,"dxfBalloonDialog");
        auto* number=noteBox->findChild<QLineEdit*>("dxfItemNumber");
        check(number&&number->text()=="1","editable position attribute");
        check(noteBox->findChild<QComboBox*>("dxfEntityLayer")&&noteBox->findChild<QDoubleSpinBox*>("dxfAngle"),"balloon transform and layer controls");
        number->setText("1A");accept(noteBox);
        const auto changedNote=read();
        check(changedNote.shapes.last().attributes.value("ITEM")=="1A","position attribute update");
        const auto moveNote=[&](const Drawing& data,QPointF from,QPointF to,QPointF tip,QPointF center){
            const auto parts=data.expand(data.shapes.last());
            tool("Select");click(parts.first().at(0));mouse(from,to);
            const auto after=read();
            const auto members=after.expand(after.shapes.last());
            check(members.size()==4&&length(members[1].points.first()-tip)<1.e-7&&
                length(members[0].points.first()-center)<1.e-7&&members.last().name=="1A","independent position grips");
            return after;
        };
        ortho->setChecked(false);
        auto movedNote=moveNote(changedNote,{30,30},{40,40},{40,40},{90,70});
        moveNote(movedNote,{90,70},{120,80},{40,40},{120,80});
        ortho->setChecked(true);
        page->undo();check(read().shapes==movedNote.shapes,"undo balloon grip");
        page->undo();page->undo();page->undo();
        const auto beforePoint=read().shapes.size();
        tool("Point");click({52,36});
        auto* pointCreate=window.findChild<QDialog*>("dxfPointDialog");
        check(pointCreate&&!page->dirty()&&pointCreate->findChild<QTableWidget*>("dxfCommandReferences")->rowCount()==1&&
              !pointCreate->findChild<QDoubleSpinBox*>("dxfEndX"),"single-point preview");
        pointCreate->reject();flush();
        check(!page->dirty()&&read().shapes.size()==beforePoint,"cancel point preview");
        tool("Point");point("51;35");
        pointCreate=window.findChild<QDialog*>("dxfPointDialog");
        pointCreate->findChild<QDoubleSpinBox*>("dxfX")->setValue(52.);
        pointCreate->findChild<QDoubleSpinBox*>("dxfY")->setValue(36.);
        confirmTool("Point");
        check(read().shapes.last().kind==Kind::Point,"native point");
        contextAction({52,36},"Properties");
        confirmTool("Point");check(!page->dirty(),"unchanged point properties");
        auto* pointBox=openProperties({52,36},"dxfPointDialog");
        check(pointBox->findChild<QComboBox*>("dxfEntityLayer"),"point layer choice");
        check(pointBox,"point properties");pointBox->findChild<QDoubleSpinBox*>("dxfX")->setValue(57.);
        accept(pointBox);
        check(length(read().shapes.last().points[0]-QPointF(57,36))<1.e-7,"move point in properties");
        page->undo();
        tool("Line");click({52.1,36.1});point("100;40");confirmTool("Line");
        check(length(read().shapes.last().points.first()-QPointF(52,36))<1.e-6,"snap to point");
        page->undo();page->undo();
        tool("Circle");point("60;60");point("20");confirmTool("Circle");
        read();contextAction({80,60},"Properties");confirmTool("Circle");
        check(!page->dirty(),"unchanged circle properties");
        auto* radiusBox=openProperties({80,60},"dxfCircleDialog");
        radiusBox->findChild<QDoubleSpinBox*>("dxfDiameter")->setValue(48.);
        accept(radiusBox);
        check(read().shapes.size()==1&&read().shapes.first().radius==24.,"edit diameter in place");
        page->undo();tool("Select");click({60,80});tool("Hatch");
        auto* lineType=window.findChild<QComboBox*>("dxfHatchLine");check(lineType,"hatch line");
        lineType->setCurrentIndex(2);confirmTool("Hatch");
        check(read().shapes.last().hatchLine=="DASHED","preselected circle and hatch line");
        if(!capture.isEmpty())check(QFile::copy(page->file(),capture+".circle.dxf"),"circle fixture");
        page->undo();
        for(auto pick:{QPointF(60,60),QPointF(80,60),QPointF(63,55)}){
            tool("Hatch");click(pick);
            window.findChild<QComboBox*>("dxfHatchLine")->setCurrentIndex(0);
            confirmTool("Hatch");
            const auto ink=read().shapes.last();
            check(ink.hatch&&ink.hatch->loops.size()==1&&ink.hatch->loops.first().points.size()==2,"isolated circle hatch");
            for(const auto& edge:primitives(ink.hatch->loops.first()))
                check(std::abs(edge.radius-20)<1.e-7&&length(edge.points[0]-QPointF(60,60))<1.e-7,"hatch radius");
            page->undo();
        }
        tool("Circle");point("60;60");point("10");confirmTool("Circle");
        tool("Hatch");click({75,60});confirmTool("Hatch");
        auto annular=read().shapes.last();
        check(annular.hatch&&annular.hatch->loops.size()==2,"annular hatch");
        page->undo();page->undo();page->undo();
        point("SPLFIT");flush();point("20;20");point("40;50");point("60;30");point("90;40");
        key(Qt::Key_Return);tool("Select");
        auto fit=read().shapes.last();
        check(fit.fitPoints.size()==4&&fit.degree==3,"interpolation points");
        for(int i=0;i<4;++i)check(length(fit.at(i/3.)-fit.fitPoints[i])<1.e-7,"interpolation equation");
        if(!capture.isEmpty())check(QFile::copy(page->file(),capture+".fit.dxf"),"fit fixture");
        click({40,50});mouse({40,50},{40,60});
        check(length(read().shapes.last().at(1./3)-QPointF(40,60))<1.e-7,"drag interpolation point");
        page->undo();check(read().shapes.last()==fit,"undo fit edit");page->redo();page->undo();page->undo();
        tool("Rectangle");click({.1,.1});click({120,80});confirmTool("Rectangle");
        auto rect=read();
        check(rect.shapes.size()==1&&rect.shapes.first().closed&&
            length(rect.shapes.first().points[0])<1.e-7&&length(rect.shapes.first().points[2]-QPointF(120,80))<1.e-7,"rectangle with ortho and origin");
        {
            const auto hover=[&](QPointF p){
                const auto zoom=.85*std::min(canvas->width()/300.,canvas->height()/200.);
                const auto at=QPointF(canvas->width()*.5,canvas->height()*.5)+QPointF(p.x()-125,80-p.y())*zoom;
                QMouseEvent move(QEvent::MouseMove,at,canvas->mapToGlobal(at),Qt::NoButton,Qt::NoButton,Qt::NoModifier);
                application.sendEvent(canvas,&move);flush();
                return canvas->grab().toImage();
            };
            for(auto name:{"Rotate","Scale","Array","Copy","Move","Mirror"}){
                key(Qt::Key_Escape);tool(name);
                auto before=hover({50,33}),onLine=hover({42,0});
                check(onLine!=before&&hover({120,42})==onLine,"whole entity hover without point markers");
                snaps->setChecked(false);check(hover({120,42})==onLine,"geometry hover independent of snaps");
                snaps->setChecked(true);click({42,0});
                const auto withSnap=hover({120,40});
                snaps->setChecked(false);check(hover({120,40})!=withSnap,"point input enables snap markers");
                snaps->setChecked(true);key(Qt::Key_Escape);flush();
            }
            check(!page->dirty(),"selection did not edit");
        }
        tool("Select");contextAction({42,0},"Explode");confirmTool("Explode");
        auto edges=read();
        check(edges.shapes.size()==4,"explode rectangle");
        {
            key(Qt::Key_Escape);tool("Delete");flush();
            auto* dialog=window.findChild<QDialog*>("dxfDeleteDialog");
            auto* list=window.findChild<QTableWidget*>("dxfDeleteSelection");
            check(dialog&&list&&dialog->findChildren<QTableWidget*>().size()==1&&list->rowCount()==0,
                "delete must open with just the pending list");
            const auto rowHeight=list->verticalHeader()->defaultSectionSize();
            const auto initialSize=dialog->size();
            const auto verifyLayout=[&](int extra){
                auto* buttons=dialog->findChild<QDialogButtonBox*>();
                const auto viewport=list->viewport()->height();
                check(buttons&&viewport>=6*rowHeight+extra&&viewport<7*rowHeight+extra,
                    "delete list must show six rows and use added height");
                const int gap=buttons->mapTo(dialog,QPoint()).y()-list->mapTo(dialog,QPoint(0,list->height())).y();
                check(gap>=0&&gap<rowHeight,"unused space above delete confirmation");
            };
            verifyLayout(0);
            click({45,0});click({120,35});
            check(list&&list->rowCount()==2&&list->item(0,2)&&list->item(1,3),"one delete row per entity");
            if(!capture.isEmpty())check(dialog->grab().save(capture+"-delete.png"),"delete capture");
            dialog->resize(initialSize+QSize(80,2*rowHeight));flush();verifyLayout(2*rowHeight);
            dialog->resize(initialSize);flush();verifyLayout(0);
            const auto both=canvas->grab().toImage();
            auto* eye=list->cellWidget(0,4)->findChild<QToolButton*>();
            check(eye&&eye->isEnabled(),"individual delete inspection");
            eye->click();flush();check(canvas->grab().toImage()!=both,"inspect one pending deletion");
            eye->click();flush();check(canvas->grab().toImage()==both,"show both again");
            const auto remaining=list->item(1,3)->text();
            list->cellWidget(0,1)->findChild<QPushButton*>()->click();flush();
            check(list->rowCount()==1&&list->item(0,3)->text()==remaining&&!page->dirty(),"remove from list only");
            confirmTool("Delete");auto kept=read();
            check(kept.shapes.size()==3&&kept.shapes.values().contains(edges.shapes.first()),"delete only listed entity");
            page->undo();check(read().shapes==edges.shapes,"undo delete list");
            tool("Delete");click({45,0});key(Qt::Key_Escape);flush();
            check(!page->dirty(),"cancel delete list");
        }
        for(bool rotate:{true,false}){
            key(Qt::Key_Escape);tool("Array");click({45,0});
            window.findChild<QComboBox*>("dxfArrayType")->setCurrentIndex(1);
            window.findChild<QSpinBox*>("dxfInstances")->setValue(2);
            window.findChild<QDoubleSpinBox*>("dxfAngle")->setValue(90.);
            window.findChild<QCheckBox*>("dxfRotateCopies")->setChecked(rotate);
            point("0;20");if(!rotate)point("0;0");
            confirmTool("Array");
            const auto duplicated=read();
            const auto& line=duplicated.shapes.last();
            check(duplicated.shapes.size()==5&&line.kind==Kind::Line&&
                  length(line.points[0]-QPointF(20,20))<1.e-7&&
                  length(line.points[1]-(rotate?QPointF(20,140):QPointF(140,20)))<1.e-7,"polar copy orientation");
            page->undo();check(read().shapes==edges.shapes,"polar line undo");
        }
        for(int i=0;i<4;++i){
            const auto part=edges.shapes.values().at(i);
            check(part.kind==Kind::Line&&part.layer==rect.shapes.first().layer&&
                part.points[0]==rect.shapes.first().points[i]&&part.points[1]==rect.shapes.first().points[(i+1)%4],
                "exploded side changed");
        }
        page->undo();check(read().shapes==rect.shapes,"undo rectangle explosion");
        page->redo();check(read().shapes==edges.shapes,"redo rectangle explosion");
        page->undo();key(Qt::Key_Escape);
        auto* explodeButton=page->findChild<QToolButton*>("dxfExplode");
        check(explodeButton&&!explodeButton->icon().pixmap(24,24).isNull(),"explode icon");
        tool("Explode");click({35,0});confirmTool("Explode");check(read().shapes==edges.shapes,"command then rectangle");
        page->undo();click({40,0});tool("Explode");confirmTool("Explode");check(read().shapes==edges.shapes,"rectangle then command");
        page->undo();key(Qt::Key_Escape);
        Shape curved{Kind::Polyline,{{0,0},{12,0},{12,15}}};curved.bulges={1.,0.};
        const auto arcParts=primitives(curved);
        check(arcParts.size()==2&&arcParts.first().kind==Kind::Arc&&std::abs(arcParts.first().radius-6.)<1.e-9&&
            length(arcParts.first().points.first()-QPointF(6,0))<1.e-9&&arcParts.last().kind==Kind::Line,"explode bulge");
        tool("Line");click({37,.2});click({37.15,79.8});confirmTool("Line");
        auto snapped=read();
        check(snapped.shapes.size()==2&&length(snapped.shapes.last().points[0]-QPointF(37,0))<1.e-7&&
            length(snapped.shapes.last().points[1]-QPointF(37,80))<1.e-7,"snap to segment interiors");
        ortho->setChecked(false);
        tool("Line");click({84,44});click({84.3,.1});confirmTool("Line");
        check(length(read().shapes.last().points[1]-QPointF(84,0))<1.e-7,"perpendicular foot");
        tool("Circle");click({88,59});click({88.4,79.7});confirmTool("Circle");
        check(std::abs(read().shapes.last().radius-21)<1.e-7,"tangent circle");
        // Source centre (88,59), R21. Avoid quadrants and segment targets.
        const auto axis=QPointF(.6,-.8);
        const auto support=QPointF(88,59);
        const Shape round=read().shapes.last();
        const auto tangentLine=[&](QPointF a,QPointF b){
            tool("Line");click(a);click(b);confirmTool("Line");
            auto line=read().shapes.last();page->undo();return line;
        };
        const auto orthogonalContact=[](QPointF a,QPointF b,QPointF center,double radius){
            return std::abs(QPointF::dotProduct(a-b,center-b))<1.e-6&&std::abs(length(b-center)-radius)<1.e-7;
        };
        const QPointF external(46,59);
        const auto contacts=lineContacts(external,round);
        check(contacts.size()==2&&lineContacts(support,round).isEmpty(),"two real tangent branches");
        for(auto q:contacts){
            const auto line=tangentLine(external,q+QPointF(.2,.2));
            check(orthogonalContact(line.points[0],line.points[1],support,21)&&length(line.points[1]-q)<1.e-7,"line tangent on either side");
            const auto reverse=tangentLine(q+QPointF(.12,-.17),external);
            check(length(reverse.points[0]-q)<1.e-7,"contact at tangent start");
            check(orthogonalContact(reverse.points[1],reverse.points[0],support,21),"tangent from round start");
        }
        auto top=round;top.kind=Kind::Arc;top.start=0.;top.span=180.;
        check(lineContacts(external,top).size()==1&&radiusContacts({88,100},top).size()==1,"discard contact outside arc");
        tool("Circle");point("200;59");point("21");confirmTool("Circle");
        const auto other=read().shapes.last();
        const auto pairs=commonContacts(round,other);
        check(pairs.size()==4,"inner and outer tangents");
        for(auto [a,b]:pairs){
            auto line=tangentLine(a+QPointF(.15,.15),b+QPointF(.1,.14));
            check(orthogonalContact(line.points[0],line.points[1],other.points.first(),21)&&
                orthogonalContact(line.points[1],line.points[0],support,21)&&
                length(line.points[0]-a)<1.e-7&&length(line.points[1]-b)<1.e-7,"common tangent branch");
        }
        page->undo();
        Shape incoming{Kind::Polyline,{{0,0},{10,0}}};
        const auto touch=chainContacts(incoming,{Kind::Line,{{30,0},{30,50}}});
        check(touch.size()==1&&length(touch.first()-QPointF(30,20))<1.e-7,"arc tangent to incoming and target lines");
        for(double distance:{30.,9.})for(double side:{1.,-1.}){
            const auto center=support+axis*distance;
            tool("Circle");click(center);click(support+axis*(21.*side)+QPointF(.23,.18));confirmTool("Circle");
            const auto tangent=read().shapes.last();
            check(length(tangent.points.first()-center)<1.e-7&&std::abs(tangent.radius-std::abs(distance-side*21.))<1.e-7,
                "circle-circle tangent contact");
            page->undo();
        }
        page->undo();page->undo();page->undo();
        for(bool reverse:{false,true}){
            const QPointF a(42,0),b(120,51);
            tool("Dimension");click(reverse?b:a);click(reverse?a:b);click({85,29});
            const auto corner=read().shapes.last();
            check(corner.kind==Kind::Dimension&&corner.dimensionKind==DimKind::Angular&&
                  std::abs(dimensionValue(corner)-90)<1.e-8,"angle between edges of a single polyline");
            page->undo();
        }
        tool("Offset");window.findChild<QDoubleSpinBox*>("dxfOffsetDistance")->setValue(5.);
        click({50,0});click({50,15});confirmTool("Offset");
        auto offset=read();
        check(offset.shapes.size()==2&&length(offset.shapes.last().points[0]-QPointF(5,5))<1.e-7&&
            length(offset.shapes.last().points[2]-QPointF(115,75))<1.e-7,"inside offset");
        check(!offsetShape(rect.shapes.first(),50),"collapsed offset");
        page->undo();page->redo();check(read().shapes.size()==2,"redo offset");page->undo();
        tool("Rotate");click({50,0});click({.1,.1});
        auto* rotation=window.findChild<QDialog*>("dxfRotationDialog");
        check(rotation&&rotation->findChild<QTableWidget*>("dxfCommandReferences")->rowCount()==3,"rotation dialog");
        click({120,0});click({0,-10});
        check(rotation->findChild<QDoubleSpinBox*>("dxfAngle")->value()==-90.,"grab angle");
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
        mouse({-12,80},{-20,84},1);
        const auto flipped=read().shapes.last();
        check(std::abs(dimensionLine(flipped).first.x()+20)<1.e-7&&flipped.arrowFlips==3,"flip and move dimension together");
        page->undo();check(read().shapes==vertical.shapes,"one Undo for grip and flip");
        page->redo();check(read().shapes.last()==flipped,"Redo grip flip");page->undo();
        mouse({-12,80},{-12,80},1);
        auto onlyFlip=vertical.shapes.last();onlyFlip.arrowFlips=3;
        check(read().shapes.last()==onlyFlip,"flip at stationary arrow grip");page->undo();
        mouse(label.points[0],label.points[0],2);
        check(read().shapes==vertical.shapes,"second right click restores arrows");
        mouse(label.points[0],{-22,95},1,true);
        check(read().shapes==vertical.shapes,"Escape cancels grip and arrow change");
        click({-12,25});
        mouse(label.points[0],{-22,95});
        check(std::abs(read().shapes.last().textShift+55.)<1.e-7,"label beyond witnesses");
        contextAction({-12,80},"FlipOne");
        check(read().shapes.last().arrowFlips==1,"flip one arrow");
        contextAction({-12,25},"FlipBoth");
        check(read().shapes.last().arrowFlips==2,"flip both arrows");
        if(!capture.isEmpty())check(QFile::copy(page->file(),capture+".shifted.dxf"),"shifted label");
        contextAction({-12,25},"Explode");confirmTool("Explode");const auto exploded=read();
        check(exploded.shapes.last().kind==Kind::Text&&std::count_if(exploded.shapes.cbegin(),exploded.shapes.cend(),
            [](const auto& s){return s.kind==Kind::Triangle;})==2,"exploded arrows and label");
        page->undo();page->redo();page->undo();
        check(read().shapes.last().arrowFlips==2,"undo explosion");
        page->undo();page->undo();page->undo();
        auto* props=openProperties({-12,25});
        auto* fixedRefs=props->findChild<QTableWidget*>("dxfDimensionReferences");
        check(fixedRefs&&!fixedRefs->cellWidget(0,1)&&fixedRefs->item(2,3)->text().contains("X "),"stored DXF dimension witnesses");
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
        auto* styleCombo=page->findChild<QComboBox*>("dxfStyles");
        check(styleCombo&&styleCombo->count()>=7&&styleCombo->currentText()=="Standard","prototype styles");
        check(styleCombo->itemText(0)=="Standard"&&styleCombo->itemText(1)=="Standard x2"&&
              styleCombo->itemText(2)=="Standard x5"&&styleCombo->itemText(3)=="Standard x10"&&
              styleCombo->itemText(4)=="Detail x2","numeric prototype style order");
        for(auto* combo:{styleCombo,page->findChild<QComboBox*>("dxfHatchStyles")}){
            combo->showPopup();flush();
            check(combo->view()->window()->geometry().top()>=combo->mapToGlobal(QPoint(0,combo->height())).y(),"popup below selector");
            combo->hidePopup();flush();
        }
        auto showSettings=[&](int section){
            tool("Settings");auto* box=window.findChild<QDialog*>("dxfSettingsDialog");
            check(box,"file showSettings");auto* tree=box->findChild<QTreeWidget*>("dxfSettingsTree");
            check(tree&&tree->topLevelItemCount()==5,"showSettings categories");
            tree->setCurrentItem(tree->topLevelItem(section));flush();return box;
        };
        read();
        auto* dxSetup=showSettings(0);accept(dxSetup);check(!page->dirty(),"unchanged defaults");
        const auto configureHatch=[&]{
            auto* dialog=showSettings(3);
            auto* name=dialog->findChild<QLineEdit*>("dxfHatchName");
            auto* store=dialog->findChild<QPushButton*>("dxfSaveHatch");
            check(name&&store&&!store->isEnabled(),"empty style name");
            dialog->findChild<QDoubleSpinBox*>("dxfDefaultSpacing")->setValue(4.5);
            dialog->findChild<QDoubleSpinBox*>("dxfHatchAngle")->setValue(37.5);
            dialog->findChild<QCheckBox*>("dxfHatchCross")->setChecked(true);
            dialog->findChild<QComboBox*>("dxfHatchLine")->setCurrentIndex(2);
            name->setText("Řez A");check(store->isEnabled(),"new style");store->click();
            name->setText("řez A");check(!store->isEnabled(),"duplicate style");name->clear();
            return dialog;
        };
        auto* toolbarHatches=page->findChild<QComboBox*>("dxfHatchStyles");
        dxSetup=configureHatch();dxSetup->reject();flush();
        check(!page->dirty()&&toolbarHatches->count()==3,"hatch cancel");
        dxSetup=configureHatch();
        if(!capture.isEmpty())check(dxSetup->grab().save(capture+".hatches.png"),"hatch preview");
        accept(dxSetup);
        const auto custom=read().defaults;
        check(custom&&custom->hatches.size()==1&&custom->pattern==3&&custom->hatches.first().angle==37.5&&
              custom->hatches.first().cross&&custom->hatches.first().name=="Řez A"&&
              toolbarHatches->currentText()=="Řez A","named hatching saved");
        page->undo();check(toolbarHatches->count()==3,"undo hatch");page->redo();
        check(toolbarHatches->count()==4&&read().defaults==custom,"redo hatch");
        dxSetup=showSettings(3);dxSetup->findChild<QPushButton*>("dxfDeleteHatch")->click();accept(dxSetup);
        check(read().defaults->hatches.empty()&&toolbarHatches->count()==3,"delete custom hatch");
        page->undo();page->undo();check(!read().defaults,"restore built-in hatches");
        dxSetup=showSettings(3);
        dxSetup->findChild<QComboBox*>("dxfHatchLine")->setCurrentIndex(2);
        dxSetup->findChild<QDoubleSpinBox*>("dxfDefaultSpacing")->setValue(4.);
        dxSetup->findChild<QComboBox*>("dxfDefaultRatio")->setEditText("1:3");
        dxSetup->reject();flush();check(!page->dirty(),"cancel defaults");
        dxSetup=showSettings(1);
        auto* grid=dxSetup->findChild<QTableWidget*>("dxfLayerGrid");
        check(grid&&grid->rowCount()==15&&grid->item(0,0)->text()=="0","template layer count");
        for(int i=1;i<15;++i)check(grid->item(i,0)->data(Qt::UserRole)==templateLayers.at(i-1),"layer order");
        check(!grid->horizontalScrollBar()->isVisible()&&!grid->verticalScrollBar()->isVisible(),"layer grid fit");
        if(!capture.isEmpty())check(window.grab().save(capture+".layers.png"),"capture layers");
        dxSetup->findChild<QComboBox*>("dxfHatchLine")->setCurrentIndex(2);
        dxSetup->findChild<QDoubleSpinBox*>("dxfDefaultSpacing")->setValue(4.);
        dxSetup->findChild<QComboBox*>("dxfDefaultRatio")->setEditText("1:3");
        dxSetup->findChild<QDoubleSpinBox*>("dxfLineScale")->setValue(2.5);
        accept(dxSetup);
        const auto defaults=read().defaults;
        check(read().lineScale==7.5,"custom scale in header");
        check(defaults&&defaults->ratio=="1:3"&&defaults->spacing==4.&&defaults->hatchLine=="DASHED","save defaults");
        page->undo();check(!read().defaults,"undo showSettings");
        dxSetup=showSettings(2);
        dxSetup->findChild<QPushButton*>("dxfEditStyle")->click();flush();
        auto* editStyle=window.findChild<QDialog*>("dxfDimensionDialog");
        check(editStyle,"edit existing style");editStyle->findChild<QDoubleSpinBox*>("dxfStyleScale")->setValue(1.75);
        accept(editStyle);accept(dxSetup);
        check(read().styles.value("Standard").scale==1.75,"edit persisted style");
        page->undo();check(read().styles.value("Standard").scale==1.,"undo persisted style");
        dxSetup=showSettings(2);
        if(!capture.isEmpty())check(window.grab().save(capture+".settings.png"),"capture showSettings");
        dxSetup->findChild<QPushButton*>("dxfAddStyle")->click();flush();
        auto* createStyle=window.findChild<QDialog*>("dxfDimensionDialog");
        check(createStyle,"dimension style");
        createStyle->findChild<QComboBox*>("dxfStyleName")->setEditText("DETAIL 2-1");
        createStyle->findChild<QDoubleSpinBox*>("dxfValueScale")->setValue(.5);
        accept(createStyle);accept(dxSetup);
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
        dxSetup=showSettings(4);
        auto* fontList=dxSetup->findChild<QListView*>("dxfFontList");
        auto* fontBox=dxSetup->findChild<QComboBox*>("dxfTextFont");
        check(fontBox&&fontList&&dxSetup->findChild<QPushButton*>("dxfLoadFont")->isEnabled(),"font picker");
        for(const auto& file:{"osifont-lgpl3fe.ttf","FreeMono.ttf","FreeSerif.ttf","FreeSans.ttf"}){
            const auto idx=fontBox->findData(file,Qt::UserRole+1);
            check(idx>=0&&!FontLibrary::instance().family(file).isEmpty(),"bundled font");
            fontList->setCurrentIndex(fontList->model()->index(idx,0));flush();
            const auto raw=QRawFont::fromFont(dxSetup->findChild<QLabel*>("dxfFontPreview")->font());
            check(raw.isValid()&&raw.familyName()==FontLibrary::instance().family(file),"preview family");
            for(const auto c:QStringLiteral("ŘČŮěšťžÄÖÜßÉŒçàŁŃźąЁёЯБЮØ±°"))
                check(raw.supportsCharacter(c),"missing glyph");
        }
        dxSetup->findChild<QComboBox*>("dxfTextHorizontal")->setCurrentIndex(1);
        dxSetup->findChild<QComboBox*>("dxfTextVertical")->setCurrentIndex(2);
        if(!capture.isEmpty())check(dxSetup->grab().save(capture+".fonts.png"),"font preview");
        accept(dxSetup);
        const auto textSetup=read();
        check(textSetup.defaults&&textSetup.defaults->face.file=="FreeSans.ttf"&&
              textSetup.defaults->textX==1&&textSetup.defaults->textY==2,"text defaults");
        dxSetup=showSettings(4);accept(dxSetup);check(!page->dirty(),"unchanged font settings");
        point("TEXT");flush();
        check(window.findChild<QPushButton*>("dxfLoadFont")&&window.findChild<QComboBox*>("dxfTextFont"),"font controls in text command");
        window.findChild<QDoubleSpinBox*>("dxfTextAngle")->setValue(31.);

        check(page->findChild<QToolButton*>("dxfLayers")->text()=="05-TEXT","text layer in toolbar");
        window.findChild<QLineEdit*>("dxfTextValue")->setText("Příčník Ø12");
        point("45;20");
        if(!capture.isEmpty())check(window.grab().save(capture+".text.png"),"capture text");
        confirmTool("Text");check(read().shapes.last().name=="Příčník Ø12"&&read().shapes.last().layer=="05-TEXT","Unicode text");
        const auto txt=read().shapes.last();
        check(txt.textX==1&&txt.textY==2&&txt.face.file=="FreeSans.ttf"&&txt.start==31.&&
              txt.points.first()==QPointF(45,20),"rotated centered text and style");
        page->undo();page->redo();check(read().shapes.last()==txt,"redo text");
        page->undo();page->undo();
        tool("Frame");point("210;0");
        auto frame=read();
        check(frame.shapes.size()==1&&frame.shapes.last().layer=="11-FRAME"&&frame.shapes.last().name=="ZE-FRAME-A4"&&
            frame.expand(frame.shapes.last()).size()>10,"native A4 frame");
        tool("Title");
        page->findChild<QLineEdit*>("dxfFieldnazev")->setText("Příčník");
        page->findChild<QLineEdit*>("dxfFielddocument.file_stem.&verze")->setText("DXF-014");
        point("210;0");auto sheet=read();
        check(sheet.shapes.size()==3&&sheet.shapes.last().layer=="12-TITLE"&&sheet.shapes.values()[1].layer=="13-BOM"&&sheet.shapes.last().name=="ZE-TITLE-CS","native title");
        auto content=sheet.expand(sheet.shapes.last());
        const auto contains=[&](QString label){return std::any_of(content.cbegin(),content.cend(),[&](const Shape& s){return s.name==label;});};
        check(contains("Příčník")&&contains("DXF-014")&&contains("1:1"),"populated title");
        check(std::any_of(content.cbegin(),content.cend(),[](const Shape& s){return s.kind==Kind::Spline;}),"native SVG logo");
        page->fit();flush();
        if(!capture.isEmpty()){
            check(window.grab().save(capture+".frame.png"),"capture frame");
            check(QFile::copy(page->file(),capture+".frame.dxf"),"frame fixture");
        }
        page->undo();page->redo();check(read().shapes.size()==3,"redo title");
        page->undo();page->undo();
        check(read().shapes.empty(),"undo frame");
        page->fit();flush();
        tool("Title");point("200;0");
        page->findChild<QLineEdit*>("dxfFieldnazev")->setText("Druhý");
        tool("Title");point("200;90");
        tool("Select");
        auto pair=read();
        check(pair.shapes.size()==4&&pair.shapes.last().attributes.value("NAME")=="Druhý"&&
            pair.shapes.last().name=="ZE-TITLE-CS","two independent insertions");
        const auto editAttributes=[&](QPointF point){
            auto* dialog=openProperties(point,"dxfAttributeDialog");
            auto* grid=dialog->findChild<QTableWidget*>("dxfAttributes");check(grid,"attribute grid");
            return std::pair{dialog,grid};
        };
        auto [header,values]=editAttributes({125,21});
        check(values->rowCount()==9&&values->item(0,1)->text()=="Příčník","title editor");
        values->item(0,1)->setText("Deska Ø12");
        accept(header);
        auto headers=read();
        check(headers.shapes.last().attributes.value("NAME")=="Druhý"&&
            headers.shapes.values().at(1).attributes.value("NAME")=="Deska Ø12","independent title value");
        accept(editAttributes({125,21}).first);check(!page->dirty(),"unchanged title");
        auto [list,cells]=editAttributes({62,67});
        check(cells->columnCount()==7&&cells->rowCount()==1,"parts list layout");
        const auto action=[&](QString name){
            auto* button=list->findChild<QPushButton*>(name);check(button&&button->isEnabled(),"row action");
            button->click();flush();
        };
        cells->item(0,0)->setText("2");cells->item(0,1)->setText("Šroub");cells->item(0,6)->setText("4");
        action("dxfAddRow");
        cells->item(1,0)->setText("1");cells->item(1,1)->setText("Deska");cells->item(1,4)->setText("S235");
        action("dxfRowUp");action("dxfRowDown");action("dxfRowUp");
        check(cells->item(0,1)->text()=="Deska"&&cells->item(1,1)->text()=="Šroub","move rows");
        action("dxfAddRow");action("dxfRemoveRow");
        if(!capture.isEmpty())check(window.grab().save(capture+".bom.png"),"BOM capture");
        accept(list);
        auto rows=read();
        check(rows.shapes.size()==5&&rows.shapes.first().attributes.value("ITEM")=="1"&&
            rows.shapes.last().attributes.value("NAME")=="Šroub"&&rows.shapes.last().points.first()==QPointF(190,70),
            "BOM row positions");
        if(!capture.isEmpty())check(QFile::copy(page->file(),capture+".attributes.dxf"),"attribute fixture");
        auto [again,tableRows]=editAttributes({62,77});
        check(tableRows->rowCount()==2&&tableRows->currentRow()==1,"reopen from upper row");
        tableRows->item(1,1)->setText("cancel");again->reject();flush();check(!page->dirty(),"cancel row edits");
        page->undo();check(read().shapes==headers.shapes,"undo table edit");
        page->redo();check(read().shapes==rows.shapes,"redo table edit");
        if(!capture.isEmpty())check(window.grab().save(capture+".table.png"),"table display");
        auto reedited=rows;
        reedited.shapes.last().attributes["QTY"]="9";
        Drawing reread;
        check(reread.read(reedited.write())&&!reread.unhandled&&reread.shapes==reedited.shapes,
            "reload then change only an attribute");
        if(!capture.isEmpty()){
            QFile fixture(capture+".updated.dxf");check(fixture.open(QIODevice::WriteOnly)&&fixture.write(reedited.write())>0,"edited fixture");
        }
        auto [removeDialog,removeGrid]=editAttributes({62,77});
        removeDialog->findChild<QPushButton*>("dxfRemoveRow")->click();
        check(removeGrid->rowCount()==1,"remove existing row");
        accept(removeDialog);
        check(read().shapes.size()==4,"commit removed row");page->undo();
        rows.shapes.remove(rows.shapes.firstKey());
        auto& changed=rows.shapes.last();
        changed.attributes["QTY"]="8";changed.start=45.;changed.radius=changed.span=2.;
        Drawing rewritten;
        check(rewritten.read(rows.write())&&!rewritten.unhandled&&rewritten.shapes.size()==4&&
            rewritten.shapes.last().attributes.value("QTY")=="8","rewrite attribute sequences");
        if(!capture.isEmpty()){
            QFile fixture(capture+".transformed.dxf");check(fixture.open(QIODevice::WriteOnly)&&fixture.write(rows.write())>0,"rotated fixture");
        }
        contextAction({62,77},"Explode");confirmTool("Explode");
        const auto parts=read();
        check(std::any_of(parts.shapes.cbegin(),parts.shapes.cend(),[](const auto& part){
            return part.kind==Kind::Text&&part.name=="Šroub"&&part.attributeTag.isEmpty();
        }),"explode attributed row into literal text");
        page->undo();
        for(int i=0;i<4;++i)page->undo();
        check(read().shapes.empty(),"undo title and BOM pairs");
        page->findChild<QLineEdit*>("dxfFieldnazev")->setText("Příčník");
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
            check(doc.shapes.size()==2&&doc.shapes.last().name=="ZE-TITLE-"+locale&&doc.shapes.last().radius==2.&&
                doc.shapes.first().name=="ZE-BOM-"+locale&&doc.shapes.first().attributes.size()==7&&
                doc.shapes.last().attributes.size()==9,
                "localized title family");
            const auto members=doc.expand(doc.shapes.last());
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
        check(outline->styleSheet()==ortho->styleSheet()&&outline->styleSheet().contains("#00cff5"),"azure format toggle");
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
        check(read().lineScale==8.,"line scale follows paper scale");
        tool("Frame");point("0;0");tool("Title");point("0;0");
        tool("Rectangle");point("-320;260");point("-100;420");confirmTool("Rectangle");
        tool("Circle");point("-180;340");point("35");confirmTool("Circle");
        accept(configureHatch());
        toolbarHatches->setCurrentIndex(0);
        tool("Hatch");
        window.findChild<QComboBox*>("dxfHatchPattern")->setCurrentIndex(3);
        point("-300;320");confirmTool("Hatch");
        const auto newHatch=read().shapes.last();
        check(newHatch.kind==Kind::Hatch&&newHatch.name=="ZC_CROSS"&&newHatch.start==37.5&&
              newHatch.radius==9.&&newHatch.hatchLine=="DASHED"&&!newHatch.outline().isEmpty(),"custom hatch geometry");
        page->undo();page->undo();
        toolbarHatches->setCurrentIndex(2);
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
        check(balloon->findChild<QLineEdit*>("dxfItemNumber")->text()=="1","visible first balloon number");
        balloon->findChild<QLineEdit*>("dxfItemNumber")->setText("12");
        confirmTool("Balloon");
        const auto numbered=read();check(numbered.shapes.last().attributes.value("ITEM")=="12"&&numbered.expand(numbered.shapes.last()).last().name=="12","balloon attribute");
        tool("Balloon");balloon=window.findChild<QDialog*>("dxfBalloonDialog");
        check(balloon->findChild<QLineEdit*>("dxfItemNumber")->text()=="13","next balloon");balloon->reject();flush();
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
            page->undo();check(ratio->currentText()=="1:2","undo line and sheet scale");
        }
        for(int i=0;i<7;++i)page->undo();
        check(read().shapes.empty(),"undo sheet contents");
        outline->click();setRatio("1:1");

        page->fit();
        tool("Ellipse");point("100;60");point("140;90");point("88;76");confirmTool("Ellipse");
        const auto oval=read().shapes.last();
        check(oval.kind==Kind::Ellipse&&length(oval.at(0)-QPointF(140,90))<1.e-7&&
              length(oval.at(.25)-QPointF(88,76))<1.e-7&&oval.span==360.,"rotated DXF ellipse");
        page->undo();
        tool("EllipticalArc");point("100;60");point("140;90");point("88;76");point("180;120");
        rightClick({88,76});point("94;68");confirmTool("EllipticalArc");
        const auto partial=read().shapes.last();
        check(partial.kind==Kind::Ellipse&&length(partial.at(0)-QPointF(88,76))<1.e-7&&
              length(partial.at(1)-QPointF(140,90))<1.e-7&&std::abs(partial.span-270.)<1.e-7,"elliptical arc direction and radial projection");
        const auto ovalContacts=lineContacts({180,120},oval);
        check(ovalContacts.size()==2&&lineContacts({180,120},partial).size()==1,"trimmed ellipse tangencies");
        for(auto q:ovalContacts){
            const auto v=q-QPointF(100,60);
            const QPointF x(.8,.6),y(-.6,.8);
            const auto gradient=x*(QPointF::dotProduct(v,x)/2500.)+y*(QPointF::dotProduct(v,y)/400.);
            check(std::abs(QPointF::dotProduct(gradient,q-QPointF(180,120)))<1.e-7&&
                  std::abs(QPointF::dotProduct(gradient,v)-1)<1.e-7,"exact ellipse tangent equation");
        }
        const auto mirrored=partial.moved(reflected({0,0},{1,0}));
        check(length(mirrored.at(0)-QPointF(140,-90))<1.e-7&&length(mirrored.at(1)-QPointF(88,-76))<1.e-7,"ellipse reflection");
        page->undo();page->redo();check(read().shapes.last()==partial,"ellipse redo");page->undo();
        tool("Arc");point("100;60");point("120;60");rightClick({100,120});point("100;120");confirmTool("Arc");
        auto clockwise=read().shapes.last();
        check(clockwise.kind==Kind::Arc&&std::abs(clockwise.span-270)<1.e-7&&length(clockwise.at(0)-QPointF(100,80))<1.e-7,"clockwise projected endpoint");
        page->undo();
        tool("Polyline");point("20;15");point("60;15");rightClick({80,35});point("80;35");
        point("60;55");rightClick({20,55});point("20;55");confirmTool("Polyline");
        const auto curvedChain=read().shapes.last();
        check(curvedChain.kind==Kind::Polyline&&curvedChain.points.size()==5&&
              std::abs(curvedChain.bulges[1]-std::tan(qDegreesToRadians(22.5)))<1.e-9&&
              std::abs(curvedChain.bulges[2]-curvedChain.bulges[1])<1.e-9&&curvedChain.bulges[3]==0.&&
              length(primitives(curvedChain)[1].points.first()-QPointF(60,35))<1.e-7,"line and consecutive tangent DXF arcs");
        page->undo();
        tool("Polyline");
        for(auto p:{"20;15","230;15","245;30","245;115","230;130","20;130","5;115","5;30","20;15"})point(p);
        confirmTool("Polyline");
        tool("Rectangle");point("72;48");point("@106;49");confirmTool("Rectangle");
        for(auto p:{"31;40","31;105","219;40","219;105"}){tool("Circle");point(p);point("9");confirmTool("Circle");}
        tool("Dimension");point("5;115");point("245;115");point("245;150");
        tool("Select");mouse({40,40},{40,40});
        auto d=read();
        check(d.shapes.size()==7&&d.current=="21-CUT"&&d.shapes.last().kind==Kind::Dimension&&
              d.shapes.last().layer=="06-DIM"&&d.shapes.first().closed,"layers, contour, dimension");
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
        for(bool rotate:{true,false}){
            key(Qt::Key_Escape);tool("Array");click({40,40});
            auto* type=window.findChild<QComboBox*>("dxfArrayType");check(type,"array types");
            type->setCurrentIndex(1);
            window.findChild<QSpinBox*>("dxfInstances")->setValue(4);
            window.findChild<QDoubleSpinBox*>("dxfAngle")->setValue(rotate?360.:-180.);
            window.findChild<QCheckBox*>("dxfRotateCopies")->setChecked(rotate);
            point("11;40");if(!rotate)point("31;40");
            check(!page->dirty(),"array preview is private");
            confirmTool("Array");const auto polar=read();
            check(polar.shapes.size()==10,"circular count includes original");
            for(int i=1;i<=3;++i){
                const double a=qDegreesToRadians((rotate?90.:-60.)*i);
                auto s=polar.shapes.values().at(6+i);
                check(s.kind==Kind::Circle&&length(s.points.first()-QPointF(11+20*std::cos(a),40+20*std::sin(a)))<1.e-7,
                      "full and signed partial circle positions");
            }
            page->undo();page->redo();check(read().shapes==polar.shapes,"polar redo");
            page->undo();check(read().shapes.size()==7,"polar undo");
        }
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
        tool("Select");contextAction({63,74},"Explode");confirmTool("Explode");
        check(read().shapes.last().kind==Kind::Circle,"explode block");page->undo();
        tool("ThreePointArc");point("190;65");point("210;65");point("200;75");confirmTool("ThreePointArc");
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
        auto* categories=picker->findChild<QTreeWidget*>("fileManagerFiles");
        check(categories,"symbol categories missing");
        QTreeWidgetItem* conventions{};
        for(int i=0;i<categories->topLevelItemCount();++i){
            auto* row=categories->topLevelItem(i);
            if(row->isHidden()||!row->data(0,Qt::UserRole+3).toBool())continue;
            const auto directory=QFileInfo(row->data(0,Qt::UserRole).toString()).fileName();
            if(directory=="drawing-conventions")conventions=row;
        }
        check(conventions,"missing drawing conventions category");
        categories->itemDoubleClicked(conventions,0);flush();
        auto* variants=selectFile(symbolFile);
        const auto thumbnail=categories->currentItem()->data(0,Qt::UserRole+4).toString();
        check(thumbnail.endsWith("ZE-PROJECTION-METHOD.symz.png")&&QFileInfo(thumbnail).isFile(),
              "DXF did not reuse the symbol thumbnail");
        check(variants->count()==3,"projection variants and model space");
        const auto key3="ZE-PROJECTION-METHOD-THIRD_ANGLE";
        chooseBlock(variants,variants->findData(key3));
        check(!picker->findChild<QLabel*>("dxfBlockPreview")->pixmap().isNull(),"symbol preview");
        if(!capture.isEmpty())check(window.grab().save(capture+".picker.png"),"capture picker");
        accept(picker);
        setRatio("1:2");ortho->setChecked(true);point("50;50");click({55,75});ortho->setChecked(false);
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
        point(page->findChild<QToolButton*>("dxfLine")->text());flush();
        entry->setText("12;");recall(Qt::Key_Escape);flush();
        check(entry->text().isEmpty()&&!window.findChild<QDialog*>("dxfLineDialog"),"command line Escape");
        Shape circle{Kind::Circle,{{0,0}}};
        circle.radius=5;
        check(!offsetShape(circle,-5)&&offsetShape(circle,2)->radius==7.,"circle offsets");
        const auto arc=through({3,0},{0,3},{-3,0});
        check(arc&&length(offsetShape(*arc,-1)->at(.5)-QPointF(0,2))<1.e-7,"arc offset");
        const Shape line45{Kind::Line,{{0,0},{10,10}}};
        check(length(offsetShape(line45,std::sqrt(2.))->points.first()-QPointF(-1,1))<1.e-7,"line offset");
        const auto split=trimParameters(circle,{{Kind::Line,{{-10,0},{10,0}}}});
        check(split.size()==3&&length(trimInterval(circle,split[1],split[2]).at(.5)-QPointF(0,-5))<1.e-7,"analytic trim");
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
        const QByteArray foreignLabel="0\nMTEXT\n10\n18\n20\n-3\n40\n2\n71\n5\n1\n36.00\n";
        const QByteArray foreignDimension="0\nDIMENSION\n2\n*D1\n70\n32\n10\n36\n20\n-3\n13\n0\n23\n0\n14\n36\n24\n0\n";
        const QByteArray drawingWithPicture="0\nSECTION\n2\nBLOCKS\n0\nBLOCK\n2\n*D1\n70\n1\n10\n0\n20\n0\n"
            "0\nLINE\n10\n0\n20\n-3\n11\n36\n21\n-3\n"+foreignLabel+
            "0\nENDBLK\n0\nENDSEC\n0\nSECTION\n2\nENTITIES\n0\nLINE\n10\n0\n20\n0\n11\n36\n21\n0\n"+
            foreignDimension+"0\nENDSEC\n0\nEOF\n";
        Drawing picture;
        check(picture.read(drawingWithPicture)&&picture.unhandled==0&&picture.dimensionPictures.size()==1&&
            picture.shapes.size()==1&&!picture.completeModel,"read-only external dimension");
        const auto pictureParts=picture.expand(picture.dimensionPictures.first());
        check(pictureParts.size()==2&&pictureParts.last().kind==Kind::Text&&pictureParts.last().name=="36.00"&&
            pictureParts.last().points[0]==QPointF(18,-3)&&pictureParts.last().textX==1&&pictureParts.last().textY==2,
            "dimension picture position and formatting");
        picture.shapes.first().points[0]={5,7};
        const auto pictureBytes=picture.write();
        check(pictureBytes.contains(foreignLabel)&&pictureBytes.contains(foreignDimension)&&picture.read(pictureBytes)&&
            picture.dimensionPictures.size()==1&&picture.expand(picture.dimensionPictures.first())==pictureParts,
            "preserve foreign dimension while editing a line");
        auto formatted=drawingWithPicture;
        formatted.replace("36.00","36.00\\PREF");
        check(picture.read(formatted)&&picture.dimensionPictures.empty()&&picture.unhandled>0,
            "unsupported dimension picture must not display a partial value");
        // Exercise idle pointer traffic with many visible curves. No edits or hover selection.
        auto dense=settings;
        for(int i=0;i<20000;++i){
            const auto x=double(i%200),y=double(i/200);
            dense.shapes.insert(dense.next++,Shape{Kind::Line,{{x,y},{x+.75,y+.5}}});
        }
        QFile large(directory.filePath("dense.dxf"));
        check(large.open(QIODevice::WriteOnly)&&large.write(dense.write())>0,"dense fixture");
        large.close();
        DxfEditor stress(ApplicationSettings{},&window);
        stress.resize(page->size());stress.show();
        check(stress.load(large.fileName(),false),"dense load");flush();
        canvas=stress.findChild<QWidget*>("dxfCanvas");check(canvas,"dense canvas");
        const auto initial=canvas->grab().toImage();
        QElapsedTimer motion;motion.start();
        for(int i=0;i<60;++i){
            const QPointF p(canvas->width()*(.2+.01*i),canvas->height()*.5);
            QMouseEvent move(QEvent::MouseMove,p,canvas->mapToGlobal(p),Qt::NoButton,Qt::NoButton,Qt::NoModifier);
            application.sendEvent(canvas,&move);application.processEvents();
        }
        std::cerr<<"DXF idle moves 20k x60 ms "<<motion.elapsed()<<'\n';
        check(canvas->grab().toImage()==initial&&!stress.dirty(),"idle motion changed the drawing");
        QKeyEvent selectAll(QEvent::KeyPress,Qt::Key_A,Qt::ControlModifier);
        application.sendEvent(canvas,&selectAll);
        motion.restart();
        key(Qt::Key_Delete);flush();
        auto* many=window.findChild<QTableWidget*>("dxfDeleteSelection");
        check(many&&many->rowCount()==20000,"dense deletion list count");
        many->scrollToBottom();flush();
        check(many->item(many->rowCount()-1,3),"dense deletion list last row");
        std::cerr<<"DXF open deletion list 20k ms "<<motion.elapsed()<<'\n';
        many->scrollToTop();flush();
        check(many->item(0,3)&&many->findChildren<QToolButton*>().size()<100,"dense deletion list recycling");
        const auto pendingCount=many->rowCount();
        many->cellWidget(0,1)->findChild<QPushButton*>()->click();flush();
        check(many->rowCount()==pendingCount-1&&!stress.dirty(),"dense exclusion");
        key(Qt::Key_Escape);flush();key(Qt::Key_Escape);flush();
        check(!stress.dirty()&&canvas->grab().toImage()==initial,"dense deletion cancel");
        auto* denseLine=stress.findChild<QToolButton*>("dxfLine");
        auto* denseEntry=stress.findChild<QLineEdit*>("dxfCoordinates");
        check(denseLine&&denseEntry,"dense drawing inputs");
        denseLine->click();flush();
        for(const auto p:{"10;5","185;80"}){
            denseEntry->setText(p);QMetaObject::invokeMethod(denseEntry,"returnPressed");
        }
        confirmTool("Line");
        const auto denseEdited=canvas->grab().toImage();
        check(stress.dirty()&&denseEdited!=initial,"dense line confirmation did not update drawing");
        stress.undo();flush();
        check(!stress.dirty()&&canvas->grab().toImage()==initial,"dense undo pixel mismatch");
        stress.redo();flush();
        check(stress.dirty()&&canvas->grab().toImage()==denseEdited,"dense redo pixel mismatch");
        // Close a tab with an active command whose dialog is owned by the main window.
        application.sendEvent(canvas,&selectAll);
        key(Qt::Key_Delete);flush();
        check(window.findChild<QDialog*>("dxfDeleteDialog"),"pending command at editor shutdown");
        std::cerr<<"DXF verification passed\n";
        return 0;
    } catch(const std::exception& e) {
        std::cerr<<"DXF verification failed: "<<e.what()<<'\n';
        return 1;
    }
}
}
