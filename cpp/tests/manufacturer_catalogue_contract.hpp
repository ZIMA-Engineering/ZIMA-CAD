#pragma once
#include "manufacturer_catalogue.hpp"
#include <QNetworkProxy>
#include <QDirIterator>
#include <QJsonDocument>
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
    const auto item=find("0011-ITEM");
    const auto hiwin=find("01-HIWIN");
    check(item.fullPackage && item.package["parts"].toInt()==225 && item.packageRoot=="03-MODULAR-SYSTEMS",
          "Signed ITEM package or archive prefix missing");
    check(hiwin.fullPackage && hiwin.package["parts"].toInt()==71 && hiwin.packageRoot=="04-GUIDE-RAILS",
          "Signed HIWIN package or archive prefix missing");
    auto skf=find("01-SKF");
    const auto bearings=find("08-BEARINGS");
    check(skf.parent==bearings.id && !skf.url.isEmpty(),"Supplier missing");
    const auto rejects=[](const auto& fn) {
        try { fn();return false; } catch(const std::exception&){return true;}
    };
    auto invalidPackage=item;
    invalidPackage.package.insert("asset","../invalid.zip");
    check(rejects([&]{(void)packageFiles(invalidPackage);}),"Unsafe asset name accepted");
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
        QSettings local(meta,QSettings::IniFormat);
        for(const auto* lang:{"cs","en","de","fr","ru","pl","it","es"}){
            const auto key=QStringLiteral("Directory/Label/")+lang;
            check(local.contains(key)==skf.labels.contains(lang)&&local.value(key).toString()==skf.labels.value(lang).toString(),
                  "Supplier metadata must preserve only published labels");
        }
        local.setValue("Directory/Label/cs","Moje ložiska");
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
        // A pre-package installation has metadata but no product files.
        auto legacy=item;
        legacy.package={};
        legacy.fullPackage=false;
        const auto oldItem=importFolder(root,destination,{legacy},legacy.id,allow).first();
        const auto localIndex=oldItem+"/0000-index/metadata.ini";
        {QSettings local(localIndex,QSettings::IniFormat);local.setValue("Directory/Label/cs","Moje ITEM");}
        tree=show(Action::UpdateFolder,oldItem);
        check(tree->topLevelItemCount()==1,"Missing ITEM package was not offered as an update");
        close(QDialogButtonBox::Ok);
        const auto parts=[&](const QString& folder) {
            QStringList files;
            QDirIterator it(folder,{"*.prtz"},QDir::Files,QDirIterator::Subdirectories);
            while(it.hasNext())files.append(it.next());
            return files;
        };
        const auto installed=parts(oldItem);
        check(installed.size()==item.package["parts"].toInt() &&
              !QFileInfo::exists(oldItem+"/0000-index/overview.ini") &&
              QSettings(localIndex,QSettings::IniFormat).value("Directory/Label/cs").toString()=="Moje ITEM",
              "ITEM import missed profiles or overwrote the local label");
        QFile edited(installed.first());
        check(edited.open(QIODevice::WriteOnly) && edited.write("local edit")==10,"Cannot edit profile fixture");
        edited.close();
        check(QFile::remove(installed.last()),"Cannot remove fixture profile");
        auto published=item;
        published.package.insert("revision",2);
        check(updateFolder(root,oldItem,published,allow) && edited.open(QIODevice::ReadOnly) &&
              edited.readAll()=="local edit" && QFileInfo::exists(installed.last()) &&
              !updateFolder(root,oldItem,published,allow),"Package update lost local edits or was not idempotent");
        edited.close();
        // Simulate an earlier supplier Part and a local file whose name
        // first appears in the next package. Only the former is replaceable.
        const auto relative=[&](const QString& file){return QDir(oldItem).relativeFilePath(file);};
        const auto read=[](const QString& file) {
            QFile f(file);check(f.open(QIODevice::ReadOnly),"Cannot read package fixture");return f.readAll();
        };
        const auto write=[](const QString& file,const QByteArray& data) {
            QFile f(file);check(f.open(QIODevice::WriteOnly)&&f.write(data)==data.size(),"Cannot write package fixture");
        };
        const auto marker=QDir(oldItem).filePath(recordPath);
        auto record=QJsonDocument::fromJson(read(marker)).object();
        auto hashes=record["files"].toObject();
        const auto original=relative(installed.first()),collision=relative(installed.at(1));
        hashes[original]=QString(64,'a');
        hashes.remove(collision);
        record["files"]=hashes;
        write(marker,QJsonDocument(record).toJson());
        const auto custom=oldItem+"/My-local-part.prtz";
        write(custom,"own part");
        write(installed.at(1),"local collision");
        const auto expected=packageFiles(item).value(original);
        for(int rev:{3,4}) {
            published.package.insert("revision",rev);
            check(updateFolder(root,oldItem,published,allow)&&!expected.isEmpty()&&read(installed.first())==expected&&
                  read(custom)=="own part"&&read(installed.at(1))=="local collision"&&
                  !QJsonDocument::fromJson(read(marker)).object()["files"].toObject().contains(collision)&&
                  !updateFolder(root,oldItem,published,allow),"Incorrect supplier replacement or local file ownership");
        }
        tree=show(Action::Add,root);
        const auto itemRows=tree->findItems("ITEM",Qt::MatchRecursive|Qt::MatchExactly);
        check(itemRows.size()==1,"ITEM unavailable in Add");
        tree->setCurrentItem(itemRows.first());
        close(QDialogButtonBox::Ok);
        check(parts(root+"/0011-ITEM").size()==installed.size(),"Fresh ITEM import is incomplete");
        const auto verifyMirror=[&](const QString& folder,const Entry& entry){
            const auto files=packageFiles(entry);
            int count=0,logos=0,pages=0;
            QDirIterator it(folder,QDir::Files|QDir::Hidden,QDirIterator::Subdirectories);
            while(it.hasNext()) {
                QFile f(it.next());
                const auto name=QDir(folder).relativeFilePath(f.fileName());
                if(name==recordPath)continue;
                check(files.contains(name) && f.open(QIODevice::ReadOnly),"Unexpected or unreadable installed file");
                const auto data=f.readAll();
                check(data==files.value(name),"Installed file differs from signed archive");
                if(name.endsWith("/logo-text.svg"))++logos;
                if(name.endsWith(".html")) {
                    check(data.contains("http-equiv=\"refresh\"") && data.contains("url=https://"),
                          "Expected original manufacturer redirect");
                    ++pages;
                }
                ++count;
            }
            check(count==files.size() && pages>0 && logos>0 && files.contains("0000-index/logo.png") &&
                  parts(folder).size()==entry.package["parts"].toInt(),"Incomplete supplier mirror");
            std::cout<<entry.directory.toStdString()<<": "<<count<<" verified files, "<<pages
                     <<" redirects, "<<logos<<" SVG logos\n";
        };
        verifyMirror(root+"/0011-ITEM",item);
        const auto fresh=importFolder(root,root,list,hiwin.id,allow).first();
        verifyMirror(fresh,hiwin);
        auto prior=hiwin;
        prior.package={};
        prior.fullPackage=false;
        const auto oldHiwin=importFolder(root,destination,{prior},prior.id,allow).first();
        check(updateFolder(root,oldHiwin,hiwin,allow),"HIWIN upgrade failed");
        verifyMirror(oldHiwin,hiwin);
        const auto pinned=oldItem+"/0000-index/overview.ini";
        {QSettings local(pinned,QSettings::IniFormat);local.setValue("Overview/Url","https://example.org/mine");}
        check(updateFolder(root,oldItem,item,allow) &&
              QSettings(pinned,QSettings::IniFormat).value("Overview/Url").toString()=="https://example.org/mine",
              "Supplier update replaced a custom website");
    }
    std::cout<<"Signed manufacturer catalogue, GUI cancel/import, custom location, move, conflicts, "
                 "repeated update, protection, local edits and category import passed\n";
}
}
