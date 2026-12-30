// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <zima/ui/background_task.hpp>
#include <zima/workspace/catalogue_copy.hpp>
#include <functional>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

namespace zima::app {
// Open, Copy and Insert publish a single Part file or the entire Assembly
// directory at once. The caller rechecks its editing context after the worker.
inline void publish_catalogue_copy(workspace::Workspace& live,const std::filesystem::path& source,
        const workspace::CatalogueSelection& selection,const QString& working,const QString& destination,
        const QString& file,bool assembly,const std::function<bool()>& current) {
    QTemporaryDir temp(QDir(working).filePath(".zc-copy-XXXXXX"));
    if(!temp.isValid())throw std::runtime_error(temp.errorString().toStdString());
    const auto staged=temp.filePath(file);
    const auto finalPath=assembly?QDir(destination).filePath(file):destination;
    ui::run_background_task([snapshot=live,source,selection,target=std::filesystem::path(staged.toStdU16String())]()mutable{
        kernel::OcctKernel calculator;
        workspace::stage_catalogue_copy(std::move(snapshot),calculator,source,selection,target);
        return true;
    });
    if(!current()||QFileInfo::exists(destination)||QFileInfo(destination).isSymLink()||
       live.document_id_for_path(std::filesystem::path(finalPath.toStdU16String()))||
       !(assembly?QDir().rename(temp.path(),destination):QFile::rename(staged,destination)))
        throw std::runtime_error("The destination is read-only or protected.");
    if(assembly)temp.setAutoRemove(false);
}
}
