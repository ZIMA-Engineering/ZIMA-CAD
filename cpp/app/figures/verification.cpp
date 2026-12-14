#include "verification.hpp"
#include "figure_tab.hpp"
#include "../assembly_workspace_window.hpp"
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QMessageBox>
#include <QMouseEvent>
#include <QOpenGLWidget>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTimer>
#include <QtEndian>
#include <cstring>
#include <iostream>

namespace zima::app {
int verify_figures(QApplication& app, AssemblyWorkspaceWindow& window) {
    auto check = [](bool ok, const char* why) {
        if (!ok)
            throw std::runtime_error(why);
    };
    QTemporaryDir tmp;
    QTimer errors;
    QObject::connect(&errors, &QTimer::timeout, [] {
        if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
            std::cerr << box->text().toStdString() << '\n';
            box->reject();
        }
    });
    errors.start(200);
    try {
        using Model = FigureTab::Model;
        const auto library = qEnvironmentVariable(
            "ZIMA_VERIFY_FIGURE_DIRECTORY", QDir::current().filePath("config/lib/02-NATIVE/01-FIGURES"));
        const auto captures = qEnvironmentVariable("ZIMA_VERIFY_FIGURE_CAPTURE");
        check(tmp.isValid(), "temporary folder");
        auto digest = [](QString path) {
            QFile f(path);
            if (!f.open(QIODevice::ReadOnly))
                return QByteArray{};
            return QCryptographicHash::hash(f.readAll(), QCryptographicHash::Sha256);
        };
        auto invalid = tmp.filePath("truncated.glb");
        QFile f(invalid);
        check(f.open(QIODevice::WriteOnly) && f.write("glTF") == 4, "write malformed test");
        f.close();
        bool rejected = false;
        try {
            Model::read(invalid);
        } catch (const std::invalid_argument&) {
            rejected = true;
        }
        check(rejected, "bad GLB accepted");
        window.resize(1360, 860);
        window.show();
        int opened = 0;
        for (QString name : {"Man-1800", "Woman-1680", "Boy-1360", "Girl-1260"}) {
            const QString source = QDir(library).filePath(name + ".glb");
            const auto before = digest(source);
            check(!before.isEmpty() && window.open_document_path(source), "library GLB did not open");
            app.processEvents();
            check(window.open_document_path(source), "reselect figure");
            app.processEvents();
            auto tabs = window.findChildren<QWidget*>("figureTab");
            check(tabs.size() == ++opened, "wrong number of tabs");
            FigureTab* tab = nullptr;
            for (auto* t : tabs)
                if (t->isVisible())
                    tab = dynamic_cast<FigureTab*>(t);
            check(tab, "active figure page");
            auto* view = tab->findChild<QOpenGLWidget*>("figureView");
            auto* picker = tab->findChild<QComboBox*>("figureJoint");
            auto* skeleton = tab->findChild<QPushButton*>("figureSkeleton");
            check(view && picker && skeleton && picker->count() == 17 && !tab->dirty(), "rig controls");
            auto& m = tab->model();
            auto joint = [&](QString label) {
                int k = picker->findText(label);
                check(k >= 0, "missing joint");
                return picker->itemData(k).toInt();
            };
            const auto hand = joint("Hand.L"), elbow = joint("Forearm.L"), shoulder = joint("UpperArm.L");
            const auto foot = joint("Foot.R");
            const auto anchor = m.location(foot), start = m.location(hand), root = m.location(shoulder);
            const auto lenA = (m.location(elbow) - root).length(),
                       lenB = (start - m.location(elbow)).length();
            float lo = 1e6f, hi = -1e6f;
            for (const auto& v : m.vertices()) {
                lo = std::min(lo, v.position.y());
                hi = std::max(hi, v.position.y());
            }
            check(std::abs((hi - lo) * 1000 - name.section('-', 1).toFloat()) < 5, "height mismatch");
            const auto mouse = [&](QEvent::Type type, QPoint pt) {
                QMouseEvent e(type, pt, view->mapToGlobal(pt),
                              type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                              type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,
                              Qt::NoModifier);
                QApplication::sendEvent(view, &e);
            };
            const auto capture = [&](QString suffix) {
                app.processEvents();
                const auto image = view->grabFramebuffer();
                check(!image.isNull(), "missing GL frame");
                int light = 0, colored = 0;
                for (int y = 0; y < image.height(); y += 4)
                    for (int x = 0; x < image.width(); x += 4) {
                        const auto pixel = image.pixelColor(x, y);
                        if (pixel.value() > 92) {
                            ++light;
                            if (pixel.saturation() > 55)
                                ++colored;
                        }
                    }
                check(light > 200 && colored > 100, "empty or uncolored GL frame");
                if (!captures.isEmpty())
                    check(image.save(QDir(captures).filePath(name + suffix + ".png")), "capture");
            };
            skeleton->click();
            capture("-rest");
            skeleton->click();
            const auto orig = m.vertices();
            const auto p = tab->jointPosition(hand);
            const auto dst = p + QPoint(view->height() / 16, -view->height() / 6);
            mouse(QEvent::MouseButtonPress, p);
            QElapsedTimer clock;
            clock.start();
            for (int step = 1; step <= 20; step++)
                mouse(QEvent::MouseMove, p + (dst - p) * step / 20.);
            mouse(QEvent::MouseButtonRelease, dst);
            auto elapsed = clock.elapsed();
            check(picker->currentData().toInt() == hand && tab->dirty() && tab->canUndo(), "mouse drag");
            auto moved = m.location(hand);
            check((moved - start).length() > .08f && (root - m.location(shoulder)).length() < 1e-5f &&
                      (anchor - m.location(foot)).length() < 1.e-5f,
                  "unexpected joint movement");
            check(std::abs((m.location(elbow) - root).length() - lenA) < 1.e-5f &&
                      std::abs((moved - m.location(elbow)).length() - lenB) < 1.e-5f,
                  "changed bone length");
            int movedVertices = 0;
            for (size_t k = 0; k < orig.size(); ++k)
                if ((orig[k].position - m.vertices()[k].position).length() > .01f)
                    ++movedVertices;
            check(movedVertices > 100, "skin is not moving");
            capture("-rig");
            if (!captures.isEmpty())
                check(window.grab().save(QDir(captures).filePath(name + "-window.png")), "window capture");
            skeleton->click();
            capture("-posed");
            auto* undo = window.findChild<QAction*>("undoAction");
            auto* redo = window.findChild<QAction*>("redoAction");
            check(undo && redo && undo->isEnabled() && !redo->isEnabled(), "workspace undo action");
            undo->trigger();
            check(!tab->dirty() && tab->canRedo() && (m.location(hand) - start).length() < 1.e-5f, "undo");
            check(redo->isEnabled() && !undo->isEnabled(), "workspace redo action");
            redo->trigger();
            check(tab->dirty() && (m.location(hand) - moved).length() < 1.e-5f, "redo");
            auto* plus = tab->findChild<QPushButton*>("figurePlus");
            auto* reset = tab->findChild<QPushButton*>("figureReset");
            check(plus && reset && reset->isEnabled(), "pose buttons");
            auto rotatedFrom = m.pose();
            plus->click();
            check(m.pose() != rotatedFrom, "rotation");
            tab->undo();
            check(m.pose() == rotatedFrom && tab->workingDirectory, "undo rotation");
            // Exercise the same source and working-directory checks as Save As.
            QDir work(tab->workingDirectory());
            check(work.mkpath("."), "working folder");
            QTemporaryDir output(work.filePath("figure-test-XXXXXX"));
            check(output.isValid(), "temporary output folder");
            const auto dstFile = output.filePath(name + QString::fromUtf8("-póza.glb"));
            auto stl = output.filePath(name + ".stl");
            check(tab->findChild<QPushButton*>("figureStl") && m.writeStl(stl) && !m.writeStl(stl) &&
                      tab->dirty(),
                  "static mesh export");
            QFile mesh(stl);
            check(mesh.open(QIODevice::ReadOnly), "read STL");
            const auto packet = mesh.readAll();
            check(packet.size() == 84 + 50 * qsizetype(m.indices().size() / 3) &&
                      qFromLittleEndian<quint32>(packet.constData() + 80) == m.indices().size() / 3,
                  "STL size");
            for (size_t j = 0; j < m.indices().size(); ++j) {
                const auto* v = packet.constData() + 84 + 50 * (j / 3) + 12 + 12 * (j % 3);
                const auto p = m.vertices()[m.indices()[j]].position;
                const auto expected = QVector3D(p.x(), -p.z(), p.y()) * 1000.f;
                for (int k = 0; k < 3; ++k) {
                    auto bits = qFromLittleEndian<quint32>(v + 4 * k);
                    float value;
                    std::memcpy(&value, &bits, sizeof(value));
                    check(value == expected[k], "STL did not preserve posed vertex in mm");
                }
            }
            check(tab->saveCopy(dstFile) && !tab->dirty(), "save new GLB");
            auto saved = digest(dstFile);
            if (!captures.isEmpty()) {
                const auto staticCopy = QDir(captures).filePath(name + "-demo.stl");
                if (!QFile::exists(staticCopy))
                    check(QFile::copy(stl, staticCopy), "demo STL");
                const auto copy = QDir(captures).filePath(name + "-demo.glb");
                if (!QFile::exists(copy))
                    check(QFile::copy(dstFile, copy), "demo GLB");
            }
            reset->click();
            check(tab->dirty() && (m.location(hand) - start).length() < 1.e-5f, "reset pose");
            check(!tab->saveCopy(dstFile) && digest(dstFile) == saved && digest(source) == before,
                  "file changed");
            auto reopened = Model::read(dstFile);
            check((reopened->location(hand) - moved).length() < 1e-5f &&
                      reopened->vertices().size() == orig.size(),
                  "restored pose");
            tab->undo();
            check(!tab->dirty(), "undo reset");
            for (size_t k = 0; k < orig.size(); ++k)
                check((reopened->vertices()[k].position - m.vertices()[k].position).length() < 1.e-5f,
                      "restored skin");
            const auto otherShoulder = joint("UpperArm.R");
            const auto opposite = reopened->location(otherShoulder);
            const auto arm = reopened->location(elbow);
            reopened->moveJoint(elbow, arm + QVector3D(.02f, .09f, .1f));
            check((reopened->location(otherShoulder) - opposite).length() < 1.e-5f &&
                      (reopened->location(elbow) - arm).length() > .01f,
                  "elbow rotated torso");
            const auto knee = joint("Shin.L"), ankle = joint("Foot.L"), hip = joint("Thigh.L");
            const auto hipFrom = m.location(hip), ankleFrom = m.location(ankle);
            const auto upper = (m.location(knee) - hipFrom).length(),
                       lower = (ankleFrom - m.location(knee)).length();
            reopened->moveJoint(ankle, ankleFrom + QVector3D(.08f, .1f, .12f));
            check((reopened->location(hip) - hipFrom).length() < 1.e-5f &&
                      (reopened->location(foot) - anchor).length() < 1.e-5f &&
                      (reopened->location(ankle) - ankleFrom).length() > .08f &&
                      std::abs((reopened->location(knee) - hipFrom).length() - upper) < 1.e-5f &&
                      std::abs((reopened->location(knee) - reopened->location(ankle)).length() - lower) <
                          1.e-5f,
                  "leg articulation");
            std::cout << name.toStdString() << " mouse drag 20 updates " << elapsed << " ms, moved vertices "
                      << movedVertices << ", button " << skeleton->text().toStdString() << std::endl;
        }
        std::cout << "Figure workspace verification passed" << std::endl;
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "Figure verification failed: " << e.what() << std::endl;
        return 1;
    }
}
} // namespace zima::app
