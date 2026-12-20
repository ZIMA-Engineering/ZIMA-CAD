#pragma once
#include <zima/sketcher/equation_curve.hpp>
#include "spline_preview.hpp"
#include <zima/ui/properties_subwindow.hpp>
#include <zima/ui/unit_spin_box.hpp>
#include <QCheckBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QPlainTextEdit>
#include <QSignalBlocker>
#include <QTimer>
#include <QVBoxLayout>
#include <functional>
#include <numbers>

namespace zima::app {

inline sketcher::CurveEquation wankel_equation() {
    return {"radius*cos(t)+ecc*cos(3*t)","radius*sin(t)+ecc*sin(3*t)",
            "0","2*pi","radius = 105\necc = 15"};
}

class EquationCurveDialog final : public ui::PropertiesSubWindow {
    using Equation=sketcher::CurveEquation;
    using Commit=std::function<void(const Equation&)>;
    Commit commit_;
    QLineEdit *x_,*y_,*start_,*end_;
    QPlainTextEdit* parameters_;
    SplinePreview* preview_;
    QLabel* error_;
    QTimer timer_;
    Equation values() const {
        return {x_->text().toStdString(),y_->text().toStdString(),
                start_->text().toStdString(),end_->text().toStdString(),parameters_->toPlainText().toStdString()};
    }
    void preview() {
        try {
            preview_->set(sketcher::equation_geometry(values()));
            error_->clear();
        } catch(const std::exception&) {
            preview_->clear();
            error_->setText(tr("Invalid curve equation or parameter range."));
        }
    }
    bool submit() override {
        timer_.stop();
        try {commit_(values());return true;}
        catch(const std::exception& e) {
            error_->setText(std::string_view(e.what())=="The equation must preserve the open or closed contour."
                ?tr("The equation must preserve the open or closed contour.")
                :tr("Invalid curve equation or parameter range."));
            return false;
        }
    }
public:
    EquationCurveDialog(QWidget* owner,const Equation& e,Commit commit,bool dxf=false)
        :PropertiesSubWindow(tr("Curve by equation"),owner),commit_(std::move(commit)) {
        setAttribute(Qt::WA_DeleteOnClose);
        setObjectName("equationCurveDialog");
        setMinimumWidth(475);
        auto* form=new QFormLayout;
        timer_.setSingleShot(true);
        timer_.setInterval(160);
        connect(&timer_,&QTimer::timeout,this,[this]{preview();});
        const auto field=[&](const QString& name,const char* key,const std::string& value) {
            auto* edit=new QLineEdit(QString::fromStdString(value),this);
            edit->setObjectName(key);
            connect(edit,&QLineEdit::textChanged,this,[this]{timer_.start();});
            form->addRow(name,edit);
            return edit;
        };
        x_=field(QStringLiteral("x(t)"),"equationX",e.x);
        y_=field(QStringLiteral("y(t)"),"equationY",e.y);
        start_=field(QStringLiteral("t₀"),"equationStart",e.start);
        end_=field(QStringLiteral("t₁"),"equationEnd",e.end);
        parameters_=new QPlainTextEdit(QString::fromStdString(e.parameters),this);
        parameters_->setObjectName("equationParameters");
        parameters_->setFixedHeight(fontMetrics().height()*4+10);
        connect(parameters_,&QPlainTextEdit::textChanged,this,[this]{timer_.start();});
        form->addRow(tr("Parametry"),parameters_);
        content_layout()->addLayout(form);
        preview_=new SplinePreview(this);
        content_layout()->addWidget(preview_);
        if(dxf) {
            auto* note=new QLabel(tr("DXF stores the spline without the equation."),this);
            note->setWordWrap(true);
            content_layout()->addWidget(note);
        }
        error_=new QLabel(this);error_->setWordWrap(true);
        content_layout()->addWidget(error_);
        preview();
    }
};
}
