#pragma once

#include <QTcpServer>
#include <QTcpSocket>
#include <QWebEngineLoadingInfo>
#include <QWebEngineSettings>

inline void verify_file_manager_website_navigation(QApplication& application, bool live) {
    QTemporaryDir fixture;
    check(fixture.isValid(), "Cannot create manufacturer website fixture");
    QTcpServer server;
    check(server.listen(QHostAddress::LocalHost), "Cannot start manufacturer website fixture");
    QStringList requests;
    QObject::connect(&server, &QTcpServer::newConnection, &server, [&] {
        while (auto* socket = server.nextPendingConnection()) {
            QObject::connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            QObject::connect(socket, &QTcpSocket::readyRead, socket, [&, socket] {
                auto input = socket->property("request").toByteArray() + socket->readAll();
                socket->setProperty("request", input);
                if (!input.contains("\r\n\r\n")) return;
                const auto target = input.split(' ').value(1);
                requests.push_back(QString::fromUtf8(target));
                const QByteArray body = "<!doctype html><title>Manufacturer website loaded</title><h1>Native web navigation</h1>";
                socket->write("HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nContent-Length: "
                    + QByteArray::number(body.size()) + "\r\nConnection: close\r\n\r\n" + body);
                socket->disconnectFromHost();
            });
        }
    });
    zima::app::ApplicationSettings settings;
    settings.file_manager.default_view = "overview";
    const auto source = live ? QFileInfo("config/lib/04-MANUFACTURERS").absoluteFilePath() : fixture.path();
    settings.file_manager.sources = {{"manufacturers", "Manufacturer libraries", source, source, true, true, true}};
    zima::app::FileManagerTab manager(settings, fixture.path());
    manager.resize(1200, 800); manager.show();
    const auto wait = [&](const auto& ready) {
        QElapsedTimer timer; timer.start();
        while (!ready() && timer.elapsed() < (live ? 45000 : 10000)) {
            application.processEvents(); QThread::msleep(10);
        }
        return ready();
    };
    for (const auto* language : {"cs", "en", "de", "fr", "ru"}) {
        if (live && QString(language) != "cs") continue;
        settings.language = language; manager.reload_settings(settings);
        const QString directory = live
            ? QFileInfo("config/lib/04-MANUFACTURERS/02-METAL-STOCK/01-FERONA").absoluteFilePath()
            : fixture.filePath(QString("manufacturer-%1").arg(language));
        const QUrl destination(live ? QString("https://www.ferona.cz//")
            : QString("http://127.0.0.1:%1/catalog?language=%2&size=M12%234#configuration").arg(server.serverPort()).arg(language));
        if (!live) {
            QDir().mkpath(directory + "/0000-index");
            QFile html(directory + QString("/0000-index/index_%1.html").arg(language));
            check(html.open(QIODevice::WriteOnly), "Cannot write manufacturer redirect fixture");
            html.write(("<!doctype html><meta http-equiv=\"refresh\" content=\"0;url="
                + destination.toString(QUrl::FullyEncoded).toHtmlEscaped() + "\">").toUtf8());
        }
        manager.navigate(directory);
        auto* web = manager.findChild<QWebEngineView*>("fileManagerOverviewWeb");
        check(web, "Manufacturer did not open the native overview");
        check(!web->settings()->testAttribute(QWebEngineSettings::LocalContentCanAccessRemoteUrls),
              "Website navigation enabled local pages' remote resource access");
        auto loaded = std::make_shared<bool>(false);
        const auto finished = QObject::connect(web, &QWebEngineView::loadFinished, &manager, [web, loaded](bool ok) {
            *loaded = ok && (web->url().scheme() == "http" || web->url().scheme() == "https");
        });
        const auto diagnostics = QObject::connect(web->page(), &QWebEnginePage::loadingChanged, &manager,
            [](const QWebEngineLoadingInfo& info) {
                if (info.status() == QWebEngineLoadingInfo::LoadFailedStatus)
                    std::cout << "Website load failed: " << info.errorCode() << " "
                              << info.errorString().toStdString() << "\n";
            });
        check(wait([&] { return *loaded; }), "Manufacturer website did not load from its local redirect");
        if (!live) {
            check(web->url() == destination, "Manufacturer redirect lost its query or fragment");
            check(web->title() == "Manufacturer website loaded", "Manufacturer website body was not loaded");
            check(requests.contains(destination.path() + '?' + destination.query(QUrl::FullyEncoded)),
                  "Native browser did not request the actual manufacturer URL");
            // Ordinary clickable links must use the same top-level transition.
            QFile html(directory + QString("/0000-index/index_%1.html").arg(language));
            check(html.open(QIODevice::WriteOnly | QIODevice::Truncate), "Cannot write manufacturer hyperlink fixture");
            const auto body = "<!doctype html><title>Local manufacturer link</title><a id=\"website\" href=\""
                + destination.toString(QUrl::FullyEncoded).toHtmlEscaped() + "\">Website</a>";
            html.write(body.toUtf8()); html.close();
            *loaded = false; manager.refresh_contents();
            check(wait([&] { return web->title() == "Local manufacturer link"; }), "Local website link page did not load");
            web->page()->runJavaScript("document.getElementById('website').click()");
            check(wait([&] { return *loaded; }), "Clicked local website link did not load");
            check(web->url() == destination, "Clicked website link lost its query or fragment");
        } else {
            check(web->url().host().endsWith("ferona.cz"), "Unexpected live manufacturer destination");
            std::cout << "Live manufacturer loaded: " << web->url().toString().toStdString()
                      << " title=" << web->title().toStdString() << "\n";
            QDir().mkpath("build/drawing-sheet-20261204");
            check(web->grab().save("build/drawing-sheet-20261204/ferona-native-web.png"), "Cannot save live manufacturer screenshot");
        }
        QObject::disconnect(finished);
        QObject::disconnect(diagnostics);
        manager.navigate(fixture.path()); application.processEvents();
        check(manager.current_directory() == fixture.path(), "Returning from a website changed directory navigation");
    }
    std::cout << "Manufacturer website navigation passed in the native File Manager\n";
}
