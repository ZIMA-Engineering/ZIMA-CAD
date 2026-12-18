#pragma once
#include <zima/kernel/geometry_kernel.hpp>
#include <QDataStream>
#include <QIODevice>
#include <zstd.h>
#include <cmath>
#include <source_location>

namespace zima::app::trail {
// Presentation data only. No kernel shapes, document paths, external resources
// or executable instructions are deserialized by the player.
constexpr int max_scene = 128 * 1024 * 1024;
inline void require(bool valid, const std::source_location& loc=std::source_location::current()) {
    if (!valid) throw std::runtime_error(std::string("Invalid trail data at ") + loc.file_name() + "#" + std::to_string(loc.line()));
}

inline QByteArray encode(const kernel::ViewerMesh& mesh) {
    QByteArray bytes;
    QDataStream out(&bytes, QIODevice::WriteOnly);
    out.setVersion(QDataStream::Qt_6_0);
    const auto count = [&](size_t n) {
        require(n <= max_scene && bytes.size() < max_scene);
        out << quint32(n);
    };
    const auto point = [&](kernel::Vec3 p) { out << p.x << p.y << p.z; };
    const auto text = [&](const std::string& value) {
        require(value.size() <= 65536);
        count(value.size());
        out.writeRawData(value.data(), int(value.size()));
    };
    const auto reference = [&](const auto& ref) {
        text(ref.owner_id);
        text(ref.semantic_key);
        text(ref.instance_path.get());
    };
    count(mesh.vertices.size());
    for (auto v : mesh.vertices) point(v);
    count(mesh.triangles.size());
    for (auto i : mesh.triangles) out << quint32(i);
    require(mesh.edges.size() <= 250000 && mesh.axes.size() <= 100000 && mesh.points.size() <= 250000);
    count(mesh.edges.size());
    for (const auto& edge : mesh.edges) {
        reference(edge.reference);
        out << edge.construction << edge.overlay << edge.infinite << edge.dash_dot << edge.parameter_seam;
        require(edge.points.size() <= (max_scene - bytes.size()) / 24);
        count(edge.points.size());
        for (auto p : edge.points) point(p);
    }
    count(mesh.points.size());
    for (const auto& p : mesh.points) {
        reference(p.reference);
        point(p.position);
        text(p.label);
        out << p.always_visible << p.construction;
    }
    count(mesh.axes.size());
    for (const auto& a : mesh.axes) {
        reference(a.reference);
        point(a.point);
        point(a.direction);
        out << a.display_length;
        text(a.label);
    }
    require(out.status() == QDataStream::Ok && bytes.size() <= max_scene);
    QByteArray compressed(qsizetype(ZSTD_compressBound(bytes.size())), Qt::Uninitialized);
    const auto size = ZSTD_compress(compressed.data(), compressed.size(), bytes.constData(), bytes.size(), 1);
    require(!ZSTD_isError(size));
    compressed.resize(qsizetype(size));
    return compressed;
}

inline kernel::ViewerMesh decode(const QByteArray& data) {
    const auto size = ZSTD_getFrameContentSize(data.constData(), data.size());
    require(size > 0 && size <= max_scene);
    QByteArray bytes(qsizetype(size), Qt::Uninitialized);
    require(ZSTD_decompress(bytes.data(), bytes.size(), data.constData(), data.size()) == size);
    QDataStream in(bytes);
    in.setVersion(QDataStream::Qt_6_0);
    kernel::ViewerMesh mesh;
    const auto count = [&](int stride, int limit) {
        quint32 n{};
        in >> n;
        require(in.status() == QDataStream::Ok && n <= quint32(limit) &&
                qint64(n)*stride <= in.device()->bytesAvailable());
        return n;
    };
    const auto point = [&]() {
        kernel::Vec3 p;
        in >> p.x >> p.y >> p.z;
        require(std::abs(p.x)<1e30 && std::abs(p.y)<1e30 && std::abs(p.z)<1e30);
        return p;
    };
    const auto text = [&]() {
        std::string value(count(1,65536), '\0');
        require(in.readRawData(value.data(), int(value.size())) == int(value.size()));
        return value;
    };
    const auto reference = [&](auto& ref) {
        ref.owner_id = text();
        ref.semantic_key = text();
        ref.instance_path = text();
    };
    mesh.vertices.resize(count(24,max_scene/24));
    for (auto& v : mesh.vertices) v = point();
    mesh.triangles.resize(count(4,max_scene/4));
    require(mesh.triangles.size()%3 == 0);
    for (auto& index : mesh.triangles) {
        in >> index;
        require(index < mesh.vertices.size());
    }
    mesh.triangle_references.append_repeated(mesh.triangles.size()/3,{});
    mesh.edges.resize(count(21,250000));
    for (auto& edge : mesh.edges) {
        reference(edge.reference);
        in >> edge.construction >> edge.overlay >> edge.infinite >> edge.dash_dot >> edge.parameter_seam;
        edge.points.resize(count(24,max_scene/24));
        for (auto& p : edge.points) p = point();
        require(!edge.infinite || edge.points.size() >= 2);
    }
    mesh.points.resize(count(42,250000));
    for (auto& p : mesh.points) {
        reference(p.reference);
        p.position = point();
        p.label = text();
        in >> p.always_visible >> p.construction;
    }
    mesh.axes.resize(count(72,100000));
    for (auto& a : mesh.axes) {
        reference(a.reference);
        a.point = point();
        a.direction = point();
        in >> a.display_length;
        require(std::abs(a.display_length)<1e30);
        a.label = text();
    }
    require(in.status() == QDataStream::Ok && in.atEnd());
    return mesh;
}
}
