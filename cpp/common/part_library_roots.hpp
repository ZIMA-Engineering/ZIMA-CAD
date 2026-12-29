// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QDir>
#include <QFileInfo>
#include <filesystem>
#include <vector>

namespace zima {
// Source visibility and write access are independent. A nested writable
// source may override an ordinary read-only source, never a Part library.
class PartLibraryRoots {
    struct Root {QString path; bool read_only,library;};
    std::vector<Root> roots_;
public:
    static QString canonical(const QString& path) {
        std::error_code error;
        const auto result=std::filesystem::weakly_canonical(
            std::filesystem::path(QFileInfo(path).absoluteFilePath().toStdU16String()),error);
        return error?QFileInfo(path).absoluteFilePath():QDir::fromNativeSeparators(QString::fromStdU16String(result.u16string()));
    }
    void add(const QString& path,bool read_only,bool library) {
        if(!path.isEmpty())roots_.push_back({canonical(path),read_only,library});
    }
    void add_factory(const QString& config) {
        if(config.isEmpty())return;
        const auto base=QFileInfo(config).absoluteDir();
        for(const auto* relative:{"lib/01-ZIMA-CAD/01-SHEETMETAL","lib/01-ZIMA-CAD/02-NATIVE","lib/02-ENGINEERING-TABLES"})
            add(base.filePath(relative),true,true);
    }
    bool locked(const QString& path,bool libraries_only=false) const {
#ifdef Q_OS_WIN
        constexpr auto sensitivity=Qt::CaseInsensitive;
#else
        constexpr auto sensitivity=Qt::CaseSensitive;
#endif
        qsizetype best=-1;
        bool locked=false;
        for(const auto& [root,read_only,library]:roots_) {
            if(!library&&(libraries_only||root.size()<=best))continue;
            if(path.compare(root,sensitivity)&&!path.startsWith(root.endsWith('/')?root:root+'/',sensitivity))continue;
            if(library)return true;
            best=root.size();
            locked=read_only;
        }
        return locked;
    }
    bool protects(const std::filesystem::path& file) const {
        const auto extension=QString::fromStdU16String(file.extension().u16string()).toLower();
        if(extension!=".prtz"&&extension!=".asmz")return false;
        return locked(canonical(QString::fromStdU16String(file.u16string())));
    }
};
}
