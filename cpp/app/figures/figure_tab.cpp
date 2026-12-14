#include "figure_tab.hpp"

#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QMouseEvent>
#include <QOpenGLBuffer>
#include <QOpenGLFunctions>
#include <QOpenGLShaderProgram>
#include <QOpenGLVertexArrayObject>
#include <QOpenGLWidget>
#include <QPainter>
#include <QPushButton>
#include <QHash>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>

namespace zima::app {
namespace {
using namespace interchange::figure;
class FigureView final : public QOpenGLWidget, protected QOpenGLFunctions {
  public:
    explicit FigureView(Model& model, QWidget* parent) : QOpenGLWidget(parent), model_(model) {
        setObjectName("figureView");
        setFocusPolicy(Qt::StrongFocus);
        setMouseTracking(true);
        auto fmt = format();
        fmt.setVersion(3, 3);
        fmt.setDepthBufferSize(24);
        fmt.setSamples(4);
        setFormat(fmt);
        fit();
    }
    ~FigureView() override {
        if (context()) {
            makeCurrent();
            for (auto tex : uploaded_)
                glDeleteTextures(1, &tex);
            vao_.destroy();
            vbo_.destroy();
            ebo_.destroy();
            shader_.reset();
            doneCurrent();
        }
    }

    bool skeleton = true;
    int selected = -1;
    std::function<void(int)> selectJoint;
    std::function<void(const Pose&)> committed;

    void fit() {
        QVector3D low = model_.vertices().front().position, high = low;
        for (auto& v : model_.vertices())
            for (int k = 0; k < 3; ++k) {
                low[k] = std::min(low[k], v.position[k]);
                high[k] = std::max(high[k], v.position[k]);
            }
        center_ = (low + high) * .5f;
        span_ = std::max((high - low).y(), std::hypot((high - low).x(), (high - low).z()));
        span_ = std::max(.0001f, span_);
        zoom_ = 1;
        pitch_ = 0;
        yaw_ = 0;
        pan_ = {};
        update();
    }
    void deformed() {
        dirty_ = true;
        update();
    }
    QPointF jointPosition(int i) const { return screen(model_.location(i)); }

