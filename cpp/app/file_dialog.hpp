#pragma once

#include <QString>
#include <QMap>

class QWidget;
class QImage;
class QSize;

namespace zima::app {

// Presentation only. Paths and file-dialog URLs keep their original spelling.
QString drive_display_name(const QString& path,const QString& systemLabel = {});
QString mapped_drive_name(const QString& path,const QString& localDevice);

QString open_file(QWidget* parent, const QString& caption,
                  const QString& initial_path, const QString& name_filter,
                  const QMap<QString, QString>& translations = {});
QString open_project_image(QWidget* parent, const QString& initial_path,
                           const QMap<QString, QString>& translations);
QImage project_image_preview(const QString& path, QSize bounds);
QString save_file(QWidget* parent, const QString& caption,
                  const QString& initial_path, const QString& name_filter,
                  const QString& default_suffix = {},
                  const QMap<QString, QString>& translations = {});
QString choose_directory(QWidget* parent, const QString& caption,
                         const QString& initial_path,
                         const QMap<QString, QString>& translations = {});

}  // namespace zima::app
