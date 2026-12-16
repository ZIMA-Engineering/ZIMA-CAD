#include <zima/interchange/figure.hpp>

#include <QBuffer>
#include <QFile>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QtEndian>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <numbers>
#include <stdexcept>
#include <optional>

namespace zima::interchange::figure {
namespace {

void require(bool ok) {
    if (!ok)
        throw std::invalid_argument("Invalid or unsupported GLB model.");
}

QJsonObject item(const QJsonArray& list, int index) {
    require(index >= 0 && index < list.size() && list.at(index).isObject());
    return list.at(index).toObject();
}

int id(const QJsonValue& value) {
    const int n = value.toInt(-1);
    require(n >= 0);
    return n;
}

float real(const QJsonValue& value) {
    require(value.isDouble() && std::abs(value.toDouble()) < 1.e9);
    return float(value.toDouble());
}

QVector3D vec(const QJsonValue& value, QVector3D fallback = {}) {
    if (value.isUndefined())
        return fallback;
    const auto a = value.toArray();
    require(a.size() == 3);
    return {real(a.at(0)), real(a.at(1)), real(a.at(2))};
}

struct View {
    const char* bytes;
    int length, stride;
};

struct Attribute {
    const char* bytes = nullptr;
    int count = 0, type = 0, width = 0, stride = 0, components = 0;
    bool normalized = false;
    unsigned integer(int i, int k = 0) const {
        const auto* p = bytes + qsizetype(i) * stride + k * width;
        if (type == 5121)
            return quint8(*p);
        if (type == 5123)
            return qFromLittleEndian<quint16>(p);
        require(type == 5125);
        return qFromLittleEndian<quint32>(p);
    }
    float number(int i, int k) const {
        if (type != 5126) {
            require(normalized && (type == 5121 || type == 5123));
            return float(integer(i, k)) / (type == 5121 ? 255.f : 65535.f);
        }
        const auto bits = qFromLittleEndian<quint32>(bytes + qsizetype(i) * stride + k * width);
        float v;
        std::memcpy(&v, &bits, sizeof(v));
        require(std::isfinite(v) && std::abs(v) < 1.e9f);
        return v;
    }
    QVector3D point(int i) const { return {number(i, 0), number(i, 1), number(i, 2)}; }
};

struct Reader {
    QJsonObject root;
    QByteArray bin;
    View view(int n) const {
        const auto v = item(root["bufferViews"].toArray(), n);
        const int from = v["byteOffset"].toInt(0), len = id(v["byteLength"]),
                  stride = v["byteStride"].toInt(0);
        require(id(v["buffer"]) == 0 && from >= 0 && len > 0 && qint64(from) + len <= bin.size() &&
                stride >= 0 && stride <= 252 && stride % 4 == 0);
        return {bin.constData() + from, len, stride};
    }
    Attribute attr(const QJsonValue& key, const QString& shape, int expected = -1) const {
        const auto a = item(root["accessors"].toArray(), id(key));
        require(!a.contains("sparse") && a["type"].toString() == shape);
        const auto v = view(id(a["bufferView"]));
        int offset = a["byteOffset"].toInt(0), count = id(a["count"]), type = id(a["componentType"]);
        int components = shape == "VEC2"   ? 2
                         : shape == "VEC3" ? 3
                         : shape == "VEC4" ? 4
                         : shape == "MAT4" ? 16
                                           : 1;
        int width = type == 5121 ? 1 : type == 5123 ? 2 : 4;
        int stride = v.stride ? v.stride : components * width;
        require((type == 5121 || type == 5123 || type == 5125 || type == 5126) && count > 0 && offset >= 0 &&
                (expected < 0 || expected == count) && stride >= components * width &&
                qint64(offset) + qint64(count - 1) * stride + components * width <= v.length);
        return {v.bytes + offset, count, type, width, stride, components, a["normalized"].toBool()};
    }
};

struct Node {
    int parent = -1;
    QMatrix4x4 fixed;
    QVector3D translation, scale{1, 1, 1};
    bool matrix = false, joint = false;
    int jointChildren = 0;
    QMatrix4x4 world;
    QQuaternion orientation;
    struct Limits {
        QQuaternion rest;
        QVector3D low, high;
    };
    std::optional<Limits> limits;

