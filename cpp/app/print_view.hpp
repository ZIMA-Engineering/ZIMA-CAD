#pragma once
#include <zima/cam/print_job.hpp>
#include <QOpenGLWidget>
#include <QOpenGLExtraFunctions>
#include <QOpenGLShaderProgram>
#include <memory>
#include <QMatrix4x4>
namespace zima::assembly {class MachineMotion;}

namespace zima::app {
class PrintView final : public QOpenGLWidget, protected QOpenGLExtraFunctions {
public:
    explicit PrintView(QWidget*);
    ~PrintView() override;
    void set_job(std::shared_ptr<const cam::printing::Job>);
    bool seek(const cam::printing::Sample&);
    void set_machine(std::shared_ptr<assembly::MachineMotion>);
    void show_machine(bool);
    void set_color(QColor color){color_=color;update();}
protected:
    void initializeGL() override;
    void paintGL() override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void wheelEvent(QWheelEvent*) override;
private:
    void cleanup();
    void upload_machine();
    std::shared_ptr<const cam::printing::Job> job_;
    cam::printing::Sample sample_{};
    std::unique_ptr<QOpenGLShaderProgram> program_;
    GLuint vao_{}, buffer_{};
    std::shared_ptr<assembly::MachineMotion> motion_;
    QMatrix4x4 from_machine_;
    struct Batch {GLsizei count;std::size_t offset;QVector3D tint;};
    std::vector<Batch> batches_;
    GLuint model_vao_{},vertices_{},indices_{};
    bool dirty_{true},machine_{true};
    float yaw_{-28},pitch_{61},zoom_{1};
    QColor color_{"#1CD6CC"};
    QPointF last_;
};
}
