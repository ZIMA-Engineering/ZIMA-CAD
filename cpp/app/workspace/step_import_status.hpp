#pragma once
#include <zima/kernel/step_import_progress.hpp>
#include <QObject>
#include <QString>

namespace zima::app::workspace_detail {
inline QString step_import_status(kernel::StepImportProgress::Snapshot s) {
    using Phase=kernel::StepImportProgress::Phase;
    switch(s.phase) {
    case Phase::Reading:return QObject::tr("Reading STEP file");
    case Phase::Transfer:return QObject::tr("Transferring geometry in OCCT");
    case Phase::Structure:return QObject::tr("Reading product structure");
    case Phase::Geometry:return QObject::tr("Converting geometry · parts %1/%2").arg(s.done).arg(s.total);
    case Phase::Parts:return QObject::tr("Processing parts · %1/%2").arg(s.done).arg(s.total);
    case Phase::Bodies:return QObject::tr("Preparing bodies · %1/%2").arg(s.done).arg(s.total);
    case Phase::Evaluating:return QObject::tr("Calculating part geometry");
    case Phase::Hierarchy:return QObject::tr("Building assembly hierarchy");
    case Phase::Preparing:return QObject::tr("Preparing documents");
    case Phase::Writing:return QObject::tr("Writing files · %1/%2").arg(s.done).arg(s.total);
    case Phase::Publishing:return QObject::tr("Finishing STEP import");
    }
    return {};
}
} // namespace zima::app::workspace_detail
