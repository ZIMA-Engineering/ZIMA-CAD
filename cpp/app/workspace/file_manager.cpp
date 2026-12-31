#include "workspace_internal.hpp"
#include <zima/document/precision.hpp>
#include "import_options.hpp"
#include <zima/interchange/neu.hpp>
#include <zima/interchange/external_step.hpp>
#include <QTemporaryDir>
#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>
#include <numbers>
#include <zima/document/physical_properties.hpp>
#include <zima/document/relation_program.hpp>
#include <zima/interchange/interchange.hpp>
#include "../file_manager_tab.hpp"
#include "../../browser/browser.hpp"
#include "../../browser/credentials.hpp"
#include <QWebEngineNewWindowRequest>
#include <QWebEnginePage>
#include "../batch_rename_dialog.hpp"
#include <zima/command_host/host.hpp>
#include "../model_preview_tab.hpp"
#include "tab_import.hpp"
#include "../dxf/editor.hpp"
#include "../figures/figure_tab.hpp"
#include "../dxf/dwg_import.hpp"
#include <QUuid>
#include "../pdf_preview_tab.hpp"
#include "../component_source_file.hpp"

#include <zima/document/file_path.hpp>
#include <zima/document/part_document.hpp>
#include <zima/document/metadata.hpp>
#include <zima/document/catalogue.hpp>
#include <zima/document/engineering_metadata.hpp>
#include "../catalogue_publication.hpp"
#include <zima/document/material_library.hpp>
#include <zima/assembly/assembly_document.hpp>
#include <zima/workspace/document_operations.hpp>
#include <zima/workspace/metadata_operations.hpp>

#include <algorithm>

