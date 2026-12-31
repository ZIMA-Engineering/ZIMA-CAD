#include "file_manager_tab.hpp"
#include "storage_transfer.hpp"
#include "proe_tools.hpp"
#include <QThread>
#include "guide_snapshot.hpp"
#include "file_entry_geometry.hpp"
#include "thumbnail_image.hpp"
#include "file_manager_includes.hpp"
#include "native_file_icon.hpp"
#include "directory_metadata.hpp"
#include "branding_image.hpp"
#include "resource_icon.hpp"
#include <zima/ui/background_task.hpp>
#include <QPainter>

#include <QAction>
#include <QDesktopServices>
#include <QClipboard>
#include <QMimeData>
#include <QTextBrowser>
#include <QToolBar>
#include <QPersistentModelIndex>
#include <QHeaderView>
#include <QSlider>
#include <QSplitter>
#include <QScrollBar>
#include <QSortFilterProxyModel>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QKeyEvent>
#include <QHelpEvent>
#include <QToolTip>
#include <QStyle>
#include <QStyledItemDelegate>
#include <QMessageBox>
#include <QStyleOptionViewItem>
#include <QApplication>
#include <QCheckBox>
#include <QCursor>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QFileDialog>
#include <QFileSystemModel>
#include <QFontDatabase>
#include <QPlainTextEdit>
#include <QListWidget>
#include <QLineEdit>
#include <QLabel>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QMenu>
#include <QPushButton>
#include <QSettings>
#include <QTabBar>
#include <QTabWidget>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QtTest/QTest>
#include <QThread>
#include <QTimer>
#include <QComboBox>
#include <QToolButton>
#include <QStackedWidget>
#include <QTreeView>
#include <QTreeWidget>
#include <QWebEngineView>
#include <QWebEnginePage>

#include <iostream>
#include <memory>
#include <stdexcept>
#include <filesystem>

namespace {
class ItemGeometryProbe final : public QStyledItemDelegate {
public:
    zima::app::FileEntryGeometry geometry(QAbstractItemView* view,const QModelIndex& index)const {
        QStyleOptionViewItem option;option.initFrom(view);option.rect=view->visualRect(index);option.decorationSize=view->iconSize();initStyleOption(&option,index);
        return zima::app::file_entry_geometry(option,index,view);
    }
};
void check(bool condition,const char* message){if(!condition)throw std::runtime_error(message);}
void touch(const QString& path){QFile file(path);check(file.open(QIODevice::WriteOnly),"Cannot create synthetic file");file.write("synthetic");}
void verify_catalogue_rows(QApplication& application) {
    using namespace zima::app;
    QTemporaryDir fixture;
    check(fixture.isValid(),"Cannot create virtual rows fixture");
    check(QDir().mkpath(fixture.filePath("0000-index")),"Cannot create metadata directory");
    QSettings columns(fixture.filePath("0000-index/metadata.ini"),QSettings::IniFormat);
    columns.setValue("Directory/Version",3);
    columns.setValue("Directory/Parameters","standard,stock,mass");
    columns.sync();
    const auto source=fixture.filePath("Cylinder.asmz");
    touch(source);
    ApplicationSettings settings;
    settings.file_manager.default_view="files";
    FileManagerTab manager(settings,fixture.path());
    manager.resize(1200,700);manager.show();
    int reads=0,opens=0;
    bool copied{};
    FileManagerChoice choice;
    manager.native_parameters_requested=[&](const QString&) {
        ++reads;
        FileManagerNativeParameters sample;
        sample.document="cylinder";
        sample.variants={{"ID-A","old","A"},{"ID-B","other","B"}};
        sample.values={{"S","25"},{"SIZE","50"},{"standard","ISO"},{"stock","base"},{"mass","12"}};
        sample.order={"standard","stock","mass","S","SIZE"};
        sample.calculated_parameters={"stock","mass"};
        sample.variants[1].parameters={{"stock","B50"},{"mass","23"}};
        sample.relations="input(S, length)\nrequire(S >= 20)\nrequire(on_step(S,1,20))\n"
            "input(SIZE, length)\nif S <= 30\n require(one_of(SIZE,20,50,100))\n"
            "else\n require(one_of(SIZE,20,40,80))\nendif\nrequire(S <= 237)\n"
            "stock = \"B\" & SIZE & \"-\" & S\nmass = model.mass";
        sample.length_unit="mm";
        return sample;
    };
    manager.catalogue_requested=[&](const QString& path,const FileManagerChoice& picked,bool copy) {
        check(path==source,"Wrong catalogue source");
        ++opens;choice=picked;copied=copy;
    };
    manager.refresh_contents();application.processEvents();
    auto* tree=manager.findChild<QTreeWidget*>("fileManagerFiles");
    check(tree&&tree->topLevelItemCount()==1,"Missing row source");
    auto* generic=tree->topLevelItem(0);
    auto* toggle=manager.findChild<QToolButton*>("fileManagerVariants");
    check(generic->childCount()==2&&generic->isExpanded()&&toggle&&toggle->isVisible(),"Missing default variants");
    toggle->click();check(!generic->isExpanded(),"Collapse failed");
    toggle->click();check(generic->isExpanded()&&reads==1,"Unexpected re-read");
    auto* variant=generic->child(1);
    check(variant->text(5)=="ISO"&&variant->text(6)=="B50"&&variant->text(7)=="23"&&
          generic->child(0)->text(7).isEmpty(),"Incorrect inheritance of variant parameters");
    auto* stockFilter=manager.findChild<QLineEdit*>("fileManagerColumnFilter_6");
    check(stockFilter,"Missing stock filter");
    stockFilter->setText("base");application.processEvents();
    check(!generic->isHidden()&&variant->isHidden(),"Parent stock exposed unrelated variants");
    stockFilter->setText("b50");application.processEvents();
    check(!generic->isHidden()&&!variant->isHidden()&&generic->child(0)->isHidden(),"Variant stock filter failed");
    stockFilter->clear();application.processEvents();
    check(!variant->data(0,Qt::UserRole).isValid()&&!(variant->flags()&Qt::ItemIsUserCheckable),"Virtual row is a file");
    auto pos=tree->visualItemRect(variant).center();
    pos.setX(tree->columnViewportPosition(0)+64);
    QTest::mouseClick(tree->viewport(),Qt::LeftButton,Qt::NoModifier,pos);
    QTest::mouseDClick(tree->viewport(),Qt::LeftButton,Qt::NoModifier,pos);
    check(opens==1&&!copied&&choice.row=="ID-B"&&choice.inputs.isEmpty(),"Double click lost row identity");
    auto* field=manager.findChild<QLineEdit*>("fileManagerInput_S");
    auto* list=manager.findChild<QComboBox*>("fileManagerInput_SIZE");
    check(field&&list&&list->count()==3&&list->currentData().toString()=="50","Missing constraints");
    const auto wheel=[&](QWidget* target,int delta) {
        const auto center=target->rect().center();
        QWheelEvent event(center,target->mapToGlobal(center),{},{0,delta},Qt::NoButton,
            Qt::NoModifier,Qt::ScrollUpdate,false);
        QApplication::sendEvent(target,&event);
    };
    QApplication::setActiveWindow(&manager);
    field->setFocus();
    wheel(list,120);
    check(list->currentText()=="50","Hover wheel changed an unfocused drop-down");
    field->setText("20");
    wheel(field,-120);
    check(field->text()=="20","Went below range");
    wheel(field,60);
    check(field->text()=="20","Partial wheel increment");
    wheel(field,60);
    check(field->text()=="21"&&variant->text(6)=="B50-21"&&variant->text(7).isEmpty(),
        "Range wheel or live text failed");
    list->setFocus();
    wheel(list,120);
    check(list->currentData().toInt()==100&&variant->text(6)=="B100-21","Skipped a discrete option");
    wheel(list,120);
    check(list->currentData().toInt()==100,"List wrapped past the maximum");
    wheel(list,-120);
    field->setFocus();
    field->setText("237,0");
    wheel(field,120);
    check(field->text()=="237,0"&&list->findData(QString("50"))<0&&list->currentIndex()==-1&&
        list->currentText()=="50"&&variant->text(6).isEmpty(),"Stale or silently replaced dependent option");
    list->setCurrentIndex(0);
    check(variant->text(6)=="B20-237"&&reads==1,"Dependent stock failed or re-read the catalogue");
    QElapsedTimer changes;changes.start();
    for(int i=0;i<100;++i) {
        wheel(field,-120);wheel(field,120);
    }
    check(variant->text(6)=="B20-237"&&reads==1,"Repeated changes read or mutated another file");
    std::cout<<"Catalogue: 200 wheel events in "<<changes.elapsed()<<" ms, no additional model reads\n";
    manager.findChild<QPushButton*>("fileManagerCopyChoice")->click();
    check(opens==2&&copied&&choice.document=="cylinder"&&choice.row=="ID-B"&&choice.row_name=="other"&&
        choice.inputs.value("S")=="237"&&choice.inputs.value("SIZE")=="20","Wrong project copy");
    check(bool(choice.copy_published),"No catalogue draft reset");
    choice.copy_published();
    check(field->text()=="25"&&list->currentData().toInt()==50&&variant->text(6)=="B50"&&
          variant->text(7)=="23","Published copy failed to reset the draft");
    list->lineEdit()->setText("100");
    check(variant->text(6)=="B100-25","Typed list value not previewed");
    tree->setCurrentItem(generic);
    check(variant->text(6)=="B50"&&variant->text(7)=="23","Original variant not restored");
    manager.findChild<QPushButton*>("fileManagerOpenChoice")->click();
    check(opens==3&&!copied&&choice.row.isEmpty()&&choice.inputs.isEmpty(),"Stale configuration on parent");
    QTemporaryDir preferences;
    check(preferences.isValid(),"Missing catalogue language fixture");
    for(const auto* language:{"cs","en","de","fr","ru","it","pl"}) {
        QSettings ini(preferences.filePath("config.ini"),QSettings::IniFormat);
        ini.setValue("Application/Language",language);
        ini.setValue("Paths/Localization",QDir::current().filePath("config/localization"));
        ini.sync();
        const auto localized=ApplicationSettings::load(preferences.path());
        check(localized.language==language,"Catalogue language ignored");
        apply_application_translations(application,localized);
        toggle->click();
        check(toggle->text()==localized.qt_translations.value("Expand variants"),"Untranslated expand button");
        toggle->click();
        check(toggle->text()==localized.qt_translations.value("Collapse variants"),"Untranslated collapse button");
        manager.findChild<QLineEdit*>("fileManagerInput_S")->setText("237");
        check(manager.findChild<QLabel*>("fileManagerCatalogueResults")->text()==
            localized.qt_translations.value("The required condition is not satisfied."),"Untranslated constraints");
        check(manager.findChild<QPushButton*>("fileManagerOpenChoice")->text()==localized.qt_translations.value("Copy and open"),
            "Configured opening action untranslated");
        manager.findChild<QLineEdit*>("fileManagerInput_S")->setText("25");
    }
}
void verify_directory_loading(QApplication& application) {
    QTemporaryDir fixture;check(fixture.isValid(),"Cannot create loading fixture");
    QDir().mkpath(fixture.filePath("empty"));touch(fixture.filePath("part.prtz"));
    zima::app::ApplicationSettings settings;settings.file_manager.default_view="files";
    zima::app::FileManagerTab manager(settings,fixture.path());
    manager.resize(1000,700);manager.show();
    auto* activity=zima::ui::OperationActivity::find(&manager);
    check(activity,"File manager has no shared loading activity");
    const auto settle=[&]{QElapsedTimer timer;timer.start();while(activity->active()&&timer.elapsed()<4000){application.processEvents();QThread::msleep(5);}check(!activity->active(),"Directory scan did not retire loading activity");};
    settle();
    int reads{};bool saw_visible{},animated{};int angle=-1;
    QTimer observer;observer.setInterval(45);
    QObject::connect(&observer,&QTimer::timeout,&manager,[&]{
        if(!activity->overlay()->isVisible())return;
        saw_visible=true;const int next=activity->overlay()->property("activityAngle").toInt();
        animated|=angle>=0&&angle!=next;angle=next;
    });
    observer.start();
    manager.native_parameters_requested=[&](const QString&){
        ++reads;return zima::ui::run_background_task([]{
            QThread::msleep(450);zima::app::FileManagerNativeParameters result;
            result.values.insert("name","Current native value");return result;
        });
    };
    const auto palette=application.palette();
    for(bool dark:{false,true,false}) {
        auto next=palette;next.setColor(QPalette::Window,dark?QColor("#20262d"):QColor(Qt::white));application.setPalette(next);
        saw_visible=animated=false;angle=-1;manager.refresh_contents();settle();
        check(saw_visible&&animated,"Directory loading did not display and animate the shared activity");
        check(!activity->overlay()->isVisible(),"Directory activity remained after loading");
        check(manager.findChild<QTreeWidget*>("fileManagerFiles")->topLevelItemCount()==2,"Loading changed directory contents");
    }
    check(reads==3,"Directory loading repeated native metadata reads");
    manager.navigate(fixture.filePath("empty"));settle();
    check(manager.findChild<QTreeWidget*>("fileManagerFiles")->topLevelItemCount()==0,"Empty folder retained old rows");
    manager.navigate(fixture.path());settle();check(reads==3,"Navigation discarded valid native metadata cache");
    manager.native_parameters_requested=[](const QString&)->zima::app::FileManagerNativeParameters{throw std::runtime_error("synthetic read failure");};
    bool failed{};try{manager.refresh_contents();}catch(const std::runtime_error&){failed=true;}
    settle();check(failed&&!activity->overlay()->isVisible(),"Failed loading left activity running");
    manager.native_parameters_requested={};manager.refresh_contents();settle();
    application.setPalette(palette);
    std::cout<<"Directory loading: animated shared activity, Light/Dark/Light, completion, empty folder, cached navigation and exception cleanup passed\n";
}
void verify_checkbox_gestures(QApplication& application) {
    QTemporaryDir fixture;check(fixture.isValid(),"Cannot create checkbox fixture");
    for(int i=0;i<4;++i)touch(fixture.filePath(i==3?QString("file-3.txt"):QString("file-%1.prtz").arg(i)));
    zima::app::ApplicationSettings settings;settings.file_manager.default_view="files";
    zima::app::FileManagerTab manager(settings,fixture.path());
    manager.resize(1100,700);manager.show();application.processEvents();
    auto* table=manager.findChild<QTreeWidget*>("fileManagerFiles");
    check(table&&table->topLevelItemCount()==4,"Checkbox fixture rows missing");
    auto* batch=manager.findChild<QPushButton*>("fileManagerBatchRename");
    check(batch&&batch->isVisible()&&!batch->isEnabled(),"Batch rename must be visible and initially disabled");
    QStringList requested;
    manager.batch_file_rename_requested=[&](const QStringList& paths){requested=paths;};
    int opened{};manager.open_file_requested=[&](const QString&){++opened;};
    ItemGeometryProbe probe;
    const auto position=[&](int row,bool checkbox) {
        const auto index=table->indexFromItem(table->topLevelItem(row),0);
        const auto geometry=probe.geometry(table,index);
        return table->style()->subElementRect(checkbox?QStyle::SE_ItemViewItemCheckIndicator:
            QStyle::SE_ItemViewItemText,&geometry.content,table).center();
    };
    const auto mouse=[&](QEvent::Type type,QPoint at,Qt::KeyboardModifiers modifiers=Qt::NoModifier) {
        if(type==QEvent::MouseButtonPress)QTest::mousePress(table->viewport(),Qt::LeftButton,modifiers,at);
        else if(type==QEvent::MouseButtonRelease)QTest::mouseRelease(table->viewport(),Qt::LeftButton,modifiers,at);
        else QTest::mouseDClick(table->viewport(),Qt::LeftButton,modifiers,at);
        application.processEvents();
    };
    const auto click=[&](int row,bool checkbox,Qt::KeyboardModifiers modifiers=Qt::NoModifier) {
        const auto at=position(row,checkbox);
        mouse(QEvent::MouseButtonPress,at,modifiers);mouse(QEvent::MouseButtonRelease,at,modifiers);
    };
    const auto state=[&](int row){return table->topLevelItem(row)->checkState(0);};
    const auto clear=[&] {
        table->clearSelection();
        table->setCurrentItem(nullptr);
        for(int row=0;row<4;++row)table->topLevelItem(row)->setCheckState(0,Qt::Unchecked);
    };
    int selection_pass{};
    const auto select_pair=[&](Qt::KeyboardModifier modifier) {
        ++selection_pass;
        click(0,false);click(1,false,modifier);
        if(table->selectedItems().size()!=2)throw std::runtime_error("Real row clicks did not retain a pair: pass "+std::to_string(selection_pass)+" count "+std::to_string(table->selectedItems().size())+" current "+std::to_string(table->indexOfTopLevelItem(table->currentItem()))+" row0 "+std::to_string(table->topLevelItem(0)->isSelected())+" row1 "+std::to_string(table->topLevelItem(1)->isSelected()));
    };
    for(auto modifier:{Qt::ControlModifier,Qt::ShiftModifier}) {
        clear();select_pair(modifier);
        // Clicking the last selected row retains Qt's pressed/current index.
        // Programmatic setSelected alone did not reproduce the release toggle.
        for(int pass=0;pass<4;++pass) {
            const auto desired=pass%2?Qt::Unchecked:Qt::Checked;
            const auto at=position(1,true);
            mouse(QEvent::MouseButtonPress,at);
            check(state(0)==desired&&state(1)==desired,"Group checkbox press chose the wrong state");
            mouse(QEvent::MouseButtonRelease,at);
            check(state(0)==desired&&state(1)==desired,"Group checkbox release toggled the rows a second time");
            check(batch->isEnabled()==(desired==Qt::Checked),"Batch rename did not follow group clicks");
            if(pass==0){
                requested.clear();
                QTest::mouseClick(batch,Qt::LeftButton);
                check(requested==QStringList{fixture.filePath("file-0.prtz"),fixture.filePath("file-1.prtz")},
                    "Batch rename did not receive exactly the checked files in preview order");
            }
            check(state(2)==Qt::Unchecked&&state(3)==Qt::Unchecked&&table->selectedItems().size()==2,
                "Checkbox gesture changed unselected rows or selection");
        }
        // Both states of a mixed selection follow the checkbox actually clicked.
        clear();table->topLevelItem(0)->setCheckState(0,Qt::Checked);select_pair(modifier);
        click(0,true);check(state(0)==Qt::Unchecked&&state(1)==Qt::Unchecked,"Mixed group did not clear");
        table->clearSelection();table->topLevelItem(0)->setCheckState(0,Qt::Checked);select_pair(modifier);
        click(1,true);check(state(0)==Qt::Checked&&state(1)==Qt::Checked,"Mixed group did not check");
        clear();select_pair(modifier);click(1,true);
        const auto at=position(1,true);
        mouse(QEvent::MouseButtonDblClick,at);mouse(QEvent::MouseButtonRelease,at);
        check(state(0)==Qt::Checked&&state(1)==Qt::Checked&&!opened,
            "Checkbox double-click reversed the group or opened a file");
        // A consumed group release must not swallow the next ordinary click.
        click(2,false);click(2,true);check(state(2)==Qt::Checked&&table->selectedItems().size()==1,
            "Single checkbox failed after a group click");
        click(2,true);check(state(2)==Qt::Unchecked,"Single checkbox did not clear");
        clear();select_pair(modifier);
        for(auto desired:{Qt::Checked,Qt::Unchecked}) {
            QKeyEvent press(QEvent::KeyPress,Qt::Key_Space,Qt::NoModifier);
            QKeyEvent release(QEvent::KeyRelease,Qt::Key_Space,Qt::NoModifier);
            QApplication::sendEvent(table,&press);QApplication::sendEvent(table,&release);application.processEvents();
            check(batch->isEnabled()==(desired==Qt::Checked),"Batch rename did not follow Space");
            check(state(0)==desired&&state(1)==desired&&state(2)==Qt::Unchecked,
                "Space no longer toggles the selected checkbox group");
        }
    }
    clear();click(0,true);
    check(!batch->isEnabled(),"Single file enabled batch rename");
    click(1,true);click(3,true);
    check(!batch->isEnabled(),"Mixed file types enabled batch rename");
    click(3,true);check(batch->isEnabled(),"Removing the unsupported file did not restore batch rename");
    manager.reload_settings(settings);application.processEvents();
    check(!batch->isEnabled(),"Batch rename kept stale checked paths after reload");
    check(!opened,"Checkbox operations opened a file");
    for(int i=0;i<4;++i){QFile file(fixture.filePath(i==3?QString("file-3.txt"):QString("file-%1.prtz").arg(i)));check(file.open(QIODevice::ReadOnly)&&file.readAll()=="synthetic","Checkbox operation modified a file");}
    std::cout<<"File checkbox gestures: real Ctrl/Shift selection, repeated press/release, mixed states, double-click, single rows and Space passed\n";
}
QTreeWidget* open_source_group(zima::app::FileManagerTab& manager,bool factory=false){
    auto* button=manager.findChild<QToolButton*>(factory?"fileManagerFactoryCatalogues":"fileManagerCatalogues");
    auto* stack=manager.findChild<QStackedWidget*>("fileManagerSourceTrees");
    check(button&&!button->isHidden()&&stack,"Source group button missing");
    QTest::mouseClick(button,Qt::LeftButton);
    QApplication::processEvents();
    auto* tree=qobject_cast<QTreeWidget*>(stack->currentWidget());
    check(tree&&tree->objectName()==(factory?"fileManagerFactoryTree":"fileManagerUserTree")&&button->isChecked(),
          "Source button did not select its tree");
    return tree;
}
QPoint source_point(QTreeWidget* tree,int index){
    auto* source=tree->topLevelItem(0)->child(index);
    check(source,"Configured source missing in its group");
    tree->scrollToItem(source);
    const auto rect=tree->visualItemRect(source);
    check(!rect.isEmpty(),"Configured source is not visible in its tree");
    return rect.center();
}
void verify_storage_skips(const zima::app::ApplicationSettings& settings){
    QDialog owner;
    QPushButton upload(&owner);
    upload.setDefault(true);
    bool sent=false;
    QObject::connect(&upload,&QPushButton::clicked,&owner,[&]{sent=true;});
    zima::app::StorageSkippedList skipped(&owner);
    auto* button=skipped.findChild<QPushButton*>();
    auto* list=skipped.findChild<QTreeWidget*>();
    auto* filter=skipped.findChild<QLineEdit*>();
    check(button&&list&&filter&&skipped.isHidden(),"Empty STORAGE details should stay hidden");
    skipped.reset({QJsonObject{{"Path","Docs/Part "},{"Directory",true},{"Reason","trailing"}},
                   QJsonObject{{"Path","Docs/.directory"},{"Reason","hidden"}}});
    const auto& translations=settings.qt_translations;
    check(!skipped.isHidden()&&list->isHidden()&&button->text()==translations.value("Show skipped items"),
          "STORAGE details not initially collapsed or translated");
    button->click();
    check(!list->isHidden()&&list->topLevelItemCount()==2&&list->headerItem()->text(1)==translations.value("Reason")&&
          list->topLevelItem(0)->text(0)==QDir::toNativeSeparators("Docs/Part ")&&
          list->topLevelItem(0)->text(1)==translations.value("Entire folder: %1").arg(translations.value("Name ends in a space or period"))&&
          list->topLevelItem(1)->text(1)==translations.value("Name starts with a dot"),"Incorrect STORAGE item or reason");
    filter->setText("DIRECTORY");
    QTest::keyClick(filter,Qt::Key_Return);
    QTest::keyClick(list,Qt::Key_Enter);
    check(!sent,"Enter while filtering skipped items confirmed publishing");
    check(list->topLevelItem(0)->isHidden()&&!list->topLevelItem(1)->isHidden(),"STORAGE path filter failed");
    filter->setText(translations.value("Name ends in a space or period"));
    check(!list->topLevelItem(0)->isHidden()&&list->topLevelItem(1)->isHidden(),"STORAGE reason filter failed");
    button->click();
    check(filter->isHidden()&&list->isHidden(),"STORAGE list did not collapse");
    skipped.reset({});
    check(skipped.isHidden()&&!list->topLevelItemCount()&&filter->text().isEmpty(),"STORAGE retained stale exclusions");
    zima::app::StorageActivity activity(&owner);
    const auto path=QStringLiteral("Čepy/A&B/část<1>.prtz");
    const auto native=QDir::toNativeSeparators(path);
    for(const auto& [phase,key]:std::array{
            std::pair{"check","Checking %1"},std::pair{"folder","Creating folder %1"},
            std::pair{"upload","Uploading %1"},std::pair{"download","Downloading %1"}}){
        activity.record({{"Phase",phase},{"Index",1},{"Total",4},{"Path",path}});
        activity.flush();
        check(activity.isReadOnly()&&!activity.isHidden()&&
              activity.toPlainText().endsWith("1/4   "+translations.value(key).arg(native)),
              "Missing localized STORAGE progress or altered file name");
    }
    for(int i=1;i<=20000;++i){
        activity.record({{"Phase","upload"},{"Index",i},{"Total",20000},{"Path",QString::number(i)+".pdf"}});
        if(i%1000==0)activity.flush();
    }
    check(activity.document()->blockCount()==160&&activity.toPlainText().contains("20000/20000")&&
          !activity.toPlainText().contains("10000.pdf"),"STORAGE activity history is unbounded or stale");
    activity.reset();
    check(activity.isHidden()&&activity.toPlainText().isEmpty(),"STORAGE retained previous file names");
}

void verify_source_branding(QApplication& application) {
    QImage artwork(9*72,2*72,QImage::Format_ARGB32_Premultiplied);artwork.fill(Qt::white);QPainter art(&artwork);art.fillRect(0,72,artwork.width(),72,QColor("#20262d"));int column=0;
    for(const auto* root:{"formats","materials","symbols","templates","lib/01-ZIMA-CAD/01-SHEETMETAL","lib/01-ZIMA-CAD/02-NATIVE","lib/02-ENGINEERING-TABLES","lib/03-MANUFACTURERS","../www/0300-documentation"}) {
        const QString directory=QFileInfo(QString("config/%1/0000-index").arg(root)).absoluteFilePath();
        QSettings metadata(directory+"/metadata.ini",QSettings::IniFormat);
        for(const auto* language:{"cs","en","de","fr","ru"})check(!metadata.value(QString("Directory/Label/%1").arg(language)).toString().trimmed().isEmpty(),"Factory root metadata is missing a localized label");
        const QString image=directory+QLatin1Char('/')+metadata.value("Directory/Logo").toString();
        check(metadata.value("Directory/LogoMode")=="logo-text"&&QFileInfo(image).isFile()&&!QIcon(image).pixmap(32,32).isNull(),"Factory root metadata has no usable SVG logo");
        for(int row=0;row<2;++row)art.drawPixmap(column*72+4,row*72+4,QIcon(image).pixmap(64,64));++column;
    }
    art.end();QDir().mkpath("build/loft-audit");check(artwork.save("build/loft-audit/factory-source-icons.png"),"Factory source artwork inspection cannot save");
    QTemporaryDir temporary;check(temporary.isValid(),"Source branding fixture directory missing");
    const QString root=temporary.path(),logo=root+"/logo-only",text=root+"/logo-text",plain=root+"/plain",missing=root+"/missing-logo";
    for(const auto& directory:{root,logo,text,plain,missing})check(QDir().mkpath(directory+"/0000-index"),"Source branding fixture cannot create directory");
    const auto svg=[](const QString& path){QFile f(path);check(f.open(QIODevice::WriteOnly),"Source branding SVG cannot open");f.write("<svg xmlns='http://www.w3.org/2000/svg' width='300' height='48' viewBox='0 0 300 48'><rect width='300' height='48' fill='#80AA1A'/></svg>");};
    {
        const auto glyph=root+"/profile.svg";
        QFile file(glyph);
        check(file.open(QIODevice::WriteOnly),"Cannot create transparent profile icon");
        file.write("<svg xmlns='http://www.w3.org/2000/svg' width='50' height='50'><path fill='#606061' d='M5 5h40v40H5z'/></svg>");
        file.close();
        const auto render=[&](QString path,bool dark,bool withText){
            QPalette p;
            p.setColor(QPalette::Window,dark?Qt::black:Qt::white);
            return zima::app::branding_pixmap(path,{30,30},p,1,withText).toImage();
        };
        auto light=render(glyph,false,true);
        const auto dark=render(glyph,true,true);
        check(dark.pixelColor(15,15)==Qt::white&&dark.pixelColor(0,0).alpha()==0&&
              light.pixelColor(15,15)==QColor("#606061")&&light==render(glyph,false,true)&&
              light==render(glyph,true,false),"Profile ink or cache isolation failed");
        QFile symbol(root+"/cutout.svg");
        check(symbol.open(QIODevice::WriteOnly),"Cannot create cut-out symbol");
        symbol.write("<svg xmlns='http://www.w3.org/2000/svg' width='30' height='30'>"
                     "<rect x='2' y='2' width='26' height='26' fill='white' stroke='#606061' stroke-width='2'/></svg>");
        symbol.close();
        const auto contrast=render(symbol.fileName(),true,true);
        check(contrast.pixelColor(2,15)==Qt::white&&contrast.pixelColor(15,15)==Qt::black&&
              render(symbol.fileName(),false,true)==render(symbol.fileName(),false,false),"White cut-out lost its contrast");
        const auto color=root+"/color.svg";
        svg(color);
        check(render(color,true,true)==render(color,false,true),"Colored logo changed with theme");
    }
    svg(root+"/0000-index/logo.svg");svg(logo+"/0000-index/logo.svg");svg(text+"/0000-index/logo-text.svg");
    for(const auto& directory:{root,logo,text,missing}) {
        QSettings metadata(directory+"/0000-index/metadata.ini",QSettings::IniFormat);
        for(const auto* language:{"cs","en","de","fr","ru"})metadata.setValue(QString("Directory/Label/%1").arg(language),QString("Label %1").arg(language));
        if(directory==missing)metadata.setValue("Directory/Logo","absent.svg");metadata.sync();
    }
    zima::app::ApplicationSettings settings;settings.language="cs";settings.file_manager.default_view="files";
    settings.local_config_path=root+"/config.ini";
    {
        auto factory=settings;
        factory.file_manager.sources={{"sketch_equations","Sketch equations",plain,plain,true,true,true}};
        zima::app::FileManagerTab manager(factory,root);
        manager.resize(1000,700);manager.show();application.processEvents();
        const auto* group=open_source_group(manager,true)->topLevelItem(0);
        const auto icon=zima::app::resource_icon("sketch-equations").pixmap(24,24).toImage();
        check(group&&group->childCount()==1&&!icon.isNull()&&group->child(0)->icon(0).pixmap(24,24).toImage()==icon,
              "Sketch equations source lost its dedicated icon");
    }
    settings.file_manager.sources={{"custom-logo","Configured logo",logo,logo,true,false,false},
        {"custom-text","Configured text",text,text,true,false,false},{"plain","Configured plain",plain,plain,true,false,false},
        {"missing","Configured missing",missing,missing,true,false,false},{"unavailable","Unavailable",root+"/absent",root+"/absent",true,false,false}};
    zima::app::FileManagerTab tab(settings,root);tab.resize(1000,700);tab.show();application.processEvents();
    const auto original_palette=application.palette();
    for(const auto* language:{"cs","en","de","fr","ru"}) {
        settings.language=language;tab.reload_settings(settings);application.processEvents();
        auto* list=open_source_group(tab);
        auto* group=list->topLevelItem(0);
        check(group&&group->childCount()==5,"Source branding fixture tree contains the wrong sources");
        const QString label=QString("Label %1").arg(language);
        auto* home_button=tab.findChild<QToolButton*>("fileManagerHome");
        check(home_button&&home_button->text()!=label&&!home_button->text().isEmpty(),"Working Home adopted directory metadata");
        check(group->child(0)->text(0).isEmpty()&&group->child(0)->data(0,Qt::AccessibleTextRole)==label,"Logo-only source lost its localized accessible label");
        check(group->child(1)->text(0)==label&&group->child(3)->text(0)==label,"User source labels did not follow metadata language or missing-logo fallback");
        check(group->child(2)->text(0)=="Configured plain","Source without metadata lost its configured name");
        check(!group->child(4)->icon(0).isNull()&&group->child(4)->toolTip(0).contains(root+"/absent"),"Unavailable source lost its feedback");
        check(group->child(0)->toolTip(0).contains(label)&&group->child(0)->toolTip(0).contains(QDir::toNativeSeparators(logo)),"Branded source tooltip lost its label/path");
        for(bool dark:{false,true,false}) {
            auto palette=original_palette;palette.setColor(QPalette::Window,dark?QColor("#20262d"):QColor(Qt::white));palette.setColor(QPalette::WindowText,dark?QColor(Qt::white):QColor(Qt::black));
            application.setPalette(palette);application.processEvents();
            const auto home=zima::app::resource_icon("web-home").pixmap(24,24).toImage();
            check(home_button->icon().pixmap(24,24).toImage()==home,"Home source lost its fixed palette-aware house icon");
            QImage image(220,38,QImage::Format_ARGB32_Premultiplied);image.fill(Qt::transparent);QPainter painter(&image);
            QStyleOptionViewItem option;option.initFrom(list);option.rect=image.rect();option.widget=list;option.decorationSize=list->iconSize();
            list->itemDelegate()->paint(&painter,option,list->indexFromItem(group->child(0)));painter.end();
            int far_ink=0;for(int y=0;y<image.height();++y)for(int x=40;x<image.width();++x)if(image.pixelColor(x,y)==QColor("#80AA1A"))++far_ink;
            check(far_ink>500,"Source logo was missing or squeezed into a folder-sized square");
            for(int i=0;i<group->childCount();++i)
                check(list->visualItemRect(group->child(i)).height()>=30,"Source artwork was clipped");
        }
        const auto at=source_point(list,1);
        for(auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}){QMouseEvent e(type,at,QPointF(list->viewport()->mapToGlobal(at)),Qt::LeftButton,type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);QApplication::sendEvent(list->viewport(),&e);}application.processEvents();
        check(tab.current_directory()==QDir::cleanPath(text)&&list->currentItem()==group->child(1),"Branded source click lost navigation or selection");
    }
    application.setPalette(original_palette);application.processEvents();
    QSettings metadata(logo+"/0000-index/metadata.ini",QSettings::IniFormat);metadata.setValue("Directory/LogoMode","none");metadata.sync();tab.reload_settings(settings);
    auto* list=open_source_group(tab);
    check(list->topLevelItem(0)->child(0)->text(0)=="Label ru","Disabling source branding failed to restore its localized label");
    auto* toolbar=tab.findChild<QToolBar*>("fileManagerSourceToolbar");
    auto* trees=tab.findChild<QStackedWidget*>("fileManagerSourceTrees");
    auto* toggle=tab.findChild<QToolButton*>("fileManagerCatalogues");
    auto* standard=tab.findChild<QToolButton*>("fileManagerFactoryCatalogues");
    check(toolbar&&trees&&toggle&&toggle->isChecked()&&standard&&standard->isHidden()&&
          toolbar->geometry().bottom()+1==trees->y()&&trees->geometry().bottom()+1==toggle->y()&&
          toggle->geometry().bottom()+1==toggle->parentWidget()->height(),
          "Expected only the active tree and its group button below the toolbar");
    const auto current=tab.current_directory();
    QTest::keyClick(toggle,Qt::Key_Space);application.processEvents();
    check(toggle->isChecked()&&trees->currentWidget()==list&&tab.current_directory()==current,
          "Repeated group activation hid the tree or changed the current directory");
    for(int i=0;i<20;++i)settings.file_manager.sources.push_back({QString("extra-%1").arg(i),"Extra",plain,plain,true,true,false});
    tab.reload_settings(settings);tab.resize(1000,400);application.processEvents();
    list=open_source_group(tab);
    check(list->height()==trees->height()&&list->verticalScrollBar()->maximum()>0,
          "A long catalogue did not scroll inside the upper tree");
    check(list->viewport()->rect().contains(source_point(list,24)),"Last catalogue source is unreachable");
    const auto docs=QFileInfo("www/0300-documentation").absoluteFilePath();
    settings.file_manager.sources.push_back({"documentation","Guides",docs,docs,true,true,true});
    tab.resize(1100,850);tab.reload_settings(settings);application.processEvents();
    auto* factory=open_source_group(tab,true);
    auto* guide=factory->topLevelItem(0);
    check(guide->childCount()==1&&guide->child(0)->data(0,Qt::UserRole+400).toString().endsWith("logo-text.svg"),
          "Guide did not receive book artwork");
    check(open_source_group(tab)->topLevelItem(0)->childCount()==25&&!standard->isChecked()&&
          !factory->isVisible()&&tab.current_directory()==current,"Switching groups mixed sources or navigated away");
    // Exercise the shipped headings and artwork independently of the user's config.
    settings.file_manager.sources.clear();
    for(const auto* name:{"formats","materials","symbols","templates","lib/01-ZIMA-CAD/01-SHEETMETAL","lib/01-ZIMA-CAD/02-NATIVE",
                          "lib/03-MANUFACTURERS","../www/0300-documentation","lib/02-ENGINEERING-TABLES"}){
        const auto path=QDir::cleanPath(QDir("config").absoluteFilePath(name));
        const auto id=path.endsWith("02-ENGINEERING-TABLES")?QString("engineering_tables"):QFileInfo(path).fileName();
        settings.file_manager.sources.push_back({id,id,path,path,true,true,true});
    }
    settings.file_manager.sources.push_back({"shop","Workshop",plain,plain,true,false,false});
    tab.resize(1200,1020);
    const auto capture=qEnvironmentVariable("ZIMA_VERIFY_CATALOGUE_CAPTURE");
    tab.findChild<QSplitter*>("fileManagerSplitter")->setSizes({340,860});
    const auto panel=[&](const QString& name){
        if(!capture.isEmpty())check(tab.findChild<QWidget*>("fileManagerSourcePanel")->grab().save(capture+name+".png"),
                                    "Catalogue tree capture failed");
    };
    for(const auto* language:{"cs","en","de","fr","ru","it","pl"}){
        settings.language=language;
        {
            QSettings ini(settings.local_config_path,QSettings::IniFormat);
            ini.setValue("Application/Language",language);
            ini.setValue("Paths/Localization",QDir::current().absoluteFilePath("config/localization"));
        }
        const auto localized=zima::app::ApplicationSettings::load(root);
        zima::app::apply_application_translations(application,localized);
        verify_storage_skips(localized);
        tab.reload_settings(settings);application.processEvents();
        check(toggle->text()==localized.qt_translations.value("My sources"),"Group heading retained the previous language");
        auto* tables=tab.findChild<QToolButton*>("fileManagerEngineeringCatalogues");
        const auto& directory=settings.file_manager.sources.at(8).resolved_path;
        const auto label=zima::app::localized_directory_label(directory,language);
        check(tables&&tables->text()==label&&label!="02-ENGINEERING-TABLES","Missing localized engineering heading");
        check(!standard->icon().isNull()&&!tables->icon().isNull()&&!toggle->icon().isNull()&&
              trees->geometry().bottom()+1==standard->y()&&standard->geometry().bottom()+1==tables->y()&&
              tables->geometry().bottom()+1==toggle->y()&&toggle->geometry().bottom()+1==toggle->parentWidget()->height(),
              "Group buttons were separated by a second set of source rows");
        QTest::mouseClick(standard,Qt::LeftButton);application.processEvents();
        auto* common=qobject_cast<QTreeWidget*>(trees->currentWidget());
        check(common&&common->topLevelItem(0)->childCount()==8&&
              !common->topLevelItem(0)->icon(0).pixmap(24,24).isNull(),"Combined catalogue roots missing");
        for(int i=0;i<8;++i){
            const auto* child=common->topLevelItem(0)->child(i);
            const auto& source=settings.file_manager.sources.at(i);
            check(child->text(0)==zima::app::localized_directory_label(source.resolved_path,language,source.name)&&
                  !child->icon(0).pixmap(24,24).isNull(),
                  "Combined catalogue did not preserve source order, labels or artwork");
        }
        if(settings.language=="cs")panel("factory");
        QTest::keyClick(tables,Qt::Key_Return);application.processEvents();
        auto* selected=qobject_cast<QTreeView*>(trees->currentWidget());
        check(selected&&tables->isChecked()&&!standard->isChecked()&&!toggle->isChecked()&&
              tab.current_directory()==directory&&selected->currentIndex().data()==label&&
              selected->currentIndex().data(Qt::UserRole+400).toString().endsWith("logo-text.svg"),
              "Opening the engineering heading lost the directory label or artwork");
        QTabBar bar;
        bar.addTab(QString{});
        tab.update_document_tab(&bar,0);
        const auto title=localized.qt_translations.value("Soubory – %1").arg(label);
        check(!bar.tabIcon(0).isNull()&&bar.tabText(0)==title.left(60)&&bar.tabToolTip(0)==title&&
              bar.accessibleTabName(0)==title,"Tab artwork or name did not follow the localized directory");
        if(settings.language=="cs")panel("engineering");
    }
    settings.language="cs";
    {QSettings ini(settings.local_config_path,QSettings::IniFormat);ini.setValue("Application/Language","cs");}
    zima::app::apply_application_translations(application,zima::app::ApplicationSettings::load(root));
    tab.reload_settings(settings);
    for(const auto* theme:{"light","dark"}){
        settings.theme=theme;
        zima::app::apply_application_appearance(application,settings);
        application.processEvents();
        const auto* group=open_source_group(tab)->topLevelItem(0);
        const auto icon=group->icon(0).pixmap(24,24).toImage();
        check(!icon.isNull()&&icon==toggle->icon().pixmap(24,24).toImage()&&
              icon.pixelColor(12,11).blue()>icon.pixelColor(12,11).red()+80,
              "My sources must use the blue personal folder in the tree and group button");
        panel(QString("sources-")+theme);
    }
    settings.file_manager.sources.last().enabled=false;
    tab.reload_settings(settings);application.processEvents();
    auto* tables=tab.findChild<QToolButton*>("fileManagerEngineeringCatalogues");
    for(const auto* theme:{"light","dark","light"}){
        settings.theme=theme;
        zima::app::apply_application_appearance(application,settings);
        application.processEvents();
        auto* factory_tree=open_source_group(tab,true);
        check(!toggle->isVisible()&&standard->isVisible()&&tables->isVisible()&&
              trees->geometry().bottom()+1==standard->y()&&standard->geometry().bottom()+1==tables->y()&&
              tables->geometry().bottom()+1==tables->parentWidget()->height(),
              "The two default group buttons do not close the bottom of the tree");
        check(!factory_tree->topLevelItem(0)->icon(0).pixmap(24,24).isNull(),
              "Factory icon disappeared on theme switch");
        if(settings.theme=="dark")panel("factory-dark");
        QTest::mouseClick(tables,Qt::LeftButton,Qt::NoModifier,QPoint(9,tables->height()/2));
        application.processEvents();
        check(tables->isChecked()&&!standard->isChecked()&&!tables->icon().isNull()&&
              trees->currentWidget()->objectName()=="fileManagerSourceTree_engineering_tables",
              "Clicking the group icon did not switch the upper tree");
        if(settings.theme=="dark")panel("engineering-dark");
    }
    settings.file_manager.sources[8].enabled=false;
    tab.reload_settings(settings);application.processEvents();
    check(!tab.findChild<QToolButton*>("fileManagerEngineeringCatalogues")->isVisible(),
          "Disabled engineering shortcut still visible");
    zima::app::apply_application_translations(application,zima::app::ApplicationSettings::load());
    std::cout<<"Source branding: seven engineering headings, five languages, custom/factory metadata, Home exception, logo/logo-text/missing/disabled fallbacks, Light/Dark/Light and actual source navigation passed\n";
}
void verify_manufacturer_catalog(QApplication& application) {
    const QString root=QFileInfo("config/lib/03-MANUFACTURERS").absoluteFilePath();
    const auto original_palette=application.palette();
    const auto original_font=application.font();
    // The Windows offscreen plugin has no system font database. Use the same
    // bundled font as the other offscreen text oracles for readable evidence.
    if(application.platformName()=="offscreen") {
        const int id=QFontDatabase::addApplicationFont(":/zima/fonts/osifont-lgpl3fe.ttf");
        const auto families=QFontDatabase::applicationFontFamilies(id);
        check(!families.empty(),"Manufacturer catalog screenshot font is unavailable");
        application.setFont(QFont(families.front(),10));
    }
    zima::app::ApplicationSettings settings;settings.file_manager.default_view="files";
    settings.file_manager.sources={{"manufacturers","Manufacturer libraries",root,root,true,true,true}};
    zima::app::FileManagerTab manager(settings,QDir::currentPath());manager.resize(1200,900);manager.show();
    const std::array<QString,5> labels={"Knihovny výrobců","Manufacturer libraries","Herstellerbibliotheken",
        "Bibliothèques de fabricants","Библиотеки производителей"};
    const std::array<QString,5> pneumatics={"Pneumatika","Pneumatics","Pneumatik","Pneumatique","Пневматика"};
    int language_index=0;
    for(const auto* language:{"cs","en","de","fr","ru"}) {
        settings.language=language;manager.reload_settings(settings);application.processEvents();
        auto* manufacturers=manager.findChild<QToolButton*>("fileManagerManufacturerCatalogues");
        check(manufacturers&&manufacturers->isVisible()&&manufacturers->text()==labels[language_index]&&
              manager.findChild<QToolButton*>("fileManagerFactoryCatalogues")->isHidden(),
              "Manufacturer source did not follow the selected language or left an empty group");
        QTest::mouseClick(manufacturers,Qt::LeftButton);application.processEvents();
        check(manager.current_directory()==root,"Manufacturer source click did not navigate");
        auto* table=manager.findChild<QTreeWidget*>("fileManagerFiles");
        const auto category=table->findItems(pneumatics[language_index],Qt::MatchExactly);
        check(category.size()==1,"Localized category missing in manufacturer source");
        const auto path=category.front()->data(0,Qt::UserRole).toString();
        check(path==root+"/05-PNEUMATICS","Localized category changed its physical English path");
        // Inspect every starter category through the production File Manager.
        QFile manifest("tools/data/manufacturer-library.json");
        check(manifest.open(QIODevice::ReadOnly),"Manufacturer catalog mapping is unavailable");
        const auto entries=QJsonDocument::fromJson(manifest.readAll()).array();
        check(entries.size()==20,"Manufacturer starter categories missing");
        QStringList directories;
        for(const auto& entry:entries) {
            const auto directory=QDir(root).filePath(entry.toObject().value("directory").toString());
            check(QFileInfo(directory).isDir(),"Manufacturer catalog lost an imported directory");
            directories.push_back(directory);
        }
        for(const auto& directory:directories) {
            manager.navigate(directory);application.processEvents();
            for(int row=0;row<table->topLevelItemCount();++row) {
                const auto* item=table->topLevelItem(row);const auto child=item->data(0,Qt::UserRole).toString();
                if(!QFileInfo(child).isDir())continue;
                check(item->text(0)==zima::app::localized_directory_label(child,language),
                    "Manufacturer directory row ignored its selected-language metadata");
            }
        }
        manager.navigate(root+"/05-PNEUMATICS");application.processEvents();
        check(manager.current_directory()==root+"/05-PNEUMATICS","Empty categories cannot be opened");
        for(bool dark:{false,true,false}) {
            auto palette=original_palette;
            palette.setColor(QPalette::Window,dark?QColor("#20262d"):QColor(Qt::white));
            palette.setColor(QPalette::WindowText,dark?QColor(Qt::white):QColor(Qt::black));
            application.setPalette(palette);application.processEvents();
            check(!manufacturers->icon().pixmap(24,24).isNull(),"Manufacturer source icon disappeared after a theme change");
        }
        if(settings.language=="cs") {
            QDir().mkpath("build/drawing-sheet-20261204");
            check(manager.grab().save("build/drawing-sheet-20261204/manufacturer-library-cs.png"),"Manufacturer catalog screenshot could not be saved");
            manager.navigate(root+"/02-METAL-STOCK");
            for(bool dark:{false,true}) {
                auto palette=original_palette;
                for(auto role:{QPalette::Window,QPalette::Base,QPalette::Button})
                    palette.setColor(role,dark?QColor("#20262d"):QColor(Qt::white));
                for(auto role:{QPalette::WindowText,QPalette::Text,QPalette::ButtonText})
                    palette.setColor(role,dark?QColor("#eef2f6"):QColor(Qt::black));
                application.setPalette(palette);application.processEvents();
                check(manager.grab().save(QString("build/drawing-sheet-20261204/manufacturer-assets-native-%1.png")
                    .arg(dark?"dark":"light")),"Manufacturer logo screenshot could not be saved");
            }
            application.setPalette(original_palette);application.processEvents();
        }
        ++language_index;
    }
    application.setPalette(original_palette);application.setFont(original_font);application.processEvents();
    std::cout<<"Manufacturer library: source click, starter categories, English paths and Light/Dark/Light passed\n";
}
void verify_symbol_thumbnails(QApplication& application){
    const auto root=QString::fromStdString((std::filesystem::path(__FILE__).parent_path().parent_path().parent_path()/"config/symbols").generic_string());
    zima::app::ApplicationSettings settings;settings.file_manager.default_view="files";zima::app::FileManagerTab manager(settings,root);int checked=0;
    QDirIterator symbols(root,{"*.symz"},QDir::Files,QDirIterator::Subdirectories);while(symbols.hasNext()){const auto file=symbols.next();manager.navigate(QFileInfo(file).absolutePath());application.processEvents();auto* table=manager.findChild<QTreeWidget*>("fileManagerFiles");bool found=false;for(int row=0;row<table->topLevelItemCount();++row){auto* item=table->topLevelItem(row);if(item->data(0,Qt::UserRole).toString()!=file)continue;const auto preview=item->data(0,Qt::UserRole+4).toString();check(preview==zima::app::document_thumbnail_path(file)&&QImage(preview).size()==QSize(640,480)&&!item->icon(zima::app::file_preview_column).isNull(),"Factory symbol has no discoverable native thumbnail");found=true;}check(found,"Factory symbol is missing from File Manager");++checked;}check(checked==14,"Current factory symbol thumbnail coverage changed");
}
void verify_drawing_part_thumbnails(QApplication& application){
    QTemporaryDir fixture;check(fixture.isValid(),"Cannot create drawing thumbnail fixture");
    const auto part=fixture.filePath("shared.name.prtz"),drawing=fixture.filePath("shared.name.DRWZ");
    touch(part);touch(drawing);touch(fixture.filePath("unrelated.drwz"));
    const auto part_image=zima::app::document_thumbnail_path(part),drawing_image=zima::app::document_thumbnail_path(drawing);
    check(QDir().mkpath(QFileInfo(part_image).absolutePath()),"Cannot create thumbnail directory");
    QImage image(20,20,QImage::Format_RGB32);image.fill(Qt::red);check(image.save(part_image),"Cannot write Part thumbnail");
    image.fill(Qt::blue);check(image.save(drawing_image)&&image.save(fixture.filePath("0000-index/thumbnails/shared.name.png")),"Cannot write stale drawing previews");
    zima::app::ApplicationSettings settings;settings.file_manager.default_view="files";
    zima::app::FileManagerTab manager(settings,fixture.path());
    auto* table=manager.findChild<QTreeWidget*>("fileManagerFiles");
    const auto row=[&](const QString& name){for(int i=0;i<table->topLevelItemCount();++i)if(table->topLevelItem(i)->text(0)==name)return table->topLevelItem(i);throw std::runtime_error("Drawing thumbnail row is missing");};
    const auto preview=[&](const QString& name){return row(name)->data(0,Qt::UserRole+4).toString();};
    const auto rendered=[&](const QString& name){return row(name)->icon(zima::app::file_preview_column).pixmap(20,20).toImage();};
    const auto original_palette=application.palette();
    for(const auto* language:{"cs","en","de","fr","ru"}){
        settings.language=language;manager.reload_settings(settings);
        for(bool dark:{false,true,false}){
            auto palette=original_palette;palette.setColor(QPalette::Base,dark?QColor("#202020"):Qt::white);palette.setColor(QPalette::Text,dark?Qt::white:Qt::black);application.setPalette(palette);application.processEvents();
            manager.navigate(fixture.path());
            check(preview("shared.name.DRWZ")==part_image&&preview("shared.name.DRWZ")==preview("shared.name.prtz"),"Drawing did not prefer the same-name Part thumbnail");
            check(rendered("shared.name.DRWZ")==rendered("shared.name.prtz")&&rendered("shared.name.DRWZ").pixelColor(10,10)==QColor(Qt::red),"Drawing does not display the Part image");
            check(preview("unrelated.drwz").isEmpty(),"Part thumbnail leaked to another drawing");
            check(row("shared.name.DRWZ")->icon(0).cacheKey()!=row("shared.name.prtz")->icon(0).cacheKey(),"Shared preview replaced the distinct file-type icons");
        }
    }
    application.setPalette(original_palette);application.processEvents();
    image.fill(Qt::green);check(image.save(part_image),"Cannot update Part thumbnail");manager.navigate(fixture.path());
    check(rendered("shared.name.DRWZ").pixelColor(10,10)==QColor(Qt::green),"Drawing retained a stale cached Part preview");
    const auto configured=fixture.filePath("custom.png");image.fill(Qt::yellow);check(image.save(configured),"Cannot write configured Part thumbnail");
    {QSettings metadata(fixture.filePath("0000-index/metadata.ini"),QSettings::IniFormat);metadata.setValue("Files/shared.name.prtz/Thumbnail","custom.png");metadata.sync();}
    manager.navigate(fixture.path());check(preview("shared.name.DRWZ")==configured&&preview("shared.name.prtz")==configured,"Drawing ignored the Part's configured thumbnail");
    check(QFile::remove(part),"Cannot remove fixture Part");manager.navigate(fixture.path());
    check(preview("shared.name.DRWZ")==drawing_image,"Drawing without its Part lost its existing preview fallback");
    touch(part);check(QFile::remove(part_image)&&QFile::remove(configured)&&QFile::remove(fixture.filePath("0000-index/thumbnails/shared.name.png")),"Cannot remove fixture Part previews");manager.navigate(fixture.path());
    check(preview("shared.name.DRWZ")==drawing_image,"Part without a thumbnail hid the drawing's existing preview");
    std::cout<<"Drawing thumbnails: same-name Part, distinct type icons, refresh, configured preview, missing Part/image fallbacks, five languages and Light/Dark/Light passed\n";
}
void verify_compact_action_row(zima::app::FileManagerTab& first,QApplication& application) {
    auto* slider=first.findChild<QSlider*>("fileManagerThumbnailSize");
    const auto original_size=first.size();
    // Start beyond the translated minimum and the splitter's initial allocation.
    // Otherwise Qt may clamp the first resize and the pane grows by less than 400.
    first.resize(std::max(3000,first.minimumSizeHint().width()+400),original_size.height());
    application.processEvents();
    const int initialWidth=slider->width();
    first.resize(first.width()+400,original_size.height());application.processEvents();
    check(slider->width()>=initialWidth+300,"Thumbnail slider did not grow with the file pane");
    int previous=slider->geometry().right();
    for(const char* name:{"fileManagerNewDirectory","fileManagerCopy","fileManagerMove","fileManagerBatchRename","fileManagerDelete"}) {
        auto* button=first.findChild<QPushButton*>(name);
        check(button&&button->x()>previous&&button->width()<=button->sizeHint().width()+2,"File action order or compact width is incorrect");
        check(slider->geometry().center().y()==button->geometry().center().y(),"File action row alignment changed");previous=button->geometry().right();
    }
    check(slider->width()>300,"Thumbnail slider did not receive the available width");
    first.resize(original_size);application.processEvents();
}
void verify_context_extension_filter(QApplication& application) {
    for (const char* language : {"cs", "en", "de", "fr", "ru"}) {
        QTemporaryDir fixture; const auto root=fixture.filePath("files"); QDir().mkpath(root+"/0000-index");
        for (const auto* name : {"first.LOG", "second.log", "keep.txt", "noextension"}) touch(root+"/"+name);
        {QSettings policy(root+"/0000-index/filters.ini",QSettings::IniFormat);policy.setValue("Filters/Hide",QStringList{"*.tmp"});policy.setValue("Filters/InheritGlobal",false);policy.setValue("custom/keep","authored");policy.sync();}
        {QSettings config(root+"/config.ini",QSettings::IniFormat);config.setValue("Application/Language",language);
         config.setValue("Paths/Localization",QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath("../../config/localization"));config.sync();}
        auto settings=zima::app::ApplicationSettings::load(root);settings.file_manager.default_view="files";
        check(settings.language==language&&settings.qt_translations.contains("Přidat do filtru (%1)"),"Extension filter language catalogue unavailable");
        zima::app::apply_application_translations(application,settings);
        zima::app::apply_application_appearance(application,settings);
        zima::app::FileManagerTab manager(settings,root);manager.resize(1200,800);manager.show();application.processEvents();
        auto* files=manager.findChild<QTreeWidget*>("fileManagerFiles");
        const auto row=[&](const QString& name){for(int i=0;i<files->topLevelItemCount();++i)if(files->topLevelItem(i)->text(0)==name)return files->topLevelItem(i);return static_cast<QTreeWidgetItem*>(nullptr);};
        const auto visible=[&](const QString& name){const auto* item=row(name);return item&&!item->isHidden();};
        const auto invoke=[&](const QString& name,bool enabled,bool trigger){
            auto* item=row(name);check(item,"Filter fixture file missing");files->clearSelection();files->setCurrentItem(item);files->scrollToItem(item);application.processEvents();
            bool inspected=false;
            QTimer::singleShot(0,[&]{auto* menu=manager.findChild<QMenu*>("fileManagerComponentMenu");check(menu,"File context menu missing");auto* action=menu->findChild<QAction*>("fileManagerFilterExtension");
                check(action&&action->isEnabled()==enabled,"Extension filter action has incorrect availability");
                if(enabled)check(action->text()==settings.qt_translations.value("Přidat do filtru (%1)").arg("*.log")&&action->toolTip()==settings.qt_translations.value("Skrýt soubory odpovídající %1 v tomto adresáři.").arg("*.log"),"Extension filter label is not localized or has the wrong pattern");
                inspected=true;if(trigger)action->trigger();menu->close();});
            files->customContextMenuRequested(files->visualItemRect(item).center());check(inspected,"File context menu was not inspected");application.processEvents();
        };
        invoke("noextension",false,false);invoke("first.LOG",true,true);
        check(!visible("first.LOG")&&!visible("second.log")&&visible("keep.txt"),"Extension filter did not immediately hide matching siblings");
        {QSettings policy(root+"/0000-index/filters.ini",QSettings::IniFormat);check(policy.value("Filters/Hide").toStringList()==QStringList{"*.tmp","*.log"}&&!policy.value("Filters/InheritGlobal").toBool()&&policy.value("custom/keep")=="authored","Extension filter lost existing policy or unrelated metadata");}
        manager.navigate(QDir(root).absoluteFilePath(".."));manager.navigate(root);check(!visible("second.log"),"Extension filter did not survive navigation");
        manager.findChild<QToolButton*>("fileManagerFilters")->click();auto* editor=manager.findChild<QDialog*>("fileManagerFiltersDialog");check(editor,"Filter editor missing");
        editor->findChild<QPlainTextEdit*>("fileManagerHiddenPatterns")->setPlainText("*.tmp");editor->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();application.processEvents();
        check(visible("first.LOG")&&visible("second.log"),"Removing the context rule did not restore files");
        settings.file_manager.sources.push_back({"readonly","Read only",root,root,true,true,false});manager.reload_settings(settings);invoke("first.LOG",false,false);
        check(QFileInfo::exists(root+"/first.LOG")&&QFileInfo::exists(root+"/second.log"),"Filtering modified the original files");
    }
    zima::app::apply_application_translations(application,zima::app::ApplicationSettings::load());
    zima::app::apply_application_appearance(application,zima::app::ApplicationSettings{});
    std::cout<<"Extension context filter: five languages, case-insensitive siblings, persistence, removal, no extension and read-only passed\n";
}

