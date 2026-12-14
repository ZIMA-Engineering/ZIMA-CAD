#pragma once
#include <QWidget>
#include <functional>
#include <memory>

namespace zima::app {
struct ApplicationSettings;
class DxfEditor final : public QWidget {
public:
    explicit DxfEditor(const ApplicationSettings& settings,QWidget* parent);
    ~DxfEditor() override;
    bool load(const QString& target,bool create);
    bool loadConvertedDwg(const QString& source,const QString& target,const QByteArray& data);
    QString dwgSource() const;
    QString file() const;
    bool save(bool as=false);
    bool exportPdf(const QString& target);
    bool confirmClose();
    bool dirty() const;
    void undo();
    void redo();
    bool canUndo() const;
    bool canRedo() const;
    void fit();
    std::function<void()> changed;
    std::function<QString()> workingDirectory;
    std::function<bool(const QString&)> allowed;
private:
    bool loadData(const QString& target,const QByteArray& data,bool create,const QString& dwg);
    class Impl;
    std::unique_ptr<Impl> d;
};
}
