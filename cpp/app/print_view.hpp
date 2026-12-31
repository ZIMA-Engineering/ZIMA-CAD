#pragma once
#include <zima/cam/print_job.hpp>
#include <QOpenGLWidget>
#include <QOpenGLExtraFunctions>
#include <QOpenGLShaderProgram>
#include <memory>

namespace zima::app {
class PrintView final : public QOpenGLWidget, protected QOpenGLExtraFunctions {
public:
    explicit PrintView(QWidget*);
    ~PrintView() override;
    void set_job(std::shared_ptr<const cam::printing::Job>);
    void seek(const cam::printing::Sample&);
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
    std::shared_ptr<const cam::printing::Job> job_;
    cam::printing::Sample sample_{};
    std::unique_ptr<QOpenGLShaderProgram> program_;
    GLuint vao_{}, buffer_{};
    bool dirty_{true},machine_{true};
    float yaw_{-28},pitch_{61},zoom_{1};
    QColor color_{"#1CD6CC"};
    QPointF last_;
};
}