  private:
    Model& model_;
    QOpenGLVertexArrayObject vao_;
    QOpenGLBuffer vbo_, ebo_{QOpenGLBuffer::IndexBuffer};
    std::unique_ptr<QOpenGLShaderProgram> shader_;
    std::vector<GLuint> textures_;
    QHash<qint64, GLuint> uploaded_;
    bool dirty_ = true, ready_ = false;
    QVector3D center_;
    float span_ = 1, zoom_ = 1, yaw_ = 0, pitch_ = 0;
    QPointF last_, pan_, start_;
    Pose original_;
    QVector3D pivot_;
    int dragging_ = -1;
    float scale() const { return .87f * std::min(width(), height()) / span_ * zoom_; }
    QQuaternion viewRotation() const { return QQuaternion::fromEulerAngles(pitch_, yaw_, 0); }
    QPointF screen(QVector3D p) const {
        auto q = viewRotation().rotatedVector(p - center_) * scale();
        return QPointF(width() * .5 + q.x(), height() * .5 - q.y()) + pan_;
    }
    int hit(QPointF p) const {
        if (!skeleton)
            return -1;
        double best = 14;
        int choice = -1;
        for (const auto& j : model_.joints()) {
            auto d = QLineF(p, jointPosition(j.node)).length();
            if (d < best) {
                best = d;
                choice = j.node;
            }
        }
        return choice;
    }
    void initializeGL() override {
        initializeOpenGLFunctions();
        shader_ = std::make_unique<QOpenGLShaderProgram>();
        const char* vs = R"GL(#version 330
layout(location=0) in vec3 position;
layout(location=1) in vec3 normal;
layout(location=2) in vec2 uv;
uniform mat4 mvp;
uniform mat3 turn;
out vec3 N;
out vec2 coords;
void main(){
    gl_Position=mvp*vec4(position,1.0);
    N=turn*normal;
    coords=uv;
})GL";
        const char* fs = R"GL(#version 330
in vec3 N;
in vec2 coords;
uniform vec3 tint;
uniform sampler2D image0;
uniform bool useMap;
out vec4 color;
void main(){
    vec3 n=normalize(N);
    if(n.z<0.0)n=-n;
    vec3 base=tint;
    if(useMap)base*=texture(image0,coords).rgb;
    float key=max(0.0,dot(n,normalize(vec3(-0.45,0.72,0.66))));
    float rim=pow(1.0-max(0.0,n.z),3.0)*max(0.0,n.x+0.35);
    float spec=pow(max(0.0,dot(n,normalize(vec3(-0.28,0.42,1.0)))),25.0);
    color=vec4(base*(0.66+0.36*key+0.08*n.y)+0.06*spec+vec3(0.10,0.14,0.18)*rim,1);
})GL";
        ready_ = shader_->addShaderFromSourceCode(QOpenGLShader::Vertex, vs) &&
                 shader_->addShaderFromSourceCode(QOpenGLShader::Fragment, fs) && shader_->link() &&
                 vao_.create() && vbo_.create() && ebo_.create();
        if (!ready_)
            return;
        QOpenGLVertexArrayObject::Binder bind(&vao_);
        shader_->bind();
        vbo_.bind();
        vbo_.setUsagePattern(QOpenGLBuffer::DynamicDraw);
        vbo_.allocate(int(model_.vertices().size() * sizeof(Vertex)));
        for (int i = 0; i < 3; ++i)
            shader_->enableAttributeArray(i);
        shader_->setAttributeBuffer(0, GL_FLOAT, offsetof(Vertex, position), 3, sizeof(Vertex));
        shader_->setAttributeBuffer(1, GL_FLOAT, offsetof(Vertex, normal), 3, sizeof(Vertex));
        shader_->setAttributeBuffer(2, GL_FLOAT, offsetof(Vertex, uv), 2, sizeof(Vertex));
        ebo_.bind();
        ebo_.allocate(model_.indices().data(), int(model_.indices().size() * sizeof(unsigned)));
        for (auto& m : model_.materials()) {
            GLuint tex = 0;
            if (uploaded_.contains(m.texture.cacheKey()))
                tex = uploaded_.value(m.texture.cacheKey());
            else if (!m.texture.isNull()) {
                glGenTextures(1, &tex);
                glBindTexture(GL_TEXTURE_2D, tex);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
                glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, m.texture.width(), m.texture.height(), 0, GL_RGBA,
                             GL_UNSIGNED_BYTE, m.texture.constBits());
                glGenerateMipmap(GL_TEXTURE_2D);
                uploaded_.insert(m.texture.cacheKey(), tex);
            }
            textures_.push_back(tex);
        }
        shader_->release();
    }
    void paintGL() override {
        glClearColor(.105f, .134f, .17f, 1);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        if (ready_) {
            QOpenGLVertexArrayObject::Binder bind(&vao_);
            glEnable(GL_DEPTH_TEST);
            glDepthFunc(GL_LEQUAL);
            glDisable(GL_CULL_FACE);
            glDisable(GL_BLEND);
            shader_->bind();
            if (dirty_) {
                vbo_.bind();
                vbo_.write(0, model_.vertices().data(), int(model_.vertices().size() * sizeof(Vertex)));
                dirty_ = false;
            }
            QMatrix4x4 mat;
            const auto s = scale();
            mat.ortho(-width() * .5f / s, width() * .5f / s, -height() * .5f / s, height() * .5f / s,
                      -5 * span_, 5 * span_);
            mat.translate(pan_.x() / s, -pan_.y() / s, 0);
            mat.rotate(viewRotation());
            mat.translate(-center_);
            shader_->setUniformValue("mvp", mat);
            shader_->setUniformValue("turn", viewRotation().toRotationMatrix());
            shader_->setUniformValue("image0", 0);
            glActiveTexture(GL_TEXTURE0);
            int i = 0;
            for (auto& m : model_.materials()) {
                const auto texture = textures_[i++];
                glBindTexture(GL_TEXTURE_2D, texture);
                shader_->setUniformValue("useMap", int(texture != 0));
                shader_->setUniformValue("tint",
                                         QVector3D(m.color.redF(), m.color.greenF(), m.color.blueF()));
                glDrawElements(GL_TRIANGLES, m.count, GL_UNSIGNED_INT,
                               reinterpret_cast<const void*>(sizeof(unsigned) * size_t(m.first)));
            }
            glBindTexture(GL_TEXTURE_2D, 0);
            glDisable(GL_DEPTH_TEST);
            shader_->release();
        }
        QPainter p(this);
        if (!ready_) {
            p.setPen(Qt::white);
            p.drawText(rect(), Qt::AlignCenter, QObject::tr("OpenGL 3.3 is required."));
            return;
        }
        if (!skeleton)
            return;
        p.setRenderHint(QPainter::Antialiasing);
        const QColor cyan(45, 215, 253), amber(255, 191, 83);
        for (auto& j : model_.joints())
            if (j.parent >= 0) {
                auto a = jointPosition(j.parent), b = jointPosition(j.node);
                p.setPen(QPen(QColor(13, 28, 40, 130), 4));
                p.drawLine(a, b);
                p.setPen(QPen(j.node == selected ? amber : cyan, 1.5));
                p.drawLine(a, b);
            }
        for (auto& j : model_.joints()) {
            const bool hot = j.node == selected;
            p.setPen(QPen(hot ? amber : cyan, 2));
            p.setBrush(hot ? amber : QColor(21, 40, 54));
            const int r = hot ? 6 : 4;
            p.drawEllipse(jointPosition(j.node), r, r);
        }
    }
    void wheelEvent(QWheelEvent* e) override {
        const float factor = std::pow(1.0015f, e->angleDelta().y());
        auto offset = e->position() - QPointF(width() * .5, height() * .5) - pan_;
        const auto z = std::clamp(zoom_ * factor, .08f, 40.f);
        pan_ += (1 - z / zoom_) * offset;
        zoom_ = z;
        update();
        e->accept();
    }
    void mousePressEvent(QMouseEvent* e) override {
        last_ = start_ = e->position();
        if (e->button() == Qt::LeftButton && (dragging_ = hit(start_)) >= 0) {
            selected = dragging_;
            original_ = model_.pose();
            pivot_ = model_.location(selected);
            selectJoint(selected);
            update();
        }
    }
    void mouseMoveEvent(QMouseEvent* e) override {
        const auto delta = e->position() - last_;
        last_ = e->position();
        if (dragging_ >= 0 && e->buttons().testFlag(Qt::LeftButton)) {
            const auto v = (last_ - start_) / scale();
            model_.moveJoint(dragging_,
                             pivot_ +
                                 viewRotation().conjugated().rotatedVector({float(v.x()), float(-v.y()), 0}),
                             &original_);
            deformed();
        } else if (e->buttons().testFlag(Qt::RightButton) ||
                   (e->buttons() && e->modifiers().testFlag(Qt::ShiftModifier))) {
            pan_ += delta;
            update();
        } else if (e->buttons()) {
            yaw_ += float(delta.x()) * .45f;
            pitch_ = std::clamp(pitch_ + float(delta.y()) * .45f, -89.f, 89.f);
            update();
        } else
            setCursor(hit(last_) >= 0 ? Qt::OpenHandCursor : Qt::ArrowCursor);
    }
    void mouseReleaseEvent(QMouseEvent* e) override {
        if (e->button() == Qt::LeftButton && dragging_ >= 0) {
            dragging_ = -1;
            committed(original_);
            original_.clear();
        }
    }
};
} // namespace