    QQuaternion constrained(QQuaternion candidate) const {
        if(!limits)return candidate;
        // Blender local XYZ uses Rz * Ry * Rx. Qt's Euler convenience
        // functions use a different order. Work in bind-relative axes.
        const auto& l=*limits;
        const auto r=(l.rest.conjugated()*candidate).normalized().toRotationMatrix();
        const float cy=std::hypot(r(0,0),r(1,0));
        QVector3D a(cy>1e-6f?std::atan2(r(2,1),r(2,2)):std::atan2(-r(1,2),r(1,1)),
                    std::atan2(-r(2,0),cy),cy>1e-6f?std::atan2(r(1,0),r(0,0)):0.f);
        constexpr float pi=3.14159265358979323846f;
        const auto alternate=[&](float v){return v>0.f?v-pi:v+pi;};
        const QVector3D b(alternate(a.x()),-alternate(a.y()),alternate(a.z()));
        const auto clamp=[&](QVector3D v){
            for(int i=0;i<3;++i)v[i]=std::clamp(v[i],l.low[i],l.high[i]);
            return v;
        };
        auto angles=clamp(a);
        const auto second=clamp(b);
        if((b-second).lengthSquared()<(a-angles).lengthSquared())angles=second;
        else if(a==angles)return candidate;
        angles*=180.f/pi;
        return (l.rest*QQuaternion::fromAxisAndAngle(0,0,1,angles.z())*
            QQuaternion::fromAxisAndAngle(0,1,0,angles.y())*
            QQuaternion::fromAxisAndAngle(1,0,0,angles.x())).normalized();
    }
};
struct Bone {
    int index;
    QMatrix4x4 inverseBind;
};
struct Influence {
    std::array<unsigned, 4> joint{};
    std::array<float, 4> weight{};
};
struct Batch {
    int node, first, count;
    std::vector<Bone> bones;
};
struct Transform {
    QMatrix4x4 matrix;
    QMatrix3x3 normals;
    QVector3D normal(QVector3D n) const {
        const auto* m = normals.constData();
        return {m[0] * n.x() + m[3] * n.y() + m[6] * n.z(), m[1] * n.x() + m[4] * n.y() + m[7] * n.z(),
                m[2] * n.x() + m[5] * n.y() + m[8] * n.z()};
    }
};
} // namespace
struct Model::Data : Reader {
    Pose pose, initial;
    int rig = -1;
    float homeY = 0.f;
    double sampleKg = 0.;
    std::vector<Node> nodes;
    std::vector<int> order;
    std::vector<Joint> joints;
    std::vector<Batch> batches;
    std::vector<Vertex> source, vertices;
    std::vector<Influence> influences;
    std::vector<unsigned> indices;
    std::vector<Material> materials;
    QMap<int, QImage> images;
    qint64 pixels = 0;

    void world() {
        for (int i : order) {
            auto& n = nodes[i];
            QMatrix4x4 local;
            if (n.matrix)
                local = n.fixed;
            else {
                auto translation=n.translation;
                if(i==rig)translation.setY(pose.rootY);
                local.translate(translation);
                local.rotate(pose.rotations[i]);
                local.scale(n.scale);
            }
            const auto rot =
                n.matrix ? QQuaternion::fromRotationMatrix(local.normalMatrix()).normalized() : pose.rotations[i];
            n.world = n.parent < 0 ? local : nodes[n.parent].world * local;
            n.orientation = n.parent < 0 ? rot : (nodes[n.parent].orientation * rot).normalized();
            if (n.joint)
                require(n.world.map(QVector3D{}).lengthSquared() < 1e18f);
        }
    }

    void update() {
        world();
        for (const auto& batch : batches) {
            std::vector<Transform> bones;
            for (const auto& b : batch.bones) {
                auto matrix = nodes[b.index].world * b.inverseBind;
                bones.push_back({matrix, matrix.normalMatrix()});
            }
            const auto& m = nodes[batch.node].world;
            const Transform rigid{m, m.normalMatrix()};
            for (int i = batch.first; i < batch.first + batch.count; ++i) {
                const auto& src = source[i];
                auto& dst = vertices[i];
                if (bones.empty()) {
                    dst.position = m.map(src.position);
                    dst.normal = rigid.normal(src.normal).normalized();
                } else {
                    const auto& skin = influences[i];
                    QVector3D p, n;
                    for (int j = 0; j < 4; ++j)
                        if (skin.weight[j] > 0) {
                            const auto& b = bones[skin.joint[j]];
                            p += b.matrix.map(src.position) * skin.weight[j];
                            n += b.normal(src.normal) * skin.weight[j];
                        }
                    dst.position = p;
                    dst.normal = n.normalized();
                }
                require(std::isfinite(dst.position.lengthSquared()) && dst.position.lengthSquared() < 1e18f);
            }
        }
    }

    Material material(int index) {
        Material m;
        m.color = QColor(206, 211, 219);
        if (index < 0)
            return m;
        const auto mat = item(root["materials"].toArray(), index);
        const auto pbr = mat["pbrMetallicRoughness"].toObject();
        m.color = Qt::white;
        if (pbr.contains("baseColorFactor")) {
            auto a = pbr["baseColorFactor"].toArray();
            require(a.size() == 4);
            auto channel = [&](int i) {
                const auto x = std::clamp(real(a.at(i)), 0.f, 1.f);
                return x < .0031308f ? 12.92f * x : 1.055f * std::pow(x, 1.f / 2.4f) - .055f;
            };
            m.color = QColor::fromRgbF(channel(0), channel(1), channel(2));
        }
        if (pbr.contains("baseColorTexture")) {
            const auto tex = pbr["baseColorTexture"].toObject();
            require(tex["texCoord"].toInt() == 0);
            const auto index = id(item(root["textures"].toArray(), id(tex["index"]))["source"]);
            if (!images.contains(index)) {
                const auto img = item(root["images"].toArray(), index);
                const auto mime = img["mimeType"].toString();
                require(mime == "image/png" || mime == "image/jpeg");
                const auto v = view(id(img["bufferView"]));
                QByteArray contents = QByteArray::fromRawData(v.bytes, v.length);
                QBuffer buf(&contents);
                require(buf.open(QIODevice::ReadOnly));
                QImageReader reader(&buf, mime == "image/png" ? "png" : "jpeg");
                reader.setAutoDetectImageFormat(false);
                auto size = reader.size();
                require(size.width() > 0 && size.height() > 0 && size.width() <= 8192 &&
                        size.height() <= 8192);
                pixels += qint64(size.width()) * size.height();
                require(pixels <= 32000000);
                auto texture = reader.read();
                require(!texture.isNull() && texture.size() == size);
                images[index] = texture.convertToFormat(QImage::Format_RGBA8888);
            }
            m.texture = images[index];
        }
        return m;
    }

