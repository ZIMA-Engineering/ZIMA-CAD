#pragma once
#include "manufacturer_catalogue.hpp"
#include <QNetworkProxy>
#include <QStandardPaths>
#include <QSettings>
#include <QTemporaryDir>
#include <QDialogButtonBox>
#include <QPushButton>
#include <QTreeWidget>
#include <QTest>
#include <QElapsedTimer>

namespace {
void verify_manufacturer_download(QApplication& app,bool live) {
    using namespace zima::app::manufacturers;
    QStandardPaths::setTestModeEnabled(true);
    QTemporaryDir tmp;
    check(tmp.isValid(),"Missing catalogue sandbox");
    const auto root=tmp.path(), destination=tmp.filePath("Moji dodavatelé");
    check(QDir().mkpath(destination),"Local destination failed");
    QFile data(":/zima/manufacturers.json");
    check(data.open(QIODevice::ReadOnly),"Missing catalogue");
    const auto raw=data.readAll();
    const auto list=verifiedCatalogue(raw);
    const auto find=[&](const QString& name){
        for (const auto& entry:list)if(entry.directory==name)return entry;
        throw std::runtime_error("Catalogue fixture missing");
    };
    auto skf=find("01-SKF");
    const auto bearings=find("08-BEARINGS");
    check(skf.parent==bearings.id && !skf.url.isEmpty(),"Supplier missing");
    const auto rejects=[](const auto& fn) {
        try { fn();return false; } catch(const std::exception&){return true;}
    };
    auto modified=raw;
    modified.replace("01-SKF","01-ABC");
    check(rejects([&]{(void)verifiedCatalogue(modified);}),"Modified catalogue accepted");
    const Writable allow=[](const QString&){return true;};
    const Writable deny=[](const QString&){return false;};
    check(rejects([&]{(void)importFolder(root,destination,list,skf.id,deny);}),"Read-only folder accepted");
    check(rejects([&]{(void)importFolder(root,QDir(root).absoluteFilePath(".."),list,skf.id,allow);}),"Outside folder accepted");
    if (!live)QNetworkProxy::setApplicationProxy(QNetworkProxy(QNetworkProxy::HttpProxy,"127.0.0.1",1));
    QWidget owner;
    owner.resize(1200,820);owner.show();
    int changes=0;
    const auto show=[&](Action action,const QString& folder){
        openBrowser(&owner,&owner,root,folder,"cs",action,allow,[&]{++changes;});
        QTreeWidget* tree=nullptr;
        QElapsedTimer timer;
        timer.start();
        while (timer.elapsed()<20000) {
            app.processEvents();
            tree=owner.findChild<QTreeWidget*>("manufacturerCatalogueTree");
            if (tree && tree->topLevelItemCount()>0)break;
            QTest::qWait(10);
        }
        check(tree && tree->topLevelItemCount()>=(action==Action::Add?19:1),"Catalogue tree not loaded");
        return tree;
    };
    const auto close=[&](QDialogButtonBox::StandardButton button){
        auto* box=owner.findChild<QDialogButtonBox*>();
        check(box && box->button(button)->isEnabled(),"Catalogue button not ready");
        box->button(button)->click();
        QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
        app.processEvents();
    };
    auto* tree=show(Action::Add,destination);
    check(tree->findItems("Ložiska",Qt::MatchExactly).size()==1,"Localized category missing");
    if (live) {
        bool online=false;
        for(auto* label:owner.findChildren<QLabel*>())
            if(label->text().contains("Select a folder to add"))online=true;
        check(online,"Live GitHub request fell back to cached data");
    }
    close(QDialogButtonBox::Cancel);
    check(!changes && QDir(destination).isEmpty(),"Cancel wrote data");
    tree=show(Action::Add,destination);
    const auto rows=tree->findItems("SKF",Qt::MatchRecursive|Qt::MatchExactly);
    check(rows.size()==1,"Manufacturer not found");
    tree->setCurrentItem(rows.first());
    close(QDialogButtonBox::Ok);
    const auto path=destination+"/01-SKF";
    check(changes==1 && QFileInfo::exists(path+"/0000-index/catalogue.json") &&
        !QFileInfo::exists(destination+"/08-BEARINGS"),"Parent/sibling copied or marker missing");
    check(rejects([&]{(void)importFolder(root,destination,list,skf.id,allow);}),"Duplicate accepted");
    const auto moved=tmp.filePath("Přejmenováno");
    check(installedFolders(root)==QStringList{path} && QDir().rename(path,moved) &&
          installedFolders(root)==QStringList{moved},"Moved record not recovered");
    const auto meta=moved+"/0000-index/metadata.ini",link=moved+"/0000-index/overview.ini";
    check(!updateFolder(root,moved,skf,allow),"Unchanged item updated");
    {
        QSettings local(meta,QSettings::IniFormat);local.setValue("Directory/Label/cs","Moje ložiska");
    }
    QFile example(moved+"/local.txt");
    check(example.open(QIODevice::WriteOnly) && example.write("test")==4,"Sample data");
    example.close();
    skf.labels["cs"]="New";skf.labels["en"]="New supplier";skf.url="https://example.org/new";
    check(rejects([&]{updateFolder(root,moved,skf,deny);}),"Read-only update allowed");
    check(updateFolder(root,moved,skf,allow),"Update failed");
    check(QSettings(meta,QSettings::IniFormat).value("Directory/Label/cs").toString()=="Moje ložiska" &&
          QSettings(meta,QSettings::IniFormat).value("Directory/Label/en").toString()=="New supplier" &&
          QSettings(link,QSettings::IniFormat).value("Overview/Url").toString()==skf.url &&
          example.open(QIODevice::ReadOnly) && example.readAll()=="test","Local change lost");
    check(!updateFolder(root,moved,skf,allow),"Repeated update made changes");
    const auto folders=importFolder(root,destination,list,bearings.id,allow);
    check(folders.size()>=4 && installedFolders(root).size()==folders.size()+1,
          "Whole category did not include supplier folders");
    if(live) {
        tree=show(Action::UpdateFolder,moved);
        check(tree->topLevelItemCount()==1,"Single-folder check inspected other suppliers");
        close(QDialogButtonBox::Ok);
        check(QSettings(link,QSettings::IniFormat).value("Overview/Url").toString()==find("01-SKF").url,
              "Single-folder update lost published URL");
        check(updateFolder(root,moved,skf,allow),"Update fixture");
        tree=show(Action::CheckAll,root);
        check(tree->topLevelItemCount()==1,"Global check included unchanged suppliers");
        close(QDialogButtonBox::Ok);
        check(!updateFolder(root,moved,find("01-SKF"),allow) &&
              QSettings(meta,QSettings::IniFormat).value("Directory/Label/cs").toString()=="Moje ložiska",
              "Global update lost local name or did not finish");
    }
    std::cout<<"Signed manufacturer catalogue, GUI cancel/import, custom location, move, conflicts, "
                 "repeated update, protection, local edits and category import passed\n";
}
}
