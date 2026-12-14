#include "pdf_preview_tab.hpp"
#include "resource_icon.hpp"
#include <QComboBox>
#include <QCoreApplication>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPainter>
#include <QPdfDocument>
#include <QPdfDocumentRenderOptions>
#include <QPdfPageNavigator>
#include <QPdfView>
#include <QPrintDialog>
#include <QPrinter>
#include <QScopeGuard>
#include <zima/ui/operation_cancel.hpp>
#include <memory>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QSplitter>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <stdexcept>
#include <vector>

namespace zima::app {
PdfPreviewTab::PdfPreviewTab(const QString& path,QWidget* parent):QWidget(parent),path_(path) {
    setObjectName("pdfPreviewTab");
    document_=new QPdfDocument(this);
    if(document_->load(path)!=QPdfDocument::Error::None||document_->pageCount()<1)
        throw std::runtime_error(tr("PDF nelze otevřít: %1").arg(QFileInfo(path).fileName()).toStdString());
    auto* layout=new QHBoxLayout(this);layout->setContentsMargins(0,0,0,0);
    auto* splitter=new QSplitter(this);layout->addWidget(splitter);
    auto* sidebar=new QWidget(splitter);auto* left=new QVBoxLayout(sidebar);left->setContentsMargins(4,4,4,4);
    auto* printing=new QPushButton(resource_icon("print"),tr("Tisk…"),sidebar);printing->setObjectName("pdfPrint");left->addWidget(printing);
    print_scale_=new QComboBox(sidebar);print_scale_->setObjectName("pdfPrintScale");
    print_scale_->addItems({tr("Tisk: skutečná velikost (100 %)"),tr("Tisk: přizpůsobit papíru")});
    left->addWidget(print_scale_);
    pages_=new QTreeWidget(sidebar);pages_->setObjectName("pdfPages");pages_->setHeaderHidden(true);left->addWidget(pages_,1);
    auto* root=new QTreeWidgetItem(pages_,{QFileInfo(path).fileName()});root->setExpanded(true);
    for(int index=0;index<document_->pageCount();++index) {
        auto* item=new QTreeWidgetItem(root,{tr("Strana %1").arg(document_->pageLabel(index))});
        item->setData(0,Qt::UserRole,index);
        const auto size=document_->pagePointSize(index);
        item->setToolTip(0,QStringLiteral("%1 × %2 mm").arg(size.width()*25.4/72.,0,'f',2).arg(size.height()*25.4/72.,0,'f',2));
    }
    auto* content=new QWidget(splitter);auto* center=new QVBoxLayout(content);center->setContentsMargins(4,4,4,4);
    auto* controls=new QHBoxLayout;center->addLayout(controls);
    const auto button=[&](const char* name,const QString& text,const char* icon) {
        auto* value=new QToolButton(content);value->setObjectName(name);value->setToolTip(text);value->setIcon(resource_icon(icon));controls->addWidget(value);return value;
    };
    previous_=button("pdfPrevious",tr("Předchozí stránka"),"web-back");
    next_=button("pdfNext",tr("Další stránka"),"web-forward");
    page_=new QSpinBox(content);page_->setObjectName("pdfPageNumber");page_->setRange(1,document_->pageCount());controls->addWidget(page_);
    controls->addWidget(new QLabel(tr("z %1").arg(document_->pageCount()),content));
    auto* minus=button("pdfZoomOut",tr("Oddálit"),"zoom-out");
    auto* plus=button("pdfZoomIn",tr("Přiblížit"),"zoom-in");
    zoom_=new QComboBox(content);zoom_->setObjectName("pdfZoom");
    zoom_->addItems({tr("Celá stránka"),tr("Šířka stránky"),QStringLiteral("100 %")});
    controls->addWidget(zoom_);controls->addStretch();
    view_=new QPdfView(content);view_->setObjectName("pdfView");view_->setDocument(document_);
    view_->setPageMode(QPdfView::PageMode::MultiPage);view_->setZoomMode(QPdfView::ZoomMode::FitInView);center->addWidget(view_,1);
    splitter->setStretchFactor(0,0);splitter->setStretchFactor(1,1);splitter->setSizes({260,900});
    connect(pages_,&QTreeWidget::currentItemChanged,this,[this](QTreeWidgetItem* item){if(item&&item->data(0,Qt::UserRole).isValid())select_page(item->data(0,Qt::UserRole).toInt());});
    connect(page_,qOverload<int>(&QSpinBox::valueChanged),this,[this](int value){select_page(value-1);});
    connect(previous_,&QToolButton::clicked,this,[this]{select_page(page_->value()-2);});
    connect(next_,&QToolButton::clicked,this,[this]{select_page(page_->value());});
    connect(view_->pageNavigator(),&QPdfPageNavigator::currentPageChanged,this,&PdfPreviewTab::synchronize_page);
    connect(zoom_,qOverload<int>(&QComboBox::activated),this,[this](int index){
        if(index==0)view_->setZoomMode(QPdfView::ZoomMode::FitInView);
        else if(index==1)view_->setZoomMode(QPdfView::ZoomMode::FitToWidth);
        else if(index==2)set_zoom(1.);
    });
    connect(minus,&QToolButton::clicked,this,[this]{set_zoom(view_->zoomFactor()/1.25);});
    connect(plus,&QToolButton::clicked,this,[this]{set_zoom(view_->zoomFactor()*1.25);});
    connect(printing,&QPushButton::clicked,this,&PdfPreviewTab::print_dialog);
    synchronize_page(0);
}

void PdfPreviewTab::select_page(int page) {
    page=std::clamp(page,0,document_->pageCount()-1);
    view_->pageNavigator()->jump(page,QPointF{});synchronize_page(page);
}
void PdfPreviewTab::synchronize_page(int page) {
    if(page<0||page>=document_->pageCount())return;
    const QSignalBlocker a(page_),b(pages_);
    page_->setValue(page+1);pages_->setCurrentItem(pages_->topLevelItem(0)->child(page));
    previous_->setEnabled(page>0);next_->setEnabled(page+1<document_->pageCount());
}
void PdfPreviewTab::set_zoom(qreal factor) {
    factor=std::clamp(factor,.1,8.);view_->setZoomMode(QPdfView::ZoomMode::Custom);view_->setZoomFactor(factor);
    const QSignalBlocker block(zoom_);
    if(zoom_->count()==3)zoom_->addItem(QString{});
    zoom_->setItemText(3,QStringLiteral("%1 %").arg(factor*100.,0,'f',0));zoom_->setCurrentIndex(3);
}

QString PdfPreviewTab::print_to(QPrinter& printer,bool fit_to_paper,const std::function<bool(int,int)>& progress) {
    std::error_code file_error;
    if(!printer.outputFileName().isEmpty()&&std::filesystem::equivalent(
            std::filesystem::u8path(printer.outputFileName().toUtf8().constData()),
            std::filesystem::u8path(path_.toUtf8().constData()),file_error))
        return tr("Tisk nesmí přepsat otevřený soubor PDF.");
    int first=0,last=document_->pageCount()-1;
    if(printer.printRange()==QPrinter::PageRange){first=std::max(0,printer.fromPage()-1);last=std::min(last,printer.toPage()-1);}
    else if(printer.printRange()==QPrinter::CurrentPage)first=last=page_->value()-1;
    if(first>last)return tr("Neplatný rozsah stránek.");
    std::vector<int> order;for(int page=first;page<=last;++page)order.push_back(page);
    if(printer.pageOrder()==QPrinter::LastPageFirst)std::reverse(order.begin(),order.end());
    const int copies=printer.supportsMultipleCopies()?1:std::max(1,printer.copyCount());
    std::vector<int> jobs;
    if(printer.collateCopies())for(int copy=0;copy<copies;++copy)jobs.insert(jobs.end(),order.begin(),order.end());
    else for(const auto page:order)for(int copy=0;copy<copies;++copy)jobs.push_back(page);
    const auto page_layout=printer.pageLayout();
    printer.setFullPage(true);QPainter painter;
    if(!painter.begin(&printer))return tr("Tisk se nepodařilo zahájit.");
    const auto fail=[&](const QString& message){printer.abort();painter.end();return message;};
    for(std::size_t job=0;job<jobs.size();++job) {
        if(job&&!printer.newPage())return fail(tr("Tisk stránky selhal."));
        const auto points=document_->pagePointSize(jobs[job]);
        const QRectF paper=page_layout.fullRectPixels(printer.resolution());
        const auto printable=page_layout.paintRectPixels(printer.resolution());
        QSizeF size=points*(printer.resolution()/72.);
        if(fit_to_paper)size.scale(printable.size(),Qt::KeepAspectRatio);
        if(!std::isfinite(size.width())||!std::isfinite(size.height())||size.width()<1||size.height()<1||size.width()>1e8||size.height()>1e8)
            return fail(tr("Neplatná velikost stránky PDF."));
        const QSize pixels(static_cast<int>(std::ceil(size.width())),static_cast<int>(std::ceil(size.height())));
        const QPoint origin=((fit_to_paper?QRectF(printable):paper).center()-QPointF(size.width()/2,size.height()/2)).toPoint();
        const QRect visible=QRect(QPoint{},pixels).intersected(printable.translated(-origin));
        painter.setClipRect(printable);
        for(int y=visible.top();y<=visible.bottom();y+=1024)for(int x=visible.left();x<=visible.right();x+=1024) {
            if(progress&&!progress(static_cast<int>(job),static_cast<int>(jobs.size())))return fail(tr("Tisk byl zrušen."));
            const QRect tile(x,y,std::min(1024,visible.right()-x+1),std::min(1024,visible.bottom()-y+1));
            QPdfDocumentRenderOptions options;options.setScaledSize(pixels);options.setScaledClipRect(tile);
            options.setRenderFlags(QPdfDocumentRenderOptions::RenderFlag::Annotations);
            const auto image=document_->render(jobs[job],tile.size(),options);
            if(image.isNull())return fail(tr("Tisk stránky selhal."));
            painter.drawImage(origin+tile.topLeft(),image);
        }
    }
    if(!painter.end()||printer.printerState()==QPrinter::Error)return tr("Tisk stránky selhal.");
    if(progress)progress(static_cast<int>(jobs.size()),static_cast<int>(jobs.size()));
    return {};
}

void PdfPreviewTab::print_dialog() {
    QPrinter printer(QPrinter::HighResolution);printer.setResolution(600);
    printer.setDocName(QFileInfo(path_).completeBaseName());
    printer.setPageSize(QPageSize(document_->pagePointSize(0),QPageSize::Point,QString{},QPageSize::ExactMatch));
    QPrintDialog dialog(&printer,this);dialog.setMinMax(1,document_->pageCount());
    dialog.setOption(QAbstractPrintDialog::PrintCurrentPage,true);
    if(dialog.exec()!=QDialog::Accepted)return;
    print_with_progress(printer,print_scale_->currentIndex()==1);
}

bool PdfPreviewTab::print_with_progress(QPrinter& printer,bool fit_to_paper) {
    using Activity=ui::OperationActivity;
    QString error;
    bool canceled=false;
    {
        auto* activity=Activity::find(this);
        std::unique_ptr<Activity> standalone;
        if(!activity){
            standalone=std::make_unique<Activity>(window(),view_);
            activity=standalone.get();
        }
        QPointer<QWidget> previous=activity->view();
        const auto restore=qScopeGuard([&]{activity->set_view(previous);});
        activity->set_view(view_);
        const auto title=tr("Tisk PDF…");
        QLabel pages(title,activity->overlay());
        pages.setObjectName("pdfPrintPages");
        activity->overlay()->layout()->addWidget(&pages);
        pages.show();
        ui::OperationCancel buttons(*activity,"pdfPrintCancel",tr("Zrušit"));
        connect(buttons.cancel(),&QPushButton::clicked,&buttons,[&]{canceled=true;});
        Activity::InputBlock gate(nullptr,buttons.cancel());
        Activity::Scope progress(activity,title,nullptr,Activity::Presentation::Immediate);
        int last=-1;
        error=print_to(printer,fit_to_paper,[&](int page,int count){
            if(page==count)return true; // The printer has already finished.
            if(last!=page){
                last=page;
                pages.setText(title+QStringLiteral("  %1 / %2").arg(page+1).arg(count));
                activity->overlay()->adjustSize();
            }
            QCoreApplication::processEvents();
            return !canceled;
        });
    }
    if(!error.isEmpty()&&!canceled)QMessageBox::warning(this,tr("Tisk PDF"),error);
    return error.isEmpty();
}
}
