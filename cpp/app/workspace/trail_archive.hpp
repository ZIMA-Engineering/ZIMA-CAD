#pragma once
#include "trail_scene.hpp"
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QTemporaryFile>

namespace zima::app::trail {
// UTF-8 event lines with length-prefixed compressed 3D blocks. Only the
// timeline and byte offsets stay in memory during recording and seeking.
struct Event {
    qint64 time{};
    QJsonObject data;
    qint64 offset{};
    int size{};
    int scene{-1}, camera{-1}, caption{-1}, pointer{-1}, click{-1}, selection{-1};
};

class Archive {
    static constexpr int max_line = 65536;
    static constexpr auto header = "{\"format\":\"ZIMA-CAD Trail\",\"version\":1}\n";
    std::unique_ptr<QFile> file;
    qint64 complete{};
    bool own_buffer{};

    void index(QJsonObject data, qint64 offset, int size) {
        const auto kind = data.value("kind").toString();
        const auto ms = data.value("ms").toInteger(-1);
        require(!kind.isEmpty() && ms >= duration() && ms <= 604800000 && events.size() < 2000000);
        Event event = events.empty() ? Event{} : events.back();
        event.data = std::move(data);
        event.time = ms;
        event.offset = offset;
        event.size = size;
        const int i = int(events.size());
        if (kind == "scene") event.scene = i;
        if (kind == "camera") event.camera = i;
        if (kind == "pointer" || kind == "click") event.pointer = i;
        if (kind == "click") event.click = i;
        if (kind == "selection") event.selection = i;
        if (!event.data.value("text").toString().isEmpty()) event.caption = i;
        events.push_back(std::move(event));
        complete = file->pos();
    }
public:
    std::vector<Event> events;
    qint64 duration() const { return events.empty() ? 0 : events.back().time; }
    QString path() const { return file ? file->fileName() : QString{}; }

    void begin(const QString& directory) {
        auto buffer = std::make_unique<QTemporaryFile>(QDir(directory).filePath("ZIMA-XXXXXX.trailz.part"));
        require(buffer->open() && buffer->write(header) == qstrlen(header) && buffer->flush());
        buffer->setAutoRemove(false);
        file = std::move(buffer);
        own_buffer = true;
        complete = file->pos();
        events.clear();
    }
    void append(qint64 ms, const QString& kind, QJsonObject data = {}, const QByteArray& block = {}) {
        data["kind"] = kind;
        data["ms"] = ms;
        if (!block.isEmpty()) {
            require(block.size() <= max_scene);
            data["bytes"] = block.size();
            data["sha256"] = QString::fromLatin1(QCryptographicHash::hash(block,QCryptographicHash::Sha256).toHex());
        }
        const auto line = QJsonDocument(data).toJson(QJsonDocument::Compact) + '\n';
        require(line.size() < max_line && file->write(line) == line.size());
        const auto offset = file->pos();
        if (!block.isEmpty()) require(file->write(block) == block.size() && file->putChar('\n'));
        require(file->flush());
        index(std::move(data), offset, int(block.size()));
    }
    void load(const QString& name) {
        events.clear();
        own_buffer = false;
        file = std::make_unique<QFile>(name);
        require(file->open(QIODevice::ReadOnly) && file->readLine(max_line) == header);
        const bool recover = name.endsWith(".part",Qt::CaseInsensitive);
        while (!file->atEnd()) {
            const auto line = file->readLine(max_line);
            if (recover && !line.endsWith('\n') && file->atEnd()) break;
            require(line.endsWith('\n'));
            auto data = QJsonDocument::fromJson(line).object();
            const auto size = data.value("bytes").toInteger(0);
            const auto offset = file->pos();
            require(size >= 0 && size <= max_scene && (size > 0) == (data.value("kind") == "scene"));
            if (size) {
                if (recover && file->size()-offset <= size) break;
                require(file->size()-offset > size && file->seek(offset+size) && file->read(1) == "\n");
            }
            index(std::move(data),offset,int(size));
        }
        require(!events.empty() && events.front().time==0 && events.front().data.value("kind")=="start" && (recover || events.back().data.value("kind") == "end"));
    }
    kernel::ViewerMesh scene(int i) {
        const auto& item = events.at(i);
        require(file->seek(item.offset));
        const auto block = file->read(item.size);
        require(block.size() == item.size &&
                QCryptographicHash::hash(block,QCryptographicHash::Sha256).toHex() ==
                item.data.value("sha256").toString().toLatin1());
        return decode(block);
    }
    void save(const QString& name) {
        if (QFileInfo(name) == QFileInfo(path())) return;
        QSaveFile target(name);
        require(file->seek(0) && target.open(QIODevice::WriteOnly));
        while (file->pos() < complete) {
            const auto bytes = file->read(std::min<qint64>(1048576,complete-file->pos()));
            require(!bytes.isEmpty() && target.write(bytes)==bytes.size());
        }
        if (events.back().data.value("kind") != "end") {
            const auto end = QJsonDocument(QJsonObject{{"kind","end"},{"ms",duration()}}).toJson(QJsonDocument::Compact)+'\n';
            require(target.write(end)==end.size());
        }
        require(target.commit());
        auto saved = std::make_unique<QFile>(name);
        require(saved->open(QIODevice::ReadOnly));
        if (own_buffer) file->remove();
        file = std::move(saved);
        own_buffer = false;
    }
};
}
