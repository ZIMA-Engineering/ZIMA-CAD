#pragma once
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <vector>

inline void verify_portable_factory_sources() {
    QTemporaryDir temporary;require(temporary.isValid(),"Factory source fixture unavailable");
    const auto root=native_test_path(temporary.path())+QString::fromUtf8("/Portable knihovna Š");
#ifdef _WIN32
    const QString platform="windows", executable="/zima-cad-cpp.exe";
#else
    const QString platform="linux", executable="/bin/zima-cad-cpp";
#endif
    const auto older=root+"/"+platform+"/2026100101";
    const auto newer=root+"/"+platform+"/2026102003";
    write(root+"/launcher.ini","[launcher]\n");
    QJsonArray defaults;
    for(const auto& item:std::vector<std::pair<QString,QString>>{{"formats","formats"},{"materials","materials"},
        {"symbols","symbols"},{"templates","templates"},{"sheet_metal","lib/01-ZIMA-CAD/01-SHEETMETAL"},
        {"native","lib/01-ZIMA-CAD/02-NATIVE"},{"manufacturers","lib/03-MANUFACTURERS"},{"engineering_tables","lib/02-ENGINEERING-TABLES"}}) {
        defaults.push_back(QJsonObject{{"id",item.first},{"name",item.first},{"path",item.second},
            {"factory",true},{"enabled",true},{"readOnly",item.first!="manufacturers"}});
        write(newer+"/config/"+item.second+"/factory-marker.txt","new factory");
    }
    const auto prepare=[&](const QString& runtime){
        write(runtime+executable,"fixture");write(runtime+"/version.json","{}\n");
        write(runtime+"/config/config.ini","[Application]\nLanguage=en\n");
        QSettings values(runtime+"/config/config.ini",QSettings::IniFormat);
        values.setValue("FileManager/Sources",QString::fromUtf8(QJsonDocument(defaults).toJson(QJsonDocument::Compact)));values.sync();
    };
    prepare(newer);write(older+"/config/config.ini","old factory");
    QDir().mkpath(root+"/Projects");
    require(!QFileInfo::exists(older+"/config/lib/02-ENGINEERING-TABLES"),"Old-version missing-directory reproduction is invalid");
    const auto source=[](const zima::app::ApplicationSettings& settings,const QString& id)->zima::app::FileManagerSource {
        for(const auto& item:settings.file_manager.sources)if(item.id==id)return item;
        throw std::runtime_error("Missing required factory source: "+id.toStdString());
    };
    write(newer+"/config/sketch-equations/example.txt","starter");
    const auto fresh=zima::app::ApplicationSettings::load(root+"/Projects",newer+executable);
    for(const auto& item:defaults) {
        const auto row=item.toObject();const auto actual=source(fresh,row["id"].toString());
        if(actual.id=="manufacturers"){
            require(actual.resolved_path==root+"/config/lib/03-MANUFACTURERS"&&!actual.read_only,
                    "Editable manufacturer root must live outside the versioned program");
            continue;
        }
        if(QDir::cleanPath(actual.resolved_path)!=newer+"/config/"+row["path"].toString())
            throw std::runtime_error("Fresh factory source resolved outside the active version: "+actual.resolved_path.toStdString()+" expected "+(newer+"/config/"+row["path"].toString()).toStdString());
        require(QFileInfo::exists(actual.resolved_path+"/factory-marker.txt"),"Fresh factory library is not reachable");
    }
    QJsonArray legacy;
    for(const auto& item:std::vector<std::pair<QString,QString>>{
        {"sheet_metal","lib/01-SHEETMETAL"},{"native","lib/02-NATIVE"},
        {"manufacturers","lib/05-MANUFACTURERS"},{"engineering_tables","lib/03-ENGINEERING-TABLES"}})
        legacy.append(QJsonObject{{"id",item.first},{"path",item.first=="native"?older+"/config/"+item.second:item.second},
                                   {"factory",true},{"readOnly",true},{"enabled",false}});
    {
        QSettings shared(root+"/config/config.ini",QSettings::IniFormat);
        shared.setValue("FileManager/Sources",QString::fromUtf8(QJsonDocument(legacy).toJson(QJsonDocument::Compact)));
        shared.sync();
    }
    const auto equations=source(fresh,"sketch_equations");
    require(equations.resolved_path==root+"/config/sketch-equations"&&!equations.read_only&&
            read(equations.resolved_path+"/example.txt")=="starter","Missing editable sketch equations");
    write(equations.resolved_path+"/example.txt","user");
    const auto remapped=zima::app::ApplicationSettings::load(root+"/Projects",newer+executable);
    for(const auto& item:legacy){
        const auto id=item.toObject()["id"].toString();
        const auto actual=source(remapped,id);
        require(actual.resolved_path==source(fresh,id).resolved_path && !actual.enabled && actual.read_only,
                "A retired library path or its access preferences were not migrated");
    }
    const auto previous=root+"/config/lib/05-MANUFACTURERS";
    write(previous+"/Private/local.txt","private");
    const auto retained=zima::app::ApplicationSettings::load(root+"/Projects",newer+executable);
    require(source(retained,"manufacturers").resolved_path==previous&&read(previous+"/Private/local.txt")=="private",
            "A previously populated editable root must stay accessible");
    require(QDir().rename(previous,previous+"-custom"),"Could not isolate the legacy root fixture");
    QJsonArray old_sources{QJsonObject{{"id","formats"},{"name","formats"},{"path","formats"},
        {"factory",true},{"enabled",false},{"readOnly",false}},
        QJsonObject{{"id","custom-relative"},{"name","Workshop"},{"path","workshop"},{"factory",false},{"enabled",true},{"readOnly",false}},
        QJsonObject{{"id","custom-absolute"},{"name","Supplier"},{"path",root+"/supplier"},{"factory",false},{"enabled",false},{"readOnly",true}}};
    old_sources.push_back(QJsonObject{{"id","materials"},{"name","materials"},{"path","../"+platform+"/2026100101/config/materials"},{"factory",true}});
    old_sources.push_back(QJsonObject{{"id","symbols"},{"name","symbols"},{"path","my-symbols"},{"factory",true}});
    old_sources.push_back(QJsonObject{{"id","manufacturers"},{"name","manufacturers"},
        {"path","lib/04-MANUFACTURERS"},{"factory",true},{"readOnly",true}});
    write(root+"/config/workshop/user.part","custom");write(root+"/supplier/user.part","custom");
    {
        QSettings shared(root+"/config/config.ini",QSettings::IniFormat);
        shared.setValue("FileManager/Sources",QString::fromUtf8(QJsonDocument(old_sources).toJson(QJsonDocument::Compact)));
        shared.setValue("Paths/Templates","my-templates");shared.setValue("UserData/Keep","unchanged");shared.sync();
    }
    const auto before=read(root+"/config/config.ini"),factory_before=read(newer+"/config/config.ini");
    const auto upgraded=zima::app::ApplicationSettings::load(root+"/Projects",newer+executable);
    const auto tables=source(upgraded,"engineering_tables");
    require(tables.resolved_path==newer+"/config/lib/02-ENGINEERING-TABLES"&&QFileInfo::exists(tables.resolved_path),"New factory library missing after older configuration upgrade");
    require(upgraded.file_manager.sources.size()==fresh.file_manager.sources.size()+2,"New defaults duplicate or omit custom sources");
    require(source(upgraded,"manufacturers").resolved_path==root+"/config/lib/03-MANUFACTURERS"&&
            !source(upgraded,"manufacturers").read_only,"Legacy factory manufacturer path did not migrate");
    write(root+"/config/lib/03-MANUFACTURERS/08-BEARINGS/Private/record.txt","private content");
    const auto restarted=zima::app::ApplicationSettings::load(root+"/Projects",newer+executable);
    require(!source(restarted,"manufacturers").read_only,
            "Restart without saving settings locked the newly initialized manufacturer library");
    require(source(upgraded,"documentation").resolved_path==newer+"/www/0300-documentation","Guides did not resolve into the current runtime");
    const auto formats=source(upgraded,"formats");require(!formats.enabled&&!formats.read_only,"Upgrade reset factory source preferences");
    require(source(upgraded,"custom-relative").resolved_path==root+"/config/workshop","Upgrade moved a relative custom source");
    require(source(upgraded,"custom-absolute").resolved_path==root+"/supplier"&&!source(upgraded,"custom-absolute").enabled,"Upgrade moved or enabled an absolute custom source");
    require(source(upgraded,"templates").resolved_path==root+"/config/my-templates","Factory source ignored explicit template path");
    require(source(upgraded,"materials").resolved_path==newer+"/config/materials","Materialized older factory path did not follow the active version");
    require(source(upgraded,"symbols").resolved_path==root+"/config/my-symbols","Explicit factory source override was replaced");
    require(read(root+"/config/config.ini")==before&&read(newer+"/config/config.ini")==factory_before,"Loading rewrote user or factory settings");
    auto saved=upgraded;QString error;require(saved.save(&error),"Factory source preferences could not be saved");
    const auto next=root+"/"+platform+"/2026102101";prepare(next);
    write(next+"/config/lib/02-ENGINEERING-TABLES/factory-marker.txt","next factory");
    const auto switched=zima::app::ApplicationSettings::load(root+"/Projects",next+executable);
    require(source(switched,"engineering_tables").resolved_path==next+"/config/lib/02-ENGINEERING-TABLES","Saved settings pinned an old version library");
    require(source(switched,"manufacturers").resolved_path==root+"/config/lib/03-MANUFACTURERS"&&
            read(source(switched,"manufacturers").resolved_path+"/08-BEARINGS/Private/record.txt")=="private content",
            "Saved manufacturer library did not survive version switch");
    auto locked=switched;
    for(auto& row:locked.file_manager.sources)if(row.id=="manufacturers")row.read_only=true;
    require(locked.save(&error)&&source(zima::app::ApplicationSettings::load(root+"/Projects",next+executable),
            "manufacturers").read_only,"Explicit protection of the new manufacturer path was lost");
    QSettings custom(root+"/config/config.ini",QSettings::IniFormat);
    QJsonArray custom_sources{QJsonObject{{"id","manufacturers"},{"factory",true},{"path","my-vendors"},{"readOnly",true}}};
    custom_sources.append(old_sources.at(0));
    custom.setValue("FileManager/Sources",QString::fromUtf8(QJsonDocument(custom_sources).toJson(QJsonDocument::Compact)));
    custom.sync();
    const auto custom_settings=zima::app::ApplicationSettings::load(root+"/Projects",next+executable);
    require(source(custom_settings,"manufacturers").resolved_path==root+"/config/my-vendors"&&
            source(custom_settings,"manufacturers").read_only,"Custom manufacturer path or protection changed");
    require(source(switched,"documentation").resolved_path==next+"/www/0300-documentation","Saved guides pinned an old runtime");
    require(!source(switched,"formats").enabled,"Version switch reset a disabled factory source");
    require(QSettings(root+"/config/config.ini",QSettings::IniFormat).value("UserData/Keep")=="unchanged","Settings save lost custom data");
    require(read(equations.resolved_path+"/example.txt")=="user","Equation overwritten by upgrade");
    auto configured=switched;
    configured.configured_paths["SketchEquations"]="custom-equations";
    require(configured.save(&error),"Cannot save equations directory");
    const auto equation_settings=zima::app::ApplicationSettings::load(root+"/Projects",next+executable);
    require(source(equation_settings,"sketch_equations").resolved_path==equation_settings.resolved_paths.value("SketchEquations")&&
            equation_settings.resolved_paths.value("SketchEquations").endsWith("/custom-equations"),"Equation source mismatch");
    std::cout<<"Portable factory sources: missing old directories, defaults, saved preferences, custom libraries and version switching passed\n";
}
