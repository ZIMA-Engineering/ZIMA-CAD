#pragma once
#include <zima/assembly/flexibility_motion_input.hpp>
#include <zima/viewer/mesh_view.hpp>
#include <QObject>
#include <QPointer>

namespace zima::app {
class FlexibilityMotionController final:public QObject {
public:
    FlexibilityMotionController(QObject*,viewer::MeshView*,const document::DocumentSession&,
        std::string definition,std::function<bool()> current,std::function<void(const QString&)> feedback,
        std::optional<document::BodyFlexibilityDefinition> draft = {});
    ~FlexibilityMotionController() override;
    static FlexibilityMotionController* find(QObject*);
    void prepare();
    void retire();
    void reset();
    [[nodiscard]] bool current() const;
    [[nodiscard]] bool active() const;
    [[nodiscard]] double coordinate() const {return motion_?motion_->coordinate():0;}
private:
    bool publish_scene();
    bool publish();
    void install_controls();
    QPointer<viewer::MeshView> view_;
    const document::DocumentSession* session_;
    std::string definition_id_;
    std::optional<document::BodyFlexibilityDefinition> draft_;
    std::function<bool()> current_;
    std::function<void(const QString&)> feedback_;
    std::unique_ptr<document::PreparedBodyFlexibility> motion_;
    std::unique_ptr<assembly::FlexibilityMotionInput> input_;
    kernel::ViewerMesh original_;
    std::size_t publication_{};
    double radius_{1};
};
}