namespace zima::app {
using workspace_detail::run_background_task;

void AssemblyWorkspaceWindow::manage_materials(const QString& initial_path){
    if(properties_dialog_){properties_dialog_->raise();return;}
    const QString working=QString::fromStdString(document::path_to_utf8(working_directory_));
    auto* dialog=new MaterialDialog(initial_path.isEmpty()?application_settings_.resolved_paths.value("Materials"):initial_path,
        [this,working](const QString& directory,bool parameters){return file_manager_can_write(application_settings_,working,directory,parameters);},
        [this]{for(const auto& [id,page]:file_manager_tabs_)page->refresh_materials();},application_settings_,this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);properties_dialog_=dialog;
    connect(dialog,&QObject::destroyed,this,[this,dialog]{if(properties_dialog_==dialog)properties_dialog_=nullptr;});dialog->show();
}
namespace {
class ImportTargetDialog final : public ui::PropertiesSubWindow {
public:
    using Validate=std::function<QString(const QString&,const QString&)>;
    ImportTargetDialog(const QFileInfo& source,const QString& working,const DocumentNaming& naming,
                       Validate validate,QWidget* parent)
        : PropertiesSubWindow(tr("Import as"),parent),naming_(naming),validate_(std::move(validate)) {
        setObjectName("fileManagerImportTarget");
        setAttribute(Qt::WA_DeleteOnClose);
        setMinimumWidth(420);
        auto* form=new QFormLayout;
        const auto label=[&](const QString& name,const QString& value) {
            auto* field=new QLabel(this);
            field->setTextFormat(Qt::PlainText);
            field->setWordWrap(true);
            field->setText(value);
            form->addRow(name,field);
        };
        label(tr("Soubor"),source.fileName());
        const auto via=interchange::external_step::application(source.suffix());
        if(via=="Blender")label(tr("Formát"),tr("Blender geometry or rigged figure (Part only)"));
        else if(!via.isEmpty())label(tr("Formát"),tr("%1 → STEP (geometry without feature history)").arg(via));
        auto* choices=new QHBoxLayout;
        auto* part=new QRadioButton(tr("Díl"),this);
        part->setIcon(resource_icon("part"));
        assembly_=new QRadioButton(tr("Sestava"),this);
        assembly_->setIcon(resource_icon("assembly"));
        part->setObjectName("importAsPart");
        assembly_->setObjectName("importAsAssembly");
        const auto file=std::filesystem::u8path(source.absoluteFilePath().toStdString());
        const bool assemblyOnly=interchange::format_from_path(file)==interchange::Format::Neu &&
                                interchange::neutral_assembly(file);
        assembly_->setEnabled(source.suffix().compare("glb",Qt::CaseInsensitive)!=0);
        part->setEnabled(!assemblyOnly);
        const bool asAssembly=assemblyOnly || source.suffix().compare("sldasm",Qt::CaseInsensitive)==0;
        part->setChecked(!asAssembly);
        assembly_->setChecked(asAssembly);
        choices->addWidget(part);
        choices->addWidget(assembly_);
        form->addRow(tr("Typ dokumentu"),choices);
        name_=new QLineEdit(naming_.normalize(QString::fromStdString(document::path_to_utf8(interchange::exchange_stem(file)))),this);
        name_->setObjectName("importTargetName");
        form->addRow(tr("Název souboru"),name_);
        label(tr("Pracovní adresář"),QDir::toNativeSeparators(working));
        content_layout()->addLayout(form);
    }
    QString type() const { return assembly_->isChecked()?"assembly":"part"; }
    QString stem() const { return naming_.normalize(name_->text().trimmed()); }
private:
    bool submit() override {
        const auto name=stem();
        if(name.isEmpty()||name=="."||name==".."||name.contains('/')||name.contains('\\')||name.contains(':')) {
            show_submission_error(tr("Zadejte název souboru."));
            return false;
        }
        name_->setText(name);
        const auto error=validate_(type(),name);
        if(error.isEmpty())return true;
        show_submission_error(error);
        name_->selectAll();
        name_->setFocus();
        return false;
    }
    DocumentNaming naming_;
    Validate validate_;
    QRadioButton* assembly_{};
    QLineEdit* name_{};
};

std::filesystem::path native_path(const QString& path){
#ifdef Q_OS_WIN
    return std::filesystem::path(path.toStdWString());
#else
    return std::filesystem::u8path(path.toStdString());
#endif
}
template<class Document> FileManagerNativeParameters parameters_from(const Document& document){
    FileManagerNativeParameters result;
    for(const auto& parameter:document.user_parameter_order)result.order.push_back(QString::fromStdString(parameter));
    for(const auto& [parameter,value]:document.user_parameters){const QString key=QString::fromStdString(parameter);result.values.insert(key,QString::fromStdString(value));if(!result.order.contains(key))result.order.push_back(key);}
    for(const auto& [parameter,labels]:document.user_parameter_labels){QMap<QString,QString> localized;for(const auto& [language,label]:labels)localized.insert(QString::fromStdString(language),QString::fromStdString(label));result.labels.insert(QString::fromStdString(parameter),std::move(localized));}
    for(const auto& [parameter,values]:document.user_parameter_values){QMap<QString,QString> localized;for(const auto& [language,value]:values)localized.insert(QString::fromStdString(language),QString::fromStdString(value));const QString key=QString::fromStdString(parameter);result.localized_values.insert(key,std::move(localized));if(!result.order.contains(key))result.order.push_back(key);}
    return result;
}
// This optional index is disposable. It never supplies geometry or input
// values, and is ignored for edits or a different revision of a native file.
QJsonObject indexed_family_parameters(const QString& path,const QString& indexPath) {
    // Different workspaces may use different configuration roots.
    static QMutex mutex;
    static QHash<QString,QHash<QString,QJsonObject>> loaded;
    const auto index=[&] {
        QMutexLocker lock(&mutex);
        if(loaded.contains(indexPath))return loaded.value(indexPath);
        QHash<QString,QJsonObject> result;
        QFile input(indexPath);
        if(input.open(QIODevice::ReadOnly))while(!input.atEnd()) {
            const auto entry=QJsonDocument::fromJson(input.readLine()).array();
            if(entry.size()==2&&entry.at(0).isString()&&entry.at(1).isObject())
                result.insert(entry.at(0).toString(),entry.at(1).toObject());
        }
        loaded.insert(indexPath,result);
        return result;
    }();
    if(index.isEmpty())return {};
    QFile source(path);
    QCryptographicHash sha(QCryptographicHash::Sha256);
    if(!source.open(QIODevice::ReadOnly)||!sha.addData(&source))return {};
    return index.value(QString::fromLatin1(sha.result().toHex()));
}
void add_catalogue(FileManagerNativeParameters& data,const std::string& id,
        const std::string& family,const std::string& relations,
        const std::map<std::string,std::string>& units,const QString& language,bool assembly,
        const QString& path,const QString& indexPath) {
    if(!family.empty()) {
        const auto table=document::parse_family_table(family);
        QJsonObject indexed;
        std::map<QString,std::pair<std::string,double>> inputDimensions;
        if(!table.instances.empty()&&!relations.empty()) {
            try {
                for(const auto& input:document::catalogue_inputs(relations)) {
                    const auto key=QString::fromStdString(input.name);
                    const auto binding=table.bindings.find(input.default_dimension);
                    if(binding==table.bindings.end()||binding->second.kind!="dimension"||data.values.value(key)!="0")continue;
                    const auto scale=input.angle?(units.contains("Angle")&&units.at("Angle")=="rad"?180./std::numbers::pi:1.):
                        document::length_unit_mm(units.contains("Length")?units.at("Length"):"mm");
                    inputDimensions.emplace(key,std::make_pair(input.default_dimension,scale));
                }
                for(const auto& [key,expression]:document::RelationProgram(relations).target_expressions())
                    data.calculated_parameters.push_back(QString::fromStdString(key));
                if(!assembly&&!data.unsaved&&!data.calculated_parameters.isEmpty())
                    indexed=indexed_family_parameters(path,indexPath);
            } catch(const document::RelationError&) {data.unresolved_relations=true;}
        }
        for(const auto& row:table.instances) {
            FileManagerVariant entry{QString::fromStdString(row.id),QString::fromStdString(row.name),
                QString::fromStdString(row.display_name(language.toStdString()))};
            if(relations.find("input")!=std::string::npos)entry.dimensions=row.values;
            const auto values=indexed.value(entry.id).toObject();
            for(const auto& key:data.calculated_parameters)
                if(values.value(key).isString())entry.parameters.insert(key,values.value(key).toString());
            for(const auto& [key,source]:inputDimensions) {
                const auto& [dimension,scale]=source;
                if(!row.values.contains(dimension))continue;
                auto value=QString::fromStdString(row.values.at(dimension));
                if(scale!=1.) {
                    bool ok=false;
                    const double number=value.toDouble(&ok);
                    if(!ok)continue;
                    value=QString::number(number/scale,'g',17);
                }
                entry.parameters.insert(key,value);
            }
            data.variants.push_back(std::move(entry));
        }
    }
    if(!assembly&&data.variants.isEmpty()&&relations.empty())return;
    data.document=QString::fromStdString(id);
    data.relations=QString::fromStdString(relations);
    if(units.contains("Length"))data.length_unit=QString::fromStdString(units.at("Length"));
    if(units.contains("Angle"))data.angle_unit=QString::fromStdString(units.at("Angle"));
}
void set_parameter_value(document::UserParameterData& data,const QString& parameter,const QString& value,const QString& language){
    const std::string name=parameter.toStdString();auto& values=data.values[name];
    const bool localized=std::ranges::any_of(values,[](const auto& entry){return !entry.first.empty();});
    values[localized?language.toStdString():std::string{}]=value.toStdString();
    if(std::ranges::find(data.order,name)==data.order.end())data.order.push_back(name);
    document::normalize_user_parameters(data);
}
template<class Document> void set_parameter(Document& doc,const QString& parameter,const QString& value,const QString& language){
    document::UserParameterData data{doc.user_parameters,doc.user_parameter_order,doc.user_parameter_labels,doc.user_parameter_values};set_parameter_value(data,parameter,value,language);
    doc.user_parameters=std::move(data.flat);doc.user_parameter_order=std::move(data.order);doc.user_parameter_labels=std::move(data.labels);doc.user_parameter_values=std::move(data.values);
}
}

static FileManagerNativeParameters disk_parameters(const QString& path,const QString& indexPath,const QString& language){
    try{
        const auto requested=std::filesystem::absolute(native_path(path)).lexically_normal();
        const auto suffix=QFileInfo(path).suffix().toLower();
        FileManagerNativeParameters result;
        if(suffix=="matz") {
            const auto material=document::load_material_library(requested);
            for(const auto& [property,value]:material.properties) {
                const auto key=QString::fromStdString(property);
                if(property=="MATERIAL_NAME")result.order.prepend(key);else result.order.push_back(key);
                result.values.insert(key,QString::fromStdString(value));
                const auto descriptions=material.descriptions.find(property);
                const auto unit=material.units.find(property);
                if(unit!=material.units.end())result.units.insert(key,QString::fromStdString(unit->second));
                for(const auto* language:{"cs","en","de","fr","ru","pl","it","es","pt","zh","ja","ar","fa","he","tr","hi"}) {
                    std::string label=property;
                    if(descriptions!=material.descriptions.end()) {
                        auto found=descriptions->second.find(language);
                        if(found==descriptions->second.end())found=descriptions->second.find("");
                        if(found!=descriptions->second.end()&&!found->second.empty())label=found->second;
                    }
                    result.labels[key].insert(language,QString::fromStdString(label));
                }
            }
            return result;
        }
        if(QStringList{"toolz","prtz","asmz","frmz","tblz","symz"}.contains(suffix)){
            document::CatalogueMetadata options;
            const auto data=suffix=="prtz"||suffix=="asmz"
                ?document::read_catalogue_parameters(requested,options)
                :document::read_native_user_parameters(requested);
            struct ParameterInspection {
                const decltype(data.flat)& user_parameters;
                const decltype(data.order)& user_parameter_order;
                const decltype(data.labels)& user_parameter_labels;
                const decltype(data.values)& user_parameter_values;
            };
            result=parameters_from(ParameterInspection{data.flat,data.order,data.labels,data.values});
            result.decimals=options.decimals;
            if(!options.document_id.empty())add_catalogue(result,options.document_id,options.family_table,
                options.relations,options.units,language,suffix=="asmz",path,indexPath);
        }
        return result;
    }catch(const std::exception& error){
        FileManagerNativeParameters result;
        result.error=QString::fromUtf8(error.what());
        return result;
    }
}

FileManagerTab* AssemblyWorkspaceWindow::open_file_manager(const QString& initial_path) {
    if(properties_dialog_||!active_sketch_id_.empty()) {
        state_->setText(tr("Nejprve dokončete nebo zrušte otevřené vlastnosti."));return nullptr;
    }
    ui::OperationActivity::Scope loading(operation_activity_,tr("Pracuji…"),nullptr,
        ui::OperationActivity::Presentation::Immediate);
    const auto id=QStringLiteral("files:%1").arg(++file_manager_tab_sequence_,8,10,QLatin1Char('0'));
    const QString working=QString::fromStdString(document::path_to_utf8(working_directory_));
    // The first Files tab belongs to this launch's project, even when a
    // shell-opened document postponed its creation. Later tabs resume browsing.
    const auto& folder=file_manager_tab_sequence_==1&&initial_path.isEmpty()?working:initial_path;
    auto* page=new FileManagerTab(application_settings_,working,folder,file_manager_stack_,
        FileManagerTab::Purpose::Browse,[this](QWebEnginePage* web,QLineEdit* overview,QLineEdit* files){
            connect(browser_runtime_,&browser::Runtime::closing_profile,web,[web]{delete web;});
            connect(web,&QWebEnginePage::newWindowRequested,web,[this,web](QWebEngineNewWindowRequest& request) {
                if(!request.isUserInitiated()||!browser::Bookmarks::allowed_url(web->url()))return;
                const auto url=request.requestedUrl();
                if(!url.isEmpty()&&url!=QUrl("about:blank")&&!browser::Bookmarks::allowed_url(url))return;
                if(auto* tab=browser_runtime_->new_page())request.openIn(tab);
            });
            auto* logins=browser_runtime_->credentials();
            logins->attach(web);
            for(auto* address:{overview,files})if(address)logins->watch_address(web,address);
        },[this] {
            ensure_browser_runtime();
            return browser_runtime_->profile();
        });
    active_preview_=nullptr;active_render_page_=nullptr;
    active_browser_=nullptr;if(browser_stack_)browser_stack_->hide();
    file_manager_tabs_[id]=page;file_manager_stack_->addWidget(page);active_file_manager_=page;
    page->preview_file_requested=[this](const QString& path){open_model_preview(path);};
    page->open_file_requested=[this,page](const QString& path) {
        const auto format=interchange::format_from_path(native_path(path));
        if(!path.endsWith(".glb",Qt::CaseInsensitive)&&
           interchange::external_step::application(QFileInfo(path).suffix()).isEmpty()&&
           format!=interchange::Format::Step&&format!=interchange::Format::Iges&&
           format!=interchange::Format::SolidWorks&&format!=interchange::Format::Neu&&format!=interchange::Format::FreeCad&&format!=interchange::Format::Stl) {
            static_cast<void>(open_document_path(path,true));
            return;
        }
        if(properties_dialog_){properties_dialog_->raise();return;}
        if(active_file_manager_!=page||!active_sketch_id_.empty()||section_dialog_)return;
        const auto working=working_directory_;
        auto* target=new ImportTargetDialog(QFileInfo(path),QString::fromStdString(document::path_to_utf8(working)),
            application_settings_.document_naming,[this,working](const QString& type,const QString& stem) {
                const auto name=stem+(type=="assembly"?".asmz":".prtz");
                const auto file=working/native_path(name);
                if(QFileInfo::exists(QString::fromStdString(document::path_to_utf8(file)))||workspace_.document_id_for_path(file))
                    return tr("Soubor %1 již existuje nebo je otevřený.").arg(name);
                return QString{};
            },this);
        properties_dialog_=target;
        connect(target,&QDialog::finished,this,[this,target] {
            if(properties_dialog_==target)properties_dialog_=nullptr;
        });
        connect(target,&QDialog::accepted,this,[this,target,path,format,working,source=QPointer<QWidget>(page)] {
            const auto type=target->type(),name=target->stem();
            const auto ready=[this,working,source] {
                return source&&active_file_manager_==source&&working_directory_==working&&
                    !properties_dialog_&&active_sketch_id_.empty()&&!section_dialog_;
            };
            const auto start=[this,path,type,name,ready](std::optional<double> mesh,bool direct,bool invalid,bool recover) {
                if(!ready()) {
                    QMessageBox::warning(this,tr("Import nelze provést"),tr("Cílový dokument se během nastavení importu změnil."));
                    return;
                }
                if(!QFileInfo(path).isFile()){
                    QMessageBox::warning(this,tr("Import nelze provést"),tr("Soubor neexistuje."));
                    return;
                }
                QString transfer=path;
                std::shared_ptr<QTemporaryDir> staging;
                const auto suffix=QFileInfo(path).suffix();
                const auto via=interchange::external_step::application(suffix);
                if(!via.isEmpty()){
                    const auto program=interchange::external_step::executable(suffix);
                    if(program.isEmpty()){
                        QMessageBox::warning(this,tr("Import nelze provést"),
                            tr("The %1 command-line converter is not installed or configured.").arg(via));
                        return;
                    }
                    // Both import prompts have been accepted. Keep the isolated STEP
                    // alive until the background reader has frozen its geometry.
                    staging=std::make_shared<QTemporaryDir>();
                    begin_status_operation(tr("Importuji %1…").arg(QFileInfo(path).fileName()));
                    transfer=run_background_task([&]{
                        return interchange::external_step::convert(program,path,*staging);
                    });
                    if(transfer.isEmpty()){
                        finish_status_operation(tr("Import selhal"),false);
                        QMessageBox::warning(this,tr("Import selhal"),
                            via=="Blender"?tr("Blender could not convert this scene."):tr("%1 could not export this design to STEP.").arg(via));
                        return;
                    }
                    const bool rig=transfer.endsWith(".glb",Qt::CaseInsensitive);
                    finish_status_operation(via+(rig?QStringLiteral(" → GLB"):QStringLiteral(" → STEP")));
                    if(rig && type!="part"){
                        QMessageBox::warning(this,tr("Import nelze provést"),tr("Import the rigged figure into a Part first."));
                        return;
                    }
                    if(!ready())return;
                }
                const auto error=create_document(type,name);
                if(!error.isEmpty()){QMessageBox::warning(this,tr("Import nelze provést"),error);return;}
                import_selected_file(transfer,mesh,direct,invalid,recover,via.isEmpty()?QString{}:path);
                tab_import::retain_input(this,QString::fromStdString(workspace_.displayed_document_id()),staging);
            };
            QTimer::singleShot(0,this,[this,path,type,format,ready,start] {
                if(!ready())return;
                if(format==interchange::Format::Stl||path.endsWith(".glb",Qt::CaseInsensitive))start({},false,false,false);
                else workspace_detail::show_import_options(this,properties_dialog_,application_settings_,path,type=="assembly",start);
            });
        });
        target->show();
    };
    page->restore_target_open=[this](const QString& path){
        return workspace_.document_id_for_path(native_path(path)).has_value();
    };
    page->batch_file_rename_requested=[this](const QStringList& paths){
        if(paths.size()<2 || !native_file_operation_ready())return;
        const auto working=QString::fromStdString(document::path_to_utf8(working_directory_));
        auto* dialog=new BatchRenameDialog(paths,workspace_,application_settings_,working,
            [this]{return native_file_operation_ready(rename_document_dialog_);},
            [this](const workspace::FileRenameResult& result){
                const auto kind=result.ok()?command_host::ChangeKind::Rename:command_host::ChangeKind::Files;
                apply_console_change({kind,workspace_.active_document_id()});
                for(const auto& [key,manager]:file_manager_tabs_)manager->refresh_contents();
            },this);
        rename_document_dialog_=dialog;
        connect(dialog,&QObject::destroyed,this,[this,dialog]{
            if(rename_document_dialog_==dialog)rename_document_dialog_=nullptr;
        });
        dialog->show();
    };
    page->native_file_rename_requested=[this,id](const QString& path){
        if(!native_file_operation_ready()||
            !file_manager_can_write(application_settings_,QString::fromStdString(document::path_to_utf8(working_directory_)),QFileInfo(path).absolutePath()))return;
        auto document_id=workspace_.document_id_for_path(native_path(path));
        if(!document_id){
            if(!open_document_path(path))return;
            document_id=workspace_.document_id_for_path(native_path(path));
        }
        if(!document_id)return;
        for(int index=0;index<tabs_->count();++index)if(tabs_->tabData(index)==id){tabs_->setCurrentIndex(index);break;}
        rename_document_file(*document_id);
        if(rename_document_dialog_)connect(rename_document_dialog_,&QObject::destroyed,this,[this]{
            for(const auto& [key,manager]:file_manager_tabs_)manager->refresh_contents();
        });
    };
    page->new_tab_requested=[this](const QString& path){open_file_manager(path);};
    page->component_menu_requested=[this](QMenu* menu,const QString& file,const FileManagerChoice& choice) {
        if(properties_dialog_||!active_sketch_id_.empty())return;
        struct Target {QString label;std::string root,path;};
        std::vector<Target> targets;
        const auto displayed=workspace_.displayed_document_id();
        const auto active_path=workspace_.active_occurrence_path();
        if(!active_path.empty()&&workspace_.open_assembly(workspace_.active_document_id())) {
            QStringList names;
            auto owner_id=displayed;
            if(const auto* root=workspace_.open_assembly(owner_id))names<<QString::fromStdString(root->session.document().name);
            for(const auto& occurrence:assembly::InstancePath::decode(active_path).occurrence_ids) {
                const auto* owner=workspace_.open_assembly(owner_id);if(!owner)break;
                const auto& components=owner->session.document().components;
                const auto item=std::ranges::find(components,occurrence,&assembly::PartOccurrence::occurrence_id);
                if(item==components.end())break;
                names<<QString::fromStdString(item->name);owner_id=item->source_document_id;
            }
            targets.push_back({names.join(" / "),displayed,active_path});
        }
        std::vector<Target> roots;
        for(int i=0;i<tabs_->count();++i) {
            const auto id=tabs_->tabData(i).toString().toStdString();
            if(workspace_.open_assembly(id))roots.push_back({tabs_->tabText(i),id,{}});
        }
        std::stable_sort(roots.begin(),roots.end(),[&](const auto& a,const auto& b){
            return a.root==displayed&&b.root!=displayed;
        });
        targets.insert(targets.end(),roots.begin(),roots.end());
        if(targets.empty())return;
        auto* insert=menu->addMenu(resource_icon("assembly"),tr("Insert into Assembly"));
        insert->setObjectName("fileManagerInsertAssemblyMenu");
        for(const auto& target:targets) {
            auto* action=insert->addAction(resource_icon("assembly"),target.label);
            action->setObjectName("fileManagerInsertAssemblyTarget");
            action->setData(QString::fromStdString(target.root));
            if(const auto* owner=workspace_.open_assembly(target.root))
                action->setToolTip(QString::fromStdString(document::path_to_utf8(owner->path)));
            connect(action,&QAction::triggered,this,[this,target,file,choice] {
                if(properties_dialog_||!active_sketch_id_.empty())return;
                int tab=-1;
                for(int i=0;i<tabs_->count();++i)if(tabs_->tabData(i).toString().toStdString()==target.root){tab=i;break;}
                if(tab<0)return;
                tabs_->setCurrentIndex(tab);
                if(workspace_.displayed_document_id()!=target.root)return;
                if(!target.path.empty()&&!activate_occurrence_for_test(target.path))return;
                if(!workspace_.open_assembly(workspace_.active_document_id()))return;
                try {insert_component_path(native_path(file),{},choice.row.isEmpty()&&choice.inputs.isEmpty()?nullptr:&choice);}
                catch(const std::exception& error){report_operation_error(tr("Vložení selhalo"),QString::fromUtf8(error.what()));}
            });
        }
    };
    page->working_directory_requested=[this](const QString& path){
        const auto target=std::filesystem::u8path(path.toStdString());
        if(!std::filesystem::is_directory(target)){report_operation_error(tr("Neplatný adresář"),tr("Vybraná cesta není existující adresář."));return;}
        change_working_directory(target,true);
        state_->setText(tr("Pracovní adresář: %1").arg(QDir::toNativeSeparators(path)));
    };
    page->settings_requested=[this]{
        show_global_settings();
        if(auto* dialog=dynamic_cast<GlobalSettingsDialog*>(global_settings_dialog_))dialog->show_file_manager();
    };
    page->catalogue_requested=[this,page](const QString& path,const FileManagerChoice& choice,bool copy) {
        if(active_file_manager_!=page||properties_dialog_||!active_sketch_id_.empty()||section_dialog_)return;
        if(!copy&&choice.inputs.isEmpty()) {
            if(choice.row.isEmpty())static_cast<void>(open_document_path(path,true));
            else static_cast<void>(open_document_path(path,true,std::pair{choice.document.toStdString(),choice.row.toStdString()}));
            return;
        }
        // A configured model is a project copy, including all of its component
        // files. Keep staging on the same volume so publication is one rename.
        const auto working=QString::fromStdU16String(working_directory_.u16string());
        const auto canWrite=[&]{
            return file_manager_can_write(application_settings_,working,working)&&
                working_directory_==native_path(working);
        };
        if(!canWrite()) {
            report_operation_error(tr("Uložení kopie se nezdařilo"),tr("The destination is read-only or protected."));
            return;
        }
        const QFileInfo original(path);
        const auto suffix=original.suffix().toLower();
        const bool assembly=suffix=="asmz";
        auto stem=original.completeBaseName();
        if(!choice.row.isEmpty()) {
            if(stem.endsWith("-generated",Qt::CaseInsensitive))stem.chop(10);
            if(choice.row_name.startsWith(stem,Qt::CaseInsensitive))stem=choice.row_name;
            else stem+="-"+choice.row_name;
        }
        workspace::CatalogueSelection selection{choice.document.toStdString(),choice.row.toStdString(),{}};
        for(auto it=choice.inputs.cbegin();it!=choice.inputs.cend();++it) {
            selection.inputs[it.key().toStdString()]=it.value().toStdString();
            stem+="-"+it.key()+"-"+it.value();
        }
        stem=application_settings_.document_naming.normalize(stem);
        stem.replace(QRegularExpression(QStringLiteral(R"([^\p{L}\p{N}_.+-])"),
            QRegularExpression::UseUnicodePropertiesOption),"_");
        if(stem.isEmpty()||stem=="."||stem=="..")stem="model";
        QString destination,file;
        for(int i=1;;++i) {
            const QString name=i==1?stem:stem+"-"+QString::number(i);
            file=name+"."+suffix;
            destination=QDir(working).filePath(assembly?name:file);
            if(!QFileInfo::exists(destination)&&!QFileInfo(destination).isSymLink())break;
        }
        const auto finalPath=assembly?QDir(destination).filePath(file):destination;
        begin_status_operation(tr("Pracuji…"));
        try {
            publish_catalogue_copy(workspace_,native_path(path),selection,working,destination,file,assembly,canWrite);
            finish_status_operation(QDir::toNativeSeparators(finalPath),true);
            for(const auto& [key,manager]:file_manager_tabs_)manager->refresh_contents();
            if(!copy)static_cast<void>(open_document_path(finalPath));
        } catch(const std::exception& error) {
            finish_status_operation(tr("Uložení kopie se nezdařilo"),false);
            report_operation_error(tr("Uložení kopie se nezdařilo"),QObject::tr(error.what()));
        }
    };
    page->native_parameters_requested=[this](const QString& path){return file_manager_native_parameters(path);};
    page->saved_parameters_requested=[this](QStringList paths){
        const auto indexPath=QFileInfo(application_settings_.base_config_path).dir().filePath("file-manager/family-parameters.jsonl");
        return ui::run_background_task([paths=std::move(paths),indexPath,language=application_settings_.language]{
            QMap<QString,FileManagerNativeParameters> result;
            for(const auto& path:paths)result.insert(path,disk_parameters(path,indexPath,language));
            return result;
        });
    };
    page->native_parameters_revision_requested=[this](const QString& path){
        const auto requested=std::filesystem::absolute(native_path(path)).lexically_normal();
        for(const auto& state:workspace_.documents()){
            const auto revision=std::visit([&](const auto& open)->QString{
                if constexpr(requires{open.session;})if(!open.path.empty()&&std::filesystem::absolute(open.path).lexically_normal()==requested)
                    return QString::fromStdString(open.session.document().document_id)+QLatin1Char(':')+QString::number(open.session.revision())+QLatin1Char(':')+QString::number(open.session.is_dirty());
                return {};
            },state);if(!revision.isEmpty())return revision;
        }return QString{};
    };
    page->native_parameter_edit_requested=[this](const QString& path,const QString& parameter,const QString& value){return edit_file_manager_native_parameter(path,parameter,value);};
    page->title_changed=[this,id,page](const QString& title){
        for(int index=0;index<tabs_->count();++index)if(tabs_->tabData(index)==id){page->update_document_tab(tabs_,index);break;}
        if(active_file_manager_==page)setWindowTitle(QStringLiteral("ZIMA-CAD — %1 — %2").arg(instance_->label(),title));
    };
    page->refresh_contents();
    refresh_tabs();file_manager_stack_->setCurrentWidget(page);update_document_area_visibility();
    return page;
}

void AssemblyWorkspaceWindow::select_file_manager(const QString& id) {
    const auto found=file_manager_tabs_.find(id);if(found==file_manager_tabs_.end())return;
    if(properties_dialog_||!active_sketch_id_.empty()){refresh_tabs();return;}
    active_preview_=nullptr;active_render_page_=nullptr;
    active_browser_=nullptr;active_file_manager_=found->second;
    if(browser_stack_)browser_stack_->hide();
    file_manager_stack_->setCurrentWidget(found->second);update_document_area_visibility();
    setWindowTitle(QStringLiteral("ZIMA-CAD — %1 — %2").arg(instance_->label(),found->second->tab_title()));
}

bool AssemblyWorkspaceWindow::close_file_manager(int index) {
    if(index<0||index>=tabs_->count())return false;
    const auto id=tabs_->tabData(index).toString();const auto found=file_manager_tabs_.find(id);
    if(found==file_manager_tabs_.end())return false;
    const bool active=active_file_manager_==found->second;auto* page=found->second;
    file_manager_tabs_.erase(found);file_manager_stack_->removeWidget(page);delete page;
    if(active){active_file_manager_=nullptr;if(!file_manager_tabs_.empty()){
        active_file_manager_=file_manager_tabs_.begin()->second;file_manager_stack_->setCurrentWidget(active_file_manager_);
    }}
    refresh_tabs();if(active&&!active_file_manager_)refresh_scene();else update_document_area_visibility();return true;
}

void AssemblyWorkspaceWindow::reload_file_managers() {
    for(const auto& [id,page]:file_manager_tabs_)page->reload_settings(application_settings_);
}

bool AssemblyWorkspaceWindow::open_dxf_tab(const QString& path,bool create){
    if(!active_sketch_id_.empty()||(!create&&properties_dialog_))return false;
    const auto key=[](const QString& file){
        QFileInfo info(file);return info.exists()?info.canonicalFilePath():info.absoluteFilePath();
    };
    const bool dwg=!create&&path.endsWith(".dwg",Qt::CaseInsensitive);
    const auto source=key(path);
    QSet<QString> openTargets;
    for(const auto& [id,page]:preview_tabs_)if(auto* other=dynamic_cast<DxfEditor*>(page)){
        const auto target=key(other->file());
        if(dwg)openTargets.insert(target.toCaseFolded());
        if((dwg?other->dwgSource():target)==source){
            if(create)return false;
            select_model_preview(id);refresh_tabs();return true;
        }
    }
    auto editor=std::make_unique<DxfEditor>(application_settings_,preview_stack_);
    if(dwg){
        const auto converter=dxf::dwgConverter();
        if(converter.isEmpty()){
            report_operation_error(tr("Open DXF"),tr("Install GNU LibreDWG or set ZIMA_DWG2DXF to the absolute path of dwg2dxf."));
            return false;
        }
        begin_status_operation(tr("Converting DWG to DXF…"));
        const auto data=run_background_task([converter,source]{return dxf::convertDwg(converter,source);});
        const QFileInfo original(path);
        const auto base=original.absoluteDir().filePath(original.completeBaseName());
        QString target=base+".dxf";
        for(int i=1;QFileInfo::exists(target)||QFileInfo(target).isSymLink()||
            openTargets.contains(key(target).toCaseFolded());++i)
            target=base+"-"+QString::number(i)+".dxf";
        const bool ok=!data.isEmpty()&&editor->loadConvertedDwg(source,target,data);
        const auto status=ok?tr("Open DXF"):tr("Could not convert this DWG to an editable DXF.");
        finish_status_operation(status,ok);
        if(!ok){report_operation_error(tr("Open DXF"),status);return false;}
    }else if(!editor->load(path,create)){
        if(!create)report_operation_error(tr("Open DXF"),tr("Cannot edit this DXF. Check the file or open the read-only preview."));
        return false;
    }
    auto* page=editor.release();
    const auto id="preview:dxf:"+QUuid::createUuid().toString();
    page->workingDirectory=[this]{return QString::fromStdString(document::path_to_utf8(working_directory_));};
    page->allowed=[this,key,page](const QString& target){
        for(const auto& [id,widget]:preview_tabs_)if(auto* other=dynamic_cast<DxfEditor*>(widget))
            if(page!=other&&key(other->file())==key(target))return false;
        return file_manager_can_write(application_settings_,QString::fromStdString(document::path_to_utf8(working_directory_)),
            QFileInfo(target).absolutePath());
    };
    page->changed=[this,page,id]{
        if(!preview_tabs_.contains(id))return;
        if(active_preview_==page){
            undo_action_->setEnabled(page->canUndo());redo_action_->setEnabled(page->canRedo());
        }
        for(int i=0;i<tabs_->count();++i)if(tabs_->tabData(i).toString()==id){
            auto* slot=tabs_->tabButton(i,QTabBar::RightSide);
            if(slot)if(auto* marker=slot->findChild<QLabel*>("documentTabDirtyMarker"))
                marker->setText(page->dirty()?"*":"");
            auto title=QFileInfo(page->file()).fileName();
            if(tabs_->tabText(i)!=title)refresh_tabs();
            break;
        }
    };
    remember_document_camera();
    preview_tabs_[id]=page;preview_stack_->addWidget(page);
    active_preview_=page;active_browser_=nullptr;active_file_manager_=nullptr;active_render_page_=nullptr;
    preview_stack_->setCurrentWidget(page);refresh_tabs();page->setFocus();
    return true;
}
bool AssemblyWorkspaceWindow::open_model_preview(const QString& path){
    if(properties_dialog_||!active_sketch_id_.empty()){state_->setText(tr("Nejprve dokončete nebo zrušte otevřené vlastnosti."));return false;}
    const QString canonical=QFileInfo(path).canonicalFilePath();if(canonical.isEmpty())return false;
    const QString id="preview:"+canonical;auto found=preview_tabs_.find(id);if(found!=preview_tabs_.end()){select_model_preview(id);refresh_tabs();return true;}
    const bool async=QStringList{"step","stp","iges","igs"}.contains(QFileInfo(canonical).suffix().toLower());
    if(!async)begin_status_operation(tr("Načítám náhled: %1").arg(QFileInfo(path).fileName()));
    std::unique_ptr<QWidget> pending;
    try{
        if(canonical.endsWith(".glb",Qt::CaseInsensitive)){
            auto model=run_background_task([canonical]{return FigureTab::Model::read(canonical);});
            auto tab=std::make_unique<FigureTab>(std::move(model),canonical,preview_stack_);
            tab->workingDirectory=[this]{return QString::fromStdString(document::path_to_utf8(working_directory_));};
            tab->allowed=[this](const QString& name){
                return file_manager_can_write(application_settings_,QString::fromStdString(document::path_to_utf8(working_directory_)),
                    QFileInfo(name).absolutePath());
            };
            tab->changed=[this,id,figure=tab.get()]{
                if(!preview_tabs_.contains(id))return;
                if(active_preview_==figure){
                    undo_action_->setEnabled(figure->canUndo());redo_action_->setEnabled(figure->canRedo());
                }
                for(int i=0;i<tabs_->count();++i)if(tabs_->tabData(i).toString()==id){
                    auto* slot=tabs_->tabButton(i,QTabBar::RightSide);
                    if(slot)if(auto* marker=slot->findChild<QLabel*>("documentTabDirtyMarker"))
                        marker->setText(figure->dirty()?"*":"");
                    break;
                }
            };
            pending=std::move(tab);
        }
        else if(QFileInfo(path).suffix().compare("pdf",Qt::CaseInsensitive)==0)pending=std::make_unique<PdfPreviewTab>(canonical,preview_stack_);
        else if(QFileInfo(path).suffix().compare("dxf",Qt::CaseInsensitive)==0){auto page=std::make_unique<ModelPreviewTab>(canonical,preview_stack_);page->load_dxf();pending=std::move(page);}
        else{
            auto tab=std::make_unique<ModelPreviewTab>(canonical,preview_stack_);
            auto* page=tab.get();
            auto* details=page->findChild<QLabel*>("previewDetails");
            details->setText(tr("Načítám náhled: %1").arg(QFileInfo(path).fileName()));
            auto result=std::make_shared<StepPreviewData>();
            std::stop_source stop;
            auto task=std::make_shared<std::future<void>>(tab_import::submit([canonical,result]{
                *result=load_step_preview(canonical);
            },stop.get_token()));
            auto* poll=new QTimer(page);
            connect(page,&QObject::destroyed,[stop]() mutable {stop.request_stop();});
            connect(poll,&QTimer::timeout,page,[this,page,details,result,task,poll]{
                if(task->wait_for(std::chrono::milliseconds(0))!=std::future_status::ready)return;
                poll->stop();poll->deleteLater();
                try{task->get();page->set_step(std::move(*result));}
                catch(const std::exception& error){details->setText(tr("Načtení náhledu selhalo")+" — "+tr(error.what()));}
            });
            poll->start(35);
            pending=std::move(tab);
        }
        auto* page=pending.release();preview_tabs_[id]=page;preview_stack_->addWidget(page);active_preview_=page;active_browser_=nullptr;active_file_manager_=nullptr;active_render_page_=nullptr;
        preview_stack_->setCurrentWidget(page);refresh_tabs();update_document_area_visibility();if(!async)finish_status_operation(tr("Náhled načten."));return true;
    }catch(const std::exception& error){finish_status_operation(tr("Načtení náhledu selhalo"),false);report_operation_error(tr("Načtení náhledu selhalo"),QObject::tr(error.what()));}
    return false;
}
void AssemblyWorkspaceWindow::select_model_preview(const QString& id){
    const auto found=preview_tabs_.find(id);if(found==preview_tabs_.end())return;
    if(properties_dialog_||!active_sketch_id_.empty()){refresh_tabs();return;}
    active_browser_=nullptr;active_file_manager_=nullptr;active_preview_=found->second;active_render_page_=nullptr;preview_stack_->setCurrentWidget(found->second);update_document_area_visibility();
}
bool AssemblyWorkspaceWindow::close_model_preview(int index){
    if(index<0||index>=tabs_->count())return false;const QString id=tabs_->tabData(index).toString();const auto found=preview_tabs_.find(id);if(found==preview_tabs_.end())return false;
    if(auto* dxf=dynamic_cast<DxfEditor*>(found->second);dxf&&!dxf->confirmClose())return true;
    if(auto* figure=dynamic_cast<FigureTab*>(found->second);figure&&!figure->confirmClose())return true;
    const auto origin=found->second->property("pdfBrowserOrigin").toString();
    const bool active=active_preview_==found->second;auto* page=found->second;preview_tabs_.erase(found);preview_stack_->removeWidget(page);delete page;
    if(active&&browser_tabs_.contains(origin)){select_browser(origin);refresh_tabs();return true;}
    if(active){active_preview_=nullptr;if(!preview_tabs_.empty()){active_preview_=preview_tabs_.begin()->second;preview_stack_->setCurrentWidget(active_preview_);}}
    refresh_tabs();if(active&&!active_preview_){preserve_view_on_refresh_=true;refresh_scene();}else update_document_area_visibility();return true;
}

FileManagerNativeParameters AssemblyWorkspaceWindow::file_manager_native_parameters(const QString& path)const{
    FileManagerNativeParameters result;const auto requested=std::filesystem::absolute(native_path(path)).lexically_normal();
    const auto indexPath=QFileInfo(application_settings_.base_config_path).dir().filePath("file-manager/family-parameters.jsonl");
    try{
        for(const auto& state:workspace_.documents()){
            const auto found=std::visit([&](const auto& value)->std::optional<FileManagerNativeParameters>{
                if(value.path.empty()||std::filesystem::absolute(value.path).lexically_normal()!=requested)return std::nullopt;
                if constexpr(requires{value.session;}) {
                    const auto& doc=value.session.document();
                    if(!doc.family.parent_id.empty())return std::nullopt;
                    auto data=parameters_from(doc);
                    data.unsaved=value.session.is_dirty();
                    if constexpr(requires{doc.document_precision;})
                        data.decimals=static_cast<int>(document::precision_value(doc.document_precision,"decimal_places",3));
                    if constexpr(requires{doc.family_table;doc.relations;doc.document_units;}) {
                        const auto suffix=QFileInfo(path).suffix().toLower();
                        if(suffix=="prtz"||suffix=="asmz")add_catalogue(data,doc.document_id,
                            doc.family_table,doc.relations,doc.document_units,application_settings_.language,suffix=="asmz",path,indexPath);
                    }
                    return data;
                }
                else return std::nullopt;
            },state);if(found)return *found;
        }
        return ui::run_background_task([path,indexPath,language=application_settings_.language]{
            return disk_parameters(path,indexPath,language);
        });
    }catch(const std::exception& error){result.error=QString::fromUtf8(error.what());}
    return result;
}

QString AssemblyWorkspaceWindow::edit_file_manager_native_parameter(const QString& path,const QString& parameter,const QString& value){
    const auto requested=std::filesystem::absolute(native_path(path)).lexically_normal();
    try{
        for(const auto& state:workspace_.documents()){
            const auto id=std::visit([&](const auto& open)->std::string{
                if(open.path.empty()||std::filesystem::absolute(open.path).lexically_normal()!=requested)return {};
                if constexpr(requires{open.session;})return open.session.document().document_id;else return {};
            },state);if(id.empty())continue;
            auto data=workspace::user_parameters(workspace_,id);set_parameter_value(data,parameter,value,application_settings_.language);
            if(!workspace::set_user_parameters(workspace_,id,std::move(data)))return tr("Dokument již není aktivní.");
            const auto saved=workspace::prepare_document_save(workspace_,id,requested).write();
            if(!workspace::complete_document_save(workspace_,saved))return tr("Dokument se během ukládání změnil. Zkuste úpravu znovu.");
            refresh_tabs();return {};
        }
        const QString suffix=QFileInfo(path).suffix().toLower();
        if(suffix=="matz") {
            auto material=document::load_material_library(requested);
            const auto property=material.properties.find(parameter.toStdString());
            if(property==material.properties.end())return tr("Tento typ souboru nemá upravitelné nativní parametry.");
            const auto next=value.toStdString();
            if(property->second==next)return {};
            property->second=next;
            const auto content=document::serialize_material_library(material);
            QSaveFile file(path);file.setDirectWriteFallback(false);
            if(!file.open(QIODevice::WriteOnly)||file.write(content.data(),static_cast<qint64>(content.size()))!=static_cast<qint64>(content.size())||!file.commit())return file.errorString();
            return {};
        }
        if(QStringList{"toolz","prtz","frmz","tblz","symz"}.contains(suffix)){std::vector<kernel::BodyResult> calculated;auto document=document::PartDocument::load(requested,&calculated);set_parameter(document,parameter,value,application_settings_.language);document.save(requested,calculated);return {};}
        if(suffix=="asmz"){auto document=assembly::AssemblyDocument::load(requested,{},false);set_parameter(document,parameter,value,application_settings_.language);document.save(requested);return {};}
        return tr("Tento typ souboru nemá upravitelné nativní parametry.");
    }catch(const std::exception& error){
        if(QFileInfo(path).suffix().compare("matz",Qt::CaseInsensitive)==0)return QObject::tr(error.what());
        return QString::fromUtf8(error.what());
    }
}

} // namespace zima::app