    void mesh(int node, const QJsonObject& info) {
        const auto mesh = item(root["meshes"].toArray(), id(info["mesh"]));
        Batch batch{node, int(source.size()), 0, {}};
        if (info.contains("skin")) {
            auto skin = item(root["skins"].toArray(), id(info["skin"]));
            auto list = skin["joints"].toArray();
            require(!list.isEmpty() && list.size() <= 1024);
            Attribute ibm;
            if (skin.contains("inverseBindMatrices")) {
                ibm = attr(skin["inverseBindMatrices"], "MAT4", int(list.size()));
                require(ibm.type == 5126);
            }
            for (int j = 0; j < list.size(); ++j) {
                auto k = id(list.at(j));
                require(k < int(nodes.size()) && !nodes[k].matrix);
                nodes[k].joint = true;
                QMatrix4x4 mat;
                if (ibm.bytes)
                    for (int col = 0; col < 4; ++col)
                        for (int row = 0; row < 4; ++row)
                            mat(row, col) = ibm.number(j, 4 * col + row);
                batch.bones.push_back({k, mat});
            }
        }
        for (const auto primitive : mesh["primitives"].toArray()) {
            const auto obj = primitive.toObject();
            require(obj["mode"].toInt(4) == 4 && materials.size() < 2048);
            auto m = material(obj["material"].toInt(-1));
            const auto attrs = obj["attributes"].toObject();
            const auto pos = attr(attrs["POSITION"], "VEC3");
            require(pos.type == 5126 && source.size() + pos.count <= 1500000);
            const int base = int(source.size());
            Attribute normals, uv, joints, weights;
            if (attrs.contains("NORMAL"))
                normals = attr(attrs["NORMAL"], "VEC3", pos.count);
            if (!m.texture.isNull())
                uv = attr(attrs["TEXCOORD_0"], "VEC2", pos.count);
            if (!batch.bones.empty()) {
                require(!attrs.contains("JOINTS_1") && !attrs.contains("WEIGHTS_1"));
                joints = attr(attrs["JOINTS_0"], "VEC4", pos.count);
                weights = attr(attrs["WEIGHTS_0"], "VEC4", pos.count);
                require((joints.type == 5121 || joints.type == 5123) && !joints.normalized);
            }
            for (int i = 0; i < pos.count; ++i) {
                Vertex vertex{pos.point(i), {}, {}};
                if (normals.bytes)
                    vertex.normal = normals.point(i);
                if (uv.bytes)
                    vertex.uv = QVector2D(uv.number(i, 0), uv.number(i, 1));
                source.push_back(vertex);
                Influence inf;
                if (joints.bytes) {
                    float total = 0;
                    for (int k = 0; k < 4; ++k) {
                        inf.joint[k] = joints.integer(i, k);
                        inf.weight[k] = weights.number(i, k);
                        require(inf.joint[k] < batch.bones.size() && inf.weight[k] >= 0 &&
                                inf.weight[k] <= 1);
                        total += inf.weight[k];
                    }
                    require(total > 1e-6f);
                    for (auto& weight : inf.weight)
                        weight /= total;
                }
                influences.push_back(inf);
            }
            m.first = int(indices.size());
            Attribute ix;
            if (obj.contains("indices"))
                ix = attr(obj["indices"], "SCALAR");
            m.count = ix.bytes ? ix.count : pos.count;
            require(m.count % 3 == 0 && indices.size() + m.count <= 6000000);
            for (int k = 0; k < m.count; ++k) {
                auto idx = ix.bytes ? ix.integer(k) : unsigned(k);
                require(idx < unsigned(pos.count));
                indices.push_back(base + idx);
            }
            if (!normals.bytes)
                for (int k = m.first; k < m.first + m.count; k += 3) {
                    auto& a = source[indices[k]];
                    auto& b = source[indices[k + 1]];
                    auto& c = source[indices[k + 2]];
                    auto n = QVector3D::crossProduct(b.position - a.position, c.position - a.position);
                    a.normal += n;
                    b.normal += n;
                    c.normal += n;
                }
            materials.push_back(m);
        }
        batch.count = int(source.size()) - batch.first;
        batches.push_back(std::move(batch));
    }
    void parse() {
        const auto list = root["nodes"].toArray();
        require(!list.isEmpty() && list.size() <= 8192);
        nodes.resize(list.size());
        pose.rotations.resize(nodes.size());
        for (int i = 0; i < list.size(); ++i) {
            const auto n = item(list, i);
            auto& out = nodes[i];
            const auto constraint=n["extras"].toObject().value("zcLocalXYZ");
            if(!constraint.isUndefined()){
                const auto a=constraint.toArray();
                require(a.size()==3 && a[0].toArray().size()==4);
                const auto q=a.at(0).toArray();
                Node::Limits limits{{real(q[3]),real(q[0]),real(q[1]),real(q[2])},vec(a.at(1)),vec(a.at(2))};
                require(std::abs(limits.rest.length()-1.f)<.001f);
                limits.rest.normalize();
                for(int axis=0;axis<3;++axis)
                    require(limits.low[axis]>=-3.142f && limits.high[axis]<=3.142f && limits.low[axis]<=limits.high[axis]);
                out.limits=limits;
            }
            if (n.contains("matrix")) {
                auto mat = n["matrix"].toArray();
                require(mat.size() == 16);
                out.matrix = true;
                for (int k = 0; k < 16; ++k)
                    out.fixed(k % 4, k / 4) = real(mat.at(k));
            } else {
                out.translation = vec(n["translation"]);
                out.scale = vec(n["scale"], {1, 1, 1});
                if (n.contains("rotation")) {
                    auto a = n["rotation"].toArray();
                    require(a.size() == 4);
                    pose.rotations[i] = {real(a.at(3)), real(a.at(0)), real(a.at(1)), real(a.at(2))};
                    require(std::abs(pose.rotations[i].length() - 1) < .01f);
                    pose.rotations[i].normalize();
                }
            }
            for (auto child : n["children"].toArray()) {
                const int k = id(child);
                require(k < list.size() && nodes[k].parent < 0);
                nodes[k].parent = i;
            }
        }
        auto scene = item(root["scenes"].toArray(), root["scene"].toInt(0));
        std::vector<bool> active(nodes.size());
        for (auto node : scene["nodes"].toArray()) {
            auto i = id(node);
            require(i < list.size() && nodes[i].parent < 0);
            active[i] = true;
        }
        for (int i = 0; i < list.size(); ++i)
            if (nodes[i].parent < 0)
                order.push_back(i);
        for (size_t j = 0; j < order.size(); ++j) {
            const int i = order[j];
            const auto n = list.at(i).toObject();
            if (active[i] && n.contains("mesh"))
                mesh(i, n);
            for (auto child : n["children"].toArray()) {
                const int k = id(child);
                active[k] = active[i];
                order.push_back(k);
            }
        }
        require(order.size() == nodes.size() && !indices.empty());
        for (int i : order)
            if (nodes[i].joint) {
                require(active[i] && joints.size() < 1024);
                auto name = list.at(i).toObject()["name"].toString().left(128);
                auto parent = nodes[i].parent;
                if (parent >= 0 && nodes[parent].joint)
                    ++nodes[parent].jointChildren;
                joints.push_back({i, parent >= 0 && nodes[parent].joint ? parent : -1,
                                  name.isEmpty() ? QString("#%1").arg(i) : name});
            }
        // Only the four library rigs have a known shared, Y-up root for
        // the skin and the skeleton. Preserve arbitrary imported hierarchies.
        if(joints.size()==17 && joints.front().name=="Hips" &&
           std::count_if(nodes.begin(),nodes.end(),[](const Node& n){return n.parent<0;})==1) {
            const int parent=nodes[joints.front().node].parent;
            if(parent>=0 && nodes[parent].parent<0 && !nodes[parent].matrix && !nodes[parent].joint) {
                const auto entry=list.at(parent).toObject();
                const auto name=entry["name"].toString();
                if(name=="Man-1800")sampleKg=80.;
                else if(name=="Woman-1680")sampleKg=65.;
                else if(name=="Boy-1360")sampleKg=32.;
                else if(name=="Girl-1260")sampleKg=25.;
                if(sampleKg>0) {
                    rig=parent;
                    pose.rootY=nodes[rig].translation.y();
                    const auto value=entry["extras"].toObject().value("zcDefaultY");
                    homeY=value.isDouble()?real(value):pose.rootY;
                }
            }
        }
        vertices = source;
        initial = pose;
        update();
    }
};

Model::Model() : data(std::make_unique<Data>()) {}
Model::~Model() = default;
std::unique_ptr<Model> Model::read(const QString& path) {
    QFile file(path);
    require(file.open(QIODevice::ReadOnly) && file.size() >= 28 && file.size() <= 128 * 1024 * 1024);
    return fromGlb(file.read(128 * 1024 * 1024));
}

std::unique_ptr<Model> Model::fromGlb(const QByteArray& bytes) {
    require(bytes.size() >= 28 && bytes.size() <= 128 * 1024 * 1024);
    auto result = std::unique_ptr<Model>(new Model);
    auto& d = *result->data;
    auto u32 = [&](int i) {
        require(i >= 0 && i + 4 <= bytes.size());
        return qFromLittleEndian<quint32>(bytes.constData() + i);
    };
    require(bytes.startsWith("glTF") && u32(4) == 2 && u32(8) == bytes.size() && u32(16) == 0x4e4f534a);
    const auto size = u32(12);
    require(size % 4 == 0 && size <= 16 * 1024 * 1024 && size + 28 <= bytes.size());
    const auto offset = 20 + size;
    require(u32(offset + 4) == 0x004e4942 && qint64(u32(offset)) + offset + 8 == bytes.size());
    d.root = QJsonDocument::fromJson(bytes.mid(20, size)).object();
    require(d.root["asset"].toObject()["version"].toString() == "2.0" &&
            d.root["extensionsRequired"].toArray().isEmpty());
    auto buffers = d.root["buffers"].toArray();
    const auto buffer = item(buffers, 0);
    require(buffers.size() == 1 && !buffer.contains("uri") && id(buffer["byteLength"]) <= u32(offset));
    d.bin = bytes.mid(offset + 8, id(buffer["byteLength"]));
    d.parse();
    return result;
}
const std::vector<Vertex>& Model::vertices() const {
    return data->vertices;
}
const std::vector<unsigned>& Model::indices() const {
    return data->indices;
}
const std::vector<Material>& Model::materials() const {
    return data->materials;
}
const std::vector<Joint>& Model::joints() const {
    return data->joints;
}
const Pose& Model::pose() const {
    return data->pose;
}
const Pose& Model::initial() const {
    return data->initial;
}
QVector3D Model::location(int node) const {
    return data->nodes.at(node).world.map(QVector3D{});
}
std::optional<EyeCamera> Model::eyeCamera() const {
    // Only opt in to an explicitly authored, joint-mounted perspective camera.
    // An ordinary scene camera must never become the mannequin's viewpoint.
    const auto cameras=data->root["cameras"].toArray();
    if(cameras.isEmpty())return {};
    const auto nodes=data->root["nodes"].toArray();
    for(qsizetype i=0;i<nodes.size();++i) {
        const auto node=nodes.at(i).toObject();
        const int index=node["camera"].toInt(-1);
        if(index<0 || index>=cameras.size() || node["name"].toString()!=QStringLiteral("Eyes"))continue;
        const auto& mount=data->nodes.at(i);
        int parent=mount.parent;
        while(parent>=0 && !data->nodes[parent].joint)parent=data->nodes[parent].parent;
        if(parent<0)continue;
        const auto lens=cameras.at(index).toObject();
        const double degrees=lens["perspective"].toObject()["yfov"].toDouble()*180./std::numbers::pi;
        if(lens["type"].toString()!=QStringLiteral("perspective") || !(degrees>=1. && degrees<=175.))continue;
        const auto position=location(int(i));
        if(!(position.lengthSquared()<1.e18f))continue;
        return EyeCamera{position,mount.orientation.rotatedVector({0,0,-1}),
            mount.orientation.rotatedVector({0,1,0}),degrees,parent};
    }
    return {};
}
void Model::aimCamera(const EyeCamera& start, const Pose& dragStart, float rightDegrees, float upDegrees) {
    auto& d=*data;
    const auto& node=d.nodes.at(start.joint);
    require(node.joint && dragStart.rotations.size()==d.nodes.size());
    const auto& initial=dragStart.rotations[start.joint];
    // Map the actual eye frame into the bone's parent, including any
    // intervening camera mount. Yaw about the rest up direction so repeated
    // horizontal drags while looking up do not introduce a roll.
    const auto parent=node.parent<0?QQuaternion{}:d.nodes[node.parent].orientation;
    const auto localUp=initial.conjugated().rotatedVector(parent.conjugated().rotatedVector(start.up));
    const auto rest=node.limits?node.limits->rest:d.initial.rotations[start.joint];
    const auto up=rest.rotatedVector(localUp).normalized();
    const auto right=parent.conjugated().rotatedVector(QVector3D::crossProduct(start.forward,start.up)).normalized();
    const auto yaw=QQuaternion::fromAxisAndAngle(up,-rightDegrees);
    const auto pitch=QQuaternion::fromAxisAndAngle(right,upDegrees);
    auto& rotation=d.pose.rotations[start.joint];
    const auto previous=rotation;
    rotation=rightDegrees==0.f&&upDegrees==0.f?initial:node.constrained((yaw*pitch*initial).normalized());
    if(rotation==previous)return;
    try {d.update();}
    catch(const std::invalid_argument&) {rotation=previous;d.update();}
}

void Model::resetPose() {
    setPose(defaultPose());
}

Pose Model::defaultPose() const {
    // Keep the baseline of the current editing session for Cancel and unchanged OK.
    // Older files without a saved default start from their imported rotations.
    auto pose = data->initial;
    pose.rootY=data->homeY;
    const auto list = data->root["nodes"].toArray();
    for (const auto& joint : data->joints) {
        const auto a = list.at(joint.node).toObject()["extras"].toObject()["zcDefaultRotation"].toArray();
        if (a.size() != 4 || !std::all_of(a.begin(), a.end(), [](const QJsonValue& v){ return v.isDouble(); }))
            continue;
        QQuaternion q(float(a[3].toDouble()), float(a[0].toDouble()), float(a[1].toDouble()), float(a[2].toDouble()));
        if (std::abs(q.length() - 1.f) < .001f) pose.rotations[joint.node] = q.normalized();
    }
    return pose;
}

double Model::libraryMassKg() const { return data->sampleKg; }
bool Model::hasLibraryRig() const { return data->rig>=0; }

Pose Model::onSupport(Stance stance) const {
    Pose result=data->pose;
    if(!hasLibraryRig())return result;
    // The minimum of each rendered triangle is attained at a vertex.
    // Ignore any unused vertices. One micrometre covers skinning roundoff.
    float bottom=1.e9f;
    if(stance==Stance::Sitting || stance==Stance::Driving) {
        // The seating patch includes the pelvis and the proximal thighs.
        // Cut it off halfway to the knees in the rig's forward direction so
        // shins and shoes can extend below the seat. No fixed human dimensions.
        const auto hip=location(data->joints.front().node);
        float front=hip.z();
        for(const auto& j:data->joints)
            if(j.name.startsWith("Shin."))
                front=std::max(front,(location(j.node).z()+hip.z())*.5f);
        for(auto i:data->indices) {
            const auto& p=data->vertices[i].position;
            if(p.z()<=front)bottom=std::min(bottom,p.y());
        }
        require(bottom<1.e9f);
    } else {
        for(auto i:data->indices)bottom=std::min(bottom,data->vertices[i].position.y());
    }
    if(std::abs(bottom)>1.e-6f)result.rootY-=bottom;
    return result;
}

Pose Model::stance(Stance stance) const {
    auto result=defaultPose();
    if(stance==Stance::Standing)return result;
    // Flexion in the library rig's rest frame (Y up, +Z forward). Convert
    // each angle to its own parent space before applying local joint limits.
    float hips=0, spine=0, thigh=0, shin=0, arm=0, elbow=0, inward=0;
    switch(stance) {
        case Stance::Sitting: thigh=-86;shin=82;arm=-6;elbow=-43;inward=23;break;
        case Stance::Driving: spine=-7;thigh=-87;shin=57;arm=-54;elbow=-55;inward=17;break;
        case Stance::Kneeling: shin=100;arm=-10;elbow=-30;break;
        case Stance::Climbing: spine=5;inward=9;break;
        case Stance::Walking: spine=3;inward=9;break;
        case Stance::Squatting: spine=30;thigh=-94;shin=124;arm=-111;inward=11;break;
        case Stance::Bending: spine=42;thigh=-10;shin=17;arm=-42;break;
        case Stance::Reaching: arm=-90;inward=16;break;
        case Stance::Raised: arm=-155;elbow=-15;break;
        case Stance::Lying: hips=-90;break;
        default: break;
    }
    std::vector<QQuaternion> rest(result.rotations.size());
    const auto list=data->root["nodes"].toArray();
    for(const int i:data->order) {
        const auto& node=data->nodes[i];
        const auto parent=node.parent<0?QQuaternion{}:rest[node.parent];
        const auto local=node.matrix?QQuaternion::fromRotationMatrix(node.fixed.normalMatrix()):result.rotations[i];
        rest[i]=(parent*local).normalized();
        if(!node.joint)continue;
        const auto bone=list.at(i).toObject()["name"].toString();
        const auto name=bone.section('.',0,0);
        const bool left=bone.endsWith(".L");
        float ankle=stance==Stance::Kneeling?29.f:-thigh-shin;
        // A raised knee and the opposite reaching arm form one stride.
        if(stance==Stance::Climbing) {
            thigh=left?-64:-14; shin=left?100:7; ankle=-thigh-shin;
            arm=left?-51:-131; elbow=left?-84:-32;
        } else if(stance==Stance::Walking) {
            thigh=left?-24:20; shin=left?6:16; ankle=left?8:2;
            arm=left?23:-14; elbow=left?-9:-15;
        }
        const float angle=name=="Hips"?hips:name=="Spine"?spine:name=="Thigh"?thigh:name=="Shin"?shin:
            name=="Foot"?ankle:name=="UpperArm"?arm:name=="Forearm"?elbow:0.f;
        if(angle!=0) {
            auto delta=QQuaternion::fromAxisAndAngle(parent.conjugated().rotatedVector({1,0,0}),angle);
            if(name=="UpperArm" && inward!=0)
                delta*=QQuaternion::fromAxisAndAngle(parent.conjugated().rotatedVector({0,0,1}),
                                                      left?-inward:inward);
            result.rotations[i]=node.constrained((delta*result.rotations[i]).normalized());
        }
    }
    return result;
}

void Model::setPose(const Pose& pose) {
    require(pose.rotations.size() == data->nodes.size());
    data->pose = pose;
    data->update();
}
void Model::rotate(int i, const QVector3D& axis, float degrees) {
    const auto& node = data->nodes.at(i);
    require(node.joint);
    const auto local = node.orientation.conjugated().rotatedVector(axis);
    auto before = data->pose.rotations[i];
    data->pose.rotations[i] = node.constrained((before * QQuaternion::fromAxisAndAngle(local, degrees)).normalized());
    try {
        data->update();
    } catch (const std::invalid_argument&) {
        data->pose.rotations[i] = before;
        data->update();
    }
}

void Model::moveJoint(int i, const QVector3D& target, const Pose* dragStart) {
    auto& d = *data;
    const auto parent = [&](int k) {
        const int p = d.nodes.at(k).parent;
        return p >= 0 && d.nodes[p].joint ? p : -1;
    };
    const int mid = parent(i);
    if (mid < 0)
        return;
    const int top = parent(mid);
    // Evaluate each pointer position relative to the pose at press time.
    // Only the final transform needs a full skin evaluation.
    const auto& original = dragStart ? *dragStart : d.pose;
    require(original.rotations.size() == d.nodes.size());
    const auto oldMid = original.rotations[mid];
    const auto oldTop = top >= 0 ? original.rotations[top] : QQuaternion{};
    if (dragStart) {
        d.pose = *dragStart;
        d.world();
    }
    if ((target - location(i)).lengthSquared() < 1.e-14f) {
        d.update();
        return;
    }
    try {
        auto align = [&](int k, QVector3D a, QVector3D b) {
            if (a.lengthSquared() < 1e-14f || b.lengthSquared() < 1e-14f)
                return;
            const auto q = d.nodes[k].orientation;
            auto delta = QQuaternion::rotationTo(a.normalized(), b.normalized());
            d.pose.rotations[k] = d.nodes[k].constrained((d.pose.rotations[k] * q.conjugated() * delta * q).normalized());
            d.world();
        };
        // A branch belongs to the torso or pelvis. Keep it stationary when
        // bending just an elbow or a knee, even on rigs with arbitrary names.
        if (top >= 0 && d.nodes[top].jointChildren == 1 && d.nodes[mid].jointChildren == 1) {
            // Solve in the plane of the current limb. A straight limb needs a
            // pole, chosen perpendicular to the target on its original side.
            const auto root = location(top);
            const auto a = location(mid) - root, b = location(i) - location(mid);
            const auto l = a.length(), r = b.length();
            auto dir = target - root;
            if (l > 1.e-6f && r > 1.e-6f && dir.length() > 1.e-6f) {
                const float distance = std::clamp(dir.length(), std::max(1.e-6f, std::abs(l - r)), l + r);
                dir.normalize();
                const auto old = (a + b).normalized();
                auto pole = a - QVector3D::dotProduct(a, old) * old;
                if (pole.length() < 1.e-5f)
                    pole = a;
                pole -= QVector3D::dotProduct(pole, dir) * dir;
                if (pole.length() < 1.e-6f)
                    pole = QVector3D::crossProduct(dir, std::abs(dir.x()) < .9f ? QVector3D(1, 0, 0)
                                                                                : QVector3D(0, 1, 0));
                const float x = (l * l - r * r + distance * distance) / (2.f * distance);
                align(top, a, x * dir + std::sqrt(std::max(0.f, l * l - x * x)) * pole.normalized());
            }
        }
        align(mid, location(i) - location(mid), target - location(mid));
        d.update();
    } catch (const std::invalid_argument&) {
        d.pose.rotations[mid] = oldMid;
        if (top >= 0)
            d.pose.rotations[top] = oldTop;
        d.update();
    }
}

bool Model::writeStl(const QString& path) const {
    // Match the existing ZC binary STL reader's VisCAM attribute convention.
    // Send only authored mesh triangles. Neither the camera nor the skeleton
    // overlay can contribute geometry to the snapshot.
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::NewOnly))
        return false;
    QByteArray packet("ZIMA-CAD  mm  Z-up");
    packet = packet.leftJustified(84, 0);
    qToLittleEndian(quint32(indices().size() / 3), packet.data() + 80);
    auto point = [&](int k) {
        const auto p = vertices()[indices()[k]].position;
        return QVector3D(p.x(), -p.z(), p.y()) * 1000.f;
    };
    auto flush = [&] {
        bool ok = file.write(packet) == packet.size();
        packet.resize(0);
        return ok;
    };
    packet.reserve(64 * 1024);
    for (const auto& m : materials()) {
        auto channel = [](int c) { return (c * 31 + 127) / 255; };
        const auto color = quint16(0x8000 | (channel(m.color.red()) << 10) | (channel(m.color.green()) << 5) |
                                   channel(m.color.blue()));
        for (int i = m.first; i < m.first + m.count; i += 3) {
            const auto a = point(i), b = point(i + 1), c = point(i + 2);
            const auto ab = b - a, ac = c - a;
            const auto scale = std::max(ab.length(), ac.length());
            const auto n = scale > 0 ? QVector3D::normal(ab / scale, ac / scale) : QVector3D{};
            auto offset = packet.size();
            packet.resize(offset + 50);
            char* out = packet.data() + offset;
            for (const auto& p : {n, a, b, c})
                for (int k = 0; k < 3; ++k) {
                    float value = p[k];
                    quint32 bits;
                    std::memcpy(&bits, &value, sizeof(value));
                    qToLittleEndian(bits, out);
                    out += 4;
                }
            qToLittleEndian(color, out);
            if (packet.size() >= 64000 && !flush()) {
                file.remove();
                return false;
            }
        }
    }
    if (!flush() || !file.flush()) {
        file.remove();
        return false;
    }
    return true;
}

