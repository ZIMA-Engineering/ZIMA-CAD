#pragma once
#include <QWidget>
#include <functional>
#include <memory>
#include <zima/interchange/figure.hpp>

namespace zima::app {
class FigureTab final : public QWidget {
  public:
    using Model = interchange::figure::Model;
    FigureTab(std::unique_ptr<Model> model, const QString& path, QWidget* parent = nullptr);
    ~FigureTab() override;
    bool dirty() const;
    bool canUndo() const;
    bool canRedo() const;
    void undo();
    void redo();
    void fit();
    bool save();
    bool confirmClose();
    bool saveCopy(const QString& path);
    std::function<QString()> workingDirectory;
    std::function<bool(const QString&)> allowed;
    std::function<void()> changed;
    const Model& model() const;
    QPoint jointPosition(int node) const;

  private:
    struct State;
    std::unique_ptr<State> state_;
};
} // namespace zima::app
