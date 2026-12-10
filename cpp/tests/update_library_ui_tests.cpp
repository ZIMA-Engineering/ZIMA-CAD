#include "updatespage.h"
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonValue>
#include <QPushButton>
#include <QPlainTextEdit>
#include <QTranslator>
#include <QVBoxLayout>
#include <iostream>
#include <stdexcept>

namespace {
void require(bool ok, const char* message) { if (!ok) throw std::runtime_error(message); }
class Catalog : public QTranslator {
public:
    QJsonObject values;
    QString translate(const char*, const char* source, const char*, int) const override {
        return values.value(QString::fromUtf8(source)).toString();
    }
    bool isEmpty() const override { return values.isEmpty(); }
};
struct Fixture {
    UpdatesPage::State state;
    QString blocker, choice;
    int downloads = 0, restarts = 0, cancellations = 0;
    UpdatesPage page;
    Fixture(QWidget* parent) : page([this](bool) { ++restarts; }, {
        [this] { return state; }, [] {},
        [this] { ++downloads; state.busy = true; state.prepared.clear(); },
        [this] { ++cancellations; state.busy = false; state.libraryPolicy.clear(); },
        [](bool, QString*) { return true; }, [this] { return blocker; },
        [this](const QString& policy) { choice = policy; state.libraryPolicy = policy; }
    }, parent) {
        state.installed = true;
        state.offer = {{"availableVersion", "2026121001"}, {"installable", true}};
        page.refresh();
    }
    QPushButton* button(const char* name) { auto* b = page.findChild<QPushButton*>(name); require(b, "Missing button"); return b; }
    void finish(bool changes) {
        state.busy = false; state.prepared = "2026121001"; state.phase = "prepared";
        if (changes) state.libraryChanges = {{"config/formats/ZE-TITLE-BLOCK.tblz", QJsonObject{{"sha256", "example"}}},
            {"config/templates/Deleted.prtz", QJsonValue(QJsonValue::Null)}};
        page.refresh(); QApplication::processEvents();
    }
};
}
int main(int argc, char** argv) {
    QApplication app(argc, argv);
    try {
        require(argc == 3, "Pass localization directory and screenshot directory");
        const QDir catalogs(QString::fromLocal8Bit(argv[1])), output(QString::fromLocal8Bit(argv[2]));
        require(QDir().mkpath(output.absolutePath()), "Cannot create screenshots directory");
        QWidget window; window.resize(980, 720); window.show();
        int checks = 0;
        for (const QString language : {"cs", "en", "de", "fr", "ru"}) {
            QFile file(catalogs.filePath(language + ".qt.json")); require(file.open(QIODevice::ReadOnly), "Cannot read catalog");
            Catalog translation; translation.values = QJsonDocument::fromJson(file.readAll()).object();
            app.installTranslator(&translation);
            for (const QString action : {"keep", "replace", "cancel"}) {
                Fixture test(&window); test.page.setGeometry(window.rect()); test.page.show();
                test.button("installUpdate")->click(); test.finish(true);
                require(test.restarts == 0 && test.page.findChild<QWidget*>("updateLibraryReview")->isVisible(), "Library changes restarted before review");
                require(!test.button("installUpdate")->isEnabled(), "Review can be bypassed");
                require(test.page.findChild<QPlainTextEdit*>("updateLibraryFiles")->toPlainText().contains("ZE-TITLE-BLOCK.tblz"), "Changed filename missing");
                require(test.button("keepUpdatedLibraries")->text() == translation.values["Keep my files"].toString(), "Keep choice not localized");
                require(test.button("replaceUpdatedLibraries")->text() == translation.values["Replace with backup"].toString(), "Replace choice not localized");
                if (action == "keep") require(test.page.grab().save(output.filePath("update-libraries-" + language + ".png")), "Screenshot failed");
                if (action == "cancel") {
                    test.button("cancelLibraryUpdate")->click(); app.processEvents();
                    require(test.restarts == 0 && test.cancellations == 1, "Cancel authorized restart");
                    require(!test.page.findChild<QWidget*>("updateLibraryReview")->isVisible(), "Cancelled review remains active");
                    test.button("installUpdate")->click(); app.processEvents();
                    require(test.page.findChild<QWidget*>("updateLibraryReview")->isVisible() && test.restarts == 0, "Retry skipped library choice");
                } else {
                    test.button(action == "keep" ? "keepUpdatedLibraries" : "replaceUpdatedLibraries")->click();
                    app.processEvents(); app.processEvents();
                    require(test.restarts == 1 && test.choice == action && test.downloads == 1, "Choice lost or duplicate restart");
                }
                ++checks;
            }
            {
                Fixture test(&window); test.button("installUpdate")->click(); test.finish(true);
                test.blocker = "Unsaved document"; test.button("keepUpdatedLibraries")->click(); app.processEvents();
                require(test.restarts == 0 && test.choice.isEmpty(), "Unsaved document guard bypassed");
                test.blocker.clear(); test.button("replaceUpdatedLibraries")->click();
                test.page.cancelPendingInstallation(); app.processEvents();
                require(test.restarts == 0, "Closing Settings failed to revoke queued consent"); ++checks;
            }
            {
                Fixture test(&window); test.button("installUpdate")->click(); test.finish(false);
                require(test.restarts == 1, "Unmodified update lost one-action installation"); ++checks;
            }
            app.removeTranslator(&translation);
        }
        std::cout << "Library update GUI: " << checks << " cases passed across five languages\n";
        return 0;
    } catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
