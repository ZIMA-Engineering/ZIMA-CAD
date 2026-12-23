int verify_pdf_preview_ui(QApplication& application,AssemblyWorkspaceWindow& window,const std::filesystem::path& directory) {
    try {
        const auto check=[](bool ok,const char* text){if(!ok)throw std::runtime_error(text);};
        const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
        const auto click=[&](QWidget* widget,QPoint point,bool twice=false) {
            const auto send=[&](QEvent::Type type,Qt::MouseButtons buttons){QMouseEvent event(type,QPointF(point),QPointF(widget->mapToGlobal(point)),Qt::LeftButton,buttons,Qt::NoModifier);QApplication::sendEvent(widget,&event);};
            send(QEvent::MouseButtonPress,Qt::LeftButton);send(QEvent::MouseButtonRelease,Qt::NoButton);
            if(twice){send(QEvent::MouseButtonDblClick,Qt::LeftButton);send(QEvent::MouseButtonRelease,Qt::NoButton);}flush();
        };
        const auto folder=QString::fromStdString(document::path_to_utf8(directory));
        const auto pdf=folder+"/drawing.pdf",second=folder+"/drawing-2.PDF";
        {QPdfWriter writer(pdf);writer.setResolution(254);writer.setPageSize(QPageSize(QPageSize::A4));QPainter painter(&writer);painter.fillRect(QRect(200,300,1000,100),Qt::red);painter.drawText(200,500,"ZIMA-CAD PDF workspace verification");check(painter.end(),"Cannot write PDF fixture");}
        QFile::remove(second);check(QFile::copy(pdf,second),"Cannot copy PDF fixture");
        auto part=document::PartDocument::create_default();const auto feature=test::rectangular_feature(part,{24,18,14});
        part.insert_history_entry(document::PartHistoryKind::Feature,feature.id);part.history.push_back(feature);kernel::OcctKernel kernel;
        const auto bodies=kernel.evaluate_history(part.kernel_operations());const auto native=directory/"pdf-context.prtz";part.save(native,bodies);
        check(window.open_document_path(QString::fromStdString(document::path_to_utf8(native))),"Native context failed");window.showMaximized();flush();
        const auto context=window.workspace_.displayed_document_id();const auto count=window.workspace_.documents().size();
        auto camera=window.viewer_->camera_state();camera[4]*=1.4F;camera[5]+=43.F;camera[6]-=27.F;window.viewer_->set_camera_state(camera);flush();camera=window.viewer_->camera_state();
        auto* guidance=window.command_guidance_;
        check(guidance,"Missing command guidance");
        guidance->set_guidance_enabled(true);
        guidance->set_message("CAD guidance");
        check(guidance->isVisible(),"CAD guidance missing before PDF preview");
        const auto calculations=kernel::body_calculation_count.load();
        const auto select=[&](const QString& id){for(int i=0;i<window.tabs_->count();++i)if(window.tabs_->tabData(i).toString()==id){click(window.tabs_,window.tabs_->tabRect(i).center());return;}throw std::runtime_error("Expected tab missing");};
        const auto close=[&](const QString& id){for(int i=0;i<window.tabs_->count();++i)if(window.tabs_->tabData(i).toString()==id){auto* slot=window.tabs_->tabButton(i,QTabBar::RightSide);auto* button=slot?slot->findChild<QPushButton*>():nullptr;check(button,"Tab close button missing");click(button,button->rect().center());return;}throw std::runtime_error("Tab to close missing");};
        const auto tab_order=[&] {
            QStringList result;
            for(int i=0;i<window.tabs_->count();++i)result.push_back(window.tabs_->tabData(i).toString());
            return result;
        };
        auto expected=tab_order();
        const auto check_appended=[&] {
            const auto key=window.tabs_->tabData(window.tabs_->currentIndex()).toString();
            check(!key.isEmpty()&&!expected.contains(key),"New tab was not activated");
            expected.push_back(key);
            check(tab_order()==expected,"Opening a tab changed the order of earlier tabs");
        };
        window.application_settings_.file_manager.default_view="files";auto* manager=window.open_file_manager(folder);flush();auto* files=manager->findChild<QTreeWidget*>("fileManagerFiles");check(files,"File Manager table missing");
        check_appended();
        QTreeWidgetItem* entry{};for(int row=0;row<files->topLevelItemCount();++row){auto* item=files->topLevelItem(row);for(int col=0;col<files->columnCount();++col)if(item->text(col)=="drawing.pdf")entry=item;}
        check(entry,"PDF missing from File Manager");files->scrollToItem(entry);flush();auto rect=files->visualItemRect(entry);click(files->viewport(),QPoint(100,rect.center().y()),true);
        check(window.preview_tabs_.size()==1&&dynamic_cast<PdfPreviewTab*>(window.active_preview_.data()),"Double-click did not open internal PDF tab");
        check_appended();
        check(guidance->isHidden(),"PDF opened with guidance");
        guidance->set_message("Required feedback",true);
        guidance->set_notice("Update available");flush();
        check(guidance->isHidden()&&guidance->notice_label()->isVisible(),"PDF guidance and update notice not independent");
        guidance->set_notice({});flush();
        check(guidance->parentWidget()->isHidden(),"Empty PDF feedback header still consumes space");
        const auto id="preview:"+QFileInfo(pdf).canonicalFilePath();check(window.open_document_path(pdf)&&window.preview_tabs_.size()==1,"Reopen duplicated PDF tab");
        check(window.open_document_path(second)&&window.preview_tabs_.size()==2,"Second PDF tab failed");flush();
        check_appended();
        check(guidance->isHidden(),"Guidance returned on second PDF");
        select(id);check(window.active_preview_==window.preview_tabs_.at(id),"PDF tab selection failed");
        // QtPdf renders asynchronously. Registry/page-count success alone
        // does not prove that the user can see the authored PDF content.
        auto* pdf_view=window.active_preview_->findChild<QWidget*>("pdfView");check(pdf_view,"PDF viewer missing");
        bool rendered=false;QElapsedTimer deadline;deadline.start();
        while(!rendered&&deadline.elapsed()<10000) {
            QEventLoop loop;QTimer::singleShot(20,&loop,&QEventLoop::quit);loop.exec();
            const auto pixels=pdf_view->grab().toImage();int red_pixels=0;
            for(int y=0;y<pixels.height();y+=4)for(int x=0;x<pixels.width();x+=4){const auto c=pixels.pixelColor(x,y);if(c.red()>200&&c.green()<40&&c.blue()<40)++red_pixels;}
            rendered=red_pixels>100;
        }
        check(rendered,"Authored PDF content never appeared in the workspace viewer");
        check(guidance->isHidden(),"Guidance returned on PDF tab switch");
        window.grab().save(folder+"/pdf-workspace.png");
        select(QString::fromStdString(context));check(window.viewer_->camera_state()==camera,"PDF switching changed CAD camera");
        guidance->set_message("CAD guidance");
        check(guidance->isVisible(),"CAD guidance not restored after leaving PDF");
        check(window.workspace_.documents().size()==count&&window.workspace_.displayed_document_id()==context&&window.workspace_.active_document_id()==context,"PDF took CAD document ownership");
        close(id);select("preview:"+QFileInfo(second).canonicalFilePath());close("preview:"+QFileInfo(second).canonicalFilePath());check(window.preview_tabs_.empty(),"PDF close leaked preview tabs");
        select(QString::fromStdString(context));check(window.viewer_->camera_state()==camera&&kernel::body_calculation_count.load()==calculations,"PDF lifecycle recalculated or moved CAD geometry");
        check(guidance->isVisible(),"CAD guidance not restored after closing PDF");
        expected.removeLast();expected.removeLast();
        check(tab_order()==expected,"Closing previews reordered surviving tabs");
        const auto open_another=[&](const auto& model,const char* name) {
            const auto file=directory/name;model.save(file);
            check(window.open_document_path(QString::fromStdString(document::path_to_utf8(file))),"Cannot open tab fixture");
            flush();check_appended();
        };
        open_another(document::PartDocument::create_default(),"tabs.prtz");
        open_another(assembly::AssemblyDocument::create_default(),"tabs.asmz");
        open_another(drawing::DrawingDocument::create_default(),"tabs.drwz");
        check(window.open_document_path(QString::fromStdString(document::path_to_utf8(native))),"Cannot reopen native tab");
        flush();check(tab_order()==expected&&window.workspace_.displayed_document_id()==context,"Reopening moved or duplicated a tab");
        std::cout<<"PDF guidance isolation, File Manager double-click, distinct/reused tabs, closing, CAD ownership and unchanged camera/calculation count passed\n";return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