struct FigureTab::State {
    std::unique_ptr<Model> model;
    FigureView* view;
    QString path;
    Pose saved;
    std::vector<Pose> undo, redo;
    QPushButton* reset;
    FigureTab* owner;
    void notify() {
        view->deformed();
        reset->setEnabled(model->pose() != model->initial());
        if (owner->changed)
            owner->changed();
    }
    void commit(const Pose& before) {
        if (before == model->pose())
            return;
        if (undo.size() == 100)
            undo.erase(undo.begin());
        undo.push_back(before);
        redo.clear();
        notify();
    }
    void step(std::vector<Pose>& from, std::vector<Pose>& to) {
        if (from.empty())
            return;
        to.push_back(model->pose());
        model->setPose(from.back());
        from.pop_back();
        notify();
    }
};
FigureTab::FigureTab(std::unique_ptr<Model> model, const QString& path, QWidget* parent)
    : QWidget(parent), state_(std::make_unique<State>()) {
    setObjectName("figureTab");
    auto& s = *state_;
    s.owner = this;
    s.model = std::move(model);
    s.path = path;
    s.saved = s.model->pose();
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    auto* row = new QHBoxLayout;
    layout->addLayout(row);
    auto* bones = new QPushButton(QObject::tr("Show skeleton"), this);
    bones->setCheckable(true);
    bones->setChecked(true);
    bones->setObjectName("figureSkeleton");
    row->addWidget(bones);
    auto* picker = new QComboBox(this);
    picker->setMinimumContentsLength(12);
    picker->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    picker->setObjectName("figureJoint");
    for (const auto& j : s.model->joints())
        picker->addItem(j.name, j.node);
    row->addWidget(picker, 1);
    auto* axes = new QComboBox(this);
    axes->setObjectName("figureAxes");
    axes->addItems({"X", "Y", "Z"});
    axes->setCurrentIndex(2);
    row->addWidget(axes);
    for (int dir : {-1, 1}) {
        auto* button = new QPushButton(dir < 0 ? QStringLiteral("−5°") : QStringLiteral("+5°"), this);
        button->setObjectName(dir < 0 ? "figureMinus" : "figurePlus");
        button->setAutoRepeat(true);
        connect(button, &QPushButton::clicked, this, [&s, axes, dir] {
            if (s.view->selected < 0)
                return;
            auto before = s.model->pose();
            QVector3D axis;
            axis[axes->currentIndex()] = 1;
            s.model->rotate(s.view->selected, axis, float(dir * 5));
            s.commit(before);
        });
        row->addWidget(button);
    }
    s.reset = new QPushButton(QObject::tr("Reset pose"), this);
    s.reset->setObjectName("figureReset");
    s.reset->setEnabled(false);
    row->addWidget(s.reset);
    auto* saveAs = new QPushButton(QObject::tr("Save pose as…"), this);
    saveAs->setObjectName("figureSave");
    row->addWidget(saveAs);
    const bool rigged = picker->count() > 0;
    for (int k = 0; k < row->count(); ++k)
        row->itemAt(k)->widget()->setVisible(rigged);
    auto* stl = new QPushButton(QObject::tr("Export STL…"), this);
    stl->setObjectName("figureStl");
    stl->setToolTip(QObject::tr("Export the current mesh in millimetres for static import into a Part."));
    row->addWidget(stl);
    connect(stl, &QPushButton::clicked, this, [this] {
        const auto name = QFileInfo(state_->path).completeBaseName() + ".stl";
        const auto dir = workingDirectory ? workingDirectory() : QFileInfo(state_->path).absolutePath();
        auto path = QFileDialog::getSaveFileName(this, QObject::tr("Export STL…"), QDir(dir).filePath(name),
                                                 "STL (*.stl)", nullptr, QFileDialog::DontConfirmOverwrite);
        if (path.isEmpty())
            return;
        if (!path.endsWith(".stl", Qt::CaseInsensitive))
            path += ".stl";
        if ((!allowed || allowed(path)) && this->model().writeStl(path))
            return;
        QMessageBox::warning(
            this, QObject::tr("Export STL…"),
            QObject::tr("Choose a new file name in a writable folder. Existing files are protected."));
    });
    s.view = new FigureView(*s.model, this);
    layout->addWidget(s.view, 1);
    auto* hint = new QLabel(
        rigged ? QObject::tr(
                     "Drag a joint to pose. Drag the background to orbit. Right drag to pan. Wheel to zoom.")
               : QObject::tr(
                     "Mesh preview without a skeleton. Drag to orbit. Right drag to pan. Wheel to zoom."),
        this);
    hint->setWordWrap(true);
    hint->setMargin(5);
    layout->addWidget(hint);
    s.view->committed = [&s](const Pose& old) { s.commit(old); };
    s.view->selectJoint = [picker](int node) { picker->setCurrentIndex(picker->findData(node)); };
    if (rigged)
        s.view->selected = picker->currentData().toInt();
    connect(picker, &QComboBox::currentIndexChanged, this, [&s, picker] {
        s.view->selected = picker->currentData().toInt();
        s.view->update();
    });
    connect(bones, &QPushButton::toggled, this, [&s](bool on) {
        s.view->skeleton = on;
        s.view->update();
    });
    connect(s.reset, &QPushButton::clicked, this, [&s] {
        auto old = s.model->pose();
        s.model->setPose(s.model->initial());
        s.commit(old);
    });
    connect(saveAs, &QPushButton::clicked, this, [this] { save(); });
}
FigureTab::~FigureTab() = default;
const FigureTab::Model& FigureTab::model() const {
    return *state_->model;
}
QPoint FigureTab::jointPosition(int i) const {
    return state_->view->jointPosition(i).toPoint();
}
bool FigureTab::dirty() const {
    return state_->saved != model().pose();
}
bool FigureTab::canUndo() const {
    return !state_->undo.empty();
}
bool FigureTab::canRedo() const {
    return !state_->redo.empty();
}
void FigureTab::undo() {
    state_->step(state_->undo, state_->redo);
}
void FigureTab::redo() {
    state_->step(state_->redo, state_->undo);
}
void FigureTab::fit() {
    state_->view->fit();
}
bool FigureTab::saveCopy(const QString& path) {
    if (!path.endsWith(".glb", Qt::CaseInsensitive) || (allowed && !allowed(path)) ||
        !model().writeCopy(path))
        return false;
    state_->saved = model().pose();
    state_->notify();
    return true;
}
bool FigureTab::save() {
    const auto name = QFileInfo(state_->path).completeBaseName() + "-pose.glb";
    const auto dir = workingDirectory ? workingDirectory() : QFileInfo(state_->path).absolutePath();
    auto path = QFileDialog::getSaveFileName(this, QObject::tr("Save pose as…"), QDir(dir).filePath(name),
                                             "glTF (*.glb)", nullptr, QFileDialog::DontConfirmOverwrite);
    if (path.isEmpty())
        return false;
    if (!path.endsWith(".glb", Qt::CaseInsensitive))
        path += ".glb";
    if (saveCopy(path))
        return true;
    QMessageBox::warning(
        this, QObject::tr("Save pose as…"),
        QObject::tr("Choose a new file name in a writable folder. Existing files are protected."));
    return false;
}
bool FigureTab::confirmClose() {
    if (!dirty())
        return true;
    const auto answer = QMessageBox::question(
        this, QObject::tr("Save pose as…"), QObject::tr("Save this pose in a new GLB file before closing?"),
        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Cancel);
    return answer == QMessageBox::Discard || (answer == QMessageBox::Save && save());
}
} // namespace zima::app
