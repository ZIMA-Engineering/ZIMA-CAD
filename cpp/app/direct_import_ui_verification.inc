// Exercise the real File/Import chooser, options window and queued import.
template<class Run,class Flush>
int verify_direct_import_routing(QApplication& application,AssemblyWorkspaceWindow& window,
        const std::filesystem::path& directory,Run run,Flush flush) {
    const auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    window.showMaximized();flush();
    kernel::OcctKernel engine;
    kernel::StepProduct part;part.definition_id="ui-import-part";part.name="UI import Part";
    part.body=test::profile_body(engine,{10,20,30});
    auto other=part;other.translation={50,0,0};
    kernel::StepProduct group;group.definition_id="ui-import-group";group.name="UI import Group";group.children={part,other};
    auto repeated=group;repeated.translation={0,70,0};repeated.rotation_degrees={0,0,90};
    kernel::StepProduct root;root.definition_id="ui-import-root";root.name="UI import Root";root.children={group,repeated};
    const auto stem="direct-import-ui-"+QUuid::createUuid().toString(QUuid::Id128).toStdString();
    const auto step=std::filesystem::absolute(directory/(stem+".step"));
    const auto iges=std::filesystem::absolute(directory/(stem+".iges"));
    engine.export_step(root,document::path_to_utf8(step));engine.export_iges(part,document::path_to_utf8(iges));
    auto* action=window.findChild<QAction*>("importDocumentAction");check(action,"Import menu missing");
    auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QWidget*>("modelWorkspace"));check(view,"Import View missing");
    const auto command=[&](const char* name,commands::Json args=commands::Json::object()) {
        return run(QString::fromStdString(commands::Json{{"command",name},{"arguments",std::move(args)}}.dump())).data;
    };
    std::filesystem::path input;QString error;bool chosen=false,timed_out=false;
    QTimer chooser;chooser.setInterval(50);
    QObject::connect(&chooser,&QTimer::timeout,[&] {
        if(auto* file=qobject_cast<QFileDialog*>(QApplication::activeModalWidget())) {
            if(!chosen) {
                file->setDirectory(QString::fromStdString(document::path_to_utf8(input.parent_path())));
                file->selectFile(QString::fromStdString(document::path_to_utf8(input.filename())));
                chosen=true;return;
            }
            if(auto* field=file->findChild<QLineEdit*>("fileNameEdit"))field->setText(QString::fromStdString(document::path_to_utf8(input)));
            QMetaObject::invokeMethod(file,"accept",Qt::DirectConnection);
        } else if(auto* message=qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
            error=message->text();message->accept();
        }
    });
    QTimer timeout;timeout.setSingleShot(true);
    QObject::connect(&timeout,&QTimer::timeout,[&] {
        timed_out=true;if(auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget()))dialog->reject();
    });
    const auto open_options=[&] {
        chosen=false;timed_out=false;error.clear();chooser.start();timeout.start(10000);
        action->trigger();timeout.stop();flush();
        check(chosen&&!timed_out&&error.isEmpty(),"Import chooser failed");
        ImportOptionsDialog* options=nullptr;
        for(auto* candidate:window.findChildren<QDialog*>())
            if(auto* dialog=dynamic_cast<ImportOptionsDialog*>(candidate);dialog&&dialog->isVisible())options=dialog;
        check(options,"File/Import did not open its options");
        auto* direct=options->findChild<QCheckBox*>("importDirectComponents");
        check(direct&&direct->isVisible()&&!direct->isChecked(),"Direct insertion is not visible/default off for Assembly");
        return options;
    };
    for(bool use_iges:{false,true}) {
        input=use_iges?iges:step;
        std::optional<kernel::ViewerMesh> wrapped;
        for(bool direct:{false,true}) {
            const auto name=stem+(use_iges?"-iges":"-step")+(direct?"-direct":"-wrapped");
            run(QString::fromStdString("new assembly "+name));flush();
            auto* options=open_options();
            options->findChild<QCheckBox*>("importDirectComponents")->click();
            options->buttons()->button(QDialogButtonBox::Cancel)->click();flush();chooser.stop();
            check(command("component.list").at("total")==0,"Cancelled import inserted components");
            options=open_options();
            if(direct)options->findChild<QCheckBox*>("importDirectComponents")->click();
            options->buttons()->button(QDialogButtonBox::Ok)->click();flush();chooser.stop();
            check(error.isEmpty(),"Accepted import reported an error");
            const auto rows=command("component.list").at("items");
            check(rows.size()==(direct&&!use_iges?2u:1u),"GUI import option did not reach the native insertion path");
            if(!use_iges)for(const auto& row:rows)
                check(row.at("kind")=="assembly"&&row.at("child_count")==2,"GUI import flattened the inner hierarchy");
            check(!view->mesh().triangles.empty(),"GUI import did not present material");
            if(!direct)wrapped=view->mesh();
            else {
                const auto& actual=view->mesh();check(wrapped&&actual.triangles.size()==wrapped->triangles.size(),"Direct GUI import lost material");
                for(std::size_t n=0;n<actual.triangles.size();++n) {
                    const auto& a=actual.vertices[actual.triangles[n]];const auto& b=wrapped->vertices[wrapped->triangles[n]];
                    check(std::hypot(a.x-b.x,a.y-b.y,a.z-b.z)<1e-8,"Direct GUI import changed occurrence transforms");
                }
            }
            command("undo");check(command("component.list").at("total")==0,"GUI import was not one Undo step");
            command("redo");check(command("component.list").at("items")==rows,"GUI import Redo changed occurrence data");
            command("save");command("close");flush();
            check(window.open_document_path(QString::fromStdString(document::path_to_utf8(directory/(name+".asmz")))) ,"Imported Assembly cannot reopen");
            flush();check(command("component.list").at("items")==rows,"Native reopen changed imported occurrence data");
            command("close");flush();
            std::cout<<"Import routing "<<(use_iges?"IGES":"STEP")<<" direct="<<direct<<" Cancel/OK/Undo/Redo/reopen passed\n";
        }
    }
    return 0;
}
