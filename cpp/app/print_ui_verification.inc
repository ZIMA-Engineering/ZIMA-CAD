auto doc=test::print_bracket();
kernel::OcctKernel engine;
const auto path=directory/"bracket.prtz";
doc.save(path,workspace::calculate_part_with_resolved_references(engine,doc));
window.resize(1560,1000);window.show();
check(window.open_document_path(QString::fromStdString(document::path_to_utf8(path))),"Cannot open print fixture");
flush();window.activate_body({});flush();
auto& session=window.workspace_.open_part(doc.document_id)->session;
QTreeWidgetItem* cam_root{};
for(QTreeWidgetItemIterator it(window.tree_);*it;++it)
    if((*it)->data(0,Qt::UserRole+3)=="part-cam-group"){cam_root=*it;break;}
check(cam_root,"Missing CAM");
window.activate_assembly_group(cam_root);flush();
const auto revision=session.revision();
const auto generation=session.data_generation();
auto* action=window.findChild<QAction*>("createPrintAction");
check(action&&action->isEnabled(),"Missing print action");
action->trigger();flush();
auto* dialog=window.findChild<QDialog*>("printDialog");
check(dialog&&dialog->isVisible(),"Missing print properties");
auto* view=dialog->findChild<QOpenGLWidget*>("printPreview");
auto* calculate=dialog->findChild<QPushButton*>("printCalculate");
auto* export_button=dialog->findChild<QPushButton*>("printSave");
auto* machine=dialog->findChild<QCheckBox*>("printMachine");
auto* supports=dialog->findChild<QCheckBox*>("printSupports");
auto* layer=dialog->findChild<QSpinBox*>("printLayer");
auto* timeline=dialog->findChild<QSlider*>("printTimeline");
auto* play=dialog->findChild<QAction*>("printPlayAction");
auto* pause=dialog->findChild<QAction*>("printPauseAction");
auto* stop=dialog->findChild<QAction*>("printStopAction");
auto* up=dialog->findChild<QComboBox*>("printUp");
check(view&&calculate&&export_button&&layer&&machine&&supports&&timeline&&play&&pause&&stop&&up,"Missing print control");
check(!export_button->isEnabled()&&!play->isEnabled()&&calculate->isEnabled(),"Calculation must be explicit");
const auto run=[&]{
    calculate->click();QElapsedTimer t;t.start();
    while(!play->isEnabled()&&t.elapsed()<10000){flush();QThread::msleep(5);}
    flush();
    if(!play->isEnabled())std::cerr<<dialog->findChild<QLabel*>("printStatus")->text().toStdString()<<std::endl;
    check(play->isEnabled()&&layer->maximum()==208&&!calculate->isEnabled(),"Calculation did not publish a plate");
};
run();
check(export_button->isEnabled()&&layer->value()==208,"Ready job not available");
if(view->isValid()){
    auto capture=[&](const char* title){
        auto image=view->grabFramebuffer().convertToFormat(QImage::Format_RGB32);
        check(!image.isNull(),"No print framebuffer");
        image.save(QString::fromStdString(document::path_to_utf8(directory/title)));
        int part=0,support=0;
        for(int y=0;y<image.height();++y)for(int x=0;x<image.width();++x){
            auto pixel=image.pixel(x,y);
            if(qGreen(pixel)>100&&qRed(pixel)<60&&qBlue(pixel)>90&&qGreen(pixel)>qBlue(pixel))++part;
            if(qRed(pixel)>110&&qGreen(pixel)>60&&qBlue(pixel)<105&&qRed(pixel)>qGreen(pixel))++support;
        }
        check(part>100&&support>100,"Part or support deposits missing");
    };
    capture("rig.png");
    machine->click();flush();capture("roads.png");
}
play->trigger();QThread::msleep(110);flush();
check(pause->isEnabled()&&timeline->value()>0&&timeline->value()<1000,"Playback did not advance");
pause->trigger();flush();
check(play->isEnabled()&&!pause->isEnabled(),"Cannot pause");
stop->trigger();flush();check(timeline->value()==0,"Cannot reset");
timeline->setValue(550);flush();check(layer->value()>1&&layer->value()<208,"Seek did not change layer");
layer->setValue(42);flush();check(layer->value()==42&&timeline->value()<550,"Layer seek lost its endpoint");
QTemporaryDir output;
check(output.isValid(),"Missing output directory");
const auto file=std::filesystem::path(output.filePath("bracket.gcode").toStdU16String());
choose_file(export_button,file);
QFile data(output.filePath("bracket.gcode"));
check(data.open(QIODevice::ReadOnly),"G-code export failed");
const auto bytes=data.readAll();
check(bytes.count(";LAYER:")==208&&bytes.contains(";TYPE:Bridge")&&bytes.contains(";TYPE:Interface"),"Missing printed features");
supports->click();flush();check(!play->isEnabled()&&!export_button->isEnabled(),"Stale paths reused");
run();check(!export_button->isEnabled(),"Unsupported print exported");
up->setCurrentIndex(1);flush();run();
check(export_button->isEnabled(),"Inverted plate unnecessarily rejected");
up->setCurrentIndex(0);calculate->click();dialog->reject();flush();
check(!window.properties_dialog_&&session.revision()==revision&&session.data_generation()==generation,"CAM playback changed Part");
std::cout<<"3D print UI checks passed "<<checks<<std::endl;
return 0;
