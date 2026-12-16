#pragma once

#include <QByteArray>
#include <QColor>
#include <QImage>
#include <QMatrix4x4>
#include <QQuaternion>
#include <QString>
#include <QVector2D>
#include <QVector3D>
#include <array>
#include <memory>
#include <optional>
#include <vector>

namespace zima::interchange::figure {

// Positions are in glTF world space (metres, Y up). Joint identity is the
// source node index, never a translated name or position in the joint picker.
struct Pose {
    std::vector<QQuaternion> rotations;
    float rootY = 0.f; // glTF root translation in metres along the local up axis
    void clear() { rotations.clear(); rootY=0.f; }
    bool operator==(const Pose&) const = default;
};
struct NamedPose {
    QString name;
    Pose pose;
    bool operator==(const NamedPose&) const = default;
};
struct FigureSettings {
    double massKg = 0.;
    bool includeMass = false;
    std::vector<NamedPose> poses;
    bool operator==(const FigureSettings&) const = default;
};
enum class Stance { Standing, Sitting, Driving, Kneeling, Squatting, Bending, Reaching, Raised, Lying, Climbing, Walking };
struct Vertex {
    QVector3D position, normal;
    QVector2D uv;
};
struct Material {
    QColor color;
    QImage texture;
    int first = 0, count = 0;
};
struct Joint {
    int node = -1;
    int parent = -1;
    QString name;
};
struct EyeCamera {
    QVector3D position, forward, up;
    double verticalDegrees;
    int joint = -1;
};
class Model {
  public:
    static std::unique_ptr<Model> read(const QString& path);
    static std::unique_ptr<Model> fromGlb(const QByteArray& bytes);
    QByteArray glb(const FigureSettings* settings = nullptr) const;
    FigureSettings settings() const;
    double libraryMassKg() const;
    Pose defaultPose() const;
    Pose stance(Stance) const;
    bool hasLibraryRig() const;
    // Align the current skin to the seat for seated stances and to the floor otherwise.
    Pose onSupport(Stance stance=Stance::Standing) const;
    ~Model();
    const std::vector<Vertex>& vertices() const;
    const std::vector<unsigned>& indices() const;
    const std::vector<Material>& materials() const;
    const std::vector<Joint>& joints() const;
    const Pose& pose() const;
    const Pose& initial() const;
    QVector3D location(int node) const;
    [[nodiscard]] std::optional<EyeCamera> eyeCamera() const;
    void aimCamera(const EyeCamera& start, const Pose& dragStart, float rightDegrees, float upDegrees);
    void setPose(const Pose&);
    void resetPose();
    // Rotate the chain leading to the selected joint, keeping the proximal
    // pivot fixed. An out-of-reach target is clamped to the available span.
    void moveJoint(int node, const QVector3D& target, const Pose* dragStart = nullptr);
    void rotate(int node, const QVector3D& worldAxis, float degrees);
    bool writeCopy(const QString& path) const;
    // Freeze the current mesh in millimetres, Z up, without changing its editable pose.
    bool writeStl(const QString& path) const;

  private:
    struct Data;
    std::unique_ptr<Data> data;
    Model();
};
} // namespace zima::interchange::figure