void verify_proe_tools(QApplication& application){
    using namespace zima::app;
    QTemporaryDir fixture;
    check(fixture.isValid(),"No fixture for PTC tools");
    const auto root=fixture.filePath("test folder");
    const auto folder=root+"/PTC";
    check(QDir().mkpath(folder+"/sub"),"Cannot create PTC folder");
    for(const auto* name:{"part.prt.9","part.prt.999","part.prt.1000","part.asm.1","test assembly.asm.250","part.drw.7",
                          "sheet.drw.0007","sheet.drw.7","a.prtz.3","a.prtz.4","foo.txt.1","foo.txt.2",
                          "sub/old.asm.1","sub/old.asm.2","test.neu.9","test.neu.123456789012345678901234"})
        touch(folder+"/"+name);
    const auto plan=proe::obsolete(folder);
    check(plan.size()==3,"PTC preview selected a sibling, duplicate revision, unrelated file or nested folder");
    for(const auto& r:plan)check(proe::unchanged(r)&&
        (r.keeper.endsWith("/part.prt.1000")||r.keeper.endsWith("/test.neu.123456789012345678901234")),
        "PTC preview retained the wrong version");
    const auto ps=root+"/test 100%.PS";
    const auto input=QByteArray("%!PS-Adobe-3.0\n0 0 moveto 100 200 lineto stroke showpage\n");
    {QFile f(ps);check(f.open(QIODevice::WriteOnly)&&f.write(input)==input.size(),"PostScript fixture");}
    ApplicationSettings settings;
    settings.base_config_path=fixture.filePath("config.ini");
    settings.local_config_path=root+"/config.ini";
    // A project layout must not opt in or choose the program to run.
    {
        QSettings project(root+"/file-manager-layout.ini",QSettings::IniFormat);
        project.setValue("ProE/Enabled",true);
        project.setValue("ProE/Launcher",root+"/untrusted");
        project.sync();
    }
    settings.file_manager.default_view="files";
    FileManagerTab manager(settings,root);manager.resize(1200,800);manager.show();application.processEvents();
    auto* files=manager.findChild<QTreeWidget*>("fileManagerFiles");
    auto* tools=manager.findChild<QAction*>("fileManagerProeTools");
    check(files&&tools,"Pro/E preferences missing");
    const auto invoke=[&](const QString& name,const char* command,bool trigger,bool expected=true){
        auto rows=files->findItems(name,Qt::MatchExactly,0);
        check(rows.size()==1,"Pro/E test row unavailable");
        auto* row=rows.first();
        files->clearSelection();files->setCurrentItem(row);files->scrollToItem(row);application.processEvents();
        bool found=false;
        QTimer::singleShot(0,&manager,[&]{
            auto* menu=manager.findChild<QMenu*>("fileManagerComponentMenu");
            if(!menu)menu=manager.findChild<QMenu*>("fileManagerDirectoryMenu");
            if(!menu)return;
            auto* action=menu->findChild<QAction*>(command);
            found=action&&action->isEnabled();
            if(found&&trigger)action->trigger();
            menu->close();
        });
        files->customContextMenuRequested(files->visualItemRect(row).center());
        application.processEvents();check(found==expected,"Unexpected Pro/E action availability");
    };
    invoke("test 100%.PS","fileManagerPsToPdf",false,false);
    invoke("PTC","fileManagerPsToPdf",false,false);
    tools->trigger();application.processEvents();
    auto* dialog=manager.findChild<QDialog*>("fileManagerProeSettings");
    auto* toggle=dialog?dialog->findChild<QCheckBox*>("proeEnabled"):nullptr;
    check(toggle&&!toggle->isChecked(),"Pro/E tools must be opt-in");
    toggle->click();
    dialog->findChild<QLineEdit*>("proeLauncher")->setText(QCoreApplication::applicationFilePath());
    dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
    application.processEvents();
    const auto cfg=proe::options(fixture.filePath("file-manager-layout.ini"));
    check(cfg.enabled&&cfg.launcher==QCoreApplication::applicationFilePath()&&
          proe::options(root+"/file-manager-layout.ini").launcher==root+"/untrusted",
          "Pro/E preferences leaked between the project and the application");
    invoke("PTC","fileManagerLaunchProe",false);
    invoke("PTC","fileManagerCleanPtc",true);
    auto* preview=manager.findChild<QDialog*>("fileManagerPtcPreview");
    check(preview&&preview->findChild<QTreeWidget*>()->topLevelItemCount()==3,"PTC preview list missing");
    auto* ok=preview->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);
    check(!ok->isEnabled(),"Cleanup missing explicit consent");
    preview->findChild<QCheckBox*>("ptcConsent")->click();
    check(ok->isEnabled(),"PTC confirmation disabled after consent");
    {QFile changed(folder+"/part.prt.1000");check(changed.open(QIODevice::Append)&&changed.write("changed")>0,"Cannot change retained file");}
    check(!proe::unchanged(plan.first()),"PTC change check missed modified retained file");
    bool warned=false;QTimer timer;
    QObject::connect(&timer,&QTimer::timeout,&manager,[&]{
        if(auto* box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget())){warned=true;box->accept();}
    });
    timer.start(10);ok->click();timer.stop();application.processEvents();
    check(warned&&proe::obsolete(folder).size()==3,"Cleanup proceeded on a stale plan");
    const auto gs=proe::ghostscript(cfg);
    if(!gs.isEmpty()){
        timer.start(10);invoke("test 100%.PS","fileManagerPsToPdf",true);timer.stop();
        QFile pdf(root+"/test 100%.pdf"),source(ps);
        check(pdf.open(QIODevice::ReadOnly)&&pdf.peek(5)=="%PDF-"&&source.open(QIODevice::ReadOnly)&&source.readAll()==input,
              "PS conversion lost source or did not produce PDF");
        check(!proe::convert(gs,QFileInfo(ps)).isEmpty(),"PS conversion allowed overwriting an existing PDF");
        std::cout<<"Ghostscript PS conversion and overwrite prevention passed\n";
    }else invoke("test 100%.PS","fileManagerPsToPdf",false);
    // A folder offers the tool even without an individually visible PS row.
    for(const auto& name:QStringList{"test 100%.PS","skip.eps","plot.PLT","existing.ps","sub/nested.ps","test 100%.eps"})
        check(QFile::copy(ps,folder+"/"+name),"Folder PostScript fixture");
    touch(folder+"/hpgl.plt");
    check(QDir(folder).mkdir("pdf"),"Cannot create PDF output folder");
    touch(folder+"/pdf/existing.pdf");
    const auto existingSize=QFileInfo(folder+"/pdf/existing.pdf").size();
    invoke("PTC","fileManagerPsToPdf",true);
    auto* batch=manager.findChild<QDialog*>("fileManagerPsToPdfPreview");
    auto* batchRows=batch?batch->findChild<QTreeWidget*>():nullptr;
    check(batchRows&&batchRows->topLevelItemCount()==5,"PS2PDF missed PS, EPS or PLT or included nested or non-PostScript files");
    auto* actions=batch->findChild<QDialogButtonBox*>();
    auto* accept=actions->button(QDialogButtonBox::Ok);
    auto* output=batch->findChild<QCheckBox*>();
    const auto row=[&](const QString& name){
        auto found=batchRows->findItems(name,Qt::MatchExactly,0);
        check(found.size()==1,"PS2PDF missing source row");return found.first();
    };
    check(!accept->isEnabled()&&output->isChecked()&&row("existing.ps")->isDisabled(),
          "PS2PDF approved duplicate outputs or allowed an overwrite");
    row("test 100%.eps")->setCheckState(0,Qt::Unchecked);
    row("skip.eps")->setCheckState(0,Qt::Unchecked);
    check(accept->isEnabled(),"Cannot resolve PDF conflict by selecting just one source");
    auto* overwrite=batch->findChild<QCheckBox*>("psToPdfOverwrite");
    check(overwrite&&!overwrite->isChecked(),"PS2PDF must require explicit consent");
    overwrite->click();
    check(!row("existing.ps")->isDisabled()&&row("existing.ps")->checkState(0)==Qt::Checked&&
          row("skip.eps")->checkState(0)==Qt::Unchecked,"Overwrite changed unrelated selections");
    output->click();
    check(!overwrite->isChecked(),"Overwrite consent followed a destination change");
    check(!row("existing.ps")->isDisabled()&&row("plot.PLT")->text(1)=="plot.pdf","In-place PS2PDF output");
    actions->button(QDialogButtonBox::Cancel)->click();
    application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
    check(!QFileInfo::exists(folder+"/plot.pdf")&&!QFileInfo::exists(folder+"/pdf/plot.pdf"),"Cancel converted a file");
    if(!gs.isEmpty()){
        invoke("PTC","fileManagerPsToPdf",true);
        batch=manager.findChild<QDialog*>("fileManagerPsToPdfPreview");
        check(batch,"PS2PDF did not reopen");batchRows=batch->findChild<QTreeWidget*>();
        row("test 100%.eps")->setCheckState(0,Qt::Unchecked);
        row("skip.eps")->setCheckState(0,Qt::Unchecked);
        warned=false;timer.start(10);
        batch->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
        timer.stop();application.processEvents();
        check(!warned&&!QFileInfo::exists(folder+"/pdf/skip.pdf")&&
              QFileInfo(folder+"/pdf/existing.pdf").size()==existingSize,"Batch conversion error or ignored selection");
        for(const auto& name:QStringList{"plot.PLT","test 100%.PS"}){
            QFile pdf(folder+"/pdf/"+QFileInfo(name).completeBaseName()+".pdf"),original(folder+"/"+name);
            check(pdf.open(QIODevice::ReadOnly)&&pdf.peek(5)=="%PDF-"&&original.open(QIODevice::ReadOnly)&&original.readAll()==input,
                  "Folder conversion lost the original or the new PDF");
        }
    }
    QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
    const auto pdfPath=folder+"/pdf/existing.pdf";
    if(!gs.isEmpty()){
        const auto reviewed=proe::replaceablePdf(pdfPath);
        check(reviewed.has_value(),"Missing PDF snapshot");
        {QFile f(pdfPath);check(f.open(QIODevice::Append)&&f.write("later")==5,"Cannot simulate a changed PDF");}
        check(!proe::convert(gs,QFileInfo(folder+"/existing.ps"),folder+"/pdf",reviewed).isEmpty()&&
              QFileInfo(pdfPath).size()==existingSize+5,"A stale PDF was overwritten");
        const auto before=proe::replaceablePdf(pdfPath);
        check(!proe::convert(root+"/missing-gs",QFileInfo(folder+"/existing.ps"),folder+"/pdf",before).isEmpty()&&
              proe::replaceablePdf(pdfPath)==before,"Failed converter lost the previous PDF");
        invoke("PTC","fileManagerPsToPdf",true);
        batch=manager.findChild<QDialog*>("fileManagerPsToPdfPreview");
        batchRows=batch->findChild<QTreeWidget*>();
        accept=batch->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);
        row("skip.eps")->setCheckState(0,Qt::Unchecked);
        check(!accept->isEnabled(),"No files should be selected");
        batch->findChild<QCheckBox*>("psToPdfOverwrite")->click();
        check(!accept->isEnabled(),"Overwrite bypassed duplicate output check");
        for(const auto& name:QStringList{"test 100%.PS","test 100%.eps","plot.PLT"})row(name)->setCheckState(0,Qt::Unchecked);
        check(accept->isEnabled(),"Cannot replace a single PDF");
        warned=false;timer.start(10);accept->click();timer.stop();application.processEvents();
        QFile replaced(pdfPath);
        check(!warned&&replaced.open(QIODevice::ReadOnly)&&replaced.peek(5)=="%PDF-"&&
              !QFileInfo::exists(folder+"/pdf/skip.pdf"),"Explicit overwrite failed");
        QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
        std::cout<<"Explicit PS2PDF overwrite passed\n";
    }
    const auto captures=qEnvironmentVariable("ZIMA_PS2PDF_GUIDE");
    if(!captures.isEmpty())for(const auto* language:{"en","cs","de","fr","ru","es","pt","zh","ja","ar","fa","he","tr","hi","it","pl"}){
        {QSettings config(root+"/config.ini",QSettings::IniFormat);config.setValue("Application/Language",language);
         config.setValue("Paths/Localization",QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath("../../config/localization"));config.sync();}
        const auto localized=ApplicationSettings::load(root);
        apply_application_translations(application,localized);
        invoke("PTC","fileManagerPsToPdf",true);
        batch=manager.findChild<QDialog*>("fileManagerPsToPdfPreview");
        batchRows=batch->findChild<QTreeWidget*>();
        overwrite=batch->findChild<QCheckBox*>("psToPdfOverwrite");
        check(localized.language==language&&overwrite->text()==localized.qt_translations.value("Overwrite existing PDFs for selected files"),
              "Missing localized PS2PDF label");
        overwrite->click();row("test 100%.eps")->setCheckState(0,Qt::Unchecked);
        application.processEvents();
        check(batch->grab().save(captures+"/ps2pdf-"+language+".png"),"Cannot save PS2PDF guide capture");
        batch->reject();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
    }
    manager.navigate(folder);application.processEvents();
    auto* trees=manager.findChild<QStackedWidget*>("fileManagerSourceTrees");
    auto* folders=trees?qobject_cast<QTreeView*>(trees->currentWidget()):nullptr;
    check(folders&&folders->currentIndex().isValid(),"Project folder missing in source Tree");
    bool hasBatch=false;
    QTimer::singleShot(0,&manager,[&]{
        if(auto* menu=manager.findChild<QMenu*>("fileManagerTreeMenu")) {
            auto* action=menu->findChild<QAction*>("fileManagerPsToPdf");
            hasBatch=action&&action->isEnabled()&&action->text()=="PS2PDF";
            menu->close();
        }
    });
    folders->customContextMenuRequested(folders->visualRect(folders->currentIndex()).center());
    application.processEvents();check(hasBatch,"PS2PDF missing from folder Tree menu");
    invoke("part.prt.1000","fileManagerLaunchProe",true);
    const auto report=folder+"/probe-result.txt";
    QElapsedTimer wait;wait.start();
    while(!QFileInfo::exists(report)&&wait.elapsed()<5000)QThread::msleep(20);
    QFile probe(report);
    check(probe.open(QIODevice::ReadOnly)&&probe.readAll()==QFileInfo(folder+"/part.prt.1000").canonicalFilePath().toUtf8(),
          "Launcher did not pass the complete numbered file and working directory");
    probe.close();
    check(probe.remove(),"Could not reset the private launcher probe");
    const auto rows=files->findItems("test assembly.asm.250",Qt::MatchExactly,0);
    check(rows.size()==1,"Numbered Assembly missing from the test folder");
    files->scrollToItem(rows.front());application.processEvents();
    const QPoint at(files->columnViewportPosition(0)+files->columnWidth(0)/2,files->visualItemRect(rows.front()).center().y());
    QTest::mouseClick(files->viewport(),Qt::LeftButton,Qt::NoModifier,at);
    QTest::mouseDClick(files->viewport(),Qt::LeftButton,Qt::NoModifier,at);
    wait.restart();
    while(!QFileInfo::exists(report)&&wait.elapsed()<5000)QTest::qWait(20);
    check(probe.open(QIODevice::ReadOnly)&&probe.readAll()==QFileInfo(folder+"/test assembly.asm.250").canonicalFilePath().toUtf8(),
          "Double-click lost the Assembly revision, space in its name or working directory");
    probe.close();
    const auto example=proe::script_example();
    const auto scriptName=proe::script_name(example);
    check(!scriptName.isEmpty()&&proe::script_name("../"+scriptName).isEmpty()&&
          proe::script_name("sub/"+scriptName).isEmpty()&&proe::script_name("./part.prt.9").isEmpty(),
          "Script selection escaped the current folder");
    tools->trigger();application.processEvents();
    dialog=manager.findChild<QDialog*>("fileManagerProeSettings");
    auto* local=dialog?dialog->findChild<QPushButton*>("proeUseLocalScript"):nullptr;
    check(local&&local->text()==example,"Local Pro/E script shortcut missing");
    local->click();
    check(dialog->findChild<QLineEdit*>("proeLauncher")->text()==example,"Script name is not relative");
    dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
    application.processEvents();
    const auto relative=proe::options(fixture.filePath("file-manager-layout.ini"));
    check(relative.launcher=="./"+scriptName,"Relative script preference not retained");
    const auto script=folder+"/"+scriptName;
    auto writeScript=[&](const QString& name){
        QFile output(name);
#ifdef Q_OS_WIN
        const QByteArray text="@echo off\r\nsetlocal DisableDelayedExpansion\r\n>launch.txt echo [%1]\r\n";
#else
        const QByteArray text="#!/bin/bash\nprintf '[\"%s\"]\\n' \"$1\" >launch.txt\n";
#endif
        check(output.open(QIODevice::WriteOnly)&&output.write(text)==text.size(),"Could not write private launch script");
    };
    writeScript(script);
    check(!proe::launch(relative,QFileInfo(folder)),"Unconfirmed script launched");
    const auto verifyReport=[&](const QString& where,const QString& argument){
        QFile result(where+"/launch.txt");
        wait.restart();
        while((!result.exists()||result.size()==0)&&wait.elapsed()<5000)QTest::qWait(15);
        const auto expected="[\""+QDir::toNativeSeparators(argument)+"\"]";
        check(result.open(QIODevice::ReadOnly)&&QString::fromLocal8Bit(result.readAll()).trimmed()==expected,
              "Script launch lost the working directory or a quoted revision");
        result.close();
    };
    int prompts=0;bool allow=false,unexpected=false;
    QTimer answer;
    QObject::connect(&answer,&QTimer::timeout,&manager,[&]{
        auto* box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        if(!box)return;
        if(box->objectName()!="proeConfirmScript"||!box->text().contains(QDir::toNativeSeparators(script))){
            unexpected=true;box->reject();return;
        }
        ++prompts;
        box->button(allow?QMessageBox::Ok:QMessageBox::Cancel)->click();
    });
    answer.start(5);
    invoke("test assembly.asm.250","fileManagerLaunchProe",true);
    check(prompts==1&&!QFileInfo::exists(folder+"/launch.txt"),"Local script Cancel failed");
    allow=true;
    invoke("test assembly.asm.250","fileManagerLaunchProe",true);
    check(prompts==2&&!unexpected,"Local script confirmation failed");
    verifyReport(folder,folder+"/test assembly.asm.250");
    const auto firstDigest=proe::script_hash(script);
    {QFile changed(script);check(changed.open(QIODevice::Append)&&changed.write("\n")==1,"Cannot change script");}
    check(!proe::launch(relative,QFileInfo(folder),firstDigest),"Modified script used stale approval");
    allow=false;
    invoke("test assembly.asm.250","fileManagerLaunchProe",true);
    answer.stop();
    check(prompts==3&&!unexpected,"Modified script did not require a new confirmation");
    const auto other=folder+"/sub";
    const auto special=other+"/test & %PATH% ! (v).drw.8";
    touch(special);
    check(!proe::launch(relative,QFileInfo(special),proe::script_hash(script)),
          "Missing local script resolved in a different folder");
    writeScript(other+"/"+scriptName);
    check(proe::launch(relative,QFileInfo(special),proe::script_hash(other+"/"+scriptName)),
          "Could not start script for the other folder");
    verifyReport(other,special);
    std::cout<<"Relative Pro/E script, per-folder working directory, literal numbered arguments, Cancel and reapproval passed\n";
    // Use a private destination so the test never populates the user's recycle bin.
    const auto bin=fixture.filePath("trash");
    check(QDir().mkpath(bin),"Cannot create PTC test trash");
    const auto fresh=proe::obsolete(folder);
    const auto trash=[&](const QString& path){return QFile::rename(path,QDir(bin).filePath(QFileInfo(path).fileName()));};
    check(!proe::cleanup(folder,fresh,[](const QString&){return false;},trash).isEmpty()&&
          proe::obsolete(folder)==fresh,"PTC cleanup ignored protection");
    check(proe::cleanup(folder,fresh,[](const QString&){return true;},trash).isEmpty()&&
          proe::obsolete(folder).isEmpty()&&QDir(bin).entryList(QDir::Files).size()==3,"Confirmed PTC cleanup failed");
    for(const auto& r:fresh)check(!QFileInfo::exists(r.path)&&QFileInfo::exists(r.keeper),"PTC cleanup lost keeper");
    for(const auto* name:{"sheet.drw.0007","sheet.drw.7","a.prtz.3","foo.txt.1","sub/old.asm.1"})
        check(QFileInfo::exists(folder+"/"+name),"PTC cleanup moved an unrelated file");
    std::cout<<"Optional Pro/E commands, preview, protected and confirmed cleanup and launch passed\n";
}

