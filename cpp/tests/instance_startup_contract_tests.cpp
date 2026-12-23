#include "application_instance.hpp"
#include "startup_arguments.hpp"
#include <zima/document/part_document.hpp>
#include <zima/assembly/assembly_document.hpp>
#include <zima/drawing/drawing_document.hpp>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QProcess>
#include <QProcessEnvironment>
#include <QTemporaryDir>
#include <QThread>
#include <QSaveFile>
#include <QSettings>
#include <iostream>
#include <stdexcept>
#include <functional>
#include <set>

namespace {
void require(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}
bool until(const std::function<bool()>& ready, int timeout = 20000) {
    QElapsedTimer elapsed;
    elapsed.start();
    while (elapsed.elapsed() < timeout) {
        if (ready()) return true;
        QCoreApplication::processEvents();
        QThread::msleep(25);
    }
    return false;
}
QJsonObject report(const QString& root, qint64 pid) {
    QFile file(QDir(root).filePath(QString::number(pid) + ".json"));
    if (!file.open(QIODevice::ReadOnly)) return {};
    return QJsonDocument::fromJson(file.readAll()).object();
}
void command(const QString& root, qint64 pid, const QString& name) {
    QFile file(QDir(root).filePath(QString::number(pid) + "." + name));
    require(file.open(QIODevice::WriteOnly), "Cannot send instance command");
}
struct Cleanup {
    QString root;
    ~Cleanup() {
        for (const auto& name : QDir(root).entryList({"*.json"}, QDir::Files)) {
            QFile file(QDir(root).filePath(QFileInfo(name).completeBaseName() + ".quit"));
            if (file.open(QIODevice::WriteOnly)) file.close();
        }
    }
};

// Keep real File Manager layout preferences out of these process fixtures.
void prepare_home(const QString& folder,const QString& previous) {
    QSettings config(folder+"/config.ini",QSettings::IniFormat);
    config.setValue("Setup/Status","completed");
    config.setValue("Browser/OpenOnStartup",false);
    config.setValue("Paths/WorkingDirectory",folder);
    config.sync();
    QSettings layout(folder+"/file-manager-layout.ini",QSettings::IniFormat);
    layout.setValue("Navigation/Last",QStringList{"working",previous,previous,""});
    layout.sync();
}

void verify_remembered_directory(const QString& executable) {
    QTemporaryDir fixture;
    require(fixture.isValid(), "No remembered-directory fixture");
    const auto root=fixture.path();
    const auto state=QDir(root).filePath("state");
    const auto first=QDir(root).filePath("first");
    const auto last=QDir(root).filePath(QString::fromUtf8("poslední pracovní adresář"));
    require(QDir().mkpath(first)&&QDir().mkpath(last),"Cannot prepare working directories");
    prepare_home(root,first);
    prepare_home(first,root);
    prepare_home(last,first);
    {QSettings config(last+"/config.ini",QSettings::IniFormat);config.setValue("Application/Theme","light");config.setValue("Setup/Status","completed");config.sync();}
    auto environment=QProcessEnvironment::systemEnvironment();
    environment.insert("ZIMA_VERIFY_INSTANCE_DIRECTORY",root);
    environment.insert("ZIMA_VERIFY_WORKSPACE_STATE_DIRECTORY",state);
    Cleanup cleanup{root};
    const auto launch=[&](QProcess& process,const QStringList& arguments) {
        process.setWorkingDirectory(root);
        process.setProgram(executable);process.setProcessEnvironment(environment);process.setArguments(arguments);process.start();
        require(process.waitForStarted(),"Cannot launch remembered-directory GUI");
        const auto pid=process.processId();
        require(until([&]{return !report(root,pid).isEmpty();}),"Remembered-directory GUI did not report");
        return pid;
    };
    const auto close=[&](QProcess& process,qint64 pid) {
        command(root,pid,"quit");require(process.waitForFinished(10000)&&process.exitCode()==0,"Remembered-directory GUI did not close cleanly");
    };
    QProcess baseline;
    const auto baseline_pid=launch(baseline,{});
    const auto fallback=report(root,baseline_pid)["directory"].toString();
    require(fallback==root&&report(root,baseline_pid)["filesDirectory"].toString()==root,
            "Plain startup must show Home instead of the previous Files folder");
    close(baseline,baseline_pid);
    QProcess older,changed;
    const auto older_pid=launch(older,{"--working-directory",first});
    const auto changed_pid=launch(changed,{"--working-directory",first});
    QSaveFile request(QDir(root).filePath(QString::number(changed_pid)+".command"));
    require(request.open(QIODevice::WriteOnly),"Cannot request File Manager working-directory change");
    request.write(QJsonDocument(QJsonObject{{"id",1},{"request",QJsonObject{{"command","gui.working-directory"},{"arguments",QJsonObject{{"path",last}}}}}}).toJson());
    require(request.commit(),"Cannot publish File Manager request");
    require(until([&]{return report(root,changed_pid)["request"].toInt()==1;}),"File Manager did not change directory");
    require(report(root,changed_pid)["success"].toBool()&&report(root,changed_pid)["directory"].toString()==last,"File Manager working directory differs");
    close(changed,changed_pid);close(older,older_pid);
    prepare_home(last,first);
    QProcess reopened;
    const auto reopened_pid=launch(reopened,{});
    require(report(root,reopened_pid)["directory"].toString()==last,"A fresh process did not restore the last File Manager directory");
    require(report(root,reopened_pid)["baseColor"].toString()=="#ffffff","Restored project configuration was not loaded");
    require(report(root,reopened_pid)["filesDirectory"].toString()==last,
            "Files did not open at the remembered Unicode working directory");
    close(reopened,reopened_pid);
    require(QDir().rename(last,last+" moved"),"Cannot simulate a missing remembered directory");
    QProcess missing;
    const auto missing_pid=launch(missing,{});
    require(report(root,missing_pid)["directory"].toString()==fallback,"Missing remembered directory did not fall back to configured directory");
    require(report(root,missing_pid)["filesDirectory"].toString()==fallback,"Files missed the fallback working directory");
    close(missing,missing_pid);
    QProcess explicit_directory;
    const auto explicit_pid=launch(explicit_directory,{"--working-directory",first});
    require(report(root,explicit_pid)["directory"].toString()==first,"Remembered directory overrode explicit startup directory");
    close(explicit_directory,explicit_pid);
    const auto part_path=last+" moved/external.prtz";
    zima::document::PartDocument::create_default().save(std::filesystem::u8path(part_path.toStdString()));
    QProcess document;
    const auto document_pid=launch(document,{part_path});
    require(report(root,document_pid)["directory"].toString()==last+" moved"&&report(root,document_pid)["documents"].toArray()==QJsonArray{"external.prtz"},"Remembered directory overrode shell document context");
    close(document,document_pid);
    std::cout<<"Working directory: GUI change, fresh process restore, Unicode, project overrides, concurrent close, missing path, explicit directory and external document passed\n";
}
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName("zima-instance-contract");
    try {
        if(app.arguments().size()==3&&app.arguments().at(2)=="--remember-working-directory") {
            verify_remembered_directory(app.arguments().at(1));return 0;
        }
        QTemporaryDir temp;
        require(temp.isValid(), "No test directory");
        const auto root = temp.path();
        const auto lock_root = QDir(root).filePath("locks");
        {
            zima::app::ApplicationInstance first(lock_root);
            auto second = std::make_unique<zima::app::ApplicationInstance>(lock_root);
            zima::app::ApplicationInstance third(lock_root);
            require(first.number() == 1 && second->number() == 2 && third.number() == 3,
                "Live instance numbers collide");
            second.reset();
            zima::app::ApplicationInstance reused(lock_root);
            require(reused.number() == 2 && third.number() == 3,
                "Releasing a number renumbered another running instance");
        }
        QFile blocked(QDir(root).filePath("not-a-directory"));
        require(blocked.open(QIODevice::WriteOnly), "Cannot create fallback fixture");
        blocked.close();
        bool rejected=false;
        try {zima::app::ApplicationInstance fallback(blocked.fileName());}catch(const std::exception&){rejected=true;}
        require(rejected,"Unwritable reservation must not start an unprotected instance");
        {
            zima::app::ApplicationInstance a(lock_root),b(lock_root);
            require(zima::app::ApplicationInstance::path_key(root)==zima::app::ApplicationInstance::path_key(QDir(root).filePath(".")),"Directory alias has a different reservation key");
            a.reserve_file(blocked.fileName());
            b.reserve_file(blocked.fileName());
            a.retain_files({});b.reserve_file(blocked.fileName());
        }

        const auto part_dir = QDir(root).filePath("Project one");
        const auto assembly_dir = QDir(root).filePath("Project two");
        const auto drawing_dir = QDir(root).filePath("Project three");
        const auto fourth_dir = QDir(root).filePath("Project four");
        const auto spare_dir = QDir(root).filePath("Project five");
        require(QDir().mkpath(part_dir) && QDir().mkpath(assembly_dir) && QDir().mkpath(drawing_dir) && QDir().mkpath(fourth_dir) && QDir().mkpath(spare_dir), "No project folders");
        prepare_home(fourth_dir,part_dir);
        prepare_home(assembly_dir,part_dir);
        const auto part_path = QDir(part_dir).filePath("compare part.prtz");
        const auto sibling_part_path = QDir(part_dir).filePath("compare sibling.prtz");
        const auto assembly_path = QDir(assembly_dir).filePath("compare assembly.asmz");
        const auto drawing_path = QDir(drawing_dir).filePath("compare drawing.drwz");
        zima::document::PartDocument::create_default().save(std::filesystem::path(part_path.toStdString()));
        zima::document::PartDocument::create_default().save(std::filesystem::path(sibling_part_path.toStdString()));
        zima::assembly::AssemblyDocument::create_default().save(std::filesystem::path(assembly_path.toStdString()));
        zima::drawing::DrawingDocument::create_default().save(std::filesystem::path(drawing_path.toStdString()));

        const auto parsed = zima::app::parse_startup_arguments(
            {"ZIMA-CAD", "--working-directory", root, part_path});
        require(parsed.documents == QStringList{part_path} && parsed.working_directory == part_dir,
            "A shell document must select its own project folder");
        const auto option_dir = QDir(root).filePath("folder.prtz");
        QDir().mkpath(option_dir);
        require(zima::app::parse_startup_arguments({"ZIMA-CAD", "-w", option_dir}).documents.isEmpty(),
            "Working directory was reopened as a document");
        require(zima::app::parse_startup_arguments({"ZIMA-CAD", "--working-directory=" + option_dir})
                .working_directory == option_dir, "Equals-form working directory failed");
        for (const QString extension : {"PRTZ", "ASMZ", "DRWZ", "FRMZ", "TBLZ", "SYMZ"}) {
            const auto path = QDir(root).filePath(QString::fromUtf8("výkres s mezerou.") + extension);
            require(zima::app::parse_startup_arguments({"ZIMA-CAD", "--", path}).documents == QStringList{path},
                "Case-insensitive/Unicode external path was not preserved");
        }

        require(app.arguments().size() == 2, "Expected path to GUI executable");
        const auto executable = app.arguments().at(1);
        auto environment = QProcessEnvironment::systemEnvironment();
        environment.insert("ZIMA_VERIFY_INSTANCE_DIRECTORY", root);
        environment.insert("ZIMA_VERIFY_WORKSPACE_STATE_DIRECTORY", QDir(root).filePath("state"));
        QProcess first, second, third;
        Cleanup cleanup{root};
        for (auto* process : {&first, &second, &third}) {
            process->setProgram(executable);
            process->setProcessEnvironment(environment);
            process->setProcessChannelMode(QProcess::MergedChannels);
        }
        first.setArguments({"--working-directory", root, part_path});
        second.setArguments({assembly_path});
        third.setArguments({drawing_path});
        first.start(); second.start(); third.start();
        require(first.waitForStarted() && second.waitForStarted() && third.waitForStarted(),
            "Parallel document launches failed");
        const auto first_pid = first.processId(), second_pid = second.processId(), third_pid = third.processId();
        require(until([&] { return !report(root, first_pid).isEmpty() &&
            !report(root, second_pid).isEmpty() && !report(root, third_pid).isEmpty(); }),
            "Real GUI instances did not open their documents");
        const auto a = report(root, first_pid), b = report(root, second_pid), c = report(root, third_pid);
        for (const auto& data : {a, b, c})
            require(data.contains("newWindowAvailable") && !data["newWindowAvailable"].toBool(),
                "Window menu still offers New Window");
        const std::set<int> numbers{a["instance"].toInt(), b["instance"].toInt(), c["instance"].toInt()};
        require(numbers.size() == 3 && *numbers.begin() > 0, "Parallel process numbers collide");
        QProcess shared_directory;
        shared_directory.setProgram(executable);shared_directory.setProcessEnvironment(environment);
        shared_directory.setArguments({sibling_part_path});shared_directory.start();
        require(shared_directory.waitForStarted(),"Sibling document process did not start");
        const auto shared_directory_pid=shared_directory.processId();
        require(until([&]{return !report(root,shared_directory_pid).isEmpty();}),
            "Sibling document process did not report startup");
        const auto shared=report(root,shared_directory_pid);
        require(shared["documents"].toArray()==QJsonArray{"compare sibling.prtz"}&&
            shared["directory"].toString()==part_dir&&
            !numbers.contains(shared["instance"].toInt()),
            "A shell launch could not open another document from a shared working directory");
        command(root,shared_directory_pid,"quit");
        require(shared_directory.waitForFinished(10000)&&shared_directory.exitCode()==0,
            "Sibling document process did not close cleanly");
        int request_id=0;
        const auto execute=[&](qint64 pid,const QString& name,const QJsonObject& args) {
            QSaveFile request(QDir(root).filePath(QString::number(pid)+".command"));
            require(request.open(QIODevice::WriteOnly),"Cannot send instance request");
            const int id=++request_id;
            request.write(QJsonDocument(QJsonObject{{"id",id},{"request",QJsonObject{{"command",name},{"arguments",args}}}}).toJson());
            require(request.commit(),"Cannot publish instance request");
            require(until([&]{return report(root,pid)["request"].toInt()==id;}),"Instance did not answer command");
            return report(root,pid)["success"].toBool();
        };
        require(execute(third_pid,"cd",{{"path",QDir(assembly_dir).filePath(".")}})&&
            report(root,third_pid)["directory"].toString()==assembly_dir,
            "Changing to another process's working directory was rejected");
        require(execute(third_pid,"cd",{{"path",drawing_dir}}),
            "Cannot restore the Drawing working directory after the sharing check");
        require(execute(first_pid,"cd",{{"path",spare_dir}}),"Cannot change to an unused directory");
        require(!execute(third_pid,"open",{{"path",part_path}})&&report(root,third_pid)["documents"].toArray().size()==1,
            "An open file became available when its owner changed working directory");
        require(a["documents"].toArray() == QJsonArray{"compare part.prtz"} &&
            b["documents"].toArray() == QJsonArray{"compare assembly.asmz"} &&
            c["documents"].toArray() == QJsonArray{"compare drawing.drwz"},
            "Shell launch mixed documents between instances");
        require(a["directory"].toString() == part_dir && b["directory"].toString() == assembly_dir,
            "Independent startup project directories were lost");
        for (const auto& data : {a, b, c})
            require(data["title"].toString().contains(QString("Instance %1").arg(data["instance"].toInt())) &&
                data["title"].toString().endsWith(data["documents"].toArray().first().toString()),
                "Title does not identify the stable instance and displayed document");

        QProcess fourth_process;
        fourth_process.setProgram(executable);
        fourth_process.setProcessEnvironment(environment);
        fourth_process.setArguments({"--working-directory", fourth_dir});
        fourth_process.start();
        require(fourth_process.waitForStarted(), "External launch did not start an independent process");
        const auto fourth_pid = fourth_process.processId();
        require(until([&] { return !report(root, fourth_pid).isEmpty(); }),
            "Externally launched instance did not report startup");
        const auto fourth = report(root, fourth_pid);
        require(fourth.contains("newWindowAvailable") && !fourth["newWindowAvailable"].toBool(),
            "Empty instance still offers New Window");
        require(fourth["documents"].toArray().size()==1 && !numbers.contains(fourth["instance"].toInt()) &&
            fourth["directory"].toString()==fourth_dir && fourth["filesDirectory"].toString()==fourth_dir,
            "Folder launch did not open exactly one Files tab at Home");

        command(root, first_pid, "close-document");
        require(until([&] { return report(root, first_pid)["documents"].toArray().isEmpty(); }),
            "Cannot close a document in its own instance");
        const auto cleared = report(root, first_pid);
        require(cleared["instance"] == a["instance"] && cleared["title"].toString().contains(
                QString("Instance %1").arg(a["instance"].toInt())) &&
            report(root, second_pid)["documents"] == b["documents"],
            "Closing a document changed another instance or lost its number");
        require(execute(second_pid,"gui.files",{})&&report(root,second_pid)["filesDirectory"].toString()==assembly_dir,
            "Files after a shell launch did not start in the document directory");
        require(execute(third_pid,"open",{{"path",part_path}}),"Closing a document did not release its file reservation");
        require(report(root,third_pid)["directory"].toString()==drawing_dir,
            "Opening another native document changed the running instance working directory");
        const auto extra_path=QDir(fourth_dir).filePath("extra part.prtz");
        zima::document::PartDocument::create_default().save(std::filesystem::path(extra_path.toStdString()));
        require(execute(third_pid,"gui.open",{{"path",extra_path}})&&
            report(root,third_pid)["directory"].toString()==drawing_dir,
            "GUI opening another model changed the running instance working directory");
        require(execute(third_pid,"gui.open",{{"path",part_path}})&&
            report(root,third_pid)["directory"].toString()==drawing_dir,
            "Reactivating an open model changed the working directory");
        command(root, first_pid, "quit");
        require(first.waitForFinished(10000) && first.exitCode() == 0, "First instance did not close cleanly");
        require(second.state() == QProcess::Running && third.state() == QProcess::Running,
            "Closing one instance closed another");
        const auto crash_path=QDir(spare_dir).filePath("crash recovery part.prtz");
        zima::document::PartDocument::create_default().save(std::filesystem::path(crash_path.toStdString()));
        QProcess crashed;crashed.setProgram(executable);crashed.setProcessEnvironment(environment);
        crashed.setArguments({crash_path});crashed.start();
        require(crashed.waitForStarted(),"Cannot start crash-recovery fixture");
        const auto crashed_pid=crashed.processId();
        require(until([&]{return report(root,crashed_pid)["documents"].toArray()==QJsonArray{"crash recovery part.prtz"};}),
            "Crash-recovery instance did not reserve its document");
        crashed.kill();require(crashed.waitForFinished(10000),"Cannot terminate crash-recovery fixture");
        QProcess recovered;recovered.setProgram(executable);recovered.setProcessEnvironment(environment);
        recovered.setArguments({crash_path});recovered.start();
        require(recovered.waitForStarted(),"Cannot restart crash-recovery fixture");
        const auto recovered_pid=recovered.processId();
        require(until([&]{return report(root,recovered_pid)["documents"].toArray()==QJsonArray{"crash recovery part.prtz"};}),
            "A crashed process left a permanent document reservation");
        command(root,recovered_pid,"quit");require(recovered.waitForFinished(10000)&&recovered.exitCode()==0,"Recovered instance did not close");
        command(root, fourth_pid, "quit");
        command(root, second_pid, "quit");
        command(root, third_pid, "quit");
        require(fourth_process.waitForFinished(10000) && fourth_process.exitCode() == 0 &&
            second.waitForFinished(10000) && third.waitForFinished(10000) &&
            second.exitCode() == 0 && third.exitCode() == 0, "Remaining instances did not close cleanly");
        for (const QString source : {"config/formats/ZE-DRAWING-FRAME.frmz",
                "tests/fixtures/drawing-library/ZE-TITLE-BLOCK-CS.tblz", "config/symbols/annotations/ZE-TEXT.symz"}) {
            const auto path = QDir(fourth_dir).filePath(QString::fromUtf8("knihovní prvek.") + QFileInfo(source).suffix());
            require(QFile::copy(source,path), "Cannot copy library launch fixture");
            QProcess library;
            library.setProgram(executable);library.setProcessEnvironment(environment);
            library.setArguments({path});library.start();
            require(library.waitForStarted(), "Library external launch failed");
            const auto pid=library.processId();
            require(until([&]{return !report(root,pid).isEmpty();}), "Library launch did not report startup");
            const auto data=report(root,pid);
            require(data["documents"].toArray()==QJsonArray{QFileInfo(path).fileName()} &&
                data["directory"].toString()==fourth_dir, "Library shell launch did not open the requested document");
            command(root,pid,"quit");
            require(library.waitForFinished(10000)&&library.exitCode()==0, "Library instance did not close cleanly");
        }
        std::cout << "Independent Part/Assembly/Drawing and library launch, independent external startup, stable numbering, and argument contracts passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Instance contract: " << error.what() << '\n';
        return 1;
    }
}
