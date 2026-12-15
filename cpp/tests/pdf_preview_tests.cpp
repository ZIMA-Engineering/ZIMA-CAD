#include "pdf_preview_tab.hpp"
#include "application_settings.hpp"
#include "resource_icon.hpp"
#include <QApplication>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QPainter>
#include <QPdfDocument>
#include <QPdfPageNavigator>
#include <QPdfView>
#include <QPdfWriter>
#include <QPrinter>
#include <QPrintPreviewWidget>
#include <QLabel>
#include <QTimer>
#include <QSettings>
#include <zima/ui/operation_activity.hpp>
#include <QPushButton>
#include <QSpinBox>
#include <QTemporaryDir>
#include <QToolButton>
#include <QTreeWidget>
#include <QtTest/QTest>
#include <iostream>
#include <filesystem>
#include <stdexcept>

namespace {
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
QByteArray digest(const QString& path){QFile file(path);check(file.open(QIODevice::ReadOnly),"Read failed");return QCryptographicHash::hash(file.readAll(),QCryptographicHash::Sha256);}
void fixture(const QString& path) {
    QPdfWriter writer(path);writer.setResolution(254);writer.setPageSize(QPageSize(QSizeF(160,200),QPageSize::Millimeter));writer.setPageMargins(QMarginsF{});
    QPainter painter(&writer);
    for(int page=0;page<3;++page) {
        if(page==1){writer.setPageSize(QPageSize(QSizeF(240,160),QPageSize::Millimeter));check(writer.newPage(),"Fixture page failed");}
        if(page==2){writer.setPageSize(QPageSize(QSizeF(160,200),QPageSize::Millimeter));check(writer.newPage(),"Fixture page failed");}
        // 254 DPI = exactly ten pixels per mm: a 100 mm wide bar crosses a tile boundary.
        painter.setPen(QPen(Qt::black,2));painter.drawLine(100,100,1400,1800);
        painter.fillRect(QRect(200,300,1000,100),page==0?Qt::red:page==1?Qt::green:Qt::blue);
        painter.drawText(QRect(200,500,1100,150),Qt::AlignLeft,QString("PDF page %1 - 100 mm scale check").arg(page+1));
    }
    check(painter.end(),"Fixture close failed");
}
QRect color_bounds(const QImage& image,int channel) {
    QRect result;
    for(int y=0;y<image.height();++y)for(int x=0;x<image.width();++x){const auto c=image.pixelColor(x,y);const int a=channel==0?c.red():channel==1?c.green():c.blue();const int b=channel==0?c.green():c.red();const int d=channel==2?c.green():c.blue();if(a>180&&b<90&&d<90)result=result.united(QRect(x,y,1,1));}
    return result;
}
void check_print(const QString& path,int pages,const QList<int>& colors,double expected_width) {
    QPdfDocument pdf;check(pdf.load(path)==QPdfDocument::Error::None&&pdf.pageCount()==pages,"Printed page count differs");
    for(int page=0;page<pages;++page){auto size=pdf.pagePointSize(page)*254./72.;const auto image=pdf.render(page,size.toSize());check(!image.isNull(),"Printed PDF render failed");const auto bounds=color_bounds(image,colors[page]);std::cout<<"printed page "<<page<<" bar "<<bounds.x()<<","<<bounds.y()<<" "<<bounds.width()<<"x"<<bounds.height()<<"\n";check(std::abs(bounds.width()-expected_width)<3,"Printed 100 mm bar has incorrect physical scale");const auto middle=bounds.center().y();for(int x=bounds.left()+2;x<bounds.right()-2;++x){const auto color=image.pixelColor(x,middle);check((colors[page]==0?color.red():colors[page]==1?color.green():color.blue())>180,"Tile seam or missing print content");}}
}
void configure(QPrinter& printer,const QString& path){printer.setOutputFormat(QPrinter::PdfFormat);printer.setOutputFileName(path);printer.setResolution(254);printer.setPageSize(QPageSize(QSizeF(160,200),QPageSize::Millimeter));printer.setPageMargins(QMarginsF{});}
}
int main(int argc,char** argv) {
    QApplication app(argc,argv);QTemporaryDir directory;
    zima::app::install_dialog_button_icons();
    try {
        check(directory.isValid(),"Temporary directory failed");const auto input=directory.filePath("drawing.pdf");fixture(input);const auto original=digest(input);
        zima::app::PdfPreviewTab tab(input);tab.resize(1100,750);tab.show();check(QTest::qWaitForWindowExposed(&tab),"PDF window not exposed");
        auto* view=tab.findChild<QPdfView*>("pdfView");auto* pages=tab.findChild<QTreeWidget*>("pdfPages");auto* number=tab.findChild<QSpinBox*>("pdfPageNumber");auto* zoom=tab.findChild<QComboBox*>("pdfZoom");
        check(tab.document()->pageCount()==3&&pages->topLevelItem(0)->childCount()==3,"Page tree incomplete");
        QTest::mouseClick(tab.findChild<QToolButton*>("pdfNext"),Qt::LeftButton);check(number->value()==2&&view->pageNavigator()->currentPage()==1,"Next page failed");
        QTest::mouseClick(tab.findChild<QToolButton*>("pdfPrevious"),Qt::LeftButton);check(number->value()==1,"Previous page failed");
        const auto third=pages->topLevelItem(0)->child(2);QTest::mouseClick(pages->viewport(),Qt::LeftButton,Qt::NoModifier,pages->visualItemRect(third).center());check(number->value()==3&&!tab.findChild<QToolButton*>("pdfNext")->isEnabled(),"Page tree navigation failed");
        number->setFocus();number->selectAll();QTest::keyClicks(number,"2");QTest::keyClick(number,Qt::Key_Return);check(view->pageNavigator()->currentPage()==1,"Page number input failed");
        zoom->setFocus();QTest::keyClick(zoom,Qt::Key_Home);QTest::keyClick(zoom,Qt::Key_Down);check(view->zoomMode()==QPdfView::ZoomMode::FitToWidth,"Fit width failed");
        QTest::keyClick(zoom,Qt::Key_Down);check(view->zoomMode()==QPdfView::ZoomMode::Custom&&view->zoomFactor()==1.,"100 percent zoom failed");
        QTest::mouseClick(tab.findChild<QToolButton*>("pdfZoomIn"),Qt::LeftButton);check(std::abs(view->zoomFactor()-1.25)<1e-12,"Zoom in failed");
        QTest::mouseClick(tab.findChild<QToolButton*>("pdfZoomOut"),Qt::LeftButton);check(std::abs(view->zoomFactor()-1)<1e-12,"Zoom out failed");
        auto* preview=tab.findChild<QPushButton*>("pdfPrintPreview");
        check(preview&&!tab.findChild<QPrintPreviewWidget*>(),"PDF print preview must be available on demand");
        preview->click();app.processEvents();
        auto* sheet=tab.findChild<QPrintPreviewWidget*>("pdfPrintSheet");
        check(sheet&&sheet->isVisible()&&!view->isVisible()&&sheet->pageCount()==1,"Missing single sheet preview");
        check(color_bounds(sheet->grab().toImage(),1).width()>40,"Print preview missed the current landscape sheet");
        auto* scale=tab.findChild<QComboBox*>("pdfPrintScale");
        scale->setCurrentIndex(1);app.processEvents();
        check(color_bounds(sheet->grab().toImage(),1).width()>40,"Fit preview lost the drawing");
        tab.findChild<QToolButton*>("pdfNext")->click();app.processEvents();
        check(number->value()==3&&color_bounds(sheet->grab().toImage(),2).width()>40,"Stale print preview after page navigation");
        preview->click();scale->setCurrentIndex(0);
        number->setValue(2);preview->click();app.processEvents();
        check(color_bounds(sheet->grab().toImage(),1).width()>40,"Stale sheet on reopening print preview");
        preview->click();app.processEvents();
        check(view->isVisible()&&!sheet->isVisible()&&number->value()==2&&digest(input)==original,"Print preview changed the PDF or the selection");
        QPrinter actual;configure(actual,directory.filePath("actual.pdf"));actual.setResolution(600);actual.setPrintRange(QPrinter::PageRange);actual.setFromTo(1,1);check(tab.print_with_progress(actual,false),"Actual-size print failed");check_print(actual.outputFileName(),1,{0},1000);
        QPrinter fit;configure(fit,directory.filePath("fit.pdf"));fit.setPageSize(QPageSize(QSizeF(80,100),QPageSize::Millimeter));fit.setPrintRange(QPrinter::PageRange);fit.setFromTo(1,1);check(tab.print_to(fit,true).isEmpty(),"Fit print failed");check_print(fit.outputFileName(),1,{0},500);
        QPrinter reverse;configure(reverse,directory.filePath("reverse.pdf"));reverse.setPageSize(QPageSize(QSizeF(240,240),QPageSize::Millimeter));reverse.setPageOrder(QPrinter::LastPageFirst);check(tab.print_to(reverse,false).isEmpty(),"Reverse print failed");check_print(reverse.outputFileName(),3,{2,1,0},1000);
        QPrinter current;configure(current,directory.filePath("current.pdf"));current.setPageSize(QPageSize(QSizeF(240,160),QPageSize::Millimeter));current.setPrintRange(QPrinter::CurrentPage);check(tab.print_to(current,false).isEmpty(),"Current page print failed");check_print(current.outputFileName(),1,{1},1000);
        QPrinter some;configure(some,directory.filePath("ranges.pdf"));some.setPrintRange(QPrinter::PageRange);
        some.setPageRanges(QPageRanges::fromString("1,3"));
        check(tab.print_to(some,false).isEmpty(),"Non-contiguous page selection failed");
        check_print(some.outputFileName(),2,{0,2},1000);
        QPrinter overwrite;configure(overwrite,input);check(!tab.print_to(overwrite,false).isEmpty()&&digest(input)==original,"Source PDF overwritten");
        const auto alias=directory.filePath("source-alias.pdf");std::filesystem::create_hard_link(std::filesystem::u8path(input.toUtf8().constData()),std::filesystem::u8path(alias.toUtf8().constData()));QPrinter linked;configure(linked,alias);check(!tab.print_to(linked,false).isEmpty()&&digest(input)==original,"Source overwritten through hard link");
        for(const bool collate:{false,true}){QPrinter copies;configure(copies,directory.filePath(collate?"collated.pdf":"copies.pdf"));copies.setPageSize(QPageSize(QSizeF(240,240),QPageSize::Millimeter));copies.setPrintRange(QPrinter::PageRange);copies.setFromTo(1,2);copies.setCopyCount(2);copies.setCollateCopies(collate);check(tab.print_to(copies,false).isEmpty(),"Copy printing failed");check_print(copies.outputFileName(),4,collate?QList<int>{0,1,0,1}:QList<int>{0,0,1,1},1000);}
        QPrinter canceled;configure(canceled,directory.filePath("cancel.pdf"));int callbacks{};check(!tab.print_to(canceled,false,[&](int,int){return ++callbacks<2;}).isEmpty()&&callbacks==2,"Print cancellation failed");
        {
            zima::ui::OperationActivity activity(&tab,pages);
            for(const bool escape:{false,true}){
                bool displayed=false;
                QTimer::singleShot(0,&tab,[&]{
                    auto* overlay=activity.overlay();
                    auto* cancel=overlay->findChild<QPushButton*>("pdfPrintCancel");
                    auto* counter=overlay->findChild<QLabel*>("pdfPrintPages");
                    displayed=activity.active()&&activity.view()==view&&overlay->isVisible()&&
                        !overlay->testAttribute(Qt::WA_TransparentForMouseEvents)&&cancel&&cancel->isVisible()&&
                        counter&&counter->text().endsWith("1 / 3");
                    if(escape)QTest::keyClick(view,Qt::Key_Escape);
                    else if(cancel)QTest::mouseClick(cancel,Qt::LeftButton);
                });
                QPrinter job;configure(job,directory.filePath(escape?"escaped.pdf":"stopped.pdf"));
                check(!tab.print_with_progress(job,false)&&displayed,"PDF progress or Cancel/Escape failed");
                check(!activity.active()&&activity.view()==pages&&activity.overlay()->isHidden()&&
                      activity.overlay()->testAttribute(Qt::WA_TransparentForMouseEvents)&&
                      !activity.overlay()->findChild<QPushButton*>("pdfPrintCancel")&&
                      !activity.overlay()->findChild<QLabel*>("pdfPrintPages"),
                      "Print controls or view retained after cancellation");
            }
        }
        QPrinter unavailable;configure(unavailable,directory.filePath("missing/output.pdf"));check(!tab.print_to(unavailable,false).isEmpty(),"Unavailable output was accepted");
        for(const auto* language:{"cs","en","de","fr","ru","it","pl"}) {
            QSettings config(directory.filePath("config.ini"),QSettings::IniFormat);
            config.setValue("Application/Language",language);
            config.setValue("Paths/Localization",QDir::current().absoluteFilePath("config/localization"));
            config.sync();
            const auto settings=zima::app::ApplicationSettings::load(directory.path());
            const auto& object=settings.qt_translations;
            check(settings.language==language&&object.contains("Tisk PDF…")&&object.contains("Zrušit"),"Print catalog missing");
            zima::app::apply_application_translations(app,settings);
            zima::app::apply_application_appearance(app,settings);
            bool translated=false;
            QTimer::singleShot(0,&tab,[&]{
                auto* overlay=tab.findChild<QWidget*>("operationActivityOverlay");
                auto* counter=tab.findChild<QLabel*>("pdfPrintPages");
                auto* cancel=tab.findChild<QPushButton*>("pdfPrintCancel");
                translated=overlay&&counter&&cancel&&!cancel->icon().isNull()&&counter->text()==object.value("Tisk PDF…")+"  1 / 3"&&
                    cancel->text()==object.value("Zrušit");
                if(translated&&settings.language=="cs")overlay->grab().save("build/verification/pdf-progress-cs.png");
                if(cancel)cancel->click();
            });
            QPrinter job;configure(job,directory.filePath("localized.pdf"));
            check(!tab.print_with_progress(job,false)&&translated,"Print activity translation differs");
            zima::app::PdfPreviewTab localized(input);check(localized.findChild<QPushButton*>("pdfPrint")->text()==object.value("Tisk…"),"Print translation differs");check(localized.findChild<QComboBox*>("pdfPrintScale")->itemText(0)==object.value("Tisk: skutečná velikost (100 %)"),"Print scale translation differs");
            check(object.contains("Print preview")&&localized.findChild<QPushButton*>("pdfPrintPreview")->text()==object.value("Print preview"),"Print preview translation differs");
        }
        for(const auto* theme:{"light","dark","light"}){zima::app::ApplicationSettings settings;settings.theme=theme;zima::app::apply_application_appearance(app,settings);app.processEvents();for(const auto* name:{"pdfZoomIn","pdfZoomOut","pdfNext"})check(!tab.findChild<QToolButton*>(name)->icon().pixmap(24,24).isNull(),"PDF icon absent");QTest::qWait(100);tab.grab().save(QString("build/verification/pdf-viewer-%1.png").arg(theme));}
        check(digest(input)==original,"Viewer changed source PDF");bool rejected{};try{zima::app::PdfPreviewTab missing(directory.filePath("missing.pdf"));}catch(const std::exception&){rejected=true;}check(rejected,"Missing PDF was accepted");
        std::cout<<"PASS PDF navigation, zoom, languages, themes, exact print scale, tiled content, ranges, cancellation and source protection\n";return 0;
    }catch(const std::exception& error){std::cerr<<"FAIL "<<error.what()<<"\n";return 1;}
}