void verify_storage_menus(QApplication& application){
    QTemporaryDir fixture;
    const auto root=fixture.path();
    check(fixture.isValid() && QDir().mkpath(root+"/Project"),"STORAGE fixture unavailable");
    touch(root+"/Report.pdf");
    zima::app::ApplicationSettings settings;
    settings.file_manager.default_view="files";
    settings.file_manager.identities.append({"publisher","Test","Company"});
    settings.file_manager.sources.append({"demo","Demo",root,root,true,false,false,true,"publisher"});
    zima::app::FileManagerTab manager(settings,root);
    manager.resize(1200,800);manager.show();application.processEvents();
    auto* files=manager.findChild<QTreeWidget*>("fileManagerFiles");
    const auto verify_source=[&](bool enabled){
        auto* tree=open_source_group(manager);
        const auto point=source_point(tree,0);
        bool found=false,valid=false;
        QTimer::singleShot(0,&manager,[&]{
            auto* menu=manager.findChild<QMenu*>("fileManagerSourceMenu");
            if(!menu)return;
            found=true;
            auto* upload=menu->findChild<QAction*>("fileManagerStorageUpload");
            auto* download=menu->findChild<QAction*>("fileManagerStorageDownload");
            auto* link=menu->findChild<QAction*>("fileManagerStorageCopyLink");
            valid=enabled ? upload && download && download->isEnabled() && link && !upload->icon().isNull() && !link->icon().isNull()
                          : !upload && !download && !link;
            if(valid && enabled){
                for(const auto mode:{QIcon::Normal,QIcon::Selected}){
                    for(auto* action:{upload,download,link}){
                        const auto image=action->icon().pixmap(QSize(24,24),mode).toImage();
                        int azure=0,outline=0;
                        for(int y=0;y<image.height();++y)for(int x=0;x<image.width();++x){
                            const auto color=image.pixelColor(x,y);
                            if(color.alpha()<200)continue;
                            if(color.red()<50 && color.green()>160 && color.blue()>210)++azure;
                            if(color.lightness()<90)++outline;
                        }
                        valid &= azure>5 && outline>5;
                    }
                }
            }
            menu->close();
        });
        tree->customContextMenuRequested(point);
        application.processEvents();
        check(found && valid,"STORAGE source actions or icons do not match source settings");
    };
    const auto verify=[&](const QString& name,bool link,bool upload,bool takeBackup=false){
        const auto rows=files->findItems(name,Qt::MatchExactly,0);
        check(rows.size()==1,"Missing STORAGE menu fixture");
        auto* item=rows.first();
        files->clearSelection();files->setCurrentItem(item);files->scrollToItem(item);
        application.processEvents();
        bool found=false,canLink=false,canUpload=false,canDownload=false,canBackup=false,created=false;
        QTimer::singleShot(0,&manager,[&]{
            auto* menu=manager.findChild<QMenu*>("fileManagerComponentMenu");
            if(!menu)menu=manager.findChild<QMenu*>("fileManagerDirectoryMenu");
            if(!menu)return;
            found=true;
            auto* copy=menu->findChild<QAction*>("fileManagerStorageCopyLink");
            auto* send=menu->findChild<QAction*>("fileManagerStorageUpload");
            canLink=copy && !copy->icon().isNull();
            canUpload=send && !send->icon().isNull();
            auto* receive=menu->findChild<QAction*>("fileManagerStorageDownload");
            canDownload=receive && receive->isEnabled() && !receive->icon().isNull();
            auto* backup=menu->findChild<QAction*>("fileManagerFolderBackup");
            canBackup=backup && backup->isEnabled() && !backup->icon().isNull();
            if(takeBackup && canBackup){
                QTimer dismiss;
                QObject::connect(&dismiss,&QTimer::timeout,&manager,[&]{
                    if(auto* box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget())){
                        created=box->icon()==QMessageBox::Information;
                        box->accept();
                    }
                });
                dismiss.start(10);
                backup->trigger();
            }
            menu->close();
        });
        files->customContextMenuRequested(files->visualItemRect(item).center());
        application.processEvents();
        check(canBackup==(name=="Project" && !settings.file_manager.sources.first().read_only) &&
              (!takeBackup||created),"Unexpected folder backup behavior");
        check(found && canLink==link && canUpload==upload && canDownload==(upload && !settings.file_manager.sources.first().read_only),"Unexpected STORAGE menu actions");
    };
    verify("Report.pdf",true,false);
    check(QDir().mkpath(root+"/Project/Sub/0000-index/backup/previous"),"Cannot stage earlier backup");
    touch(root+"/Project/Sub/0000-index/backup/previous/test.txt");
    touch(root+"/Project/Sub/0000-index/logo.svg");
    touch(root+"/Project/first.pdf");
    verify("Project",true,true,true);
    touch(root+"/Project/second.pdf");
    verify("Project",true,true,true);
    const QDir backups(root+"/Project/0000-index/backup");
    const auto snapshots=backups.entryList(QDir::Dirs|QDir::NoDotAndDotDot|QDir::Hidden,QDir::Name);
    check(snapshots.size()==2,"Each folder backup must create a separate snapshot");
    for(const auto& name:snapshots){
        const auto snapshot=backups.filePath(name);
        check(QFileInfo::exists(snapshot+"/first.pdf") &&
              QFileInfo::exists(snapshot+"/Sub/0000-index/logo.svg") &&
              QFileInfo::exists(snapshot+"/second.pdf")==(name==snapshots.last()) &&
              !QFileInfo::exists(snapshot+"/0000-index/backup") &&
              !QFileInfo::exists(snapshot+"/Sub/0000-index/backup"),"Recursive or incomplete backup");
    }
    const auto history=[&] {
        application.sendPostedEvents(nullptr,QEvent::DeferredDelete);
        auto* folder=files->findItems("Project",Qt::MatchExactly,0).value(0);
        check(folder,"Missing test folder");
        files->clearSelection();files->setCurrentItem(folder);files->scrollToItem(folder);
        QTimer::singleShot(0,&manager,[&]{
            auto* menu=manager.findChild<QMenu*>("fileManagerComponentMenu");
            if(!menu)menu=manager.findChild<QMenu*>("fileManagerDirectoryMenu");
            if(!menu)return;
            auto* action=menu->findChild<QAction*>("fileManagerFolderHistory");
            menu->close();
            if(action && action->isEnabled())action->trigger();
        });
        files->customContextMenuRequested(files->visualItemRect(folder).center());
        application.processEvents();
        auto* dialog=manager.findChild<QDialog*>("fileManagerFolderHistoryDialog");
        check(dialog && dialog->isVisible(),"Backup history is unavailable");
        return dialog;
    };
    const auto project=root+"/Project",first=project+"/first.pdf",logo=project+"/Sub/0000-index/logo.svg";
    const auto read=[](const QString& file) {
        QFile data(file);check(data.open(QIODevice::ReadOnly),"Missing restored file");
        return data.readAll();
    };
    const auto write=[&](QByteArray bytes) {
        QFile f(first);check(f.open(QIODevice::WriteOnly)&&f.write(bytes)==bytes.size(),"Cannot prepare conflict");
    };
    write("changed 1");touch(project+"/extra.txt");
    check(QFile::remove(logo),"Cannot stage a missing file");
    auto* dialog=history();
    auto* versions=dialog->findChild<QComboBox*>("historyVersions");
    auto* tree=dialog->findChild<QTreeWidget*>("historyTree");
    auto* changes=dialog->findChild<QTreeWidget*>("historyChanges");
    check(versions && tree && changes && versions->count()==2 &&
          versions->currentData()==snapshots.last(),"Unexpected history order");
    versions->setCurrentIndex(1);
    check(tree->findItems("second.pdf",Qt::MatchExactly|Qt::MatchRecursive).isEmpty(),
          "Older snapshot shows a later file");
    tree->setCurrentItem(tree->topLevelItem(0));
    check(changes->topLevelItemCount()==2,"Wrong number of changed files");
    dialog->reject();
    check(read(first)=="changed 1"&&!QFileInfo::exists(logo),"Cancel restored data");
    dialog=history();
    tree=dialog->findChild<QTreeWidget*>("historyTree");
    auto* ok=dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);
    auto* item=tree->findItems("first.pdf",Qt::MatchExactly|Qt::MatchRecursive).value(0);
    check(item,"File missing from snapshot");
    tree->setCurrentItem(item);
    check(ok->isEnabled(),"Missing single-file restore");
    manager.restore_target_open=[&](const QString& file){return file==first;};
    ok->click();
    check(dialog->isVisible() && read(first)=="changed 1","Open document was overwritten");
    manager.restore_target_open={};
    write("changed 2");
    ok->click();
    check(dialog->isVisible() && read(first)=="changed 2" && !ok->isEnabled(),"Stale restore went through");
    tree->setCurrentItem(item);ok->click();
    check(read(first)=="synthetic" && !QFileInfo::exists(logo),"Single-file restore affected other paths");
    dialog=history();
    tree=dialog->findChild<QTreeWidget*>("historyTree");
    tree->setCurrentItem(tree->findItems("Sub",Qt::MatchExactly|Qt::MatchRecursive).value(0));
    dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
    check(read(logo)=="synthetic" && read(project+"/extra.txt")=="synthetic" &&
          read(project+"/Sub/0000-index/backup/previous/test.txt")=="synthetic" &&
          backups.entryList(QDir::Dirs|QDir::NoDotAndDotDot|QDir::Hidden,QDir::Name)==snapshots,
          "Subfolder restore changed unrelated files or backups");
    application.sendPostedEvents(nullptr,QEvent::DeferredDelete);
    const auto palette=application.palette();
    for(bool dark:{false,true,false}){
        auto theme=palette;
        theme.setColor(QPalette::Window,dark?QColor("#20262d"):QColor(Qt::white));
        theme.setColor(QPalette::WindowText,dark?Qt::white:Qt::black);
        theme.setColor(QPalette::HighlightedText,QColor("#102027"));
        theme.setColor(QPalette::Highlight,QColor("#00D1FF"));
        application.setPalette(theme);application.processEvents();
        verify_source(true);
    }
    application.setPalette(palette);
    settings.file_manager.sources.first().read_only=true;
    manager.reload_settings(settings);
    verify("Project",true,true);
    settings.file_manager.sources.first().read_only=false;
    settings.file_manager.sources.first().storage=false;
    manager.reload_settings(settings);
    verify("Report.pdf",false,false);
    verify_source(false);
}

