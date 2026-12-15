#pragma once

#include <QWidget>
#include <functional>

class QComboBox;
class QPdfDocument;
class QPdfView;
class QPrinter;
class QPrintPreviewWidget;
class QSpinBox;
class QToolButton;
class QTreeWidget;

namespace zima::app {
class PdfPreviewTab final : public QWidget {
    Q_OBJECT
public:
    explicit PdfPreviewTab(const QString& path,QWidget* parent=nullptr);
    [[nodiscard]] QPdfDocument* document() const { return document_; }
    // Empty result means success. Rendering uses printer-resolution tiles;
    // the source PDF is never replaced with the interactive display image.
    [[nodiscard]] QString print_to(QPrinter& printer,bool fit_to_paper,
        const std::function<bool(int,int)>& progress={});
    // Called after the print dialog has supplied the printer and page range.
    bool print_with_progress(QPrinter& printer,bool fit_to_paper);
private:
    QString path_;
    QPdfDocument* document_{};
    QPdfView* view_{};
    QPrintPreviewWidget* preview_{};
    QTreeWidget* pages_{};
    QSpinBox* page_{};
    QToolButton* previous_{};
    QToolButton* next_{};
    QComboBox* zoom_{};
    QComboBox* print_scale_{};
    void select_page(int page);
    void synchronize_page(int page);
    void set_zoom(qreal factor);
    void print_dialog();
    void set_print_paper(QPrinter& printer) const;
    QString render_print(QPrinter& printer,bool fit_to_paper,
                         const std::function<bool(int,int)>& progress,bool preview);
};
}
