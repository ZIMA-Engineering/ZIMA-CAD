#pragma once
#include <zima/sketcher/equation_curve.hpp>
#include "spline_preview.hpp"
#include "file_dialog.hpp"
#include <QComboBox>
#include <QFile>
#include <QPushButton>
#include <QSaveFile>
#include <QStringConverter>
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

// Portable UTF-8 transfer of the five editor fields. A file never becomes
// a document dependency. Parsing and fitting both precede any field changes.
inline QByteArray curve_equation_text(const sketcher::CurveEquation& e) {
    return QByteArray::fromStdString("x(t) = "+e.x+"\ny(t) = "+e.y+"\nt0 = "+e.start+
        "\nt1 = "+e.end+"\n[parameters]\n"+e.parameters);
}

inline std::optional<sketcher::CurveEquation> parse_curve_equation(QByteArray text) {
    if(text.size()>8192||text.contains('\0'))return {};
    QStringDecoder decoder(QStringDecoder::Utf8,QStringConverter::Flag::Stateless);
    const QString decoded=decoder(text.replace("\r\n","\n"));
    if(decoder.hasError()||decoded.contains('\r'))return {};
    const auto lines=decoded.split('\n');
    if(lines.size()<5||lines[4].trimmed()!="[parameters]")return {};
    sketcher::CurveEquation e;
    int i=0;
    for(const auto& [key,field]:std::array<std::pair<QString,std::string*>,4>{{
        {"x(t)",&e.x},{"y(t)",&e.y},{"t0",&e.start},{"t1",&e.end}}}) {
        const auto line=lines[i++];
        const auto equals=line.indexOf('=');
        if(equals<0||line.left(equals).trimmed()!=key)return {};
        auto value=line.mid(equals+1);
        if(value.startsWith(' '))value.remove(0,1);
        *field=value.toStdString();
    }
    e.parameters=lines.mid(5).join('\n').toStdString();
    return e;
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
    std::vector<Equation> examples_;
    bool replace_fields(const Equation& e) {
        try {
            const auto geometry=sketcher::equation_geometry(e);
            const auto valid=[](const auto& text) {
                const auto q=QString::fromStdString(text);
                return !q.contains(QChar::ParagraphSeparator)&&!q.contains(QChar::LineSeparator);
            };
            if(!valid(e.x)||!valid(e.y)||!valid(e.start)||!valid(e.end)||!valid(e.parameters))return false;
            x_->setText(QString::fromStdString(e.x));
            y_->setText(QString::fromStdString(e.y));
            start_->setText(QString::fromStdString(e.start));
            end_->setText(QString::fromStdString(e.end));
            parameters_->setPlainText(QString::fromStdString(e.parameters));
            timer_.stop();
            preview_->set(geometry);
            error_->clear();
            return true;
        }catch(const std::exception&){return false;}
    }
    Equation values() const {
        return {x_->text().toStdString(),y_->text().toStdString(),
                start_->text().toStdString(),end_->text().toStdString(),parameters_->toPlainText().toStdString()};
    }
    QString curve_error(const std::exception& e) const {
        return std::string_view(e.what())=="Cannot approximate the equation to 1e-8 mm. Check the parameter range and singularities."
            ?tr("Cannot approximate the equation to 1e-8 mm. Check the parameter range and singularities.")
            :tr("Invalid curve equation or parameter range.");
    }
    void preview() {
        try {
            preview_->set(sketcher::equation_geometry(values()));
            error_->clear();
        } catch(const std::exception& e) {
            preview_->clear();
            error_->setText(curve_error(e));
        }
    }
    bool submit() override {
        timer_.stop();
        try {commit_(values());return true;}
        catch(const std::exception& e) {
            error_->setText(std::string_view(e.what())=="The equation must preserve the open or closed contour."
                ?tr("The equation must preserve the open or closed contour.")
                :curve_error(e));
            return false;
        }
    }
public:
    bool load_equation(const QString& path) {
        QFile file(path);
        if(file.open(QIODevice::ReadOnly)) {
            const auto e=parse_curve_equation(file.read(8193));
            if(file.error()==QFileDevice::NoError&&file.atEnd()&&e&&replace_fields(*e))return true;
        }
        error_->setText(tr("Cannot load this curve equation. Check the file and expressions."));
        return false;
    }
    bool save_equation(const QString& path) {
        const auto equation=values();
        try {static_cast<void>(sketcher::equation_geometry(equation));}
        catch(const std::exception& e) {
            error_->setText(curve_error(e));return false;
        }
        const auto text=curve_equation_text(equation);
        QSaveFile file(path);
        if(!file.open(QIODevice::WriteOnly)||file.write(text)!=text.size()||!file.commit()) {
            error_->setText(tr("Cannot save the curve equation."));return false;
        }
        error_->clear();return true;
    }
    EquationCurveDialog(QWidget* owner,const Equation& e,Commit commit,bool dxf=false,const QMap<QString,QString>& translations={},
                        const QString& directory={})
        :PropertiesSubWindow(tr("Curve by equation"),owner),commit_(std::move(commit)) {
        setAttribute(Qt::WA_DeleteOnClose);
        setObjectName("equationCurveDialog");
        setMinimumWidth(510);
        auto* tools=new QHBoxLayout;
        auto* library=new QComboBox(this);
        library->setObjectName("equationLibrary");
        library->setPlaceholderText(tr("Curve library"));
        library->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        const auto add=[&](QString label,Equation value){
            library->addItem(label);examples_.push_back(std::move(value));
        };
        add(tr("Wankel housing"),wankel_equation());
        add(tr("Circle involute"),{"base*(cos(t)+t*sin(t))","base*(sin(t)-t*cos(t))","0","1.2","base = 32"});
        add(tr("Archimedean spiral"),{"(inner+pitch*t/(2*pi))*cos(t)","(inner+pitch*t/(2*pi))*sin(t)",
            "0","turns*2*pi","inner = 8\npitch = 12\nturns = 3"});
        add(tr("Cycloid"),{"radius*(t-sin(t))","radius*(1-cos(t))","0","2*pi","radius = 10"});
        add(tr("Sine wave"),{"t","amplitude*sin(2*pi*t/period)","0","3*period","amplitude = 8\nperiod = 40"});
        add(tr("Ellipse"),{"major*cos(t)","minor*sin(t)","0","2*pi","major = 60\nminor = 35"});
        add(tr("Radial cam"),{"(base+lift*(1-cos(lobes*t))/2)*cos(t)","(base+lift*(1-cos(lobes*t))/2)*sin(t)",
            "0","2*pi","base = 35\nlift = 8\nlobes = 3"});
        add(tr("Hypotrochoid"),{"(outer-inner)*cos(t)+offset*cos((outer-inner)*t/inner)",
            "(outer-inner)*sin(t)-offset*sin((outer-inner)*t/inner)","0","2*pi","outer = 60\ninner = 10\noffset = 7"});
        add(tr("Catenary"),{"t","scale*(exp(t/scale)+exp(-t/scale)-2)/2",
            "-span/2","span/2","span = 120\nscale = 55"});
        add(tr("Superellipse"),{"a*cos(t)/(abs(cos(t))^n+abs(sin(t))^n)^(1/n)",
            "b*sin(t)/(abs(cos(t))^n+abs(sin(t))^n)^(1/n)","0","2*pi","a = 55\nb = 32\nn = 4"});
        add(tr("Bell nozzle profile"),{"length*t/4",
            "r0+(rin-r0)*(1-cos(pi*min(t,0)))/2+(rout-r0)*ln(1+max(t,0)^2)/ln(10)",
            "-1","3","length = 100\nrin = 25\nr0 = 10\nrout = 45"});
        add(tr("Parabolic mirror"),{"t^2/(4*focal)","t","-diameter/2","diameter/2","diameter = 100\nfocal = 45"});
        add(tr("Aspheric lens surface"),{"t^2/(radius+sqrt(radius^2-(1+k)*t^2))+a4*t^4","t",
            "-diameter/2","diameter/2","diameter = 80\nradius = 55\nk = -0.5\na4 = 0.000001"});
        library->setCurrentIndex(-1);
        connect(library,&QComboBox::activated,this,[this,library](int i) {
            if(i>=0&&i<int(examples_.size())&&!replace_fields(examples_[i]))
                error_->setText(tr("Invalid curve equation or parameter range."));
            library->setCurrentIndex(-1);
        });
        auto* load=new QPushButton(tr("Load equation…"),this);
        auto* save=new QPushButton(tr("Save equation…"),this);
        load->setObjectName("equationLoad");save->setObjectName("equationSave");
        tools->addWidget(library,1);tools->addWidget(load);tools->addWidget(save);
        content_layout()->addLayout(tools);
        connect(load,&QPushButton::clicked,this,[this,translations,directory]{
            const auto path=open_file(this,tr("Load equation…"),directory,tr("Curve equation (*.txt)"),translations);
            if(!path.isEmpty())load_equation(path);
        });
        connect(save,&QPushButton::clicked,this,[this,translations,directory]{
            const auto path=save_file(this,tr("Save equation…"),directory,tr("Curve equation (*.txt)"),"txt",translations);
            if(!path.isEmpty())save_equation(path);
        });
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