void verify_file_controls(QApplication& application,bool navigation_only=false){
    if(!navigation_only){
        verify_storage_menus(application);
        verify_context_extension_filter(application);
        verify_proe_tools(application);
        QTemporaryDir ordered;
        const QString root=ordered.path();
        const QStringList folders={"04-SHAFTS-SPLINES-GEARS","18-TRANSMISSIONS","05-FASTENERS"};
        for(const auto& folder:folders)check(QDir().mkpath(root+"/"+folder),"Cannot create ordering fixture");
        QDir().mkpath(root+"/0000-index");
        QSettings keys(root+"/0000-index/filters.ini",QSettings::IniFormat);
        keys.setValue("SortKeys/18-TRANSMISSIONS","04-TRANSMISSIONS");keys.sync();
        zima::app::ApplicationSettings settings;settings.file_manager.default_view="files";
        settings.file_manager.sources.push_back({"tables","Tables",root,root,true,false,false});
        zima::app::FileManagerTab manager(settings,root,root);manager.show();application.processEvents();
        auto* files=manager.findChild<QTreeWidget*>("fileManagerFiles");
        auto* tiles=manager.findChild<QListWidget*>("fileManagerOverview");
        manager.findChild<QTabWidget*>("fileManagerViews")->setCurrentIndex(0);application.processEvents();
        check(files&&tiles&&files->topLevelItemCount()==3&&tiles->count()==3,"Missing ordered directories");
        for(int i=0;i<folders.size();++i){
            check(files->topLevelItem(i)->data(0,Qt::UserRole).toString()==root+"/"+folders[i],"Wrong folder order in Files");
            check(tiles->item(i)->data(Qt::UserRole).toString()==root+"/"+folders[i],"Wrong folder order in overview");
        }
    }
    QTemporaryDir fixture;check(fixture.isValid(),"Cannot create file controls fixture");const QString root=fixture.filePath("home"),child=root+"/child";QDir().mkpath(child+"/0000-index");QDir().mkpath(root+"/0000-index");
    {
        zima::app::ApplicationSettings navigation;navigation.language="cs";navigation.file_manager.default_view="files";
        navigation.file_manager.sources.push_back({"parent","Parent",root,root,true,false,false});
        zima::app::FileManagerTab manager(navigation,root,child);manager.resize(1100,700);manager.show();application.processEvents();
        auto* up=manager.findChild<QToolButton*>("fileManagerUp");
        auto* back=manager.findChild<QToolButton*>("fileManagerBack");
        auto* forward=manager.findChild<QToolButton*>("fileManagerForward");
        check(up&&back&&forward&&!up->icon().isNull()&&up->isEnabled(),"Up navigation is unavailable at a nested source root");
        if(const auto capture=qEnvironmentVariable("ZIMA_VERIFY_FILE_CONTROLS_CAPTURE");!capture.isEmpty())
            check(manager.grab().save(capture),"Cannot capture File Manager navigation controls");
        auto* toolbar=manager.findChild<QToolBar*>("fileManagerSourceToolbar");
        auto* home=manager.findChild<QToolButton*>("fileManagerHome");
        auto* settings_action=manager.findChild<QAction*>("fileManagerSettings");
        check(toolbar&&settings_action,"File Manager tree toolbar or settings action missing");
        auto* settings_button=qobject_cast<QToolButton*>(toolbar->widgetForAction(settings_action));
        auto* use_current=manager.findChild<QToolButton*>("fileManagerUseCurrentDirectory");
        auto* context=manager.findChild<QToolButton*>("fileManagerContext");
        for(const auto* theme:{"light","dark","light"}) {
            navigation.theme=theme;
            zima::app::apply_application_appearance(application,navigation);application.processEvents();
            QToolButton* previous=nullptr;
            for(auto* button:{settings_button,home,use_current,context}) {
                check(button&&button->parentWidget()==toolbar&&button->isVisible()&&!button->icon().pixmap(20,20).isNull()&&
                      button->toolButtonStyle()==Qt::ToolButtonIconOnly&&button->size()==QSize(30,32)&&
                      button->iconSize()==QSize(20,20)&&!button->toolTip().isEmpty(),
                      "File Manager tree header lost a document-style icon button");
                if(previous)check(previous->geometry().right()<button->x()&&button->x()-previous->geometry().right()<=8,
                                  "File Manager tree header controls are out of order or separated");
                previous=button;
            }
            if(const auto capture=qEnvironmentVariable("ZIMA_VERIFY_FILE_CONTROLS_CAPTURE");!capture.isEmpty()) {
                const QFileInfo target(capture);
                check(manager.grab().save(target.absolutePath()+"/"+target.completeBaseName()+"-"+theme+".png"),
                    "Cannot capture File Manager theme controls");
            }
        }
        int settings_requests=0;
        manager.settings_requested=[&]{++settings_requests;};
        QTest::mouseClick(settings_button,Qt::LeftButton);application.processEvents();
        check(settings_requests==1&&manager.current_directory()==child,"Settings click changed folders or lost its callback");
        up->click();application.processEvents();
        check(manager.current_directory()==QDir::cleanPath(root)&&!up->isEnabled(),"Up did not stop at the displayed root");
        back->click();application.processEvents();check(manager.current_directory()==QDir::cleanPath(child),"Back lost the folder before Up");
        forward->click();application.processEvents();check(manager.current_directory()==QDir::cleanPath(root),"Forward lost the parent reached by Up");
        QDir parent(root);check(parent.cdUp(),"Fixture has no parent");
        touch(parent.filePath("parent-folder-marker.txt"));
        up->click();application.processEvents();
        check(manager.current_directory()==root,"Up escaped the displayed root");
        manager.navigate(parent.absolutePath());application.processEvents();
        auto* parent_files=manager.findChild<QTreeWidget*>("fileManagerFiles");
        bool parent_file=false,parent_child=false;
        for(int row=0;row<parent_files->topLevelItemCount();++row) {
            const auto path=parent_files->topLevelItem(row)->data(0,Qt::UserRole).toString();
            parent_file=parent_file||path==parent.filePath("parent-folder-marker.txt");parent_child=parent_child||path==root;
        }
        check(parent_file&&parent_child,"Up did not show the parent folder's own files and subdirectories");
        auto* current_path=manager.findChild<QLineEdit*>("fileManagerCurrentPath");
        check(current_path&&current_path->text()==QDir::toNativeSeparators(parent.absolutePath()),
              "Up did not display the actual parent path independently of Home");
        check(current_path->mapTo(&manager,QPoint(current_path->width(),0)).x()==manager.width()-4,
              "Current folder path should leave a small right margin");
        auto* user_button=manager.findChild<QToolButton*>("fileManagerCatalogues");
        check(user_button&&user_button->isVisible()&&!user_button->isChecked()&&
              manager.findChild<QToolButton*>("fileManagerFactoryCatalogues")->isHidden(),
              "Folder navigation picked a configured group or added a visible drive");
        auto* trees=manager.findChild<QStackedWidget*>("fileManagerSourceTrees");
        auto* current_tree=qobject_cast<QTreeView*>(trees->currentWidget());
        auto* proxy=qobject_cast<QSortFilterProxyModel*>(current_tree->model());
        auto* directory_model=qobject_cast<QFileSystemModel*>(proxy->sourceModel());
        const auto displayed_root=current_tree->currentIndex();
        check(displayed_root.isValid()&&
              directory_model->filePath(proxy->mapToSource(displayed_root))==parent.absolutePath()&&current_tree->isExpanded(displayed_root),
              "Context navigation did not select and expand the actual current folder");
        QDir context_root(parent.absolutePath());while(context_root.cdUp()){}
        auto ancestor=displayed_root;
        while(ancestor.parent()!=current_tree->rootIndex()){
            check(current_tree->isExpanded(ancestor.parent()),"Context navigation left an ancestor collapsed");
            ancestor=ancestor.parent();check(ancestor.isValid(),"Current folder escaped the displayed context");
        }
        check(directory_model->filePath(proxy->mapToSource(ancestor))==context_root.absolutePath(),
              "Up did not expose the complete filesystem context");
        check(!ancestor.data(Qt::DisplayRole).toString().isEmpty(),"Filesystem context root has no readable name");
        check(QTest::qWaitFor([&]{return current_tree->viewport()->rect().contains(current_tree->visualRect(current_tree->currentIndex()).center());},3000),
              "Current folder is outside the visible context viewport");
        if(const auto capture=qEnvironmentVariable("ZIMA_VERIFY_FILE_CONTROLS_PARENT_CAPTURE");!capture.isEmpty())
            check(manager.grab().save(capture),"Cannot capture parent navigation");
        check(manager.working_directory()==root&&!manager.findChild<QLineEdit*>("fileManagerPath"),"Navigation changed the working directory or retained the extra path row");
        check(!zima::app::file_manager_can_write(navigation,root,parent.absolutePath()),"Navigation expanded write permissions");
        check(!manager.findChild<QPushButton*>("fileManagerNewDirectory")->isEnabled(),"External navigation enabled folder creation outside configured write roots");
        const auto sources=manager.findChildren<QTreeView*>().size();
        const auto sibling=fixture.filePath("sibling");QDir().mkpath(sibling);
        manager.navigate(sibling);application.processEvents();
        check(manager.current_directory()==sibling&&manager.findChildren<QTreeView*>().size()==sources,"Sibling navigation lost its folder or duplicated the volume tree");
        check(current_path->text()==QDir::toNativeSeparators(sibling),"Sibling navigation shows a stale address");
        manager.navigate(parent.absolutePath());application.processEvents();
        manager.reload_settings(navigation);application.processEvents();
        check(manager.current_directory()==parent.absolutePath(),"Settings reload lost the external folder");
        manager.set_working_directory(child);application.processEvents();
        check(manager.current_directory()==parent.absolutePath(),"Changing Home lost the external navigation folder");
        check(home->toolTip().contains(QDir::toNativeSeparators(child)),"Home tooltip lost the new working directory");
        QTest::mouseClick(home,Qt::LeftButton);application.processEvents();
        check(manager.current_directory()==QDir::cleanPath(child),"Home did not follow a changed working directory");
        check(current_path->text()==QDir::toNativeSeparators(child),"Home did not update the current folder address");
        const auto displayed_tree_root=[&]{
            auto* tree=qobject_cast<QTreeView*>(trees->currentWidget());
            auto* filter=qobject_cast<QSortFilterProxyModel*>(tree->model());
            auto* model=qobject_cast<QFileSystemModel*>(filter->sourceModel());
            auto selected=tree->currentIndex();
            while(selected.isValid()&&selected.parent()!=tree->rootIndex())selected=selected.parent();
            check(selected.isValid(),"Selected folder is not inside the visible tree");
            return model->filePath(filter->mapToSource(selected));
        };
        check(displayed_tree_root()==child,"Home retained the surrounding filesystem context");
        check(!up->isEnabled(),"Home permits escaping the working directory with Up");
        QTest::mouseClick(context,Qt::LeftButton);application.processEvents();
        check(manager.current_directory()==child&&manager.working_directory()==child&&displayed_tree_root()==root&&user_button->isChecked()&&up->isEnabled(),
              "File Manager did not select the working directory inside its enclosing configured source");
        auto* context_tree=qobject_cast<QTreeView*>(trees->currentWidget());
        check(context_tree->isExpanded(context_tree->currentIndex()),"File Manager left the selected working directory collapsed");
        up->click();application.processEvents();
        check(manager.current_directory()==root&&!up->isEnabled(),"Context Up escaped the configured source");
        home->click();application.processEvents();
        check(manager.current_directory()==child&&displayed_tree_root()==child&&!up->isEnabled(),"Home did not restore the focused working tree");
        manager.set_working_directory(root);home->click();application.processEvents();
        check(manager.current_directory()==QDir::cleanPath(root),"Home lost its original working directory");
        manager.navigate(child);application.processEvents();
        check(displayed_tree_root()==root,"Entering a project subfolder discarded its project context");
        manager.navigate(child+"/0000-index");application.processEvents();
        check(displayed_tree_root()==root&&qobject_cast<QTreeView*>(trees->currentWidget())->currentIndex().isValid(),
              "Explicit navigation to a filtered folder lost its tree selection");
        manager.navigate(child);application.processEvents();
        up->click();application.processEvents();
        check(displayed_tree_root()==root&&!user_button->isChecked()&&!up->isEnabled(),"Up left the focused working tree");
        context->click();application.processEvents();
        check(displayed_tree_root()==root&&user_button->isChecked()&&!up->isEnabled(),"File Manager did not open the complete configured source");
        home->click();application.processEvents();
        check(!user_button->isChecked(),"Home kept the configured-source selection");
        back->click();application.processEvents();
        check(manager.current_directory()==root&&user_button->isChecked(),"Back did not restore context at the same path");
        forward->click();application.processEvents();
        check(manager.current_directory()==root&&!user_button->isChecked(),"Forward did not restore focused Home at the same path");
        auto* source_tree=open_source_group(manager);
        check(source_tree->topLevelItem(0)->childCount()==1,"Home or drive leaked into configured sources");
        QTest::mouseClick(source_tree->viewport(),Qt::LeftButton,Qt::NoModifier,source_point(source_tree,0));
        manager.navigate(child);application.processEvents();
        check(trees->currentWidget()==source_tree&&user_button->isChecked()&&
              source_tree->topLevelItem(0)->child(0)->isExpanded(),"Source navigation discarded the complete source tree");
        home->click();application.processEvents();
        auto* folder_tree=qobject_cast<QTreeView*>(trees->currentWidget());
        auto* folder_proxy=qobject_cast<QSortFilterProxyModel*>(folder_tree->model());
        auto* folder_model=qobject_cast<QFileSystemModel*>(folder_proxy->sourceModel());
        QPersistentModelIndex folder_index;
        check(QTest::qWaitFor([&]{folder_index=folder_proxy->mapFromSource(folder_model->index(child));return folder_index.isValid()&&!folder_tree->visualRect(folder_index).isEmpty();},3000),"Folder is not visible for mouse navigation");
        const auto open_folder=[&](QAbstractItemView* view,const QPoint& point){
            QTest::mouseClick(view->viewport(),Qt::LeftButton,Qt::NoModifier,point);application.processEvents();
            check(manager.current_directory()==root,"Single click unexpectedly opened a folder");
            QTest::mouseDClick(view->viewport(),Qt::LeftButton,Qt::NoModifier,point);
            QTest::mouseRelease(view->viewport(),Qt::LeftButton,Qt::NoModifier,point);application.processEvents();
            check(manager.current_directory()==child&&displayed_tree_root()==root,"Double click did not open the folder within its context");
            home->click();application.processEvents();
        };
        folder_tree->collapse(folder_index);
        QTest::mouseClick(folder_tree->viewport(),Qt::LeftButton,Qt::NoModifier,folder_tree->visualRect(folder_index).center());
        application.processEvents();
        check(manager.current_directory()==child&&!folder_tree->isExpanded(folder_index)&&displayed_tree_root()==root,
              "Working tree click should activate the folder without expanding it");
        home->click();application.processEvents();
        auto* folder_views=manager.findChild<QTabWidget*>("fileManagerViews");folder_views->setCurrentIndex(0);application.processEvents();
        auto* folder_tiles=manager.findChild<QListWidget*>("fileManagerOverview");
        QListWidgetItem* folder_tile{};for(int i=0;i<folder_tiles->count();++i)if(folder_tiles->item(i)->data(Qt::UserRole).toString()==child)folder_tile=folder_tiles->item(i);
        check(folder_tile,"Overview folder tile is missing");open_folder(folder_tiles,folder_tiles->visualItemRect(folder_tile).center());
        folder_views->setCurrentIndex(1);application.processEvents();
        auto* folder_files=manager.findChild<QTreeWidget*>("fileManagerFiles");QTreeWidgetItem* folder_row{};
        for(int i=0;i<folder_files->topLevelItemCount();++i)if(folder_files->topLevelItem(i)->data(0,Qt::UserRole).toString()==child)folder_row=folder_files->topLevelItem(i);
        check(folder_row,"Files folder row is missing");const auto folder_rect=folder_files->visualItemRect(folder_row);
        open_folder(folder_files,QPoint(folder_files->columnViewportPosition(0)+80,folder_rect.center().y()));
        QDir volume(root);while(volume.cdUp()){}manager.navigate(volume.absolutePath());application.processEvents();
        check(!up->isEnabled(),"Up remains enabled at the filesystem root");
        context->click();application.processEvents();check(manager.current_directory()==root&&!up->isEnabled(),"File Manager did not restore its configured root after external navigation");
        check(!use_current->isEnabled(),"Current-folder action is enabled without an owning workspace callback");
        QString requested;int requests=0;
        manager.working_directory_requested=[&](const QString& path){requested=path;++requests;manager.set_working_directory(path);};
        manager.navigate(sibling);application.processEvents();
        check(use_current->isEnabled()&&manager.working_directory()==root,
              "Browsing changed Home before explicit confirmation");
        QTest::mouseClick(use_current,Qt::LeftButton);application.processEvents();
        check(requests==1&&requested==sibling&&manager.current_directory()==sibling&&
              manager.working_directory()==sibling&&!use_current->isEnabled(),
              "Set as working directory did not confirm the exact current folder once");
        check(displayed_tree_root()==sibling&&!user_button->isChecked(),
              "Set as working directory did not focus the confirmed project root");
        manager.navigate(child);application.processEvents();home->click();application.processEvents();
        check(manager.current_directory()==sibling&&requests==1,"Home lost the explicitly selected working folder");
        check(QDir().mkpath(sibling+"/0000-index"),"Cannot prepare current-folder branding");
        {QFile art(sibling+"/0000-index/logo.svg");check(art.open(QIODevice::WriteOnly),"Cannot write current-folder logo");art.write("<svg xmlns='http://www.w3.org/2000/svg' width='300' height='48'><rect width='300' height='48' fill='#80AA1A'/></svg>");}
        for(const auto* mode:{"logo","logo-text","none"}) {
            {QSettings metadata(sibling+"/0000-index/metadata.ini",QSettings::IniFormat);metadata.setValue("Directory/LogoMode",mode);metadata.setValue("Directory/Logo","logo.svg");metadata.setValue("Directory/Label/cs","Current project");metadata.sync();}
            manager.reload_settings(navigation);application.processEvents();
            auto* active_tree=qobject_cast<QTreeView*>(manager.findChild<QStackedWidget*>("fileManagerSourceTrees")->currentWidget());
            const auto current=active_tree->currentIndex();
            check(current.isValid()&&active_tree->isExpanded(current)&&current.data(Qt::AccessibleTextRole).toString()=="Current project", "Current-folder root lost its metadata label");
            check(current.data(Qt::DisplayRole).toString()==(QString(mode)=="logo"?QString{}:QString("Current project")),"Current-folder root ignores logo/text presentation");
        }
        manager.navigate(child);application.processEvents();
        auto* menu_tree=qobject_cast<QTreeView*>(trees->currentWidget());bool working_menu=false;
        QTimer::singleShot(0,[&]{auto* menu=manager.findChild<QMenu*>("fileManagerTreeMenu");check(menu,"Folder context menu missing");
            auto* action=menu->findChild<QAction*>("fileManagerSetWorkingDirectory");check(action&&action->isEnabled(),"Folder working-directory action unavailable");
            working_menu=true;action->trigger();menu->close();});
        menu_tree->customContextMenuRequested(menu_tree->visualRect(menu_tree->currentIndex()).center());application.processEvents();
        check(working_menu&&requests==2&&manager.working_directory()==child&&manager.current_directory()==child&&displayed_tree_root()==child,
              "Tree working-directory action did not focus the selected folder");
        source_tree=open_source_group(manager);
        QTimer::singleShot(0,[&]{auto* menu=manager.findChild<QMenu*>("fileManagerSourceMenu");check(menu,"Source context menu missing");
            auto* action=menu->findChild<QAction*>("fileManagerSetWorkingDirectory");check(action&&action->isEnabled(),"Source working-directory action unavailable");action->trigger();menu->close();});
        source_tree->customContextMenuRequested(source_point(source_tree,0));application.processEvents();
        check(requests==3&&manager.working_directory()==root&&manager.current_directory()==root&&displayed_tree_root()==root&&!user_button->isChecked(),
              "Source working-directory action did not focus Home");
    }
    if(navigation_only){std::cout<<"Folder navigation: focused Home, complete source/context, history, working directory and actual single/double clicks passed\n";return;}
    {QSettings legacy(root+"/0000-index/files.ini",QSettings::IniFormat);legacy.setValue("files/groups","zima-cad");legacy.setValue("group/zima-cad/patterns","*.prtz");legacy.setValue("group/zima-cad/disabledPatterns","*.prtz");legacy.setValue("custom/keep","authored");legacy.sync();QSettings parent(root+"/0000-index/filters.ini",QSettings::IniFormat);parent.setValue("Filters/Hide",QStringList{"*.matz"});parent.sync();QSettings local(child+"/0000-index/filters.ini",QSettings::IniFormat);local.setValue("Filters/Hide",QStringList{"*.asmz","*.txt"});local.setValue("custom/keep","local");local.sync();}
    for(const auto* name:{"Part.prtz","Part.prtz.1","Assembly.asmz","Material.matz","Note.txt","sheet.drwz","outline.dxf","LASER.DXF","manual.pdf","SHEET.PDF","adapter.STP","profile.step","rod.IGS","mesh.STL","01.neu.1","01.prt.1","other.NEU","plan.dwg","shape.sat","link.prt.9","link.prt.999","link.PRT.1000","link.asm.12","link.drw.111","pin.test.prt.0002","pin.test.prt.10","part._drw.prt","axis.asm_.prt","test.ipt","assembly.iam","frame.idw","desk.SLDPRT","test.SLDASM","feed.f3d","level.IFC","item.CATProduct","cover.psm","model.FCStd","figure.GLB","source.mitcad","design.sc","detail.scdwg","block.x_t","badge.PNG","bill.xlsx","box.zip","LICENSE"})touch(QDir(child).filePath(name));
    zima::app::ApplicationSettings settings;settings.file_manager.default_view="files";settings.local_config_path=root+"/local.ini";
    zima::app::FileManagerTab manager(settings,root,child);manager.resize(1100,700);manager.show();application.processEvents();auto* table=manager.findChild<QTreeWidget*>("fileManagerFiles");
    verify_compact_action_row(manager,application);
    int native_reads=0;manager.native_parameters_requested=[&](const QString&){++native_reads;return zima::app::FileManagerNativeParameters{};};manager.navigate(child);const int reads_before_filter=native_reads;
    const auto visible=[&](const QString& name){for(int row=0;row<table->topLevelItemCount();++row)if(table->topLevelItem(row)->text(0)==name)return !table->topLevelItem(row)->isHidden();return false;};
    auto* assembly=manager.findChild<QToolButton*>("fileManagerType_asmz");auto* material=manager.findChild<QToolButton*>("fileManagerType_matz");check(assembly&&!assembly->isChecked()&&!visible("Assembly.asmz")&&!visible("Note.txt")&&visible("Part.prtz")&&visible("Material.matz"),"Local exclusion patterns or ignored legacy policy were applied incorrectly");
    for(const auto* extension:{"prtz","asmz","drwz","dxf","pdf","matz","frmz","tblz","symz"}){auto* button=manager.findChild<QToolButton*>(QStringLiteral("fileManagerType_%1").arg(extension));check(button&&button->text()==extension&&!button->icon().isNull()&&button->toolButtonStyle()==Qt::ToolButtonTextBesideIcon,"Type toggle lost lowercase extension or its native icon");}
    check(!manager.findChild<QToolButton*>("fileManagerFilterVersions")&&!manager.findChild<QPushButton*>("fileManagerClean"),"Obsolete version controls remain in File Manager");
    for(int row=0;row<table->topLevelItemCount();++row)check(table->topLevelItem(row)->text(0)!="Part.prtz.1","Existing numbered file is exposed as a current document");
    // Native icons may contain a few azure pixels; test the filled background.
    const auto check_azure=[&](QToolButton* button){QCursor::setPos(manager.mapToGlobal(QPoint(manager.width()+20,manager.height()+20)));application.processEvents();const auto capture=button->grab().toImage();int azure=0;for(int y=1;y<capture.height()-1;++y)for(int x=1;x<capture.width()-1;++x)if(capture.pixelColor(x,y)==QColor("#00D1FF"))++azure;check(button->isChecked()==(azure>20),"File filter checked state is not visibly azure");};
    auto* dxf=manager.findChild<QToolButton*>("fileManagerType_dxf");
    check(dxf->isVisible()&&dxf->isChecked()&&visible("outline.dxf")&&visible("LASER.DXF"),"DXF filter did not start enabled");
    auto* pdf=manager.findChild<QToolButton*>("fileManagerType_pdf");
    check(pdf->isVisible()&&pdf->isChecked()&&visible("manual.pdf")&&visible("SHEET.PDF"),"PDF filter did not start enabled");
    auto* external=manager.findChild<QToolButton*>("fileManagerExternal");
    check(external&&external->isVisible()&&external->isChecked()&&external->menu()&&
          external->popupMode()==QToolButton::MenuButtonPopup,"External files must have one default-on split button");
    check_azure(external);
    check(visible("link.PRT.1000")&&visible("link.asm.12")&&visible("link.drw.111")&&visible("pin.test.prt.10"),
          "Latest Pro/E revisions were not shown independently");
    for(const auto* older:{"link.prt.9","link.prt.999","pin.test.prt.0002"})
        check(table->findItems(older,Qt::MatchExactly,0).empty(),"Stale Pro/E version leaked");
    const auto revision=table->findItems("link.PRT.1000",Qt::MatchExactly,0);
    check(revision.size()==1&&revision.first()->text(2)=="prt"&&!revision.first()->icon(0).isNull(),"Pro/E suffix and icon");
    check(visible("01.prt.1")&&visible("01.neu.1")&&visible("other.NEU"),"Neutral files hidden by same-stem model");
    const auto neutral=table->findItems("01.neu.1",Qt::MatchExactly,0);
    check(neutral.size()==1&&neutral.first()->text(2)=="neu","Neutral revision suffix");
    QString requested;
    manager.open_file_requested=[&](const QString& path){requested=QFileInfo(path).fileName();};
    table->itemDoubleClicked(neutral.first(),0);
    check(requested=="01.neu.1","Neutral double click did not request import");
    const auto freecad=table->findItems("model.FCStd",Qt::MatchExactly,0);
    check(freecad.size()==1,"FreeCAD source missing");
    table->itemDoubleClicked(freecad.front(),0);
    check(requested=="model.FCStd","FreeCAD double click did not request import");
    for(const auto* name:{"source.mitcad","design.sc","desk.SLDPRT","test.SLDASM","feed.f3d","level.IFC","test.ipt"}){
        auto rows=table->findItems(name,Qt::MatchExactly,0);
        check(rows.size()==1,"Native design missing");
        table->itemDoubleClicked(rows.first(),0);
        check(requested==name,"Native design double click missed the STEP bridge");
    }
    const auto figure=table->findItems("figure.GLB",Qt::MatchExactly,0);
    check(figure.size()==1,"GLB source missing");
    table->itemDoubleClicked(figure.front(),0);
    check(requested=="figure.GLB","GLB double click did not request the viewer");
    const auto dwg=table->findItems("plan.dwg",Qt::MatchExactly,0);
    check(dwg.size()==1,"DWG source missing");
    table->itemDoubleClicked(dwg.first(),0);
    check(requested=="plan.dwg","DWG double click did not request import");
    manager.open_file_requested={};
    auto* step=external->findChild<QAction*>("fileManagerExternal_step");
    check(step&&step->isChecked()&&visible("adapter.STP")&&visible("profile.step"),"STEP aliases missing");
    const auto icons=table->findItems("LASER.DXF",Qt::MatchExactly,0);
    check(icons.size()==1&&icons.front()->icon(0).pixmap(20).toImage()==dxf->icon().pixmap(20).toImage(),
          "DXF filename and filter must use the same icon");
    for(const auto& [id,file]:QList<QPair<QString,QString>>{{"iges","rod.IGS"},{"stl","mesh.STL"},{"neu","01.neu.1"},{"cad","shape.sat"},{"dwg","plan.dwg"},
            {"creo","link.asm.12"},{"nx","part._drw.prt"},{"sw","desk.SLDPRT"},{"inventor","test.ipt"},
            {"catia","item.CATProduct"},{"edge","cover.psm"},{"freecad","model.FCStd"},{"parasolid","block.x_t"},
            {"mitcad","source.mitcad"},{"solidcraft","detail.scdwg"},{"gltf","figure.GLB"},
            {"images","badge.PNG"},{"documents","bill.xlsx"},{"archives","box.zip"},{"other","LICENSE"}}) {
        auto* group=external->findChild<QAction*>("fileManagerExternal_"+id);
        check(group&&group->isChecked()&&visible(file),"External group or file missing");
        group->trigger();
        check(!visible(file)&&visible("adapter.STP")&&visible("manual.pdf")&&visible("LASER.DXF"),"External group leaked");
        group->trigger();
    }
    step->trigger();
    check(!visible("adapter.STP")&&!visible("profile.step")&&visible("rod.IGS"),"STEP group not independent");
    external->click();
    check_azure(external);
    check(!visible("rod.IGS")&&!visible("LICENSE")&&visible("Part.prtz")&&visible("manual.pdf")&&visible("LASER.DXF"),
          "Master external switch hid dedicated types or missed extensionless files");
    external->click();
    check(visible("rod.IGS")&&!visible("profile.step")&&!visible("Note.txt"),"Master lost subgroup or glob exclusions");
    check(native_reads==reads_before_filter,"External filters re-read model metadata");
    check_azure(pdf);
    pdf->click();
    check_azure(pdf);
    check(!visible("manual.pdf")&&!visible("SHEET.PDF")&&visible("outline.dxf")&&visible("sheet.drwz"),"PDF filter affected other types or missed uppercase PDF");
    check_azure(dxf);
    dxf->click();
    check_azure(dxf);
    check(!visible("outline.dxf")&&!visible("LASER.DXF")&&visible("sheet.drwz")&&!visible("Note.txt"),"DXF toggle changed unrelated filters or missed uppercase DXF");
    check_azure(assembly);check_azure(material);
    assembly->click();material->click();check(visible("Assembly.asmz")&&!visible("Material.matz")&&visible("Part.prtz"),"Independent file type toggles failed");check(native_reads==reads_before_filter,"File type toggles reloaded native documents");
    check_azure(assembly);check_azure(material);
    const QMap<QString,QString> compoundTypes{{"01.prt.1","prt"},{"01.neu.1","neu"},{"link.PRT.1000","prt"},{"link.asm.12","asm"},{"link.drw.111","drw"},
        {"pin.test.prt.10","prt"},{"part._drw.prt","prt (DRW)"},{"axis.asm_.prt","prt (ASM)"}};
    for(int row=0;row<table->topLevelItemCount();++row){
        const auto* item=table->topLevelItem(row);
        if(item->data(0,Qt::UserRole+3).toBool())continue;
        const auto name=item->text(0);
        check(item->text(2)==compoundTypes.value(name,QFileInfo(name).suffix().toLower()),
              "Type column does not match the document extension or compound CAD type");
    }
    manager.navigate(root);manager.navigate(child);check(assembly->isChecked()&&!material->isChecked(),"File type choices did not survive navigation");QSettings policy(child+"/0000-index/filters.ini",QSettings::IniFormat);check(policy.value("Filters/Hide").toStringList().contains("*.matz")&&policy.value("custom/keep")=="local","Native file filter was not saved to filters.ini or dropped unknown settings");QSettings inherited(root+"/0000-index/files.ini",QSettings::IniFormat);check(inherited.value("custom/keep")=="authored"&&inherited.value("group/zima-cad/disabledPatterns")=="*.prtz","Child filters modified their parent policy");
    check(!step->isChecked()&&!visible("adapter.STP")&&visible("rod.IGS"),"External selection lost on navigation");
    step->trigger();
    check(visible("adapter.STP")&&!visible("Note.txt"),"External group did not restore or bypassed a glob");
    check(!dxf->isChecked()&&!visible("LASER.DXF")&&policy.value("Filters/Hide").toStringList().contains("*.dxf"),"Folder DXF filter did not survive navigation");
    dxf->click();
    check(visible("outline.dxf")&&visible("LASER.DXF")&&!visible("Material.matz")&&visible("sheet.drwz"),"DXF toggle did not restore just DXF files");
    check(!pdf->isChecked()&&!visible("manual.pdf")&&policy.value("Filters/Hide").toStringList().contains("*.pdf"),"Folder PDF filter did not survive navigation and DXF changes");
    pdf->click();
    check(visible("manual.pdf")&&visible("SHEET.PDF")&&visible("outline.dxf")&&!visible("Material.matz"),"PDF toggle did not restore just PDF files");
    QTimer::singleShot(0,[&]{for(auto* widget:QApplication::topLevelWidgets())if(auto* menu=qobject_cast<QMenu*>(widget);menu&&menu->isVisible()){menu->actions().front()->trigger();menu->close();}});table->header()->customContextMenuRequested(QPoint(20,10));check(table->isColumnHidden(2),"Type column cannot be hidden");manager.navigate(child);check(table->isColumnHidden(2),"Type column visibility did not survive refresh");
    auto* filters=manager.findChild<QToolButton*>("fileManagerFilters");check(filters&&!filters->icon().isNull(),"File Filters button or icon is missing");filters->click();auto* editor=manager.findChild<QDialog*>("fileManagerFiltersDialog");check(editor,"File filters editor did not open");editor->findChild<QPlainTextEdit*>("fileManagerHiddenPatterns")->setPlainText("*.prtz");editor->reject();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);check(visible("Part.prtz"),"Filter Cancel changed visibility");
    filters->click();editor=manager.findChild<QDialog*>("fileManagerFiltersDialog");editor->findChild<QCheckBox*>("fileManagerInheritGlobalFilters")->setChecked(false);editor->findChild<QPlainTextEdit*>("fileManagerHiddenPatterns")->setPlainText("Note.txt");editor->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();check(visible("0000-index")&&visible("Material.matz")&&!visible("Note.txt"),"Local filters could not override the global metadata-folder exclusion");
    auto* directory_tree=manager.findChild<QTreeView*>("fileManagerSourceTree_working");
    auto* directory_proxy=qobject_cast<QSortFilterProxyModel*>(directory_tree->model());
    auto* directory_model=qobject_cast<QFileSystemModel*>(directory_proxy->sourceModel());
    // The table above is already populated, but QFileSystemModel delivers
    // directory rows asynchronously after the filter change rebuilds the tree.
    check(QTest::qWaitFor([&] {
        return directory_proxy->mapFromSource(directory_model->index(child+"/0000-index")).isValid();
    },5000),"Metadata folder remains hard-coded hidden in the directory tree");
    settings.file_manager.hidden_patterns={"0000-index","*.matz"};manager.reload_settings(settings);check(visible("Material.matz"),"Local opt-out did not preserve visibility after changing global filters");filters->click();editor=manager.findChild<QDialog*>("fileManagerFiltersDialog");editor->findChild<QCheckBox*>("fileManagerInheritGlobalFilters")->setChecked(true);editor->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);check(!visible("0000-index")&&!visible("Material.matz"),"Global filters were not reapplied after enabling inheritance");
    auto* create=manager.findChild<QPushButton*>("fileManagerNewDirectory");check(create&&create->isEnabled(),"Writable folder creation is disabled");
    {QSettings metadata(child+"/0000-index/metadata.ini",QSettings::IniFormat);metadata.setValue("Directory/PreventParameterEdit",true);metadata.sync();}manager.navigate(child);check(create->isEnabled(),"Parameter protection incorrectly blocks folder creation");create->click();auto* naming=manager.findChild<QDialog*>("pathNameDialog");check(naming,"Folder naming dialog did not open");auto* name=naming->findChild<QLineEdit*>("pathName");name->setText("..");naming->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();check(naming->isVisible(),"Invalid folder name was accepted");name->setText("Created");naming->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();check(QDir(child+"/Created").exists(),"New folder was not created");QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
    {QSettings metadata(child+"/0000-index/metadata.ini",QSettings::IniFormat);metadata.setValue("Directory/PreventRemoval",true);metadata.sync();}manager.navigate(child);check(!create->isEnabled(),"Content protection did not block folder creation");
    {QSettings metadata(child+"/0000-index/metadata.ini",QSettings::IniFormat);metadata.setValue("Directory/PreventRemoval",false);metadata.sync();}
    settings.file_manager.sources.push_back({"protected","Protected",child,child,true,true,false});manager.reload_settings(settings);check(!create->isEnabled(),"Read-only source permits folder creation");
    for(const auto* language:{"cs","en","de","fr","ru","es","pt","zh","ja","ar","fa","he","tr","hi","pl","it"}) {
        auto translations=zima::app::ApplicationSettings::load(root);
        translations.language=language;
        // Reload the actual catalogue for each language through the normal loader.
        {QSettings ini(root+"/config.ini",QSettings::IniFormat);ini.setValue("Application/Language",language);ini.sync();}
        translations=zima::app::ApplicationSettings::load(root);
        zima::app::apply_application_translations(application,translations);
        check(translations.qt_translations.contains("Aktuální složka"),"Current-folder label is missing from the language catalogue");
        {
            if(qEnvironmentVariableIsSet("ZIMA_CAPTURE_GUIDE_DIALOGS")) {
                // Capture only the tree, with disposable project names and no user paths.
                auto guide_settings=translations;
                guide_settings.file_manager.sources.clear();
                const auto project=fixture.filePath("P-100");
                for(const auto* name:{"P-101","P-102","P-103"})
                    check(QDir().mkpath(QDir(project).filePath(name)),"Cannot prepare a guide folder");
                const auto templates=fixture.filePath("templates");
                check(QDir().mkpath(templates),"Cannot prepare a guide catalogue");
                guide_settings.file_manager.sources.push_back({"templates",translations.qt_translations.value("Šablony"),templates,templates});
                zima::app::FileManagerTab guide(guide_settings,project,project+"/P-102");
                guide.working_directory_requested=[](const QString&){};
                guide.resize(1500,440);
                guide.show();
                guide.findChild<QSplitter*>("fileManagerSplitter")->setSizes({340,1160});
                open_source_group(guide);
                guide.navigate(project+"/P-102");application.processEvents();
                QTest::qWait(250);
                zima::tests::save_guide_snapshot(*guide.findChild<QWidget*>("fileManagerSourcePanel"),language,"file-manager");
            }
            zima::app::FileManagerTab localized(translations,root,child);
            localized.resize(1100,700);localized.show();application.processEvents();
            auto* label=localized.findChild<QLabel*>("fileManagerCurrentDirectoryLabel");
            check(label&&label->text()==translations.qt_translations.value("Aktuální složka")+QLatin1Char(':'),
                  "Current-folder label did not use the selected language");
            auto* external_filter=localized.findChild<QToolButton*>("fileManagerExternal");
            check(external_filter&&external_filter->text()==translations.qt_translations.value("External")&&
                  external_filter->findChild<QAction*>("fileManagerExternal_other")->text()==translations.qt_translations.value("Other files"),
                  "External filters are not localized");
            const auto menuWidth=external_filter->style()->pixelMetric(QStyle::PM_MenuButtonIndicator,nullptr,external_filter);
            check(external_filter->width()>=external_filter->fontMetrics().horizontalAdvance(external_filter->text())+menuWidth+12,
                  "External label overlaps the drop-down arrow");
            auto* pdf_filter=localized.findChild<QToolButton*>("fileManagerType_pdf");
            check(pdf_filter&&pdf_filter->text()=="pdf"&&!pdf_filter->icon().isNull(),"PDF filter lost its extension or icon after language switch");
            auto* dxf_filter=localized.findChild<QToolButton*>("fileManagerType_dxf");
            check(dxf_filter&&dxf_filter->text()=="dxf"&&!dxf_filter->icon().isNull(),"DXF filter lost its extension or icon after language switch");
            auto* use_current=localized.findChild<QToolButton*>("fileManagerUseCurrentDirectory");
            check(use_current&&use_current->isVisible()&&use_current->text()==translations.qt_translations.value("Nastavit jako pracovní adresář")&&
                  use_current->toolTip()==use_current->text()&&use_current->accessibleName()==use_current->text(),
                  "Set as working directory did not use the selected language");
            auto* context=localized.findChild<QToolButton*>("fileManagerContext");
            auto* home=localized.findChild<QToolButton*>("fileManagerHome");
            check(home&&home->accessibleName()==translations.qt_translations.value("Domů")&&
                  home->toolTip().startsWith(home->accessibleName()+QLatin1Char('\n')),
                  "Tree header Home did not use the selected language");
            auto* catalogues=localized.findChild<QToolButton*>("fileManagerCatalogues");
            auto* factory=localized.findChild<QToolButton*>("fileManagerFactoryCatalogues");
            check(factory&&factory->text()=="ZIMA-CAD"&&catalogues&&catalogues->text()==translations.qt_translations.value("My sources")&&
                  factory->toolTip()==catalogues->toolTip()&&
                  catalogues->toolTip()==translations.qt_translations.value("Show the sources in the tree"),
                  "Catalogue toggle did not use the selected language");
            check(context&&context->text()==translations.qt_translations.value("Správce souborů")&&
                  context->accessibleName()==context->text()&&context->toolTip()==context->text()+QLatin1Char('\n')+
                  translations.qt_translations.value("Zobrazit celý zdroj a vybrat pracovní adresář"),
                  "File Manager context action did not use the selected language");
            auto* batch=localized.findChild<QPushButton*>("fileManagerBatchRename");
            check(batch&&batch->text()==translations.qt_translations.value("Batch rename…")&&
                  batch->toolTip()==translations.qt_translations.value("Check at least two .prtz, .asmz, .drwz or .toolz files in the same writable folder."),
                  "Batch rename label or help did not use the selected language");
            check(localized.findChild<QPushButton*>("fileManagerCopy")->text()==translations.qt_translations.value("Kopírovat do pracovního adresáře")&&
                  localized.findChild<QPushButton*>("fileManagerMove")->text()==translations.qt_translations.value("Přesunout do pracovního adresáře"),
                  "Working-directory transfers did not use the selected language");
        }
        const auto check_actions=[&](bool enabled,const QString& path) {
            for(const auto* id:{"fileManagerNewDirectory","fileManagerMove","fileManagerDelete"}) {
                auto* button=manager.findChild<QPushButton*>(id);
                check(button&&button->isEnabled()==enabled,"File action protection state differs");
                check(enabled?(QString(id)=="fileManagerMove"?button->toolTip()==QDir::toNativeSeparators(root):button->toolTip().isEmpty()):button->toolTip().contains(path),"File action does not explain its destination or blocking source/folder");
                if(!enabled&&QString(language)!="en")check(!button->toolTip().startsWith("Source '")&&!button->toolTip().startsWith("Folder contents"),"Protection explanation is untranslated");
            }
            check(manager.findChild<QPushButton*>("fileManagerCopy")->isEnabled()==zima::app::file_manager_can_write(settings,root,root),"Copy did not respect destination protection independently of its source");
        };
        manager.reload_settings(settings);check_actions(false,"Protected");
        settings.file_manager.sources.last().read_only=false;manager.reload_settings(settings);check_actions(true,{});
        {QSettings metadata(root+"/0000-index/metadata.ini",QSettings::IniFormat);metadata.setValue("Directory/PreventRemoval",true);metadata.sync();}
        manager.navigate(child);check_actions(false,QDir::toNativeSeparators(root));
        {QSettings metadata(root+"/0000-index/metadata.ini",QSettings::IniFormat);metadata.setValue("Directory/PreventRemoval",false);metadata.sync();}
        manager.navigate(child);check_actions(true,{});
        settings.file_manager.sources.last().read_only=true;
    }
    std::cout<<"File action protections: source read-only, inherited folder lock, unlock, copy availability and explanations in five languages passed\n";
}
template<class Predicate> bool wait_until(Predicate predicate,int timeout_ms=3000){QElapsedTimer timer;timer.start();while(timer.elapsed()<timeout_ms){QApplication::processEvents();if(predicate())return true;QThread::msleep(10);}return predicate();}
void verify_overview_tools(QApplication &application) {
    QTemporaryDir fixture;
    const auto root = fixture.filePath("Project"), index = root + "/0000-index",
               path = index + "/metadata.ini";
    const auto html = index + "/index_cs.html", gallery = root + "/Gallery";
    check(fixture.isValid() && QDir().mkpath(index) && QDir().mkpath(gallery + "/Child"),
          "Cannot stage overview data");
    auto read = [](const QString &name) {
        QFile input(name);
        check(input.open(QIODevice::ReadOnly), "Cannot read overview fixture");
        return input.readAll();
    };
    auto write = [](const QString &name, const QByteArray &data) {
        QFile output(name);
        check(output.open(QIODevice::WriteOnly) && output.write(data) == data.size(),
              "Cannot write overview fixture");
    };
    const auto sample = qEnvironmentVariable("ZIMA_TEST_LEGACY_METADATA");
    if (sample.isEmpty()) {
        write(path, "[Directory]\nVersion=2\nLabel\\cs=Projekt\nLabel\\fr=Projet\n[Parts]\npart\\note=123\n");
        write(html, "<!doctype html><meta charset=utf-8><title>Before</title>");
        QImage photo(32, 32, QImage::Format_RGB32);
        photo.fill(Qt::green);
        check(photo.save(index + "/01.jpg"), "Cannot create project picture");
    } else {
        for (const auto &name :
             {"metadata.ini", "index_cs.html", "01.jpg", "ZIMA-Engineering.svg", "logo-text.png"})
            check(QFile::copy(QDir(sample).filePath(name), QDir(index).filePath(name)),
                  "Cannot copy legacy project");
    }
    const auto original = read(path), page = read(html), picture = read(index + "/01.jpg");
    zima::app::ApplicationSettings settings;
    settings.language = "cs";
    settings.local_config_path = fixture.filePath("config.ini");
    settings.file_manager.default_view = "overview";
    settings.file_manager.sources = {{"mine", "Mine", root, root, true, false, false}};
    zima::app::FileManagerTab manager(settings, root, root);
    manager.resize(1080, 760);
    manager.show();
    application.processEvents();
    auto *tree = open_source_group(manager);
    auto *tabs = manager.findChild<QTabWidget *>("fileManagerViews");
    auto *stack = manager.findChild<QStackedWidget *>("fileManagerOverviewStack");
    auto *web = manager.findChild<QWebEngineView *>("fileManagerOverviewWeb");
    auto *tiles = manager.findChild<QListWidget *>("fileManagerOverview");
    check(web && tiles && tabs && stack && wait_until([&] { return web->url().toLocalFile() == html; }, 8000),
          "Legacy HTML missing");
    const auto project = [&] {
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QTimer::singleShot(0, [&] {
            auto *menu = manager.findChild<QMenu *>("fileManagerSourceMenu");
            check(menu, "No source menu");
            menu->findChild<QAction *>("fileManagerSourceProject")->trigger();
            menu->close();
        });
        tree->customContextMenuRequested(source_point(tree, 0));
        application.processEvents();
        auto *dialog = manager.findChild<QDialog *>("fileManagerProjectEditor");
        check(dialog, "No project editor");
        return dialog;
    };
    const auto confirm = [&](QDialog *dialog) {
        QString error;
        QTimer closer;
        QObject::connect(&closer, &QTimer::timeout, [&] {
            if (auto *message = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
                error = message->text();
                message->reject();
            }
        });
        closer.start(20);
        dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
        if (!error.isEmpty())
            throw std::runtime_error(error.toStdString());
        application.processEvents();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    };
    auto *dialog = project();
    check(dialog->findChild<QLabel *>("projectConversionNotice"), "No v2 migration notice");
    auto *choice = dialog->findChild<QComboBox *>("fileManagerOverviewContent");
    check(choice && choice->count() == 3 && choice->currentData() == "folders",
          "Missing default overview mode");
    choice->setCurrentIndex(choice->findData("images"));
    dialog->reject();
    application.processEvents();
    check(read(path) == original && !QFileInfo::exists(path + ".v2.bak"), "Cancel converted project");
    dialog = project();
    dialog->findChild<QLineEdit *>("projectTitle")->setText("Projekt 3");
    confirm(dialog);
    QSettings converted(path, QSettings::IniFormat);
    check(converted.value("Directory/Version").toInt() == 3 &&
              converted.value("Directory/Kind") == "project" &&
              !converted.value("Directory/Id").toString().isEmpty() &&
              converted.value("Project/Title/cs") == "Projekt 3" &&
              converted.value("Project/Preview") == "01.jpg" && read(path + ".v2.bak") == original &&
              read(html) == page && read(index + "/01.jpg") == picture && stack->currentWidget() != web,
          "Legacy conversion lost data or overview");
    if (sample.isEmpty())
        check(converted.value("Directory/Label/fr") == "Projet" &&
                  converted.value("Parts/part/note") == "123",
              "Legacy fields lost");
    dialog = project();
    dialog->findChild<QCheckBox *>("projectEditableOverview")->setChecked(false);
    confirm(dialog);
    check(stack->currentWidget() == web, "Original HTML not restored");
    tabs->setCurrentIndex(1);
    auto *edit = manager.findChild<QToolButton *>("fileManagerFilesEditHtml");
    auto *pin = manager.findChild<QToolButton *>("fileManagerOverviewPin");
    auto *address = manager.findChild<QLineEdit *>("fileManagerOverviewAddress");
    check(edit && edit->isVisible() && edit->isEnabled() && pin && address, "Missing overview toolbar");
    edit->click();
    auto *editor = manager.findChild<QDialog *>("fileManagerHtmlEditor");
    check(editor, "HTML editor did not open");
    editor->findChild<QPlainTextEdit *>()->insertPlainText("cancel");
    editor->reject();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    check(read(html) == page, "HTML changed on Cancel");
    edit->click();
    editor = manager.findChild<QDialog *>("fileManagerHtmlEditor");
    auto *text = editor->findChild<QPlainTextEdit *>("fileManagerHtmlSource");
    text->selectAll();
    text->insertPlainText("<!doctype html><meta charset=utf-8><title>Žluťoučký</title>");
    confirm(editor);
    check(tabs->currentIndex() == 0 && wait_until([&] { return web->title() == "Žluťoučký"; }, 8000),
          "HTML editor did not reload");
    const auto edited = read(html);
    manager.findChild<QToolButton *>("fileManagerOverviewRefresh")->click();
    check(read(html) == edited && read(path + ".v2.bak") == original,
          "Refresh overwrote authored HTML or v2 backup");
    edit->click();
    editor = manager.findChild<QDialog *>("fileManagerHtmlEditor");
    editor->findChild<QPlainTextEdit *>()->insertPlainText("stale");
    write(html, edited + "<!--external-->");
    bool blocked = false;
    try {
        confirm(editor);
    } catch (const std::runtime_error &) {
        blocked = true;
    }
    check(blocked && read(html) == edited + "<!--external-->", "Stale HTML edit overwrote external changes");
    editor->reject();
    write(html, edited);
    address->setText("javascript:alert(1)");
    QTimer::singleShot(0, [] {
        if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
            box->reject();
    });
    pin->click();
    check(!QFileInfo::exists(index + "/overview.ini") && !pin->isChecked(), "Invalid pin written");
    address->setText("https://127.0.0.1:1/manual");
    pin->click();
    check(QSettings(index + "/overview.ini", QSettings::IniFormat).value("Overview/Url") ==
              "https://127.0.0.1:1/manual",
          "Pin lost");
    manager.navigate(gallery);
    manager.navigate(root);
    check(address->text() == "https://127.0.0.1:1/manual", "Pin did not survive returning to directory");
    pin->menu()->findChild<QAction *>("fileManagerOverviewUnpin")->trigger();
    check(wait_until([&] { return web->url().toLocalFile() == html; }, 8000) && read(html) == edited,
          "Unpin damaged local HTML");
    const auto galleryIndex = gallery + "/0000-index";
    check(QDir().mkpath(galleryIndex), "No gallery index");
    QImage photo(1920, 1080, QImage::Format_RGB32);
    photo.fill(QColor(241, 30, 151));
    check(photo.save(gallery + "/000.jpg"), "No photo");
    constexpr int count = 120;
    for (int i = 1; i < count; ++i)
        check(QFile::copy(gallery + "/000.jpg", gallery + QString("/%1.jpg").arg(i, 3, 10, QChar('0'))),
              "Gallery copy failed");
    touch(gallery + "/Text.txt");
    manager.navigate(gallery);
    application.processEvents();
    check(tiles->count() == 1 && tiles->item(0)->text() == "Child", "Default overview changed");
    const auto has_photo = [&] {
        const auto image = tiles->viewport()->grab().toImage();
        for (int y = 4; y < image.height(); y += 12)
            for (int x = 4; x < image.width(); x += 12) {
                const auto c = image.pixelColor(x, y);
                if (c.red() > 220 && c.blue() > 130 && c.green() < 50)
                    return true;
            }
        return false;
    };
    for (const QString mode : {"folders", "both", "images"}) {
        manager.navigate(root);
        QSettings data(galleryIndex + "/metadata.ini", QSettings::IniFormat);
        data.setValue("Directory/OverviewContent", mode);
        data.sync();
        QElapsedTimer clock;
        clock.start();
        manager.navigate(gallery);
        application.processEvents();
        const auto opened = clock.elapsed();
        check(tiles->count() == (mode == "folders"  ? 1
                                 : mode == "images" ? count
                                                    : count + 1),
              "Incorrect gallery filter");
        if (mode != "folders") {
            check(wait_until(has_photo), "Gallery did not paint visible photos");
            const auto first = clock.elapsed();
            clock.restart();
            tiles->scrollToBottom();
            application.processEvents();
            check(wait_until(has_photo), "Gallery did not paint scrolled photos");
            std::cout << mode.toStdString() << " open " << opened << " ms, first photo " << first
                      << " ms, scroll " << clock.elapsed() << " ms\n";
        } else
            std::cout << "folders open " << opened << " ms\n";
    }
    manager.navigate(root);
    check(read(html) == edited && read(index + "/01.jpg") == picture,
          "Project originals changed while browsing");
    std::cout << "Overview tools and version 2 conversion passed (" << original.size() << " bytes)\n";
}

