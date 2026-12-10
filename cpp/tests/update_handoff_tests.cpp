#include "updateservice.h"
#include <QApplication>
#include <QCloseEvent>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QSaveFile>
#include <QTemporaryDir>
#include <QThread>
#include <QTimer>
#include <QWidget>
#include <iostream>
#include <stdexcept>

namespace {
QString installation;
void require(bool ok, const char* message) { if (!ok) throw std::runtime_error(message); }
QString resultPath(const QString& root) {
    return root + "/.updates/" +
#ifdef Q_OS_WIN
        "windows-x64"
#else
        "linux-x86_64"
#endif
        + "-result.json";
}
void writeResult(const QString& root, QJsonObject data) {
    QSaveFile file(resultPath(root));
    require(file.open(QIODevice::WriteOnly), "Cannot write fixture result");
    file.write(QJsonDocument(data).toJson()); require(file.commit(), "Cannot commit fixture result");
}
struct Window : QWidget {
    int closes = 0;
    void closeEvent(QCloseEvent* event) override { ++closes; event->accept(); }
};
}
// Only OS installation discovery is replaced. The test compiles the production
// service and starts a real detached helper, using its operation-scoped result.
QString zimaInstallationRoot(const QString&) { return installation; }
QString zimaUpdateExecutable() { return QCoreApplication::applicationFilePath(); }
class UpdateServiceHandoffTest {
public:
    static void run(QApplication& app) {
        for (const QString mode : {"ready", "error", "review", "stale", "guard"}) {
            QTemporaryDir directory; require(directory.isValid(), "Cannot create fixture root");
            installation = directory.path(); QDir().mkpath(installation + "/.updates");
            qputenv("ZIMA_HANDOFF_CASE", mode.toUtf8());
            Window window; window.show(); app.processEvents();
            UpdateService service(nullptr); service.m_preparedVersion = "2026121001";
            service.m_libraryPolicy = "keep"; service.m_reviewToken = "reviewed-fixture";
            QString blocker; service.configure({}, [&] { return blocker; });
            int shown = 0; QObject::connect(&service, &UpdateService::showSettingsRequested, [&] { ++shown; });
            service.restartPrepared(); require(service.busy(), "Installer did not enter active state");
            require(window.closes == 0, "CAD closed before installer readiness");
            if (mode == "guard") blocker = "Unsaved fixture document";
            QElapsedTimer timer; timer.start();
            while (service.busy() && timer.elapsed() < 15000) { app.processEvents(); QThread::msleep(10); }
            require(!service.busy(), "Installer result was not received");
            require(window.closes == (mode == "ready" ? 1 : 0), "Wrong shutdown behavior");
            require(shown == (mode == "ready" ? 0 : 1), "Failure/review did not reopen Settings");
            if (mode == "review") require(service.libraryPolicy().isEmpty() && service.libraryChanges().size() == 1,
                "A changed review retained stale approval");
            window.hide();
        }
        qunsetenv("ZIMA_HANDOFF_CASE");
        std::cout << "Update service handoff: readiness, error, renewed review, stale operation and unsaved guard passed\n";
    }
};
int main(int argc, char** argv) {
    try {
        if (argc > 1 && QString::fromLocal8Bit(argv[1]) == "install") {
            QCoreApplication app(argc, argv); const auto args = app.arguments();
            const auto value = [&](const QString& name) { return args.value(args.indexOf(name) + 1); };
            const auto root = value("--root"), operation = value("--operation"), mode = qEnvironmentVariable("ZIMA_HANDOFF_CASE");
            require(value("--library-policy") == "keep" && value("--review") == "reviewed-fixture", "Approval not passed to helper");
            if (mode == "ready" || mode == "guard" || mode == "stale") {
                writeResult(root, {{"operation", mode == "stale" ? "another-operation" : operation}, {"status", "ready-to-exit"}});
                QThread::msleep(2500);
            }
            QJsonObject result{{"operation", operation}, {"status", mode == "ready" ? "installed" : "error"}, {"error", "Fixture installation failed"}};
            if (mode == "review") result = {{"operation", operation}, {"status", "review-required"}, {"reviewToken", "new-review"},
                {"libraryChanges", QJsonObject{{"config/formats/Changed.tblz", QJsonObject{}}}}};
            writeResult(root, result); return 0;
        }
        QApplication app(argc, argv); app.setQuitOnLastWindowClosed(false);
        UpdateServiceHandoffTest::run(app); return 0;
    } catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
