#pragma once
#include <zima/ui/properties_subwindow.hpp>
#include <QLabel>
#include <QVBoxLayout>

namespace zima::app {
class ProfileDetachDialog final : public ui::PropertiesSubWindow {
public:
    explicit ProfileDetachDialog(QWidget* parent):PropertiesSubWindow(tr("Skica"),parent) {
        setObjectName("profileDetachDialog");setAttribute(Qt::WA_DeleteOnClose);
        auto* text=new QLabel(tr("Take an independent copy of the source Sketch and edit it?"),this);
        text->setWordWrap(true);content_layout()->addWidget(text);
        set_initial_size({420,150});set_centered_on_show();
    }
private:
    bool submit()override{return true;}
};
}