void verify_folder_paste(QApplication& application){
    // This contract uses Qt's private offscreen clipboard, never the desktop clipboard.
    if(application.platformName()!="offscreen")return;
    QTemporaryDir fixture;
    const auto root=fixture.filePath("Home"),destination=root+"/Target",outside=fixture.filePath("Other");
    check(fixture.isValid()&&QDir().mkpath(destination)&&QDir().mkpath(outside+"/Nested"),"Cannot create paste fixture");
    const QString name="Výkres 10% #1.txt";
    touch(outside+"/"+name);touch(outside+"/Nested/document.pdf");
    zima::app::ApplicationSettings settings;
    settings.local_config_path=fixture.filePath("config.ini");
    settings.file_manager.default_view="files";
    settings.file_manager.sources={{"mine","Mine",root,root,true,false,false}};
    zima::app::FileManagerTab manager(settings,root,root);
    manager.resize(960,720);manager.show();application.processEvents();
    auto* tree=open_source_group(manager);
    auto* source=tree->topLevelItem(0)->child(0);
    source->setExpanded(true);
    check(wait_until([&]{return source->childCount()==1;}),"Paste target missing");
    auto* target=source->child(0);
    const auto paste=[&](QTreeWidgetItem* item,bool enable,bool expect_error=false,
                         QList<QMessageBox::StandardButton> choices={},bool change_target=false){
        bool seen=false,failed=false;
        bool confirmed=true;
        QTimer warning;
        QObject::connect(&warning,&QTimer::timeout,&manager,[&]{
            if(auto* box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget())){
                if(box->objectName()=="fileManagerPasteOverwrite"){
                    const auto path=QDir::fromNativeSeparators(box->informativeText());
                    confirmed=confirmed&&!choices.isEmpty()&&box->defaultButton()==box->button(QMessageBox::Cancel)&&
                        (path==destination+"/"+name||path==destination+"/second.txt");
                    if(change_target&&confirmed){
                        QFile file(path);
                        confirmed=file.open(QIODevice::WriteOnly)&&file.write("external change")==15;
                    }
                    box->button(confirmed?choices.takeFirst():QMessageBox::Cancel)->click();
                }else{failed=true;box->accept();}
            }
        });
        warning.start(10);
        QTimer::singleShot(0,&manager,[&]{
            if(auto* menu=qobject_cast<QMenu*>(QApplication::activePopupWidget())){
                if(auto* action=menu->findChild<QAction*>("fileManagerPaste")){
                    seen=action->isEnabled()==enable;
                    if(enable&&seen)action->trigger();
                }
                menu->close();
            }
        });
        tree->scrollToItem(item);
        tree->customContextMenuRequested(tree->visualItemRect(item).center());
        check(seen&&confirmed&&choices.isEmpty()&&failed==expect_error&&manager.current_directory()==root,"Paste state, collision handling or target mismatch");
    };
    auto* clipboard=application.clipboard();
    clipboard->setText(outside+"/"+name);paste(target,false);
    auto* remote=new QMimeData;remote->setUrls({QUrl("https://example.invalid/test.txt")});
    clipboard->setMimeData(remote);paste(target,false);
    auto* local=new QMimeData;local->setUrls({QUrl::fromLocalFile(outside+"/"+name),QUrl::fromLocalFile(outside+"/Nested")});
    clipboard->setMimeData(local);paste(target,true);
    check(QFileInfo::exists(destination+"/"+name)&&QFileInfo::exists(destination+"/Nested/document.pdf")&&
          QFileInfo::exists(outside+"/"+name)&&QFileInfo::exists(outside+"/Nested/document.pdf"),"Paste lost a file or moved its source");
    paste(target,true,true);
    const auto write=[](const QString& path,const QByteArray& data){
        QFile file(path);check(file.open(QIODevice::WriteOnly)&&file.write(data)==data.size(),"Cannot write paste fixture");
    };
    const auto read=[](const QString& path){
        QFile file(path);check(file.open(QIODevice::ReadOnly),"Missing paste fixture");return file.readAll();
    };
    write(destination+"/"+name,"old");
    write(outside+"/"+name,"new contents");
    write(destination+"/second.txt","keep");
    write(outside+"/second.txt","second copy");
    write(outside+"/fresh.txt","new");
    auto* batch=new QMimeData;
    batch->setUrls({QUrl::fromLocalFile(outside+"/fresh.txt"),QUrl::fromLocalFile(outside+"/"+name),
                    QUrl::fromLocalFile(outside+"/second.txt")});
    clipboard->setMimeData(batch);
    paste(target,true,false,{QMessageBox::Yes,QMessageBox::Cancel});
    check(read(destination+"/"+name)=="old"&&!QFileInfo::exists(destination+"/fresh.txt")&&
          read(destination+"/second.txt")=="keep","Cancel must stop the entire batch before writing");
    paste(target,true,false,{QMessageBox::Yes,QMessageBox::No});
    check(read(destination+"/"+name)=="new contents"&&read(outside+"/"+name)=="new contents"&&
          read(destination+"/second.txt")=="keep"&&read(destination+"/fresh.txt")=="new","Overwrite or skip failed");
    auto* single=new QMimeData;single->setUrls({QUrl::fromLocalFile(outside+"/"+name)});
    clipboard->setMimeData(single);
    paste(target,true,true,{QMessageBox::Yes},true);
    check(read(destination+"/"+name)=="external change","Paste replaced a changed target");
    auto* same=new QMimeData;same->setUrls({QUrl::fromLocalFile(destination+"/"+name)});
    clipboard->setMimeData(same);paste(target,true,true);
    auto* recursive=new QMimeData;recursive->setUrls({QUrl::fromLocalFile(root)});
    clipboard->setMimeData(recursive);paste(target,true,true);
    auto* gnome=new QMimeData;
    gnome->setData("x-special/gnome-copied-files","copy\n"+QUrl::fromLocalFile(outside+"/"+name).toEncoded());
    clipboard->setMimeData(gnome);paste(source,true);
    check(QFileInfo::exists(root+"/"+name),"GNOME file URL was not copied into the source root");
    clipboard->clear();
}

void verify_catalogue_memory(QApplication& application){
    using zima::app::FileManagerTab;
    QTemporaryDir fixture;
    check(fixture.isValid(),"Cannot create navigation fixture");
    const auto home=fixture.filePath("Home"),tables=fixture.filePath("Tables"),mine=fixture.filePath("User");
    const auto target=tables+"/Current/Deep",side=tables+"/Side/Branch",branch=mine+"/Čepy/Deep";
    for(const auto& path:{home,target,side+"/Leaf",tables+"/Closed/Leaf",branch+"/Leaf",mine+"/Side/Leaf"})
        check(QDir().mkpath(path),"Cannot create navigation folders");
    zima::app::ApplicationSettings settings;
    settings.local_config_path=fixture.filePath("config.ini");
    settings.file_manager.default_view="files";
    settings.file_manager.sources={{"engineering_tables","Tables",tables,tables,true,true,true},
                                   {"mine","User",mine,mine,true,false,false},
                                   {"standard","Standard",fixture.path(),fixture.path(),true,true,true}};
    const auto show=[&](FileManagerTab& manager){
        manager.resize(1100,700);manager.show();application.processEvents();
        check(manager.working_directory()==home,"Restoring a folder changed the working directory");
    };
    const auto active=[](FileManagerTab& manager){return manager.findChild<QStackedWidget*>("fileManagerSourceTrees")->currentWidget();};
    const auto tables_tree=[&](FileManagerTab& manager){
        auto* tree=qobject_cast<QTreeView*>(active(manager));
        check(tree&&tree->objectName()=="fileManagerSourceTree_engineering_tables"&&
              manager.findChild<QToolButton*>("fileManagerEngineeringCatalogues")->isChecked(),"Lost the engineering tree");
        return tree;
    };
    const auto index=[](QTreeView* tree,const QString& path){
        auto* proxy=qobject_cast<QSortFilterProxyModel*>(tree->model());
        auto* files=qobject_cast<QFileSystemModel*>(proxy->sourceModel());
        return proxy->mapFromSource(files->index(path));
    };
    {
        FileManagerTab manager(settings,home);show(manager);
        QTest::mouseClick(manager.findChild<QToolButton*>("fileManagerEngineeringCatalogues"),Qt::LeftButton);
        auto* tree=tables_tree(manager);
        for(const auto& path:{tables+"/Side",side,tables+"/Closed"}){
            check(wait_until([&]{return index(tree,path).isValid();}),"Missing engineering branch");
            tree->expand(index(tree,path));
        }
        // Changing the active path invalidates the directory filter's transient indexes.
        const QPersistentModelIndex closed=index(tree,tables+"/Closed");
        tree->collapse(closed);
        const auto point=tree->visualRect(closed).center();
        QTest::mouseClick(tree->viewport(),Qt::LeftButton,Qt::NoModifier,point);
        application.processEvents();
        check(manager.current_directory()==tables+"/Closed"&&!tree->isExpanded(closed)&&tree->isExpanded(index(tree,side)),
              "Engineering tree click changed a branch");
        QTest::mouseDClick(tree->viewport(),Qt::LeftButton,Qt::NoModifier,point);
        QTest::mouseRelease(tree->viewport(),Qt::LeftButton,Qt::NoModifier,point);
        check(tree->isExpanded(closed),"Engineering tree double-click did not expand the active folder");
        tree->collapse(closed);
        manager.navigate(target);
    }
    {
        FileManagerTab picker(settings,home,{},nullptr,FileManagerTab::Purpose::Component);show(picker);
        check(picker.current_directory()==home,"Component picker inherited the Files tab");
        picker.navigate(mine);
    }
    std::swap(settings.file_manager.sources[0],settings.file_manager.sources[2]);
    {
        FileManagerTab manager(settings,home);show(manager);
        auto* tree=tables_tree(manager);
        check(manager.current_directory()==target,"Wrong folder after reopening Files");
        check(wait_until([&]{return tree->isExpanded(index(tree,tables+"/Side"))&&tree->isExpanded(index(tree,side));})&&
              !tree->isExpanded(index(tree,tables+"/Closed")),"Failed to restore nested and collapsed sibling branches");
        open_source_group(manager,true);
    }
    {
        FileManagerTab manager(settings,home);show(manager);
        check(active(manager)->objectName()=="fileManagerFactoryTree"&&manager.current_directory()==target,
              "Tree group and right-hand folder were not restored independently");
        auto* tree=open_source_group(manager);
        auto* source=tree->topLevelItem(0)->child(0);
        const auto child=[](QTreeWidgetItem* parent,const QString& name)->QTreeWidgetItem*{
            for(int i=0;i<parent->childCount();++i)if(parent->child(i)->text(0)==name)return parent->child(i);
            return nullptr;
        };
        source->setExpanded(true);
        check(wait_until([&]{return child(source,"Čepy")&&child(source,"Side");}),"User tree did not load");
        child(source,"Side")->setExpanded(true);
        child(source,"Čepy")->setExpanded(true);
        check(wait_until([&]{return child(child(source,"Čepy"),"Deep");}),"Missing user subfolder");
        auto* deep=child(child(source,"Čepy"),"Deep");
        QTest::mouseClick(tree->viewport(),Qt::LeftButton,Qt::NoModifier,tree->visualItemRect(deep).center());
        check(manager.current_directory()==branch&&!deep->isExpanded(),"User tree click must activate without expanding");
        const auto point=tree->visualItemRect(deep).center();
        QTest::mouseDClick(tree->viewport(),Qt::LeftButton,Qt::NoModifier,point);
        QTest::mouseRelease(tree->viewport(),Qt::LeftButton,Qt::NoModifier,point);
        check(deep->isExpanded(),"User tree double-click did not expand the active folder");
        QTest::mouseClick(tree->viewport(),Qt::LeftButton,Qt::NoModifier,tree->visualItemRect(source).center());
        QTest::mouseClick(tree->viewport(),Qt::LeftButton,Qt::NoModifier,tree->visualItemRect(deep).center());
        check(manager.current_directory()==branch&&deep->isExpanded(),"User tree click collapsed an open folder");
    }
    {
        FileManagerTab manager(settings,home);show(manager);
        const auto check_user=[&]{
            auto* tree=qobject_cast<QTreeWidget*>(active(manager));
            check(tree&&tree->objectName()=="fileManagerUserTree"&&manager.current_directory()==branch,
                  "User source or folder lost after reopen or settings change");
            check(wait_until([&]{
                auto* source=tree->topLevelItem(0)->child(0);
                return source->isExpanded()&&source->childCount()==2&&source->child(0)->isExpanded()&&
                       source->child(1)->isExpanded()&&tree->currentItem()&&tree->currentItem()->text(0)=="Deep";
            }),"User branch, selection or sibling lost");
        };
        check_user();
        manager.reload_settings(settings);check_user();
        qobject_cast<QTreeWidget*>(active(manager))->topLevelItem(0)->setExpanded(false);
    }
    {
        FileManagerTab manager(settings,home);show(manager);
        auto* tree=qobject_cast<QTreeWidget*>(active(manager));
        check(tree&&!tree->topLevelItem(0)->isExpanded()&&manager.current_directory()==branch,
              "Restoring the right-hand folder forced the group open");
    }
    {
        FileManagerTab explicit_tab(settings,home,target);
        check(explicit_tab.current_directory()==target,"Explicit path did not take priority");
    }
    settings.file_manager.sources[1].enabled=false;
    {
        FileManagerTab manager(settings,home);show(manager);
        check(manager.current_directory()==home,"Restored disabled source");
        manager.navigate(target);
    }
    check(QDir().rename(target,target+"-moved"),"Cannot simulate missing directory");
    {
        FileManagerTab manager(settings,home);show(manager);
        check(manager.current_directory()==home,"Did not fall back to Home for missing folder");
    }
    FileManagerTab manager(settings,tables);
    check(manager.current_directory()==home&&manager.working_directory()==tables,
          "Opening Files with another working directory lost the available folder or reset Home");
    std::cout<<"Files restored group, folder and branch state across reopen and reload, with Home and picker isolation\n";
}
void verify_directory_includes(QApplication& application){
    QTemporaryDir fixture;check(fixture.isValid(),"Cannot create include fixture");
    const auto root=fixture.path(),exports=fixture.filePath("exports"),source=fixture.filePath("native"),images=fixture.filePath("images");
    for(const auto& path:{exports,source,images})check(QDir().mkpath(path+"/0000-index/thumbnails"),"Cannot create include directories");
    touch(exports+"/PART.step");touch(exports+"/PART.dxf");touch(exports+"/other.step");
    {QSettings metadata(source+"/0000-index/metadata.ini",QSettings::IniFormat);metadata.setValue("Directory/Version",2);metadata.setValue("Directory/Parameters","material");for(const auto* language:{"cs","en","de","fr","ru"}){metadata.setValue(QString("Parameters/material/Label/%1").arg(language),QString("Material-%1").arg(language));metadata.setValue(QString("Parts/PART/material/%1").arg(language),QString("S355-%1").arg(language));}metadata.sync();}
    {QSettings metadata(exports+"/0000-index/metadata.ini",QSettings::IniFormat);metadata.setValue("Directory/Version",2);metadata.setValue("Directory/Parameters",QVariant{});metadata.setValue("Directory/Label/cs","Exports");metadata.setValue("Directory/IncludeParameters","../native");metadata.setValue("Directory/IncludeThumbnails","../images");metadata.sync();}
    QImage image(20,20,QImage::Format_RGB32);image.fill(Qt::red);check(image.save(images+"/0000-index/thumbnails/PART.png"),"Cannot write included thumbnail");
    const auto read_bytes=[](const QString& path){QFile file(path);check(file.open(QIODevice::ReadOnly),"Cannot read include metadata");return file.readAll();};
    const auto source_bytes=read_bytes(source+"/0000-index/metadata.ini");
    zima::app::ApplicationSettings settings;settings.language="cs";settings.file_manager.default_view="files";settings.file_manager.sources.push_back({"included","Included",source,source,true,true,false});
    zima::app::FileManagerTab tab(settings,root,exports);tab.resize(1200,800);tab.show();application.processEvents();
    auto* table=tab.findChild<QTreeWidget*>("fileManagerFiles");
    const auto item_for=[&](const QString& name){for(int row=0;row<table->topLevelItemCount();++row)if(table->topLevelItem(row)->text(0)==name)return table->topLevelItem(row);throw std::runtime_error("Included export row is absent");};
    for(const auto* language:{"cs","en","de","fr","ru"}){
        settings.language=language;tab.reload_settings(settings);tab.navigate(exports);check(table->columnCount()==6&&table->headerItem()->text(5)==QString("Material-%1").arg(language),"Included parameter label did not follow language");
        for(const auto* name:{"PART.step","PART.dxf"}){auto* item=item_for(name);check(item->text(5)==QString("S355-%1").arg(language)&&item->data(0,Qt::UserRole+4).toString()==images+"/0000-index/thumbnails/PART.png","Relative includes did not match the export stem independently");}
        check(item_for("other.step")->text(5).isEmpty(),"Includes leaked a different file's parameters");
    }
    settings.language="cs";tab.reload_settings(settings);tab.navigate(exports);
    QStyleOptionViewItem option;const auto index=table->indexFromItem(item_for("PART.step"),5);auto* editor=table->itemDelegate()->createEditor(table,option,index);auto* line=qobject_cast<QLineEdit*>(editor);check(line,"Local include override is not editable");line->setText("Local override");table->itemDelegate()->setModelData(editor,table->model(),index);delete editor;tab.navigate(exports);check(item_for("PART.step")->text(5)=="Local override"&&item_for("PART.dxf")->text(5)=="S355-cs","Editing an include changed the source or another export");
    {QSettings local(exports+"/0000-index/metadata.ini",QSettings::IniFormat);local.setValue("Parts/PART.step/material/cs","");local.sync();}tab.navigate(exports);check(item_for("PART.step")->text(5).isEmpty(),"An explicit empty local override was ignored");
    image.fill(Qt::blue);check(image.save(exports+"/PART.png"),"Cannot write local thumbnail");tab.navigate(exports);check(item_for("PART.dxf")->data(0,Qt::UserRole+4).toString()==exports+"/PART.png","Local thumbnail did not override an include");QFile::remove(exports+"/PART.png");
    touch(source+"/PART.prtz");QString revision="1",native_value="Live source";int reads=0;
    tab.native_parameters_revision_requested=[&](const QString&){return revision;};tab.native_parameters_requested=[&](const QString&){++reads;zima::app::FileManagerNativeParameters result;result.order={"material"};result.values.insert("material",native_value);return result;};
    tab.navigate(exports);check(item_for("PART.dxf")->text(5)==native_value,"Native source did not override its stale mirror");const auto previous_reads=reads;tab.navigate(exports);check(reads==previous_reads,"Unchanged included native data was loaded again");revision="2";native_value="Unsaved source";tab.navigate(exports);check(item_for("PART.dxf")->text(5)==native_value&&reads>previous_reads,"Included open document revision did not invalidate metadata");
    check(read_bytes(source+"/0000-index/metadata.ini")==source_bytes,"Browsing or overriding an include changed source metadata");
    const auto show_properties=[&]()->QDialog*{
        tab.findChild<QToolButton*>("fileManagerHome")->click();application.processEvents();
        auto* tree=qobject_cast<QTreeView*>(tab.findChild<QStackedWidget*>("fileManagerSourceTrees")->currentWidget());
        QTimer::singleShot(0,[&]{auto* menu=tab.findChild<QMenu*>("fileManagerTreeMenu");check(menu,"Include directory menu missing");
            auto* action=menu->findChild<QAction*>("fileManagerDirectoryProperties");check(action,"Include directory Properties missing");
            menu->setActiveAction(action);QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);QApplication::sendEvent(menu,&enter);});
        tree->customContextMenuRequested(tree->visualRect(tree->currentIndex()).center());
        auto* dialog=tab.findChild<QDialog*>("fileManagerDirectoryEditor");check(dialog,"Include directory editor missing");return dialog;
    };
    // Edit the working root through its visible folder Properties action.
    const auto root_metadata=root+"/0000-index/metadata.ini";QDir().mkpath(root+"/0000-index");{QSettings local(root_metadata,QSettings::IniFormat);local.setValue("Directory/Version",3);local.sync();}
    auto* dialog=show_properties();auto* parameters=dialog->findChild<QWidget*>("fileManagerIncludeParameters");auto* previews=dialog->findChild<QWidget*>("fileManagerIncludeThumbnails");check(parameters&&previews&&(dialog->windowFlags()&Qt::SubWindow),"Includes do not use the shared properties window");
    parameters->findChild<QPlainTextEdit*>()->setPlainText("native");previews->findChild<QPlainTextEdit*>()->setPlainText("images");application.processEvents();check(parameters->findChild<QLabel*>("includeResolved")->text()==QDir::toNativeSeparators(source),"Resolved include path is not visible");
    const auto field_position=parameters->mapTo(dialog,QPoint{}).y();dialog->resize(dialog->width()+100,dialog->height()+120);application.processEvents();check(parameters->mapTo(dialog,QPoint{}).y()==field_position,"Resizing spread the include fields vertically");
    dialog->reject();application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);{QSettings local(root_metadata,QSettings::IniFormat);check(!local.contains("Directory/IncludeParameters"),"Cancel saved pending includes");}
    dialog=show_properties();parameters=dialog->findChild<QWidget*>("fileManagerIncludeParameters");
    QTimer chooser;chooser.setInterval(10);QObject::connect(&chooser,&QTimer::timeout,&tab,[&]{if(auto* browser=qobject_cast<QFileDialog*>(QApplication::activeModalWidget())){chooser.stop();browser->setDirectory(source);browser->selectFile(source);QMetaObject::invokeMethod(browser,"accept",Qt::DirectConnection);}});chooser.start();parameters->findChild<QPushButton*>("includeBrowse")->click();chooser.stop();
    check(parameters->findChild<QPlainTextEdit*>()->toPlainText()=="native","Include directory chooser did not store a relative path");dialog->findChild<QWidget*>("fileManagerIncludeThumbnails")->findChild<QPlainTextEdit*>()->setPlainText("images");dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
    {QSettings local(root_metadata,QSettings::IniFormat);check(local.value("Directory/IncludeParameters").toStringList()==QStringList{"native"}&&local.value("Directory/IncludeThumbnails").toStringList()==QStringList{"images"},"OK did not persist independent includes");}
    dialog=show_properties();parameters=dialog->findChild<QWidget*>("fileManagerIncludeParameters");check(parameters->findChild<QPlainTextEdit*>()->toPlainText()=="native","Reopening lost the include");parameters->findChild<QToolButton*>("includeClear")->click();dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
    {QSettings local(root_metadata,QSettings::IniFormat);check(local.value("Directory/IncludeParameters").toStringList().isEmpty()&&local.value("Directory/IncludeThumbnails").toStringList()==QStringList{"images"},"Clearing parameters also cleared thumbnails");}
    dialog=show_properties();parameters=dialog->findChild<QWidget*>("fileManagerIncludeParameters");parameters->findChild<QPlainTextEdit*>()->setPlainText("missing");
    dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
    auto* invalid=dialog->findChild<QLabel*>("propertiesSubmitError");
    check(dialog->isVisible() && invalid && invalid->isVisible() && invalid->text().contains("missing"),
          "Invalid include did not keep its editor open with the missing path");
    {QSettings local(root_metadata,QSettings::IniFormat);check(local.value("Directory/IncludeParameters").toStringList().isEmpty(),
        "Invalid include was committed");}
    dialog->reject();application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
    const auto repository=QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath("../..");
    for(const auto* language:{"cs","en","de","fr","ru"}){
        {QSettings config(fixture.filePath("config.ini"),QSettings::IniFormat);config.setValue("Application/Language",language);config.setValue("Paths/Localization",QDir(repository).filePath("config/localization"));config.sync();}
        auto localized=zima::app::ApplicationSettings::load(root,QCoreApplication::applicationFilePath());check(localized.language==language&&localized.qt_translations.contains("Parametry ze zdrojových adresářů"),"Include catalog is unavailable");zima::app::apply_application_translations(application,localized);
        dialog=show_properties();bool translated=false;for(auto* label:dialog->findChildren<QLabel*>())translated=translated||label->text()==localized.qt_translations.value("Parametry ze zdrojových adresářů");check(translated,"Include UI label was not translated after changing language");
        const auto capture=qEnvironmentVariable("ZIMA_FILE_MANAGER_CAPTURE_INCLUDES");if(!capture.isEmpty()&&QString(language)=="cs"){application.processEvents();check(dialog->grab().save(capture),"Cannot capture include properties");}
        dialog->reject();application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
    }
    {QSettings config(fixture.filePath("config.ini"),QSettings::IniFormat);config.setValue("Application/Language","cs");config.sync();}zima::app::apply_application_translations(application,zima::app::ApplicationSettings::load(root,QCoreApplication::applicationFilePath()));
    {QSettings linked(source+"/0000-index/metadata.ini",QSettings::IniFormat);linked.setValue("Directory/IncludeParameters","../exports");linked.sync();}tab.navigate(exports);check(!tab.findChild<QLabel*>("fileManagerIncludeStatus")->text().isEmpty(),"Cyclic includes did not report a visible error");
    {QSettings linked(source+"/0000-index/metadata.ini",QSettings::IniFormat);linked.remove("Directory/IncludeParameters");linked.sync();QSettings local(exports+"/0000-index/metadata.ini",QSettings::IniFormat);local.setValue("Directory/IncludeThumbnails","../missing");local.sync();}tab.navigate(exports);check(!tab.findChild<QLabel*>("fileManagerIncludeStatus")->text().isEmpty(),"Missing thumbnail include was silently ignored");
    const QStringList absolute{source,source};check(zima::app::directory_includes(exports,"Directory/IncludeParameters",&absolute).directories.size()==2,"Absolute or duplicate source resolution failed");
}
void verify_background_file_operations(QApplication& application){
    QTemporaryDir fixture;check(fixture.isValid(),"Cannot create file operations fixture");const auto root=fixture.path();
    const auto source=root+"/source",copy=root+"/copy",moved=root+"/moved";
    for(const auto& path:{source,copy,moved})check(QDir().mkpath(path),"Cannot create operation directories");
    touch(source+"/current.prtz");
    zima::app::ApplicationSettings settings;settings.file_manager.default_view="files";
    settings.file_manager.sources.push_back({"transfer","Transfer fixture",root,root,true,false,false});
    zima::app::FileManagerTab tab(settings,root,source);tab.resize(1100,700);tab.show();application.processEvents();
    const auto select=[&](const QString& directory,const QString& name){
        tab.navigate(directory);auto* files=tab.findChild<QTreeWidget*>("fileManagerFiles");bool found=false;
        for(int row=0;row<files->topLevelItemCount();++row){auto* item=files->topLevelItem(row);const bool yes=item->text(0)==name;
            item->setCheckState(0,yes?Qt::Checked:Qt::Unchecked);found|=yes;}
        check(found,"Operation source row is missing");
    };
    const auto transfer=[&](const QString& directory,const QString& name,const QString& target,const char* button,bool expect_failure=false){
        tab.set_working_directory(target);select(directory,name);
        QTimer answer;answer.setInterval(5);bool chooser=false,warning=false;
        QObject::connect(&answer,&QTimer::timeout,&tab,[&]{
            if(auto* dialog=qobject_cast<QFileDialog*>(QApplication::activeModalWidget())){chooser=true;dialog->reject();}
            if(auto* box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget())){warning=true;std::cerr<<"Transfer result: "<<box->text().toStdString()<<'\n';box->accept();}
        });
        answer.start();tab.findChild<QPushButton*>(button)->click();answer.stop();
        if(warning!=expect_failure)std::cerr<<button<<" from "<<directory.toStdString()<<" to "<<target.toStdString()<<" enabled="<<tab.findChild<QPushButton*>(button)->isEnabled()<<'\n';
        check(!chooser,"Working-directory transfer opened a destination chooser");
        check(warning==expect_failure,"Working-directory transfer returned the wrong outcome");
        check(tab.current_directory()==directory,"Working-directory transfer changed the browsed source");
    };
    const auto bytes=[](const QString& path){QFile file(path);check(file.open(QIODevice::ReadOnly),"Transfer fixture cannot be read");return file.readAll();};
    const auto original=bytes(source+"/current.prtz");
    transfer(source,"current.prtz",copy,"fileManagerCopy");
    check(QFileInfo::exists(source+"/current.prtz")&&QFileInfo::exists(copy+"/current.prtz"),"Background copy lost the source or destination");
    check(bytes(copy+"/current.prtz")==original,"Copy changed file contents");
    {QFile file(copy+"/current.prtz");check(file.open(QIODevice::WriteOnly),"Cannot prepare collision");file.write("existing destination");}
    for(const auto* button:{"fileManagerCopy","fileManagerMove"}) {
        transfer(source,"current.prtz",copy,button,true);
        check(bytes(source+"/current.prtz")==original&&bytes(copy+"/current.prtz")=="existing destination","A collision overwrote the destination or removed the source");
        transfer(source,"current.prtz",source,button,true);
        check(bytes(source+"/current.prtz")==original,"Same-directory transfer changed the source");
    }
    check(QDir().mkpath(source+"/nested"),"Cannot create recursive transfer fixture");
    for(const auto* button:{"fileManagerCopy","fileManagerMove"}) {
        transfer(root,"source",source+"/nested",button,true);
        check(!QFileInfo::exists(source+"/nested/source")&&bytes(source+"/current.prtz")==original,"Transfer into its own subtree changed the source");
    }
    transfer(copy,"current.prtz",moved,"fileManagerMove");
    check(!QFileInfo::exists(copy+"/current.prtz")&&QFileInfo::exists(moved+"/current.prtz"),"Background move lost its destination or retained its original");
    check(bytes(moved+"/current.prtz")=="existing destination","Move changed file contents");
    const auto recycle=[&](const char* button,bool confirm,bool change){
        QTimer answer;answer.setInterval(5);bool question=false,warning=false;
        QObject::connect(&answer,&QTimer::timeout,&tab,[&]{if(auto* box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget())){
            if(box->standardButtons().testFlag(QMessageBox::Yes)){
                question=true;if(change){QFile file(source+"/archive.prtz.1");check(file.open(QIODevice::Append),"Cannot change archive at confirmation");file.write("changed");}
                box->button(confirm?QMessageBox::Yes:QMessageBox::No)->click();
            }else {warning=true;std::cerr<<"File operation diagnostic ("<<button<<"): "<<box->text().toStdString()<<'\n';box->accept();}
        }});
        answer.start();tab.findChild<QPushButton*>(button)->click();answer.stop();
        check(question,"Recycle skipped confirmation");check(warning==change,"Recycle changed-file validation produced the wrong outcome");
    };
    select(moved,"current.prtz");recycle("fileManagerDelete",false,false);check(QFileInfo::exists(moved+"/current.prtz"),"Delete Cancel changed its source");
    recycle("fileManagerDelete",true,false);check(!QFileInfo::exists(moved+"/current.prtz"),"Background Delete did not recycle its source");
    const auto project=root+"/Expanded",nested=project+"/Parts",leaf=nested+"/detail";
    check(QDir().mkpath(leaf),"Expanded project fixture");
    const auto visit=[&](zima::app::FileManagerTab& manager){
        manager.navigate(nested);
        auto* stack=manager.findChild<QStackedWidget*>("fileManagerSourceTrees");
        auto* view=qobject_cast<QTreeView*>(stack->currentWidget());
        check(view&&wait_until([&]{
            const auto idx=view->currentIndex();
            return idx.isValid()&&view->isExpanded(idx)&&view->model()->rowCount(idx)>0;
        }),"The nested directory did not finish loading");
    };
    zima::app::FileManagerTab second(settings,root,root);
    second.resize(960,720);second.show();
    visit(second);second.hide();
    auto* tree=open_source_group(tab);
    auto* top=tree->topLevelItem(0)->child(0);
    auto child=[](QTreeWidgetItem* parent,const QString& name)->QTreeWidgetItem*{
        if(parent)for(int i=0;i<parent->childCount();++i)
            if(parent->child(i)->text(0)==name)return parent->child(i);
        return nullptr;
    };
    top->setExpanded(true);
    check(wait_until([&]{return child(top,"Expanded");}),"Missing project in catalogue");
    child(top,"Expanded")->setExpanded(true);
    check(wait_until([&]{return child(child(top,"Expanded"),"Parts");}),"Missing Parts folder");
    child(child(top,"Expanded"),"Parts")->setExpanded(true);
    check(wait_until([&]{return child(child(child(top,"Expanded"),"Parts"),"detail");}),"Expanded folder not loaded");
    select(root,"source"); // An unrelated checked row must survive a tree action.
    auto tree_create=[&](QTreeWidgetItem* parent,bool confirm){
        const auto* menuName=parent==top?"fileManagerSourceMenu":"fileManagerTreeMenu";
        const QString name=confirm?"New folder ěšč":"Cancelled folder";
        bool action=false;
        QTimer::singleShot(0,&tab,[&]{
            if(auto* menu=tab.findChild<QMenu*>(menuName)){
                auto* item=menu->findChild<QAction*>("fileManagerNewSubdirectory");
                action=item&&item->isEnabled();
                if(action)item->trigger();
                menu->close();
            }
        });
        tree->scrollToItem(parent);
        tree->customContextMenuRequested(tree->visualItemRect(parent).center());
        auto* dialog=tab.findChild<QDialog*>("pathNameDialog");
        check(action&&dialog&&dialog->findChild<QComboBox*>("fileManagerDirectoryPrototype"),"Tree creation missed the prototype chooser");
        dialog->findChild<QLineEdit*>("pathName")->setText(name);
        dialog->findChild<QDialogButtonBox*>()->button(confirm?QDialogButtonBox::Ok:QDialogButtonBox::Cancel)->click();
        QApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
        check(tab.current_directory()==root,"Tree creation changed the open folder");
        return name;
    };
    const auto cancelled=tree_create(top,false);
    check(!QFileInfo::exists(root+"/"+cancelled),"Cancelled creation at source root");
    const auto created=tree_create(child(top,"Expanded"),true);
    // Intercept the system handoff so the test cannot launch a real file manager.
    QTextBrowser receiver;
    QList<QUrl> folders;
    QObject::connect(&receiver,&QTextBrowser::anchorClicked,&receiver,[&](const QUrl& url){folders.append(url);});
    QDesktopServices::setUrlHandler("file",&receiver,"anchorClicked");
    for(auto* item:{top,child(top,"Expanded")}){
        QTimer::singleShot(0,&tab,[&]{
            if(auto* menu=qobject_cast<QMenu*>(QApplication::activePopupWidget())){
                if(auto* action=menu->findChild<QAction*>("fileManagerOpenSystemFolder"))action->trigger();
                menu->close();
            }
        });
        tree->scrollToItem(item);
        tree->customContextMenuRequested(tree->visualItemRect(item).center());
    }
    QDesktopServices::unsetUrlHandler("file");
    check(folders==QList<QUrl>{QUrl::fromLocalFile(root),QUrl::fromLocalFile(project)}&&tab.current_directory()==root,
          "System file manager action must open the clicked directory without navigating the tab");
    check(QFileInfo(project+"/"+created).isDir()&&!QFileInfo::exists(root+"/"+created)&&
        wait_until([&]{return child(child(top,"Expanded"),created);}),"New folder missed its clicked parent or live tree");
    auto tree_delete=[&](bool confirm,bool protected_child){
        bool action=false,question=false,warning=false;
        QTimer answer;answer.setInterval(10);
        QObject::connect(&answer,&QTimer::timeout,&tab,[&]{
            auto* box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
            if(!box)return;
            if(box->standardButtons().testFlag(QMessageBox::Yes)){
                question=box->informativeText()==QDir::toNativeSeparators(project);
                box->button(confirm?QMessageBox::Yes:QMessageBox::No)->click();
            }else {warning=true;box->accept();}
        });
        answer.start();
        QTimer::singleShot(0,&tab,[&]{
            if(auto* menu=tab.findChild<QMenu*>("fileManagerTreeMenu")){
                auto* item=menu->findChild<QAction*>("fileManagerDeleteDirectory");
                action=item&&item->isEnabled();
                if(action)item->trigger();
                menu->close();
            }
        });
        tree->customContextMenuRequested(tree->visualItemRect(child(top,"Expanded")).center());
        answer.stop();
        check(action&&question!=protected_child&&warning==protected_child,"Wrong folder menu or confirmation");
        check(QFileInfo::exists(source),"Tree delete applied the file list checkboxes");
    };
    tree_delete(false,false);
    check(QFileInfo::exists(leaf),"Cancel changed expanded project");
    check(QDir().mkpath(leaf+"/0000-index"),"Protection fixture");
    {QSettings protection(leaf+"/0000-index/metadata.ini",QSettings::IniFormat);protection.setValue("Directory/PreventRemoval",true);}
    tree_delete(true,true);
    check(QFileInfo::exists(leaf),"Tree delete ignored protected descendant");
    {QSettings protection(leaf+"/0000-index/metadata.ini",QSettings::IniFormat);protection.setValue("Directory/PreventRemoval",false);}
    tree_delete(true,false);
    check(!QFileInfo::exists(project)&&second.current_directory()==root,"Expanded project or inactive tab not updated");
    check(wait_until([&]{return !child(top,"Expanded")&&child(top,"source");}),"Stale deleted folder");
    check(QDir().mkpath(leaf)&&wait_until([&]{return child(top,"Expanded");}),"Tree lost filesystem notifications after recycling");
    visit(second);second.navigate(root);
    select(root,"Expanded");recycle("fileManagerDelete",true,false);
    check(!QFileInfo::exists(project)&&QFileInfo::exists(source),"List could not recycle a previously opened tree");
    std::cout<<"Created a subfolder under the clicked tree parent and recycled expanded folders with another tab, protection, Cancel and live refresh\n";
    std::cout<<"Background file operations: direct working-directory copy/move, exact bytes, collisions, same-directory and recursive rejection, recycle/Cancel passed\n";
}

