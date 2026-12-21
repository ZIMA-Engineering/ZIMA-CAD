#pragma once
#include <QMap>
#include <QString>

class QDialog;
class QApplication;
class QWidget;

namespace zima::app {
QDialog* create_venturi_dialog(QWidget* parent, const QMap<QString,QString>& translations,
                               const QString& equation_directory);
int verify_venturi(QApplication&, QWidget&);
} // namespace zima::app