bool Model::writeCopy(const QString& path) const {
    const auto bytes = glb();
    QFile output(path);
    if(bytes.isEmpty() || !output.open(QIODevice::WriteOnly | QIODevice::NewOnly))
        return false;
    if(output.write(bytes) == bytes.size() && output.flush())return true;
    output.remove();
    return false;
}

FigureSettings Model::settings() const {
    FigureSettings result;
    result.massKg=libraryMassKg();
    const auto meta=data->root["asset"].toObject()["extras"].toObject()["zcFigure"].toObject();
    if(meta["version"].toDouble()!=1.)return result;
    const auto weight=meta["massKg"].toDouble();
    if(weight>=0.001 && weight<=1.e9) {
        result.massKg=weight;
        result.includeMass=meta["includeMass"].toBool();
    }
    const auto poses=meta["poses"].toArray();
    // Bound the expanded pose data even for a sparse, deeply populated rig.
    require(poses.size()<=4096 && size_t(poses.size())*data->nodes.size()<=4*1024*1024);
    for(const auto& row:poses) {
        const auto object=row.toObject();
        const auto name=object["name"].toString().trimmed();
        const auto rotations=object["joints"].toObject();
        require(!name.isEmpty() && name.size()<=1024 && rotations.size()==data->joints.size());
        Pose pose=data->initial;
        if(hasLibraryRig() && object.contains("rootY"))pose.rootY=real(object["rootY"]);
        for(const auto& j:data->joints) {
            const auto a=rotations[QString::number(j.node)].toArray();
            require(a.size()==4);
            QQuaternion q(real(a.at(3)),real(a.at(0)),real(a.at(1)),real(a.at(2)));
            require(std::abs(q.length()-1.f)<.001f);
            pose.rotations[j.node]=q.normalized();
        }
        result.poses.push_back({name,std::move(pose)});
    }
    return result;
}