void verify_native_icons_and_cleanup(QApplication& application){
    QTemporaryDir fixture;check(fixture.isValid(),"Cannot create template fixture");const auto templates=fixture.filePath("templates");check(QDir().mkpath(templates+"/0000-index")&&QDir().mkpath(templates+"/child"),"Cannot create protected templates");
    const QMap<QString,QString> names{{"START.prtz","part"},{"START.PRTZ.2","part"},{"START.asmz","assembly"},{"START.ASMZ.12","assembly"},{"sheet.drwz","drawing"},{"frame.frmz.3","drawing-format"},{"title.tblz","title-block"},{"text.symz","symbol"}};
    for(auto it=names.cbegin();it!=names.cend();++it)touch(QDir(templates).filePath(it.key()));
    {QSettings metadata(templates+"/0000-index/metadata.ini",QSettings::IniFormat);metadata.setValue("Directory/Version",3);metadata.setValue("Directory/PreventRemoval",true);metadata.sync();}
    zima::app::ApplicationSettings settings;settings.file_manager.default_view="files";settings.file_manager.sources.push_back({"templates","Templates",templates,templates,true,false,true});
    zima::app::FileManagerTab tab(settings,fixture.path(),templates);tab.resize(1100,700);tab.show();application.processEvents();
    auto* table=tab.findChild<QTreeWidget*>("fileManagerFiles");check(!tab.findChild<QToolButton*>("fileManagerFilterVersions")&&!tab.findChild<QPushButton*>("fileManagerClean"),"Removed version UI is still present");
    for(const auto* theme:{"light","dark","light"}){
        settings.theme=theme;zima::app::apply_application_appearance(application,settings);application.processEvents();
        for(int row=0;row<table->topLevelItemCount();++row){auto* item=table->topLevelItem(row);const auto icon_name=names.value(item->text(0));check(!item->text(0).contains(QRegularExpression("\\.[0-9]+$")),"Numbered file is visible in File Manager");if(icon_name.isEmpty())continue;check(!item->icon(0).isNull()&&item->icon(0).pixmap(32,32).toImage()==zima::app::resource_icon(icon_name).pixmap(32,32).toImage(),"Native current-file icon depends on system association or theme");}
    }
    check(zima::app::native_file_icon(QFileInfo(templates+"/foreign.prt")).isNull(),"Native icon mapping changed a foreign file association");
    auto* sources=open_source_group(tab,true);
    const auto sourcePoint=source_point(sources,0);
    QTimer::singleShot(0,[&]{auto* menu=tab.findChild<QMenu*>("fileManagerSourceMenu");if(menu){check(!menu->findChild<QAction*>("fileManagerSourceClean"),"Source menu still exposes archive cleanup");menu->close();}});sources->customContextMenuRequested(sourcePoint);
    tab.navigate(templates);QTimer::singleShot(0,[&]{auto* menu=tab.findChild<QMenu*>("fileManagerSourceMenu");if(menu){menu->findChild<QAction*>("fileManagerSourceProperties")->trigger();menu->close();}});sources->customContextMenuRequested(sourcePoint);auto* dialog=tab.findChild<QDialog*>("fileManagerDirectoryEditor");check(dialog,"Template Properties are unavailable");dialog->findChild<QCheckBox*>("fileManagerDirectoryPreventRemoval")->setChecked(false);dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();application.processEvents();
    for(auto it=names.cbegin();it!=names.cend();++it)check(QFileInfo::exists(QDir(templates).filePath(it.key())),"Changing protection removed a template or archive");
}

void verify_directory_scripts(QApplication& app){
    QTemporaryDir tmp;
    check(tmp.isValid(),"Script fixture");
    const auto root=tmp.filePath("Site & 100% !test!");
    const auto child=root+"/Child & test";
    const auto local=child+"/0000-index/scripts";
    const auto global=root+"/0000-index/scripts";
    check(QDir().mkpath(local)&&QDir().mkpath(global),"Script folders");
    const auto write=[](QString path,QByteArray bytes){
        QFile script(path);check(script.open(QIODevice::WriteOnly)&&script.write(bytes)==bytes.size(),"Script write");
    };
    write(global+"/Test & 100%.bat","@echo off\r\nset ZCP_ > report.txt\r\necho success\r\n");
    write(global+"/Test & 100%.sh","#!/bin/sh\nprintf '%s\\n' \"$ZCP_DIRECTORY\" \"$ZCP_DATASOURCE_ROOT\" \"$ZCP_WORKDIR\" > report.txt\necho success\n");
    write(global+"/skip.py","exit(1)");
    write(local+"/Local.bat","@exit /b 17\r\n");
    write(local+"/Local.sh","exit 17\n");
    zima::app::ApplicationSettings settings;
    settings.base_config_path=tmp.filePath("test.ini");
    settings.file_manager.default_view="files";
    settings.file_manager.sources={{"site","Site",root,root,true,false,false}};
    zima::app::FileManagerTab manager(settings,tmp.path(),root);
    manager.resize(1100,760);manager.show();app.processEvents();
    auto* files=manager.findChild<QTreeWidget*>("fileManagerFiles");
    check(files,"Folder list");
    auto* tree=open_source_group(manager);
    bool sourceMenu=false;
    QTimer::singleShot(0,&manager,[&]{
        if(auto* menu=manager.findChild<QMenu*>("fileManagerSourceMenu")){
            auto* sub=menu->findChild<QMenu*>("fileManagerScripts");
            sourceMenu=sub&&sub->actions().size()==1;
            menu->close();
        }
    });
    tree->customContextMenuRequested(source_point(tree,0));
    check(sourceMenu,"Source scripts missing or duplicated");
    auto invoke=[&](int selection,bool accept){
        manager.navigate(root);app.processEvents();
        const auto rows=files->findItems("Child & test",Qt::MatchExactly,0);
        check(rows.size()==1,"Folder missing");
        bool found=false,confirmed=false;
        QTimer::singleShot(0,&manager,[&]{
            if(auto* menu=manager.findChild<QMenu*>("fileManagerDirectoryMenu")){
                auto* scripts=menu->findChild<QMenu*>("fileManagerScripts");
                found=scripts&&scripts->actions().size()==3&&scripts->actions()[1]->isSeparator();
                if(found){
                    QTimer::singleShot(0,&manager,[&]{
                        if(auto* box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget())){
                            confirmed=box->objectName()=="fileManagerConfirmScript"&&box->defaultButton()==box->button(QMessageBox::Cancel)
                                &&box->informativeText().contains("Child & test");
                            box->button(accept?QMessageBox::Ok:QMessageBox::Cancel)->click();
                        }
                    });
                    scripts->actions()[selection]->trigger();
                }
                menu->close();
            }
        });
        files->customContextMenuRequested(files->visualItemRect(rows.front()).center());
        check(found&&confirmed,"Directory actions or confirmation missing");
        if(!accept)return;
        auto* status=manager.findChild<QMessageBox*>("fileManagerScriptStatus");
        check(status,"Script status missing");
        QElapsedTimer wait;wait.start();
        while(!status->text().contains('\n')&&wait.elapsed()<10000)QTest::qWait(15);
        check(selection==0?status->detailedText().contains("success")&&status->icon()!=QMessageBox::Warning:
              status->text().contains("17")&&status->icon()==QMessageBox::Warning,"Wrong result");
        status->close();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
    };
    invoke(0,false);
    QFile report(child+"/report.txt");
    check(!report.exists(),"Cancel executed a script");
    invoke(0,true);
    check(report.open(QIODevice::ReadOnly),"Script used wrong working directory");
    const auto content=report.readAll();
    check(content.contains(child.toUtf8())&&content.contains(root.toUtf8())&&content.contains(tmp.path().toUtf8()),
          "Source or working folder missing");
    invoke(2,true);
    settings.file_manager.sources[0].read_only=true;
    manager.reload_settings(settings);app.processEvents();
    tree=open_source_group(manager);
    bool locked=false;
    QTimer::singleShot(0,&manager,[&]{
        if(auto* menu=manager.findChild<QMenu*>("fileManagerSourceMenu")){
            locked=!menu->findChild<QMenu*>("fileManagerScripts");
            menu->close();
        }
    });
    tree->customContextMenuRequested(source_point(tree,0));
    check(locked,"Read-only source exposed scripts");
}

void verify_figure_library(QApplication& app){
    const auto root=QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath("../../config/lib/01-ZIMA-CAD/02-NATIVE");
    const auto folder=QDir(root).filePath("01-FIGURES");
    const QMap<QString,int> kg{{"Man-1800",80},{"Woman-1680",65},{"Boy-1360",32},{"Girl-1260",25}};
    const auto wait=[&](auto ready){
        QElapsedTimer timer;timer.start();
        while(!ready()&&timer.elapsed()<10000){app.processEvents();QThread::msleep(10);}
        return ready();
    };
    for(const QString lang:{"cs","en","de","fr","ru","it","pl"}){
        zima::app::ApplicationSettings settings;settings.language=lang;
        settings.theme=lang=="cs"?"dark":"light";settings.file_manager.default_view="overview";
        zima::app::apply_application_appearance(app,settings);
        zima::app::FileManagerTab tab(settings,root,root);
        tab.resize(1240,780);tab.show();app.processEvents();
        QString opened;
        tab.open_file_requested=[&](const QString& file){opened=file;};
        tab.navigate(folder);
        auto* web=tab.findChild<QWebEngineView*>("fileManagerOverviewWeb");
        check(web,"Mannequin overview missing");
        bool loaded=false;
        QObject::connect(web,&QWebEngineView::loadFinished,&tab,[&](bool ok){loaded=ok;});
        check(wait([&]{return loaded;})&&web->url().fileName()=="index_"+lang+".html","Wrong mannequin language");
        auto layout=std::make_shared<QVariant>();
        web->page()->runJavaScript("document.images.length===4 && [...document.images].every(i=>i.naturalHeight>0) && document.body.scrollWidth<=innerWidth",
            [layout](const QVariant& value){*layout=value;});
        check(wait([&]{return layout->isValid();})&&layout->toBool(),"Missing or clipped mannequin images");
        if(const auto capture=qEnvironmentVariable("ZIMA_VERIFY_LIBRARY_CAPTURE");!capture.isEmpty()){
            QTest::qWait(450);
            check(web->grab().save(capture+"-"+lang+".png"),"Cannot capture mannequin overview");
        }
        web->page()->runJavaScript("document.querySelector('section a').click()");
        check(wait([&]{return !opened.isEmpty();})&&QFileInfo(opened).fileName()=="Man-1800.prtz","Mannequin link");
        tab.findChild<QTabWidget*>("fileManagerViews")->setCurrentIndex(1);app.processEvents();
        auto* table=tab.findChild<QTreeWidget*>("fileManagerFiles");
        check(table&&table->columnCount()>=7&&table->headerItem()->text(6).contains("[kg]"),"Mass column missing");
        int parts=0;
        for(int i=0;i<table->topLevelItemCount();++i){
            auto* item=table->topLevelItem(i);
            const auto name=item->data(0,Qt::UserRole+1).toString();
            if(!kg.contains(name))continue;
            ++parts;
            check(!QImage(item->data(0,Qt::UserRole+4).toString()).isNull(),"Mannequin thumbnail");
            check(item->text(5)==name.section('-',1)&&item->text(6).toInt()==kg.value(name),"Mannequin dimensions");
        }
        check(parts==4,"Native mannequin rows");
    }
}
void verify_reference_themes(QApplication& application,const QString& relative_root,const QString& leaf,int subject_count){
    const QString repository=QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath("../..");
    const QString root=QDir(repository).filePath(relative_root);
    const auto original=zima::app::ApplicationSettings::load();
    zima::app::ApplicationSettings settings;settings.language="cs";settings.theme="light";settings.file_manager.default_view="overview";
    settings.file_manager.company_website="https://example.com/company?name=O%27Reilly&source=tables";
    zima::app::apply_application_appearance(application,settings);
    zima::app::FileManagerTab tab(settings,root,root);tab.resize(1300,850);tab.show();application.processEvents();
    auto* overview=tab.findChild<QListWidget*>("fileManagerOverview");
    check(overview&&overview->count()==subject_count,"Reference root does not use the expected automatic subject overview");
    for(int i=0;i<overview->count();++i)check(!overview->item(i)->icon().isNull(),"Units directory preview is missing");
    tab.navigate(root+"/"+leaf);
    auto* web=tab.findChild<QWebEngineView*>("fileManagerOverviewWeb");check(web,"Unit table did not open in the native overview");
    bool loaded=false;QObject::connect(web,&QWebEngineView::loadFinished,&tab,[&](bool ok){loaded=ok;});
    const auto wait=[&](const auto& ready,const char* message){QElapsedTimer timer;timer.start();while(!ready()&&timer.elapsed()<10000){application.processEvents();QThread::msleep(10);}check(ready(),message);};
    const auto read=[&](const QString& script){
        struct Result{bool done{};QVariant value;};auto result=std::make_shared<Result>();
        web->page()->runJavaScript(script,[result](const QVariant& value){result->value=value;result->done=true;});
        wait([&]{return result->done;},"Native unit table JavaScript inspection timed out");return result->value;
    };
    wait([&]{return loaded;},"Native unit table did not finish loading");
    int reloads=0;QObject::connect(web,&QWebEngineView::loadStarted,&tab,[&]{++reloads;});
    for(const auto* language:{"cs","en","de","fr","ru","pl","it"}){
        if((QString::fromLatin1(language)=="pl"||QString::fromLatin1(language)=="it")&&!relative_root.endsWith("18-TRANSMISSIONS"))continue;
        if(settings.language!=language){loaded=false;settings.language=language;tab.reload_settings(settings);wait([&]{return loaded;},"Localized native unit table did not load");}
        check(read("document.documentElement.lang").toString()==language,"Native unit table language differs from settings");
        check(read("document.querySelector('a.reference-brand')?.getAttribute('href')").toString()==settings.file_manager.company_website,"Reference logo ignored the configured company website");
        const int before=reloads;
        for(const auto* theme:{"light","dark","light"}){
            settings.theme=theme;zima::app::apply_application_appearance(application,settings);
            const bool dark=settings.theme=="dark";
            check(read("(() => {const rows=document.querySelectorAll('tbody tr');if(rows.length<2)return false;rows[0].cells[0].click();if(!rows[0].classList.contains('reference-selected-row'))return false;rows[1].cells[1].click();return document.querySelectorAll('.reference-selected-row').length===1&&rows[1].classList.contains('reference-selected-row')&&[...rows[1].cells].every(c=>getComputedStyle(c).backgroundColor==='rgb(0, 209, 255)'&&getComputedStyle(c).color==='rgb(16, 35, 44)')})()").toBool(),"Table reading marker did not move or cover the complete row");
            wait([&]{return read("document.documentElement.dataset.zimaTheme").toString()==theme;},"Unit table did not follow the application theme");
            if(relative_root.endsWith("18-TRANSMISSIONS")&&leaf.startsWith("02-BELT-DRIVES/")) {
                check(read("[...document.images].every(i=>i.complete&&i.naturalWidth>0)").toBool(),"Transmission illustration did not load");
                check(read("document.querySelectorAll('footer a').length").toInt()==0,"Transmission page retained source-link controls");
                const int expected=leaf=="02-BELT-DRIVES/01-V-PULLEYS"?8:3;
                check(read("document.querySelector('thead tr').cells.length").toInt()==expected,"Pulley table column count changed");
                read("window.__zcFrameReady=false;requestAnimationFrame(()=>requestAnimationFrame(()=>window.__zcFrameReady=true));true");
                wait([&]{return read("window.__zcFrameReady===true").toBool();},"Pulley image frame did not settle");
                const auto bounds=read("(()=>{const r=document.querySelector('figure img').getBoundingClientRect();return [r.left+2,r.top+2]})()").toList();
                // Chromium can submit the composite after the animation frame.
                QPixmap capture;
                wait([&]{
                    capture=web->grab();const auto scale=capture.devicePixelRatio();
                    const auto ink=capture.toImage().pixelColor(qRound(bounds[0].toDouble()*scale),qRound(bounds[1].toDouble()*scale));
                    return dark?ink.lightness()<96:ink.lightness()>224;
                },"Pulley diagram background did not follow its ink theme");
                QDir().mkpath("build/verification/transmission-tables-ui");
                check(capture.save(QString("build/verification/transmission-tables-ui/%1-%2-%3.png").arg(leaf.section('/',-1),language,theme)),"Could not capture transmission reference");
            }
            const auto background=application.palette().color(QPalette::Base);
            check(read("getComputedStyle(document.body).backgroundColor").toString()==QString("rgb(%1, %2, %3)").arg(background.red()).arg(background.green()).arg(background.blue()),"Unit table CSS did not follow the application palette");
            check(read("getComputedStyle(document.querySelector('.reference-brand')).backgroundColor").toString()=="rgba(0, 0, 0, 0)","Reference logo regained an opaque background");
            check(read("getComputedStyle(document.documentElement).colorScheme").toString()==(dark?"dark":"light"),"SVG logo did not inherit the application color scheme");
            if(leaf.startsWith("04-SCREWS/")) {
                wait([&]{return read("[...document.querySelectorAll('figure img')].every(i=>i.complete&&i.naturalWidth>0)").toBool();},"Factory fastener illustration did not load");
                check(read("(() => {const figures=[...document.querySelectorAll('.reference-figures-side-by-side figure')];return figures.every((f,i)=>{const r=f.getBoundingClientRect();if(i===0)return true;const p=figures[i-1].getBoundingClientRect();return Math.abs(r.top-p.top)<1&&Math.abs(r.left-p.right)<1})})()").toBool(),"Paired factory illustrations are not contiguous in one row");
                check(read("(() => {const regions=[...document.querySelectorAll('.table-scroll--frozen')];return regions.length>0&&regions.every(r=>{if(r.scrollHeight<=r.clientHeight)return true;const h=r.querySelector('thead th'),t=h.getBoundingClientRect().top;r.scrollTop=240;const ok=r.scrollTop>0&&Math.abs(h.getBoundingClientRect().top-t)<1;r.scrollTop=0;return ok})})()").toBool(),"Factory fastener table header moved while scrolling");
                if(settings.language=="cs"&&!dark) {
                    QDir().mkpath("build/factory-fastener-ui");auto filename=leaf;filename.replace('/','_');
                    check(web->grab().save("build/factory-fastener-ui/"+filename+".png"),"Could not save native HTML verification image");
                }
            }
            if(leaf=="01-GENERAL") {
                check(read("document.querySelectorAll('tbody tr').length").toInt()==392&&read("document.querySelectorAll('table').length").toInt()==1,"Merged metric table lost rows or retained split tables");
                check(read("document.querySelectorAll('tr.preferred-row').length").toInt()==25,"Merged metric table lost first-choice marking");
                check(read("(() => {const r=document.querySelector('.table-scroll--frozen'),h=r.querySelector('thead th'),b=r.querySelector('tbody td');r.scrollTop=0;const ht=h.getBoundingClientRect().top,bt=b.getBoundingClientRect().top;r.scrollTop=240;const ok=r.scrollTop>0&&Math.abs(h.getBoundingClientRect().top-ht)<1&&b.getBoundingClientRect().top<bt-100;r.scrollTop=0;return ok})()").toBool(),"Merged metric header moved or its body did not scroll");
                check(read("(() => {const r=document.querySelector('tr.preferred-row');return getComputedStyle(r.querySelector('th')).backgroundColor===getComputedStyle(r.querySelector('td')).backgroundColor&&getComputedStyle(r.querySelector('td')).backgroundColor!==getComputedStyle(document.body).backgroundColor})()").toBool(),"Preferred metric rows lost contrast or their sticky-column color");
            }
            if(leaf=="02-PRECISION"||leaf=="04-WHITWORTH"||leaf.startsWith("03-INCH/")||leaf.startsWith("06-TRAPEZOID/")||leaf=="01-SHAFT-END/03-TORQUE"||leaf=="03-FINE/03-ACCURACY")
                check(read("(() => {const regions=[...document.querySelectorAll('.table-scroll--frozen')];return regions.length>0&&regions.every(r=>{if(r.scrollHeight<=r.clientHeight)return true;const h=r.querySelector('thead th'),t=h.getBoundingClientRect().top;r.scrollTop=240;const ok=r.scrollTop>0&&Math.abs(h.getBoundingClientRect().top-t)<1;r.scrollTop=0;return ok})})()").toBool(),"Thread table header moved while scrolling");
        }
        check(reloads==before,"Changing unit table theme reloaded its page");
    }
    loaded=false;settings.file_manager.company_website.clear();tab.reload_settings(settings);wait([&]{return loaded;},"Unlinked company logo page did not load");
    check(read("!!document.querySelector('.reference-brand img')&&!document.querySelector('a.reference-brand').hasAttribute('href')").toBool(),"Clearing the company website did not retain an unlinked logo");
    zima::app::apply_application_appearance(application,original);
    std::cout<<relative_root.toStdString()<<": automatic overview, native HTML and five-language Light/Dark/Light without reload passed\n";
}
}

