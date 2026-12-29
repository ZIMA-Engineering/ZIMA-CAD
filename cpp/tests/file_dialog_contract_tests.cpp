#include "file_dialog.hpp"
#include "resource_icon.hpp"
#include <QApplication>
#include <QFileDialog>
#include <QFileSystemModel>
#include <QAbstractProxyModel>
#include <QElapsedTimer>
#include <QLineEdit>
#include <QListView>
#include <QStandardPaths>
#include <QPalette>
#include <QTemporaryDir>
#include <QTimer>
#include <QDir>
#include <QSettings>
#include <QWidget>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace {
void check(bool value,const char* message) {
    if(!value)throw std::runtime_error(message);
}
}
int main(int argc,char** argv) {
    QApplication application(argc,argv);
    try {
        using zima::app::mapped_drive_name;
        check(mapped_drive_name("X:/",R"(\Device\LanmanRedirector\;X:000000000001\cad\Projects)")=="X:  Projects (cad)"&&
              mapped_drive_name("U:/",R"(\Device\Mup\host\Library)")=="U:  Library (host)"&&
              mapped_drive_name("D:/",R"(\\server\Engineering\Storage)")=="D:  Storage (server)"&&
              mapped_drive_name("S:/",R"(\Device\Mup\;LanmanRedirector\;S:123\server\Části)")=="S:  Části (server)"&&
              mapped_drive_name("C:/",R"(\Device\HarddiskVolume3)").isEmpty()&&
              mapped_drive_name("Z:/",R"(\Device\Mup\;Z:123)").isEmpty(),"Incorrect network drive caption");
        QTemporaryDir directory;
        check(directory.isValid(),"Cannot create file-dialog fixture");
        for(int i=0;i<512;++i)
            std::ofstream((directory.path()+QString("/part-%1.prtz").arg(i)).toStdString())<<"{}";
        const auto target=directory.path()+"/selected.PRTZ";
        const QString library=directory.filePath("structural");QDir().mkpath(library+"/0000-index");QSettings metadata(library+"/0000-index/metadata.ini",QSettings::IniFormat);
        const QStringList languages{"cs","en","de","fr","ru"},labels{"Konstrukční oceli","Structural steels","Baustähle","Aciers de construction","Конструкционные стали"};
        for(int index=0;index<languages.size();++index)metadata.setValue("Directory/Label/"+languages[index],labels[index]);metadata.sync();
        std::ofstream(target.toStdString())<<"{}";
        QWidget parent;parent.resize(600,400);parent.show();
        QWidget child(&parent);
        const auto working=QUrl::fromLocalFile(library);
        const auto root=directory.filePath("ZC root");
        check(QDir().mkpath(root),"Missing ZC root");
        application.setProperty("zimaCadRoot",root);
        for(const QString name:{"wing-a.stp","wing-b.STP","wing-c.step","wing-d.STEP","wing-e.StEp"})
            std::ofstream(directory.filePath(name).toStdString())<<"";
        for(int mode=0;mode<3;++mode) {
            parent.setProperty("instanceWorkingDirectory",mode==1?directory.path():library);
            bool places=false,filters=true,drive_names=false,drive_places=false;
            QTimer::singleShot(500,&parent,[&] {
                auto* dialog=qobject_cast<QFileDialog*>(QApplication::activeModalWidget());
                if(!dialog)return;
                auto* sidebar=dialog->findChild<QListView*>("sidebar");
                const auto urls=dialog->sidebarUrls();
                const auto current=mode==1?QUrl::fromLocalFile(directory.path()):working;
                const auto home=QUrl::fromLocalFile(QDir::homePath());
                places=sidebar&&urls.size()>=4&&urls[3]==QUrl::fromLocalFile(root)&&urls.count(urls[3])==1&&
                    urls[1]==home&&urls[2]==current&&urls.count(home)==1&&urls.count(current)==1&&
                    (mode!=1||!urls.contains(working))&&dialog->directory().absolutePath()==directory.path();
                for(const auto place:{QStandardPaths::DownloadLocation,QStandardPaths::DesktopLocation,QStandardPaths::DocumentsLocation}) {
                    const auto path=QStandardPaths::writableLocation(place);
                    if(!path.isEmpty()&&QFileInfo(path).isDir())places&=urls.contains(QUrl::fromLocalFile(path));
                }
                {
                    auto* proxy=dialog->proxyModel();
                    auto* files=proxy?qobject_cast<QFileSystemModel*>(proxy->sourceModel()):nullptr;
                    drive_names=files&&proxy->rowCount()>0;
                    drive_places=drive_names;
                    for(int i=0;files&&i<proxy->rowCount();++i){
                        const auto row=proxy->index(i,0);
                        const auto source=proxy->mapToSource(row);
                        const auto path=files->filePath(source);
                        const auto label=row.data().toString().trimmed();
                        const auto native=source.data().toString().trimmed();
                        const auto expected=zima::app::drive_display_name(path);
                        const auto fallback=native.isEmpty()?QDir::toNativeSeparators(path):native;
                        drive_names&=!label.isEmpty()&&
                            label==(expected==QDir::toNativeSeparators(path)?fallback:expected)&&
                            row.data(QFileSystemModel::FilePathRole).toString()==path;
#ifdef Q_OS_WIN
                        if(QFileInfo(path).isDir())drive_places&=urls.count(QUrl::fromLocalFile(path))==1;
#endif
                    }
                }
                if(mode==0) {
                    auto* proxy=dialog->proxyModel();
                    auto* files=qobject_cast<QFileSystemModel*>(proxy->sourceModel());
                    auto dir=proxy->mapFromSource(files->index(directory.path()));
                    int available=0;
                    for(int i=0;i<proxy->rowCount(dir);++i) {
                        auto item=proxy->index(i,0,dir);
                        if(item.data().toString().startsWith("wing-")&&(item.flags()&Qt::ItemIsEnabled))++available;
                    }
                    filters=available==5;
                }
                if(const auto out=qEnvironmentVariable("ZIMA_PLACES_CAPTURE");!out.isEmpty())
                    dialog->grab().save(out+QString("/places-%1.png").arg(mode));
                if(places) {
                    const auto click=[&](int row) {
                        const auto index=sidebar->model()->index(row,0);
                        return QMetaObject::invokeMethod(sidebar,"clicked",Qt::DirectConnection,
                            Q_ARG(QModelIndex,index)) &&
                            QFileInfo(dialog->directory().absolutePath())==QFileInfo(urls[row].toLocalFile());
                    };
                    places=click(1)&&click(2)&&click(3);
                }
                dialog->reject();
            });
            if(!mode)(void)zima::app::open_file(&child,"Import",directory.path(),"STEP (*.step *.stp)");
            if(mode==1)(void)zima::app::save_file(&child,"Save",directory.filePath("wing.prtz"),"Part (*.prtz)","prtz");
            if(mode==2)(void)zima::app::choose_directory(&child,"Directory",directory.path());
            check(places,"Home, working directory or ZIMA-CAD shortcut failed");
            check(filters,"STEP extension case filtered out");
            check(drive_names,"Computer has blank or incorrect drive labels");
            check(drive_places,"A drive is missing or repeated in Places");
        }
        for(const auto& name:QStringList{"part-23.prtz","Frame.02.asmz","Příruba.01.drwz","tool.7.toolz"}) {
            bool prefilled=false;
            QTimer::singleShot(200,&parent,[&] {
                auto* dialog=qobject_cast<QFileDialog*>(QApplication::activeModalWidget());
                if(!dialog)return;
                auto* edit=dialog->findChild<QLineEdit*>("fileNameEdit");
                prefilled=edit&&edit->text()==name;
                dialog->reject();
            });
            const auto selected=zima::app::save_file(&parent,"Save As",directory.filePath(name),
                "Documents (*."+QFileInfo(name).suffix()+")",QFileInfo(name).suffix());
            check(prefilled&&selected.isEmpty(),"Save As lost the filename or ignored Cancel");
        }
        const auto original=application.palette();
        for(int iteration=0;iteration<6;++iteration) {
            const int language=iteration%5;application.setProperty("zimaLanguage",languages[language]);
            auto palette=original;
            if(iteration%3==1) {
                palette.setColor(QPalette::Window,QColor("#25292e"));
                palette.setColor(QPalette::Base,QColor("#25292e"));
                palette.setColor(QPalette::Text,Qt::white);
                palette.setColor(QPalette::WindowText,Qt::white);
            }
            application.setPalette(palette);
            QTimer heartbeat;heartbeat.setInterval(20);
            QElapsedTimer elapsed;elapsed.start();
            int beats=0;bool icon=false,visited=false,label_seen=false;
            QObject::connect(&heartbeat,&QTimer::timeout,[&] {
                auto* dialog=qobject_cast<QFileDialog*>(QApplication::activeModalWidget());
                if(!dialog)return;
                ++beats;
                auto* proxy=dialog->proxyModel();
                auto* files=proxy?qobject_cast<QFileSystemModel*>(proxy->sourceModel()):nullptr;
                if(files) {
                    const auto folder=proxy->mapFromSource(files->index(library));if(folder.isValid()){label_seen=folder.data(Qt::DisplayRole).toString()==labels[language];check(files->filePath(proxy->mapToSource(folder))==library,"Localized label changed the real directory path");}
                    const auto index=files->index(target);
                    const auto actual=proxy->mapFromSource(index);
                    if(actual.isValid()) {
                        const auto value=qvariant_cast<QIcon>(actual.data(Qt::DecorationRole));
                        icon=!value.isNull()&&!value.pixmap(QSize(20,20)).isNull();
                        // Exercise the application's palette-aware cache while
                        // the filesystem gatherer continues filling the model.
                        check(!zima::app::resource_icon("part").isNull(),"Part icon is absent");
                        visited=true;
                    }
                }
                if(elapsed.elapsed()<2000)return;
                if(iteration%2==0)dialog->reject();
                else {
                    dialog->selectFile(target);
                    if(auto* edit=dialog->findChild<QLineEdit*>("fileNameEdit"))edit->setText(target);
                    QMetaObject::invokeMethod(dialog,"accept",Qt::DirectConnection);
                }
            });
            heartbeat.start();
            const auto selected=zima::app::open_file(&parent,"File selection regression",directory.path(),"Part (*.prtz *.PRTZ)");
            heartbeat.stop();
            check(visited&&icon&&beats>=20,"File selection did not remain responsive while idle");check(label_seen,"Open dialog did not use localized directory metadata");
            check(iteration%2==0?selected.isEmpty():selected==target,"File selection changed OK/Cancel behavior");
            application.processEvents();
        }
        application.setPalette(original);
        std::cout<<"Dense file selection: idle responsiveness, concurrent icon queries, uppercase extension, Light/Dark/Light and repeated OK/Cancel passed\n";
        return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