QByteArray Model::glb(const FigureSettings* settings) const {
    // Preserve the node indices, skin, textures, bind transforms and binary
    // animation data. Retain the imported local rotations across repeated
    // edits in optional glTF extras, independently of the current pose.
    auto root = data->root;
    if(settings) {
        auto asset=root["asset"].toObject();
        const auto previous=asset.value("extras");
        require(previous.isUndefined() || previous.isNull() || previous.isObject());
        auto extras=previous.toObject();
        require(!extras.contains("zcFigure") || extras["zcFigure"].toObject()["version"].toDouble()==1.);
        require(settings->poses.size()<=4096 && settings->poses.size()*data->nodes.size()<=4*1024*1024);
        QJsonArray rows;
        for(const auto& saved:settings->poses) {
            QJsonObject rotations;
            for(const auto& j:data->joints) {
                const auto q=saved.pose.rotations.at(j.node);
                rotations[QString::number(j.node)]=QJsonArray{q.x(),q.y(),q.z(),q.scalar()};
            }
            QJsonObject row{{"name",saved.name},{"joints",rotations}};
            if(hasLibraryRig())row["rootY"]=saved.pose.rootY;
            rows.append(row);
        }
        extras["zcFigure"]=QJsonObject{{"version",1},{"massKg",settings->massKg},
                                     {"includeMass",settings->includeMass},{"poses",rows}};
        asset["extras"]=extras;
        root["asset"]=asset;
    }
    auto list = root["nodes"].toArray();
    if(hasLibraryRig() && data->pose.rootY!=data->initial.rootY) {
        auto rig=list.at(data->rig).toObject();
        const auto translation=data->nodes[data->rig].translation;
        rig["translation"]=QJsonArray{translation.x(),data->pose.rootY,translation.z()};
        const auto previous=rig.value("extras");
        require(previous.isUndefined() || previous.isNull() || previous.isObject());
        auto extras=previous.toObject();
        extras["zcDefaultY"]=data->homeY;
        rig["extras"]=extras;
        list[data->rig]=rig;
    }
    for (const auto& j : data->joints) {
        auto n = list.at(j.node).toObject();
        auto q = data->pose.rotations[j.node];
        const auto& original = data->initial.rotations[j.node];
        const auto metadata = n.value("extras");
        if (q != original && (metadata.isUndefined() || metadata.isNull() || metadata.isObject())) {
            auto extras = metadata.toObject();
            if (!extras.contains("zcDefaultRotation")) {
                extras["zcDefaultRotation"] = QJsonArray{original.x(), original.y(), original.z(), original.scalar()};
                n["extras"] = extras;
            }
        }
        n["rotation"] = QJsonArray{q.x(), q.y(), q.z(), q.scalar()};
        list[j.node] = n;
    }
    root["nodes"] = list;
    auto json = QJsonDocument(root).toJson(QJsonDocument::Compact);
    while (json.size() % 4)
        json += ' ';
    auto bin = data->bin;
    while (bin.size() % 4)
        bin += '\0';
    if (json.size() > 16 * 1024 * 1024 || json.size() + bin.size() + 28 > 128 * 1024 * 1024)
        return {};
    QByteArray bytes;
    QBuffer file(&bytes);
    if (!file.open(QIODevice::WriteOnly))
        return {};
    auto word = [&](quint32 value) {
        const auto le = qToLittleEndian(value);
        return file.write(reinterpret_cast<const char*>(&le), 4) == 4;
    };
    const bool ok = word(0x46546c67) && word(2) && word(28 + json.size() + bin.size()) && word(json.size()) &&
                    word(0x4e4f534a) && file.write(json) == json.size() && word(bin.size()) &&
                    word(0x004e4942) && file.write(bin) == bin.size();
    return ok ? bytes : QByteArray{};
}

} // namespace zima::interchange::figure