#include "manufacturer_catalogue_contract.hpp"
#include "portable_factory_file_manager_ui_contract.hpp"
#include "work_examples_file_manager_ui.hpp"
#include "directory_prototypes_ui_contract.hpp"
#include "file_manager_website_ui_contract.hpp"
#include "file_manager_metadata_protection_ui.hpp"
#include "factory_stock_material_ui.inc"
#include "component_file_dialog_ui.inc"
int main(int argc,char** argv){
    QApplication application(argc,argv);std::cout.setf(std::ios::unitbuf);
    if(argc==2&&(application.arguments().last().endsWith("/part.prt.1000")||
                  application.arguments().last().endsWith("/test assembly.asm.250"))){
        const QFileInfo part(application.arguments().last());
        if(!part.isAbsolute()||part.canonicalPath()!=QDir::current().canonicalPath())return 2;
        QFile probe("probe-result.txt");
        return probe.open(QIODevice::NewOnly|QIODevice::WriteOnly)&&probe.write(part.canonicalFilePath().toUtf8())>0?0:3;
    }
    try{
        if(argc==2&&std::string(argv[1])=="--directory-scripts"){verify_directory_scripts(application);return 0;}
        if(argc==2&&std::string(argv[1])=="--figure-library"){verify_figure_library(application);return 0;}
        if(argc==2&&std::string(argv[1])=="--directory-loading") {verify_directory_loading(application);verify_catalogue_rows(application);return 0;}
        if(argc==2&&std::string(argv[1])=="--metadata-protection") {verify_metadata_protection(application);return 0;}
        if(argc==2&&std::string(argv[1])=="--component-picker") {verify_component_file_dialog(application);return 0;}
        if(argc==2&&std::string(argv[1])=="--factory-stock-materials") {verify_factory_stock_materials(application);return 0;}
        if(argc==2&&std::string(argv[1])=="--manufacturer-websites") {verify_file_manager_website_navigation(application,false);return 0;}
        if(argc==2&&std::string(argv[1])=="--manufacturer-websites-live") {verify_file_manager_website_navigation(application,true);return 0;}
        if(argc==2&&std::string(argv[1])=="--directory-prototypes") {verify_directory_prototypes(application);return 0;}
        if(argc==2&&std::string(argv[1])=="--work-examples") {verify_work_examples(application);return 0;}
        if(argc==2&&std::string(argv[1])=="--proe-tools") {verify_proe_tools(application);return 0;}
        if(argc==2&&std::string(argv[1])=="--file-controls") {verify_checkbox_gestures(application);verify_file_controls(application);return 0;}
        if(argc==2&&std::string(argv[1])=="--folder-navigation") {verify_file_controls(application,true);return 0;}
        if(argc==2&&std::string(argv[1])=="--transmission-tables") {
            verify_reference_themes(application,"config/lib/02-ENGINEERING-TABLES/18-TRANSMISSIONS","01-GEARS/09-SPAN",3);
            verify_reference_themes(application,"config/lib/02-ENGINEERING-TABLES/18-TRANSMISSIONS","02-BELT-DRIVES/01-V-PULLEYS",3);
            verify_reference_themes(application,"config/lib/02-ENGINEERING-TABLES/18-TRANSMISSIONS","02-BELT-DRIVES/02-FLAT-PULLEYS",3);
            verify_reference_themes(application,"config/lib/02-ENGINEERING-TABLES/18-TRANSMISSIONS","03-CHAIN-DRIVES/01-ROLLER-CHAINS",3);
            verify_reference_themes(application,"config/lib/02-ENGINEERING-TABLES/18-TRANSMISSIONS","03-CHAIN-DRIVES/02-SPROCKETS",3);
            verify_reference_themes(application,"config/lib/02-ENGINEERING-TABLES/04-SHAFTS-SPLINES-GEARS","01-SHAFT-END/03-TORQUE",5);
            return 0;
        }
        if(argc==2&&std::string(argv[1])=="--drawing-thumbnails") {verify_drawing_part_thumbnails(application);return 0;}
        if(argc==2&&std::string(argv[1])=="--file-checkboxes") {verify_checkbox_gestures(application);return 0;}
        if(argc==2&&std::string(argv[1])=="--catalogue") {verify_manufacturer_download(application,false);return 0;}
        if(argc==2&&std::string(argv[1])=="--catalogue-live") {verify_manufacturer_download(application,true);return 0;}
        if(argc==2&&std::string(argv[1])=="--source-branding") {verify_source_branding(application);verify_manufacturer_catalog(application);return 0;}
        if(argc==2&&std::string(argv[1])=="--file-operations-small") {verify_background_file_operations(application);return 0;}
        if(argc==2&&std::string(argv[1])=="--file-operations") {verify_background_file_operations(application);return 0;}
        if(argc==2&&std::string(argv[1])=="--portable-factory-sources") {verify_portable_factory_file_manager_ui(application);verify_catalogue_memory(application);verify_folder_paste(application);verify_overview_tools(application);return 0;}
        if(argc==2&&std::string(argv[1])=="--factory-fasteners") {
            for(const auto* leaf:{"04-SCREWS/01-HEX-HEAD/07-SMALL-HEX","04-SCREWS/02-FITTED","04-SCREWS/03-STUDS",
                    "04-SCREWS/04-CAP-HEAD/01-SOCKET","04-SCREWS/04-CAP-HEAD/02-SLOTTED","04-SCREWS/04-CAP-HEAD/03-LARGE","04-SCREWS/04-CAP-HEAD/04-BUTTON-A2"})
                verify_reference_themes(application,"config/lib/02-ENGINEERING-TABLES/05-FASTENERS",leaf,6);
            return 0;
        }
        if(!qEnvironmentVariableIsSet("ZIMA_VERIFY_FILE_BROWSER_ONLY")) {
        {
            const QString path=QFileInfo("resources/branding/ZIMA-Engineering.svg").absoluteFilePath();
            QPalette light=application.palette(),dark=light;
            light.setColor(QPalette::Window,Qt::white);dark.setColor(QPalette::Window,QColor("#20262d"));
            const auto a=zima::app::branding_pixmap(path,{510,100},light).toImage();
            const auto b=zima::app::branding_pixmap(path,{510,100},dark).toImage();
            check(!a.isNull()&&a.size()==b.size(),"Adaptive logo lost its size");
            int ink=0,green=0,white=0,transparent=0;
            for(int y=0;y<a.height();++y)for(int x=0;x<a.width();++x){
                const auto ca=a.pixelColor(x,y),cb=b.pixelColor(x,y);
                check(ca.alpha()==cb.alpha(),"Logo theme changed transparency");
                if(ca.alpha()==0){++transparent;continue;}
                if(ca.alpha()!=255)continue;
                if(ca==QColor("#1C1B17")){++ink;check(cb==QColor("#FEFEFE"),"Dark logo ink remained black");}
                if(ca==QColor("#80AA1A")){++green;check(ca==cb,"Logo theme changed brand green");}
                if(ca==Qt::white||ca==QColor("#FEFEFE")){++white;check(ca==cb,"Logo theme inverted white lettering");}
            }
            check(ink>100&&green>100&&white>100&&transparent>100,"Logo color fixture does not cover its artwork");
            check(zima::app::branding_pixmap(path,{510,100},light).toImage()==a,"Light/Dark/Light logo cache is stale");
            QTemporaryDir legacy;
            QFile original(path);check(original.open(QIODevice::ReadOnly),"Cannot read authored logo fixture");
            auto bytes=original.readAll();
            bytes.replace("@media (prefers-color-scheme:dark) {.st1{fill:#FEFEFE;}}","");
            bytes.replace("@media print {.st1{fill:#1C1B17;}}","");
            const QString legacy_path=legacy.filePath("logo-text.svg");
            QFile copy(legacy_path);check(copy.open(QIODevice::WriteOnly)&&copy.write(bytes)==bytes.size(),"Cannot create legacy logo fixture");copy.close();
            check(zima::app::branding_pixmap(legacy_path,{510,100},dark).toImage()==b,"Previously imported ZIMA logo did not adapt");
            std::cout<<"Adaptive native logo: transparent, unchanged green/white and Light/Dark/Light ink passed\n";
        }
        verify_file_controls(application);
        verify_symbol_thumbnails(application);
        verify_drawing_part_thumbnails(application);
        verify_directory_includes(application);
        verify_native_icons_and_cleanup(application);
        verify_reference_themes(application,"config/lib/02-ENGINEERING-TABLES/01-GENERAL-STANDARDS/01-UNITS","01-BASE-UNITS",7);
        verify_reference_themes(application,"config/lib/02-ENGINEERING-TABLES/18-TRANSMISSIONS","01-GEARS/09-SPAN",3);
        verify_reference_themes(application,"config/lib/02-ENGINEERING-TABLES/18-TRANSMISSIONS","02-BELT-DRIVES/01-V-PULLEYS",3);
        verify_reference_themes(application,"config/lib/02-ENGINEERING-TABLES/18-TRANSMISSIONS","02-BELT-DRIVES/02-FLAT-PULLEYS",3);
        verify_reference_themes(application,"config/lib/02-ENGINEERING-TABLES/18-TRANSMISSIONS","03-CHAIN-DRIVES/01-ROLLER-CHAINS",3);
        verify_reference_themes(application,"config/lib/02-ENGINEERING-TABLES/18-TRANSMISSIONS","03-CHAIN-DRIVES/02-SPROCKETS",3);
        verify_reference_themes(application,"config/lib/02-ENGINEERING-TABLES/05-FASTENERS","04-SCREWS/01-HEX-HEAD/01-GRADE-AB",6);
        verify_reference_themes(application,"config/lib/02-ENGINEERING-TABLES/05-FASTENERS","01-CAPACITY",6);
        verify_reference_themes(application,"config/lib/02-ENGINEERING-TABLES/05-FASTENERS","02-HOLES",6);
        verify_reference_themes(application,"config/lib/02-ENGINEERING-TABLES/05-FASTENERS","04-SCREWS/01-HEX-HEAD/03-FULL-AB",6);
        verify_reference_themes(application,"config/lib/02-ENGINEERING-TABLES/03-THREADS/02-METRIC","01-GENERAL",3);
        verify_reference_themes(application,"config/lib/02-ENGINEERING-TABLES/03-THREADS/02-METRIC","02-PRECISION",3);
        verify_reference_themes(application,"config/lib/02-ENGINEERING-TABLES/03-THREADS","04-WHITWORTH",9);
        verify_reference_themes(application,"config/lib/02-ENGINEERING-TABLES/03-THREADS","03-INCH/02-SIZES",9);
        verify_reference_themes(application,"config/lib/02-ENGINEERING-TABLES/03-THREADS","06-TRAPEZOID/01-SIZES",9);
        verify_reference_themes(application,"config/lib/02-ENGINEERING-TABLES/04-SHAFTS-SPLINES-GEARS","01-SHAFT-END/03-TORQUE",5);
        verify_reference_themes(application,"config/lib/02-ENGINEERING-TABLES/04-SHAFTS-SPLINES-GEARS","03-FINE/03-ACCURACY",5);
        }
        const QString factory_directory=qEnvironmentVariable("ZIMA_FILE_MANAGER_VERIFY_FACTORY_LABELS");
        if(!factory_directory.isEmpty()){
            check(QFileInfo(factory_directory).isDir(),"Factory label verification directory is missing");int directories=0;
            QDirIterator metadata_files(factory_directory,{"metadata.ini"},QDir::Files,QDirIterator::Subdirectories);
            while(metadata_files.hasNext()){
                QSettings metadata(metadata_files.next(),QSettings::IniFormat);
                for(const auto& language:{"cs","en","de","fr","ru"}){
                    const QVariant value=metadata.value(QStringLiteral("Directory/Label/%1").arg(language));
                    if(value.metaType().id()!=QMetaType::QString||value.toString().trimmed().isEmpty())throw std::runtime_error((metadata.fileName()+QLatin1Char(':')+QString::fromLatin1(language)+QStringLiteral(": ")+QString::fromLatin1(value.metaType().name()?value.metaType().name():"invalid")+QStringLiteral(" — factory label is not a complete native Qt string")).toStdString());
                }
                ++directories;
            }
            check(directories==332,"Factory directory label inventory differs from 332 directories");
            std::cout<<"Native Qt reading of all 1660 factory directory labels passed\n";
        }
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_REFERENCE_TABLES_ONLY"))return 0;
        QTemporaryDir fixture(QDir::current().filePath("file-manager-test-XXXXXX"));check(fixture.isValid(),"Cannot create synthetic fixture");
        {
            const QString directory=fixture.filePath("foreign-previews");check(QDir().mkpath(directory),"Cannot create foreign preview fixtures");
            const QStringList names{"model.step","model.STP","model.iges","model.IGS","drawing.DXF","notes.txt"};
            for(const auto& name:names)touch(QDir(directory).filePath(name));
            zima::app::ApplicationSettings preview_settings;preview_settings.file_manager.default_view="files";
            zima::app::FileManagerTab preview_tab(preview_settings,directory,directory);preview_tab.resize(1100,700);preview_tab.show();application.processEvents();
            auto* table=preview_tab.findChild<QTreeWidget*>("fileManagerFiles");QString preview_request,open_request;
            preview_tab.preview_file_requested=[&](const QString& path){preview_request=path;};
            preview_tab.open_file_requested=[&](const QString& path){open_request=path;};
            QPixmap thumbnail(16,16);thumbnail.fill(Qt::red);
            for(int row=0;row<table->topLevelItemCount();++row){
                auto* item=table->topLevelItem(row);const QString path=item->data(0,Qt::UserRole).toString();
                for(const bool populated:{false,true}){
                    item->setIcon(zima::app::file_preview_column,populated?QIcon(thumbnail):QIcon{});
                    table->scrollToItem(item);application.processEvents();preview_request.clear();open_request.clear();
                    const auto point=table->visualRect(table->indexFromItem(item,zima::app::file_preview_column)).center();
                    QMouseEvent click(QEvent::MouseButtonDblClick,point,table->viewport()->mapToGlobal(point),Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(table->viewport(),&click);
                    check(open_request.isEmpty(),"Preview cell opened the filename");
                    check(QFileInfo(path).suffix()=="txt"?preview_request.isEmpty():preview_request==path,"Foreign preview depends on thumbnail or extension case");
                }
                QFile original(path);check(original.open(QIODevice::ReadOnly)&&original.readAll()=="synthetic","Preview dispatch modified its source");
            }
        }
        const QString working=fixture.filePath("working"),source=fixture.filePath("library"),read_only=fixture.filePath("read-only"),project=source+"/DEMO-001",index=project+"/0000-index",html_directory=source+"/HTML-TABLE",html_index=html_directory+"/0000-index";
        QDir root(fixture.path());
        if(!root.mkdir("working"))throw std::runtime_error(("Cannot create synthetic working directory: "+fixture.path()).toStdString());
        if(!root.mkdir("read-only"))throw std::runtime_error(("Cannot create synthetic read-only source: "+fixture.path()).toStdString());
        if(!root.mkpath("library/DEMO-001/0000-index"))throw std::runtime_error(("Cannot create synthetic project directory: "+fixture.path()).toStdString());
        if(!root.mkpath("library/DEMO-001/SUBDIR")||!root.mkpath("library/HTML-TABLE/0000-index"))throw std::runtime_error("Cannot create synthetic child directories");
        touch(working+"/PANEL.prtz");touch(read_only+"/LOCKED.prtz");touch(project+"/BRACKET.prtz");touch(project+"/ASSEMBLY.asmz");touch(project+"/notes.txt");touch(project+"/SUBDIR/child.txt");
        {QFile html(html_index+"/index_cs.html");check(html.open(QIODevice::WriteOnly),"Cannot create localized HTML overview");html.write("<!doctype html><title>Localized table</title>");QFile generic(html_index+"/index.html");check(generic.open(QIODevice::WriteOnly),"Cannot create generic HTML overview");generic.write("<!doctype html><title>Generic table</title>");QFile logo(html_index+"/logo.svg");check(logo.open(QIODevice::WriteOnly),"Cannot create SVG directory logo");logo.write("<svg xmlns='http://www.w3.org/2000/svg' width='80' height='20'><rect width='80' height='20'/></svg>");}
        {
            QSettings metadata(index+"/metadata.ini",QSettings::IniFormat);
            metadata.setValue("Directory/Version",3);metadata.setValue("Directory/Kind","project");metadata.setValue("Directory/Id","synthetic-project");
            metadata.setValue("Directory/Label/cs","Ukázkový projekt");metadata.setValue("Project/Number","DEMO-001");metadata.setValue("Project/Title/cs","Ukázkový projekt");
            metadata.setValue("Directory/SubdirectoriesAsParts",false);
            metadata.setValue("Directory/Parameters","material,note");metadata.setValue("Parameters/material/Label/cs","Materiál");metadata.setValue("Parameters/note/Label/cs","Poznámka");
            metadata.setValue("Parts/BRACKET/material","S355");metadata.sync();check(metadata.status()==QSettings::NoError,"Cannot write synthetic metadata");
        }
        {QSettings metadata(html_index+"/metadata.ini",QSettings::IniFormat);metadata.setValue("Directory/Version",3);metadata.setValue("Directory/Kind","directory");metadata.setValue("Directory/Id","synthetic-html");metadata.setValue("Directory/Label/cs","HTML tabulka");metadata.setValue("Directory/LogoMode","logo");metadata.setValue("Directory/Logo","logo.svg");metadata.sync();}
        {QFile metadata(index+"/metadata.ini");check(metadata.open(QIODevice::ReadOnly),"Cannot read parameter-list fixture");QByteArray text=metadata.readAll();metadata.close();check(text.contains("Parameters=\"material,note\""),"Scalar parameter fixture differs from Qt INI serialization");text.replace("Parameters=\"material,note\"","Parameters=material, note");check(metadata.open(QIODevice::WriteOnly|QIODevice::Truncate),"Cannot write native INI parameter list");metadata.write(text);}
        {QSettings metadata(index+"/metadata.ini",QSettings::IniFormat);metadata.setValue("Directory/Parameters","material,note,native_length");metadata.sync();}
        check(QDir().mkpath(project+"/SUBDIR/0000-index"),"Cannot create child preview fixture");
        {QImage preview(100,60,QImage::Format_RGB32);preview.fill(Qt::red);check(preview.save(project+"/SUBDIR/0000-index/01_cs.png"),"Cannot write localized preview");preview.fill(Qt::blue);check(preview.save(project+"/SUBDIR/0000-index/logo.png"),"Cannot write child branding");}

        zima::app::ApplicationSettings settings;settings.language="cs";settings.file_manager.default_view="overview";settings.file_manager.thumbnail_size=96;
        settings.file_manager.sources.push_back({"synthetic","Testovací knihovna",source,source,true,false,false});
        settings.file_manager.sources.push_back({"read-only","Knihovna jen pro čtení",read_only,read_only,true,true,false});
        zima::app::FileManagerTab first(settings,working,project);first.resize(1100,700);first.show();application.processEvents();QString native_edit,opened_file,panel_mass="6.476";int native_reads=0;
        first.open_file_requested=[&](const QString& path){opened_file=path;};
        first.native_parameters_requested=[&](const QString& path){++native_reads;zima::app::FileManagerNativeParameters data;if(path.endsWith(".prtz",Qt::CaseInsensitive)){data.order={"native_length","hidden_native","mass"};data.values.insert("hidden_native","999");data.values.insert("native_length","125");data.values.insert("mass",panel_mass);data.units.insert("mass","kg");data.labels["native_length"].insert("cs","Nativní délka");data.labels["mass"].insert("cs","hmotnost");}return data;};
        first.native_parameter_edit_requested=[&](const QString& path,const QString& parameter,const QString& value){native_edit=QFileInfo(path).fileName()+QLatin1Char(':')+parameter+QLatin1Char('=')+value;return QString{};};
        first.navigate(working);first.navigate(project);
        auto* source_trees=first.findChild<QStackedWidget*>("fileManagerSourceTrees");auto* views=first.findChild<QTabWidget*>("fileManagerViews");
        auto* overview=first.findChild<QListWidget*>("fileManagerOverview");auto* files=first.findChild<QTreeWidget*>("fileManagerFiles");
        check(first.working_directory()==working&&!first.findChild<QLineEdit*>("fileManagerPath"),"Working directory follows browsing or retained the extra path row");
        QString requested_working;first.working_directory_requested=[&](const QString& path){requested_working=path;};
        if(!factory_directory.isEmpty()){
            auto factory_settings=settings;factory_settings.file_manager.sources.push_back({"factory-verification","Factory",factory_directory,factory_directory,true,true,false});
            zima::app::FileManagerTab factory(factory_settings,working,factory_directory);
            QSettings factory_metadata(QDir(factory_directory).filePath("0000-index/metadata.ini"),QSettings::IniFormat);
            for(const auto& language:{"cs","en","de","fr","ru"}){
                factory_settings.language=language;factory.reload_settings(factory_settings);
                check(factory.findChild<QLabel*>("fileManagerOverviewTitle")->text()==factory_metadata.value(QStringLiteral("Directory/Label/%1").arg(language)).toString(),"Factory overview did not display the active-language root label");
                auto* cards=factory.findChild<QListWidget*>("fileManagerOverview");check(cards&&cards->count()==18,"Factory overview did not show all engineering subject directories");
                QSettings child_metadata(QDir(factory_directory).filePath("01-GENERAL-STANDARDS/0000-index/metadata.ini"),QSettings::IniFormat);
                check(cards->item(0)->text()==child_metadata.value(QStringLiteral("Directory/Label/%1").arg(language)).toString(),"Factory overview card did not display the active-language subject label");
            }
        }
        const QString authored=fixture.filePath("earlier-cad-metadata");check(QDir().mkpath(authored+"/0000-index"),"Cannot create earlier authored metadata fixture");
        {QSettings metadata(authored+"/0000-index/metadata.ini",QSettings::IniFormat);metadata.setValue("Directory/Version",3);metadata.setValue("Directory/Label\\cs","Dříve upravený název");metadata.sync();}
        {zima::app::FileManagerTab earlier(settings,authored,authored);check(earlier.findChild<QLabel*>("fileManagerOverviewTitle")->text()=="Dříve upravený název","Previously authored CAD directory labels were lost");}
        check(source_trees&&source_trees->count()>=3,"Working directory and configured sources do not have separate pages");
        auto* source_tree=first.findChild<QTreeView*>("fileManagerSourceTree_synthetic");check(source_tree,"Configured source tree is missing");
        auto* source_proxy=qobject_cast<QSortFilterProxyModel*>(source_tree->model());
        auto* source_model=qobject_cast<QFileSystemModel*>(source_proxy->sourceModel());
        QPersistentModelIndex project_index,html_tree_index;
        check(QTest::qWaitFor([&]{project_index=source_proxy->mapFromSource(source_model->index(project));html_tree_index=source_proxy->mapFromSource(source_model->index(html_directory));return project_index.isValid()&&html_tree_index.isValid();},3000),"Source folders did not appear in the tree");
        check(project_index.data().toString()=="Ukázkový projekt","Source tree did not use the localized metadata directory label");source_tree->expand(project_index);application.processEvents();
        check(html_tree_index.isValid()&&html_tree_index.data().toString().isEmpty()&&html_tree_index.data(Qt::AccessibleTextRole).toString()=="HTML tabulka","Logo-only directory did not hide only the visual label");
        bool exposed_index=false;for(int row=0;row<source_tree->model()->rowCount(project_index);++row)if(source_tree->model()->index(row,0,project_index).data().toString().compare("0000-index",Qt::CaseInsensitive)==0)exposed_index=true;
        check(!exposed_index,"Source tree exposed the internal 0000-index directory");
        first.findChild<QToolButton*>("fileManagerHome")->click();check(first.current_directory()==QDir::cleanPath(working),"Clicking the source itself did not open its root");
        auto* sources=open_source_group(first);
        check(sources->topLevelItem(0)->childCount()==2,"Filesystem context appeared as a configured source");
        QTest::mouseClick(sources->viewport(),Qt::LeftButton,Qt::NoModifier,source_point(sources,0));check(first.current_directory()==QDir::cleanPath(source),"Clicking a configured source did not open its root");check(files->topLevelItemCount()==2&&files->topLevelItem(0)->text(0)=="Ukázkový projekt","Files view did not use the localized metadata directory label");
        bool working_source_action=false;QTimer::singleShot(0,[&]{auto* menu=first.findChild<QMenu*>("fileManagerSourceMenu");if(!menu)return;auto* action=menu->findChild<QAction*>("fileManagerSetWorkingDirectory");working_source_action=action&&action->isEnabled();if(action)action->trigger();menu->close();});sources->customContextMenuRequested(source_point(sources,0));check(working_source_action&&requested_working==QDir::cleanPath(source),"Source root does not request the working directory through its context menu");
        requested_working.clear();source_tree->scrollTo(project_index);application.processEvents();bool working_tree_action=false;QTimer::singleShot(0,[&]{auto* menu=first.findChild<QMenu*>("fileManagerTreeMenu");if(!menu)return;auto* action=menu->findChild<QAction*>("fileManagerSetWorkingDirectory");working_tree_action=action&&action->isEnabled();if(action)action->trigger();menu->close();});source_tree->customContextMenuRequested(source_tree->visualRect(project_index).center());check(working_tree_action&&requested_working==QDir::cleanPath(project),"Directory tree does not request the selected working directory");if(!project_index.data(Qt::ToolTipRole).toString().contains(QDir::toNativeSeparators(project)))throw std::runtime_error("Directory tooltip actual="+project_index.data(Qt::ToolTipRole).toString().toStdString()+" expected="+QDir::toNativeSeparators(project).toStdString());
        bool source_properties_action=false;QTimer::singleShot(0,[&]{auto* menu=first.findChild<QMenu*>("fileManagerSourceMenu");if(!menu)return;auto* action=menu->findChild<QAction*>("fileManagerSourceProperties");source_properties_action=action;if(action)action->trigger();menu->close();});sources->customContextMenuRequested(source_point(sources,0));application.processEvents();check(source_properties_action,"Configured source does not offer directory properties");auto* directory_editor=first.findChild<QDialog*>("fileManagerDirectoryEditor");check(directory_editor,"Directory properties editor did not open for the configured source");auto* en_label=directory_editor->findChild<QLineEdit*>("fileManagerDirectoryLabel_en");auto* subdirectories=directory_editor->findChild<QCheckBox*>("fileManagerDirectorySubdirectories");auto* protection=directory_editor->findChild<QCheckBox*>("fileManagerDirectoryPreventRemoval");auto* parameters=directory_editor->findChild<QTableWidget*>("fileManagerDirectoryParameters");check(en_label&&subdirectories&&protection&&parameters,"Directory properties fields are incomplete");en_label->setText("Engineering library");subdirectories->setChecked(true);protection->setChecked(true);parameters->item(0,2)->setText("note");parameters->item(0,3)->setText("Poznámka");for(int column=4;column<parameters->columnCount();++column)parameters->item(0,column)->setText("Note");auto* directory_buttons=directory_editor->findChild<QDialogButtonBox*>();check(directory_buttons&&directory_buttons->button(QDialogButtonBox::Ok),"Directory properties confirmation is missing");directory_buttons->button(QDialogButtonBox::Ok)->click();application.processEvents();QSettings directory_metadata(source+"/0000-index/metadata.ini",QSettings::IniFormat);check(directory_metadata.value("Directory/Label/en").toString()=="Engineering library"&&directory_metadata.value("Directory/SubdirectoriesAsParts").toBool()&&directory_metadata.value("Directory/PreventRemoval").toBool()&&directory_metadata.value("Directory/Parameters").toString()=="note","Directory properties were not persisted");check(!first.findChild<QPushButton*>("fileManagerMove")->isEnabled()&&!first.findChild<QPushButton*>("fileManagerDelete")->isEnabled(),"Protected directory still enabled destructive file operations");
        // Unlock explicitly before the following metadata-authoring checks.
        QTimer::singleShot(0,[&]{auto* menu=first.findChild<QMenu*>("fileManagerSourceMenu");check(menu,"Source menu missing");menu->findChild<QAction*>("fileManagerSourceProperties")->trigger();menu->close();});
        sources->customContextMenuRequested(source_point(sources,0));application.processEvents();
        directory_editor=first.findChild<QDialog*>("fileManagerDirectoryEditor");check(directory_editor,"Protected directory inspector missing");
        check(!directory_editor->findChild<QLineEdit*>("fileManagerDirectoryLabel_en")->isEnabled(),"Protected directory metadata are editable");
        directory_editor->findChild<QCheckBox*>("fileManagerDirectoryPreventRemoval")->setChecked(false);
        directory_editor->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();application.processEvents();

        bool source_project_action=false;QTimer::singleShot(0,[&]{auto* menu=first.findChild<QMenu*>("fileManagerSourceMenu");if(!menu)return;auto* action=menu->findChild<QAction*>("fileManagerSourceProject");source_project_action=action&&action->isEnabled();if(action)action->trigger();menu->close();});
        sources->customContextMenuRequested(source_point(sources,0));application.processEvents();check(source_project_action,"Configured source does not offer project overview creation");
        auto* project_editor=first.findChild<QDialog*>("fileManagerProjectEditor");check(project_editor,"Project overview editor did not open for the configured source");project_editor->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();application.processEvents();
        QSettings source_metadata(source+"/0000-index/metadata.ini",QSettings::IniFormat);check(source_metadata.value("Directory/Version").toInt()==3&&source_metadata.value("Directory/Kind").toString()=="project","Project overview was not created at the configured source root");
        check(views&&views->count()==2,"File Manager must expose only Overview and Files");first.navigate(project);
        auto* overview_title=first.findChild<QLabel*>("fileManagerOverviewTitle");auto* overview_details=first.findChild<QLabel*>("fileManagerOverviewDetails");
        check(overview_title&&overview_title->text()=="Ukázkový projekt"&&overview_details&&overview_details->text().contains("DEMO-001"),"Project information is not integrated into Overview");
        check(overview&&overview->count()==1&&overview->item(0)->text()=="SUBDIR","Automatic directory overview exposed files or 0000-index");
        check(overview->item(0)->icon().pixmap(100,60).toImage().pixelColor(50,30)==QColor(Qt::red),"Child localized preview did not take precedence over its logo");
        const QPalette original_palette=application.palette();
        const QString capture_directory=qEnvironmentVariable("ZIMA_FILE_MANAGER_CAPTURE_DIRECTORY");
        const auto capture=[&](const QString& name){application.processEvents();auto* group=first.findChild<QToolButton*>("fileManagerCatalogues");const int groups_bottom=group->mapTo(&first,QPoint(0,group->height()-1)).y();const int overview_bottom=overview->mapTo(&first,QPoint(0,overview->height()-1)).y();check(std::abs(groups_bottom-overview_bottom)<=1,"Overview and catalogue button bottom edges differ");const int right=overview->mapTo(&first,QPoint(overview->width()-1,0)).x();const int panel_right=views->mapTo(&first,QPoint(views->width()-1,0)).x();check(std::abs(right-panel_right)<=1,"Overview retains unused right margin");if(!capture_directory.isEmpty()){QDir().mkpath(capture_directory);check(first.grab().save(QDir(capture_directory).filePath(name)),"Cannot save overview verification image");}};
        QPalette light=original_palette;light.setColor(QPalette::Window,QColor("#efefef"));light.setColor(QPalette::Button,QColor("#efefef"));light.setColor(QPalette::ButtonText,Qt::black);light.setColor(QPalette::Base,Qt::white);light.setColor(QPalette::AlternateBase,QColor("#f6f6f6"));light.setColor(QPalette::Text,Qt::black);light.setColor(QPalette::WindowText,Qt::black);light.setColor(QPalette::Mid,QColor("#b0b0b0"));application.setPalette(light);
        capture("overview-light.png");QPalette dark=light;dark.setColor(QPalette::Window,QColor("#202020"));dark.setColor(QPalette::Button,QColor("#303030"));dark.setColor(QPalette::ButtonText,Qt::white);dark.setColor(QPalette::Base,QColor("#252525"));dark.setColor(QPalette::AlternateBase,QColor("#303030"));dark.setColor(QPalette::Text,Qt::white);dark.setColor(QPalette::WindowText,Qt::white);dark.setColor(QPalette::Mid,QColor("#606060"));application.setPalette(dark);capture("overview-dark.png");check(overview->palette().color(QPalette::Text)==QColor(Qt::white),"Overview did not follow a live dark palette");application.setPalette(light);capture("overview-light-restored.png");check(overview->palette().color(QPalette::Text)==QColor(Qt::black),"Overview did not restore the live light palette");application.setPalette(original_palette);
        overview->itemClicked(overview->item(0));check(first.current_directory()==QDir::cleanPath(project),"Single-clicking an overview tile navigated");
        overview->itemDoubleClicked(overview->item(0));check(first.current_directory()==QDir::cleanPath(project+"/SUBDIR"),"Double-clicking an overview tile did not navigate");first.navigate(project);
        check(files&&files->topLevelItemCount()==3&&files->columnCount()==8,"File table did not load metadata and native parameter columns");
        bool bracket_found=false;for(int row=0;row<files->topLevelItemCount();++row){auto* item=files->topLevelItem(row);if(item->text(0)!="BRACKET.prtz")continue;bracket_found=true;check(item->text(5)=="S355"&&item->text(7)=="125","Metadata or native parameter was not loaded");files->itemDoubleClicked(item,7);check(opened_file.isEmpty(),"Double-clicking a parameter cell opened the file");files->itemDoubleClicked(item,0);check(opened_file==QDir::cleanPath(project+"/BRACKET.prtz"),"Double-clicking the file-name cell did not open the file");const auto cell=files->indexFromItem(item,7);QStyleOptionViewItem option;auto* editor=files->itemDelegate()->createEditor(files,option,cell);auto* line=qobject_cast<QLineEdit*>(editor);check(line,"Parameter delegate did not create an editor");line->setText("150");files->itemDelegate()->setModelData(editor,files->model(),cell);delete editor;}
        check(bracket_found,"Native Part is missing from the file table");
        {zima::app::FileManagerTab retained(settings,working,project);auto* retained_views=retained.findChild<QTabWidget*>("fileManagerViews");retained_views->setCurrentIndex(1);retained.set_working_directory(working);check(retained_views->currentIndex()==1,"Working-directory refresh reset the user's Files view");
        retained.resize(1100,800);retained.show();application.processEvents();
        auto* retained_sources=open_source_group(retained);
        check(wait_until([&]{return retained_sources->currentItem()&&retained_sources->currentItem()->parent()==retained_sources->topLevelItem(0)->child(0);}),
              "Current project was not selected in the source tree");
        const auto* selected=retained_sources->currentItem();
        retained.set_working_directory(project);check(retained.current_directory()==QDir::cleanPath(project)&&retained_sources->currentItem()==selected,"Overlapping working directory switched the configured source");
        retained.set_working_directory(source);check(retained.current_directory()==QDir::cleanPath(project)&&retained_sources->currentItem()==selected,"Working root change navigated away from the open chapter");
        retained.working_directory_requested=[&](const QString& directory){retained.set_working_directory(directory);};
        QTimer::singleShot(0,[&]{auto* menu=retained.findChild<QMenu*>("fileManagerSourceMenu");check(menu,"Working root source menu missing");menu->findChild<QAction*>("fileManagerSetWorkingDirectory")->trigger();menu->close();});
        retained_sources->customContextMenuRequested(source_point(retained_sources,0));
        check(retained.current_directory()==QDir::cleanPath(source)&&!retained.findChild<QToolButton*>("fileManagerCatalogues")->isChecked(),"Explicit Set Working Directory did not focus the confirmed source root");
        retained.navigate(project,false);check(retained_views->currentIndex()==1,"Same-directory refresh reset the user's Files view");retained.reload_settings(settings);check(retained_views->currentIndex()==1,"Settings reload reset the user's Files view");}
        check(files->editTriggers()==QAbstractItemView::SelectedClicked,"Parameter cells do not use the ZIMA-Parts selected-click editing behavior");
        auto* name_filter=first.findChild<QLineEdit*>("fileManagerColumnFilter_0");auto* type_filter=first.findChild<QLineEdit*>("fileManagerColumnFilter_2");check(name_filter&&type_filter,"Per-column file filters are missing");
        name_filter->setText("BRACKET");check(!files->topLevelItem(0)->isHidden()||!files->topLevelItem(1)->isHidden()||!files->topLevelItem(2)->isHidden(),"Name filter hid every matching file");int visible=0;for(int row=0;row<files->topLevelItemCount();++row)visible+=!files->topLevelItem(row)->isHidden();check(visible==1,"Name column filter did not isolate the matching file");name_filter->clear();type_filter->setText("ASMZ");visible=0;for(int row=0;row<files->topLevelItemCount();++row)visible+=!files->topLevelItem(row)->isHidden();check(visible==1,"Type column filter did not isolate the assembly");type_filter->clear();
        check(native_edit=="BRACKET.prtz:native_length=150","Native parameter edit was not routed to the document provider");
        QSettings edited(index+"/metadata.ini",QSettings::IniFormat);if(edited.value("Parts/BRACKET/native_length").toString()!="150"||edited.value("Files/BRACKET/Provider").toString()!="zima-cad"){
            for(const auto& key:edited.allKeys())std::cerr<<key.toStdString()<<'='<<edited.value(key).toString().toStdString()<<'\n';
            throw std::runtime_error("Native parameter mirror or provider was not saved");
        }

        auto* sizes=first.findChild<QSlider*>("fileManagerThumbnailSize");check(sizes,"Thumbnail size control is missing");
        check(sizes->value()==96&&sizes->minimum()==48&&sizes->maximum()==192,"Thumbnail default/range is not enlarged");
        check(!first.findChild<QLineEdit*>("fileManagerColumnFilter_1"),"Preview column has a meaningless text filter");
        sizes->setValue(72);check(files->iconSize()==QSize(72,72)&&files->columnWidth(zima::app::file_preview_column)==76,"Thumbnail slider did not change file previews and column width");
        check(!views->tabIcon(0).isNull()&&!views->tabIcon(1).isNull(),"Overview and Files icons are missing");
        check(files->columnWidth(0)<=360&&files->header()->sectionsMovable(),"Filename column stretches or cannot be reordered");
        files->header()->moveSection(0,2);application.processEvents();check(name_filter->x()==files->header()->sectionViewportPosition(0)+2,"Filter did not move with its column");files->header()->moveSection(2,0);
        views->setCurrentIndex(1);application.processEvents();
        const int previous_width=files->columnWidth(7);files->setColumnWidth(7,std::max(1600,files->viewport()->width()+100));application.processEvents();
        auto* horizontal=files->horizontalScrollBar();check(horizontal->maximum()>0,"Wide file table did not expose horizontal scrolling");
        const auto check_filter_alignment=[&]{application.processEvents();for(int column=0;column<files->columnCount();++column){auto* filter=first.findChild<QLineEdit*>(QStringLiteral("fileManagerColumnFilter_%1").arg(column));if(filter)check(filter->x()==files->header()->sectionViewportPosition(column)+2,"Filter did not scroll with its column");}};
        for(const int position:{horizontal->maximum()/2,horizontal->maximum(),0,horizontal->maximum()/3}){horizontal->setValue(position);check_filter_alignment();}
        files->header()->moveSection(0,2);check_filter_alignment();files->setColumnWidth(2,files->columnWidth(2)+20);check_filter_alignment();files->header()->moveSection(2,0);check_filter_alignment();
        files->setColumnWidth(7,previous_width);horizontal->setValue(0);check_filter_alignment();
        files->clearSelection();auto* a=files->topLevelItem(0);auto* b=files->topLevelItem(1);auto* c=files->topLevelItem(2);a->setSelected(true);b->setSelected(true);a->setCheckState(0,Qt::Checked);check(b->checkState(0)==Qt::Checked&&c->checkState(0)==Qt::Unchecked,"Checking selected rows affected the wrong group");a->setCheckState(0,Qt::Unchecked);check(b->checkState(0)==Qt::Unchecked,"Unchecking selected rows did not propagate");files->clearSelection();
        views->setCurrentIndex(1);application.processEvents();files->clearSelection();a->setSelected(true);b->setSelected(true);
        QStyleOptionViewItem checkbox;checkbox.rect=files->visualItemRect(a);checkbox.features=QStyleOptionViewItem::HasCheckIndicator|QStyleOptionViewItem::HasDecoration|QStyleOptionViewItem::HasDisplay;checkbox.checkState=a->checkState(0);checkbox.icon=a->icon(0);checkbox.decorationSize=files->iconSize();checkbox.text=a->text(0);
        const QPoint click=files->style()->subElementRect(QStyle::SE_ItemViewItemCheckIndicator,&checkbox,files).center();
        QMouseEvent press(QEvent::MouseButtonPress,click,files->viewport()->mapToGlobal(click),Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(files->viewport(),&press);QMouseEvent release(QEvent::MouseButtonRelease,click,files->viewport()->mapToGlobal(click),Qt::LeftButton,Qt::NoButton,Qt::NoModifier);QApplication::sendEvent(files->viewport(),&release);
        check(a->checkState(0)==Qt::Checked&&b->checkState(0)==Qt::Checked&&c->checkState(0)==Qt::Unchecked&&files->selectedItems().size()==2,"Actual checkbox click lost the selected row group");a->setCheckState(0,Qt::Unchecked);files->clearSelection();
        {QImage thumbnail(320,240,QImage::Format_RGB32);thumbnail.fill(Qt::red);QDir().mkpath(index+"/thumbnails");check(thumbnail.save(index+"/thumbnails/BRACKET.png")&&thumbnail.scaled(240,320,Qt::IgnoreAspectRatio).save(index+"/thumbnails/ASSEMBLY.png"),"Cannot write thumbnail fixtures");}
        first.navigate(project);application.processEvents();QTreeWidgetItem* preview_row{};for(int row=0;row<files->topLevelItemCount();++row)if(files->topLevelItem(row)->text(0)=="BRACKET.prtz")preview_row=files->topLevelItem(row);check(preview_row&&!preview_row->data(0,Qt::UserRole+4).toString().isEmpty(),"Parts-compatible basename thumbnail was not discovered");
        const auto check_uniform_rows=[&]{
            application.processEvents();
            for(int row=0;row<files->topLevelItemCount();++row){
                auto* item=files->topLevelItem(row);if(item->isHidden())continue;
                check(files->visualItemRect(item).height()==sizes->value()+4,
                    "Files row height differs for a directory, empty preview or image aspect ratio");
            }
        };
        for(const int size:{48,72,144,192,72}){sizes->setValue(size);check_uniform_rows();}
        ItemGeometryProbe geometry;const auto preview_index=files->indexFromItem(preview_row,zima::app::file_preview_column);const auto preview_geometry=geometry.geometry(files,preview_index);const QPoint preview_point=preview_geometry.thumbnail.center();check(files->indexAt(preview_point)==preview_index,"Thumbnail point does not resolve to its real styled file cell");
        // Inspect pixels drawn by the actual delegate, not only its cell bounds.
        // QIcon's raster engine does not itself enlarge a small source image.
        const auto original_preview=preview_row->icon(zima::app::file_preview_column);
        const auto preview_palette=files->palette();
        const QString svg_preview=fixture.filePath("small-preview.svg");
        {QFile svg(svg_preview);check(svg.open(QIODevice::WriteOnly),"Cannot create small SVG preview");svg.write("<svg xmlns='http://www.w3.org/2000/svg' width='10' height='6'><rect width='10' height='6' fill='#ff0000'/></svg>");}
        for(bool dark:{false,true,false}) {
            auto palette=preview_palette;palette.setColor(QPalette::Base,dark?QColor("#252525"):QColor(Qt::white));palette.setColor(QPalette::Text,dark?Qt::white:Qt::black);files->setPalette(palette);
            for(const auto source_size:{QSize(10,6),QSize(6,10),QSize(320,240),QSize(240,320)}) {
                QPixmap raster(source_size);raster.fill(Qt::red);
                for(bool svg:{false,true}) {
                    if(svg&&source_size!=QSize(10,6))continue;
                    preview_row->setIcon(zima::app::file_preview_column,svg?QIcon(svg_preview):QIcon(raster));
                    for(int size:{48,96,144,192})for(qreal ratio:{1.,2.}) {
                        QStyleOptionViewItem option;option.initFrom(files);option.rect={0,0,size+4,size+4};option.decorationSize={size,size};option.state|=QStyle::State_Enabled;option.state&=~QStyle::State_Selected;
                        files->setIconSize({size,size});QImage rendered(QSize(size+4,size+4)*ratio,QImage::Format_ARGB32);rendered.setDevicePixelRatio(ratio);rendered.fill(Qt::transparent);
                        {QPainter painter(&rendered);files->itemDelegate()->paint(&painter,option,preview_index);}
                        QRect pixels;
                        for(int y=0;y<rendered.height();++y)for(int x=0;x<rendered.width();++x){const auto color=rendered.pixelColor(x,y);if(color.red()>200&&color.green()<80&&color.blue()<80)pixels=pixels.united(QRect(x,y,1,1));}
                        const auto expected=source_size.scaled(QSize(size,size),Qt::KeepAspectRatio)*ratio;
                        check(std::abs(pixels.width()-expected.width())<=2&&std::abs(pixels.height()-expected.height())<=2,"Preview does not fill its cell at the selected size or changes image proportions");
                    }
                }
            }
        }
        preview_row->setIcon(zima::app::file_preview_column,original_preview);files->setPalette(preview_palette);files->setIconSize({sizes->value(),sizes->value()});application.processEvents();
        check(!preview_row->icon(0).isNull()&&preview_row->icon(0).cacheKey()!=qvariant_cast<QIcon>(preview_index.data(Qt::DecorationRole)).cacheKey(),"Thumbnail replaced the file-type icon");
        for(int row=0;row<files->topLevelItemCount();++row){const auto index=files->indexFromItem(files->topLevelItem(row),zima::app::file_preview_column);if(qvariant_cast<QIcon>(index.data(Qt::DecorationRole)).isNull())continue;check(geometry.geometry(files,index).thumbnail.center().x()==preview_point.x(),"Preview images do not share one vertical line");}
        QStyleOptionViewItem preview_option;check(!files->itemDelegate()->createEditor(files,preview_option,preview_index),"Preview cell created a parameter editor");
        const auto name_geometry=geometry.geometry(files,files->indexFromItem(preview_row,0));const auto type_icon=files->style()->subElementRect(QStyle::SE_ItemViewItemDecoration,&name_geometry.content,files);const auto filename=files->style()->subElementRect(QStyle::SE_ItemViewItemText,&name_geometry.content,files);check(type_icon.right()<filename.left()&&filename.right()<preview_geometry.thumbnail.left(),"Type icon, filename and thumbnail are not in their independent visual order");
        verify_compact_action_row(first,application);
        QHelpEvent help(QEvent::ToolTip,preview_point,files->viewport()->mapToGlobal(preview_point));QApplication::sendEvent(files->viewport(),&help);check(wait_until([]{return QToolTip::isVisible()&&QToolTip::text().contains("data:image/png;base64,");},1500),"Hover did not show the enlarged thumbnail after native tooltip animation");QToolTip::hideText();opened_file.clear();QMouseEvent double_click(QEvent::MouseButtonDblClick,preview_point,files->viewport()->mapToGlobal(preview_point),Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(files->viewport(),&double_click);application.processEvents();auto* inspector=first.findChild<QDialog*>("fileManagerImagePreview");check(inspector&&opened_file.isEmpty(),"Thumbnail double-click opened the CAD file instead of its image inspector");inspector->reject();application.processEvents();views->setCurrentIndex(0);

        {QSettings metadata(index+"/metadata.ini",QSettings::IniFormat);metadata.setValue("Directory/SubdirectoriesAsParts",true);metadata.sync();}QDir().mkpath(project+"/ZZZ-directory");first.navigate(project);for(const auto order:{Qt::AscendingOrder,Qt::DescendingOrder}){files->sortByColumn(0,order);check(files->topLevelItem(0)->data(0,Qt::UserRole+3).toBool(),"Directory group mixed with files");}QDir(project+"/ZZZ-directory").removeRecursively();{QSettings metadata(index+"/metadata.ini",QSettings::IniFormat);metadata.setValue("Directory/SubdirectoriesAsParts",false);metadata.sync();}first.navigate(project);

        first.navigate(html_directory);application.processEvents();auto* overview_stack=first.findChild<QStackedWidget*>("fileManagerOverviewStack");auto* overview_web=first.findChild<QWebEngineView*>("fileManagerOverviewWeb");check(overview_stack&&overview_web&&overview_stack->currentWidget()==overview_web,"Localized HTML did not replace the automatic overview");check(wait_until([&]{return QDir::cleanPath(overview_web->url().toLocalFile())==QDir::cleanPath(html_index+"/index_cs.html");}),"The active-language HTML overview did not take precedence over index.html");{QFile html(html_index+"/index_cs.html");check(html.open(QIODevice::WriteOnly|QIODevice::Truncate),"Cannot update localized HTML overview");html.write("<!doctype html><title>Aktualizovany prehled</title>");}first.refresh_contents();check(wait_until([&]{return overview_web->title()=="Aktualizovany prehled";}),"Manual refresh did not reload the current HTML overview");first.navigate(project);check(overview_stack->currentWidget()==first.findChild<QWidget*>("fileManagerAutomaticOverview"),"Automatic overview was not restored for a directory without HTML");

        { // Both localized artwork pages and the neutral fallback are optional.
            for(const auto& name:{"01_cs.html","01.html"}){QFile page(html_index+"/"+name);check(page.open(QIODevice::WriteOnly),"Cannot create artwork HTML fixture");page.write("<!doctype html><title>Artwork</title>");}
            first.navigate(html_directory);
            check(wait_until([&]{return overview_web->url().toLocalFile().endsWith("/index_cs.html");}),"Artwork page replaced an existing index");
            first.navigate(project);check(QFile::remove(html_index+"/index_cs.html")&&QFile::remove(html_index+"/index.html"),"Cannot retire index fixtures");
            first.navigate(html_directory);
            check(wait_until([&]{return overview_web->url().toLocalFile().endsWith("/01_cs.html");}),"Localized artwork page was not selected");
            auto russian=settings;russian.language="ru";first.reload_settings(russian);
            check(wait_until([&]{return overview_web->url().toLocalFile().endsWith("/01.html");}),"Missing artwork locale did not use the neutral fallback");
            first.reload_settings(settings);first.navigate(project);
        }
        auto files_settings=settings;files_settings.file_manager.default_view="files";
        zima::app::FileManagerTab second(files_settings,working,working);check(second.findChild<QTabWidget*>("fileManagerViews")->currentIndex()==1,"Initial Files preference was ignored");second.navigate(source);
        check(first.current_directory()==QDir::cleanPath(project)&&second.current_directory()==QDir::cleanPath(source),"File Manager tabs do not keep independent navigation state");
        first.navigate(working);check(views->count()==2&&views->isTabVisible(0)&&overview_title->text()=="working"&&overview_details->isHidden(),"Directory overview retained stale project information");
        check(files->columnCount()==5&&files->topLevelItemCount()==1,"Native data added an unconfigured column");
        check(!QFileInfo::exists(working+"/0000-index/metadata.ini"),"Browsing native data created a column definition");
        first.navigate(project);first.navigate(working);check(files->columnCount()==5,"Refresh rediscovered unconfigured columns");
        QDir().mkpath(working+"/0000-index");{QSettings metadata(working+"/0000-index/metadata.ini",QSettings::IniFormat);metadata.setValue("Directory/Parameters","hmotnost");metadata.setValue("Parameters/hmotnost/Label/cs","Hmotnost");metadata.sync();}
        first.navigate(project);first.navigate(working);check(files->columnCount()==6&&files->headerItem()->text(5)=="Hmotnost [kg]"&&files->topLevelItem(0)->text(5)=="6.476","Localized legacy column did not resolve the canonical native mass parameter");
        {QSettings mirrored(working+"/0000-index/metadata.ini",QSettings::IniFormat);check(mirrored.value("Parts/PANEL/hmotnost").toString()=="6.476","Canonical native mass was not mirrored under the configured legacy column");}
        const int reads_before_refresh=native_reads;panel_mass="7.125";first.navigate(working,false);check(files->topLevelItem(0)->text(5)=="6.476"&&native_reads==reads_before_refresh,"Ordinary redraw bypassed the unchanged native metadata cache");first.refresh_contents();check(files->topLevelItem(0)->text(5)=="7.125"&&native_reads>reads_before_refresh,"Manual refresh did not bypass the native metadata cache");
        {const auto mass_cell=files->indexFromItem(files->topLevelItem(0),5);QStyleOptionViewItem option;auto* editor=files->itemDelegate()->createEditor(files,option,mass_cell);auto* line=qobject_cast<QLineEdit*>(editor);check(line,"Mapped native mass parameter is not editable");line->setText("7.500");files->itemDelegate()->setModelData(editor,files->model(),mass_cell);delete editor;check(native_edit=="PANEL.prtz:mass=7.500","Legacy mass column edit did not target the canonical native parameter");}
        {QSettings metadata(working+"/0000-index/metadata.ini",QSettings::IniFormat);metadata.setValue("Directory/Parameters","native_length");metadata.sync();}first.navigate(project);first.navigate(working);check(files->columnCount()==6,"Configured native column was not displayed");
        const auto native_cell=files->indexFromItem(files->topLevelItem(0),5);QStyleOptionViewItem option;auto* editor=files->itemDelegate()->createEditor(files,option,native_cell);auto* line=qobject_cast<QLineEdit*>(editor);check(line,"Native parameter was not editable without metadata");line->setText("175");files->itemDelegate()->setModelData(editor,files->model(),native_cell);delete editor;
        QSettings created(working+"/0000-index/metadata.ini",QSettings::IniFormat);check(created.value("Directory/Version").toInt()==3&&created.value("Directory/Kind").toString()=="directory","Editing a native parameter did not initialize metadata v3");
        check(created.value("Parts/PANEL/native_length").toString()=="175"&&created.value("Files/PANEL/Provider").toString()=="zima-cad","New metadata did not mirror the native edit");
        first.navigate(read_only);check(files->topLevelItemCount()==1,"Read-only source did not display its native file");
        check(!(files->topLevelItem(0)->flags()&Qt::ItemIsEditable),"Read-only source exposed editable parameter cells");
        check(!QFileInfo::exists(read_only+"/0000-index/metadata.ini"),"Browsing a read-only source created metadata");
        sources=open_source_group(first);
        bool read_only_properties=false;QTimer::singleShot(0,[&]{auto* menu=first.findChild<QMenu*>("fileManagerSourceMenu");if(!menu)return;auto* action=menu->findChild<QAction*>("fileManagerSourceProperties");read_only_properties=action;if(action)action->trigger();menu->close();});sources->customContextMenuRequested(source_point(sources,1));application.processEvents();check(read_only_properties,"Read-only source does not offer directory properties");directory_editor=first.findChild<QDialog*>("fileManagerDirectoryEditor");check(directory_editor,"Directory properties did not open for a read-only source");en_label=directory_editor->findChild<QLineEdit*>("fileManagerDirectoryLabel_en");protection=directory_editor->findChild<QCheckBox*>("fileManagerDirectoryPreventRemoval");directory_buttons=directory_editor->findChild<QDialogButtonBox*>();check(en_label&&!en_label->isEnabled()&&protection&&!protection->isEnabled()&&directory_buttons&&directory_buttons->button(QDialogButtonBox::Ok)->isEnabled(),"Read-only source permits directory metadata editing");en_label->setText("Blocked library edit");protection->setChecked(true);directory_buttons->button(QDialogButtonBox::Ok)->click();application.processEvents();check(!QFileInfo::exists(read_only+"/0000-index/metadata.ini"),"Read-only inspector created or changed directory metadata");
        const QString delete_file=working+"/recycle-test.txt",delete_folder=working+"/recycle-folder";
        QDir().mkpath(delete_folder);for(const auto& path:{delete_file,delete_folder+"/child.txt"}){QFile file(path);check(file.open(QIODevice::WriteOnly),"Cannot create recycle fixture");file.write("recyclable");}
        {QSettings metadata(working+"/0000-index/metadata.ini",QSettings::IniFormat);metadata.setValue("Directory/SubdirectoriesAsParts",true);metadata.sync();}
        first.navigate(working);files->clearSelection();for(int row=0;row<files->topLevelItemCount();++row){auto* item=files->topLevelItem(row);const QString path=item->data(0,Qt::UserRole).toString();item->setCheckState(0,path==delete_file||path==delete_folder?Qt::Checked:Qt::Unchecked);}
        bool delete_cancelled=false;QTimer delete_cancelled_timer;delete_cancelled_timer.setInterval(5);QObject::connect(&delete_cancelled_timer,&QTimer::timeout,&first,[&]{auto* box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());if(!box)return;delete_cancelled_timer.stop();delete_cancelled=box->text().contains("koše");box->done(QMessageBox::No);});delete_cancelled_timer.start();first.findChild<QPushButton*>("fileManagerDelete")->click();check(delete_cancelled&&QFileInfo::exists(delete_file)&&QFileInfo::exists(delete_folder+"/child.txt"),"Cancelled recycle changed the selected file or folder");
        bool delete_confirmed=false;QTimer delete_confirmed_timer;delete_confirmed_timer.setInterval(5);QObject::connect(&delete_confirmed_timer,&QTimer::timeout,&first,[&]{auto* box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());if(!box)return;delete_confirmed_timer.stop();delete_confirmed=true;box->button(QMessageBox::Yes)->click();});delete_confirmed_timer.start();first.findChild<QPushButton*>("fileManagerDelete")->click();check(delete_confirmed&&!QFileInfo::exists(delete_file)&&!QFileInfo::exists(delete_folder)&&QFileInfo::exists(working+"/PANEL.prtz"),"Delete did not recycle the selected file and folder while preserving the model");

        QString protected_before;{QSettings metadata(working+"/0000-index/metadata.ini",QSettings::IniFormat);protected_before=metadata.value("Parts/PANEL/native_length").toString();metadata.setValue("Directory/PreventParameterEdit",true);metadata.sync();}
        first.navigate(working);QTreeWidgetItem* locked_native{};for(int row=0;row<files->topLevelItemCount();++row)if(files->topLevelItem(row)->text(0)=="PANEL.prtz")locked_native=files->topLevelItem(row);check(locked_native&&!(locked_native->flags()&Qt::ItemIsEditable),"Parameter protection did not lock native cells");
        const auto locked_cell=files->indexFromItem(locked_native,5);check(!files->itemDelegate()->createEditor(files,option,locked_cell),"Protected cell created an editor");native_edit.clear();QLineEdit blocked_editor;blocked_editor.setText("999");files->itemDelegate()->setModelData(&blocked_editor,files->model(),locked_cell);check(native_edit.isEmpty(),"Protected delegate called the native edit callback");QSettings locked_metadata(working+"/0000-index/metadata.ini",QSettings::IniFormat);check(locked_metadata.value("Parts/PANEL/native_length").toString()==protected_before,"Protected delegate changed persisted parameters");
        const QString inherited_parameters=working+"/params-child";QDir().mkpath(inherited_parameters+"/0000-index");{QSettings metadata(inherited_parameters+"/0000-index/metadata.ini",QSettings::IniFormat);metadata.setValue("Directory/Parameters","native_length");metadata.sync();}{QFile child(inherited_parameters+"/PANEL.prtz");check(child.open(QIODevice::WriteOnly),"Cannot create inherited parameter fixture");child.write("synthetic-native-fixture");}first.navigate(inherited_parameters);check(files->topLevelItemCount()==1&&!(files->topLevelItem(0)->flags()&Qt::ItemIsEditable),"Parameter protection was not inherited by a child directory");
        first.navigate(working);bool parameter_properties=false;auto* working_tree=qobject_cast<QTreeView*>(source_trees->currentWidget());QTimer::singleShot(0,[&]{auto* menu=first.findChild<QMenu*>("fileManagerTreeMenu");if(!menu)return;auto* action=menu->findChild<QAction*>("fileManagerDirectoryProperties");parameter_properties=action;if(action){menu->setActiveAction(action);QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);QApplication::sendEvent(menu,&enter);}else menu->close();});working_tree->customContextMenuRequested(working_tree->visualRect(working_tree->currentIndex()).center());check(parameter_properties,"Working directory properties are unavailable");directory_editor=first.findChild<QDialog*>("fileManagerDirectoryEditor");auto* parameter_protection=directory_editor?directory_editor->findChild<QCheckBox*>("fileManagerDirectoryPreventParameterEdit"):nullptr;check(parameter_protection&&parameter_protection->isChecked(),"Directory properties did not expose stored parameter protection");parameter_protection->setChecked(false);directory_editor->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();first.navigate(inherited_parameters);check(files->topLevelItem(0)->flags()&Qt::ItemIsEditable,"Removing parameter protection did not restore child editing");first.navigate(working);
        first.set_working_directory(source);check(first.working_directory()==source&&second.current_directory()==QDir::cleanPath(source),"Updating the working directory changed another tab navigation");first.set_working_directory(working);
        const QString preferences=fixture.filePath("preferences");QDir().mkpath(preferences);
        auto persisted_settings=settings;persisted_settings.base_config_path=preferences+"/config.ini";
        {QSettings layout(preferences+"/file-manager-layout.ini",QSettings::IniFormat);layout.setValue("Table/Order",QStringList{"type","file","size","modified"});layout.setValue("Widths/file",210);layout.setValue("Thumbnails/Size",48);layout.sync();}
        zima::app::FileManagerTab migrated(persisted_settings,working,working);
        auto* migrated_files=migrated.findChild<QTreeWidget*>("fileManagerFiles");auto* migrated_size=migrated.findChild<QSlider*>("fileManagerThumbnailSize");
        check(migrated_size->value()==96&&migrated_files->columnWidth(0)==210,"Preview migration lost filename width or retained the old small default");
        check(migrated_files->header()->logicalIndex(0)==2&&migrated_files->header()->logicalIndex(1)==0&&migrated_files->header()->logicalIndex(2)==1,"Preview migration did not preserve semantic column order");
        migrated_size->setValue(144);migrated.navigate(working);
        zima::app::FileManagerTab restored(persisted_settings,working,working);
        check(restored.findChild<QSlider*>("fileManagerThumbnailSize")->value()==144&&restored.findChild<QTreeWidget*>("fileManagerFiles")->columnWidth(1)==148,"Preview size/width was not restored in a new tab");
        for(const auto background:{QColor(Qt::white),QColor("#252525")}) {
            QImage input(100,100,QImage::Format_ARGB32);input.fill(background);
            for(int y=40;y<60;++y)for(int x=35;x<65;++x)input.setPixelColor(x,y,Qt::red);
            const auto compact=zima::app::compact_thumbnail_image(input);
            check(compact.size()==QSize(34,24)&&compact.pixelColor(2,2)==QColor(Qt::red),"Thumbnail retained empty margin or clipped foreground");
            if(background!=QColor(Qt::white)) {
                input.setPixelColor(92,82,QColor(background.red()+1,background.green(),background.blue()));
                check(zima::app::compact_thumbnail_image(input).width()==62,"Thumbnail clipped a foreground pixel close to the background");
            }
        }
        for(bool dark:{false,true}) {
            QImage input(100,100,QImage::Format_ARGB32);
            for(int y=0;y<100;++y){const int channel=dark?80-y/2:180+y/2;for(int x=0;x<100;++x)input.setPixelColor(x,y,QColor(channel,channel,channel));}
            for(int y=40;y<60;++y)for(int x=35;x<65;++x)input.setPixelColor(x,y,Qt::red);
            const auto compact=zima::app::compact_thumbnail_image(input);
            check(compact.size()==QSize(34,24)&&compact.pixelColor(2,2)==QColor(Qt::red),"Thumbnail retained the exact vertical View gradient or clipped foreground");
            auto faint=input;const auto background=faint.pixelColor(0,82);faint.setPixelColor(92,82,QColor(background.red()+1,background.green(),background.blue()));
            check(zima::app::compact_thumbnail_image(faint).width()==62,"Gradient crop clipped a near-background foreground pixel");
            auto edge=input;edge.setPixelColor(0,50,Qt::red);
            check(zima::app::compact_thumbnail_image(edge)==edge,"Gradient crop changed an image with foreground on its side border");
            edge=input;edge.setPixelColor(50,0,Qt::red);
            check(zima::app::compact_thumbnail_image(edge)==edge,"Gradient crop changed an image with foreground on its top border");
            edge=input;for(int x=0;x<100;++x)edge.setPixelColor(x,20,Qt::black);
            check(zima::app::compact_thumbnail_image(edge)==edge,"Gradient detection accepted a nonmonotone image background");
        }
        const QString order=working+"/sort-proof";
        for(const auto name:{QString("01-zeta"),QString("02-alpha")}) {
            const QString index=order+"/"+name+"/0000-index";QDir().mkpath(index);
            QSettings localized(index+"/metadata.ini",QSettings::IniFormat);
            localized.setValue("Directory/Label/cs",name.startsWith("01")?"Zeta":"Alfa");
            localized.setValue("Directory/Label/en",name.startsWith("01")?"Zulu":"Alpha");localized.sync();
        }
        first.navigate(order);files->sortItems(0,Qt::AscendingOrder);check_uniform_rows();
        check(files->topLevelItemCount()==2&&files->topLevelItem(0)->text(0)=="Zeta"&&files->topLevelItem(1)->text(0)=="Alfa","Directory table sorts translated labels instead of actual filenames");
        files->sortItems(0,Qt::DescendingOrder);check(files->topLevelItem(0)->text(0)=="Alfa","Descending filename order is incorrect");
        auto english=settings;english.language="en";first.reload_settings(english);first.navigate(order);files=first.findChild<QTreeWidget*>("fileManagerFiles");files->sortItems(0,Qt::AscendingOrder);
        check(files->topLevelItem(0)->text(0)=="Zulu","Changing language reordered directories");
        std::cout<<"File Manager sources, project detection, overview, parameters and independent tabs passed\n";return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
