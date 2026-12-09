#pragma once
#include <zima/ui/properties_subwindow.hpp>
#include <QColor>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QKeyEvent>
#include <QPainter>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QVBoxLayout>
#include <algorithm>
#include <array>
#include <functional>

namespace zima::app {
// RGB selection is a private dialog draft. Opacity and material properties stay
// in the owning Appearance dialog and are unaffected by choosing an RGB shade.
class AppearanceColorField final : public QWidget {
public:
  explicit AppearanceColorField(bool hue, QWidget* parent):QWidget(parent),hue_(hue) {
    setMinimumSize(hue?QSize(30,180):QSize(260,180));setFocusPolicy(Qt::StrongFocus);
    setSizePolicy(hue?QSizePolicy::Fixed:QSizePolicy::Expanding,QSizePolicy::Expanding);
  }
  double h{},s{},v{};
  std::function<void(double,double)> changed;
protected:
  void paintEvent(QPaintEvent*) override {
    QPainter p(this);const auto r=rect().adjusted(1,1,-1,-1);
    if(hue_) {
      QLinearGradient g(r.topLeft(),r.bottomLeft());
      for(int i=0;i<=6;++i)g.setColorAt(i/6.,QColor::fromHsvF(i==6?0:i/6.,1,1));
      p.fillRect(r,g);
    }else {
      p.fillRect(r,QColor::fromHsvF(h,1,1));
      QLinearGradient saturation(r.topLeft(),r.topRight());saturation.setColorAt(0,Qt::white);saturation.setColorAt(1,QColor(255,255,255,0));
      p.fillRect(r,saturation);QLinearGradient value(r.topLeft(),r.bottomLeft());value.setColorAt(0,QColor(0,0,0,0));value.setColorAt(1,Qt::black);p.fillRect(r,value);
    }
    const QPointF at(r.left()+s*(r.width()-1),r.top()+(hue_?h:1-v)*(r.height()-1));
    for(int pass=0;pass<2;++pass) {
      p.setPen(QPen(pass?Qt::white:Qt::black,pass?1:3));
      if(hue_)p.drawLine(QPointF(r.left(),at.y()),QPointF(r.right(),at.y()));
      else {p.drawLine(at+QPointF(-6,0),at+QPointF(6,0));p.drawLine(at+QPointF(0,-6),at+QPointF(0,6));}
    }
    p.setPen(palette().color(hasFocus()?QPalette::Highlight:QPalette::Mid));p.drawRect(r);
  }
  void mousePressEvent(QMouseEvent* e) override {if(e->button()==Qt::LeftButton){setFocus();pick(e->position());e->accept();}}
  void mouseMoveEvent(QMouseEvent* e) override {if(e->buttons()&Qt::LeftButton)pick(e->position());}
  void keyPressEvent(QKeyEvent* e) override {
    const int dx=e->key()==Qt::Key_Right?1:e->key()==Qt::Key_Left?-1:0;
    const int dy=e->key()==Qt::Key_Down?1:e->key()==Qt::Key_Up?-1:0;
    if(!dx&&!dy){QWidget::keyPressEvent(e);return;}
    if(changed)changed(hue_?std::clamp(h+dy/359.,0.,1.):std::clamp(s+dx/100.,0.,1.),std::clamp(v-dy/100.,0.,1.));e->accept();
  }
private:
  bool hue_;
  void pick(QPointF point) {
    const auto r=rect().adjusted(1,1,-1,-1);
    const double x=std::clamp((point.x()-r.left())/(r.width()-1),0.,1.),y=std::clamp((point.y()-r.top())/(r.height()-1),0.,1.);
    if(changed)changed(hue_?y:x,1-y);
  }
};

class AppearanceColorPicker final : public ui::PropertiesSubWindow {
public:
  AppearanceColorPicker(QColor color,std::function<void(QColor)> commit,QWidget* owner)
      :PropertiesSubWindow(tr("Vybrat barvu"),owner),color_(color.isValid()?color:QColor(Qt::white)),commit_(std::move(commit)) {
    setObjectName("appearanceColorPicker");set_initial_size({480,410});
    auto* fields=new QHBoxLayout;
    shade_=new AppearanceColorField(false,this);shade_->setObjectName("appearanceColorShade");
    hue_=new AppearanceColorField(true,this);hue_->setObjectName("appearanceColorHue");
    shade_->setAccessibleName(tr("Sytost a jas"));shade_->setToolTip(tr("Sytost a jas"));
    hue_->setAccessibleName(tr("Odstín"));hue_->setToolTip(tr("Odstín"));
    fields->addWidget(shade_,1);fields->addWidget(hue_);content_layout()->addLayout(fields);
    auto* form=new QFormLayout;
    sample_=new QLabel(this);sample_->setMinimumHeight(30);form->addRow(tr("Náhled"),sample_);
    hex_=new QLineEdit(this);hex_->setObjectName("appearancePickerHex");hex_->setMaxLength(7);form->addRow(tr("Barva (#RRGGBB)"),hex_);
    auto* channels=new QHBoxLayout;
    for(int i=0;i<3;++i) {
      channels->addWidget(new QLabel(QString::fromLatin1(i==0?"R":i==1?"G":"B"),this));
      rgb_[i]=new QSpinBox(this);rgb_[i]->setRange(0,255);rgb_[i]->setObjectName(QStringLiteral("appearancePickerChannel%1").arg(i));channels->addWidget(rgb_[i]);
      connect(rgb_[i],&QSpinBox::valueChanged,this,[this]{color_=QColor(rgb_[0]->value(),rgb_[1]->value(),rgb_[2]->value());sync(true);});
    }
    form->addRow(channels);content_layout()->addLayout(form);
    connect(hex_,&QLineEdit::textEdited,this,[this](const QString& text){const QColor color(text);if(text.size()==7&&color.isValid()){color_=color;sync(true);}});
    hue_->changed=[this](double h,double){hue_->h=std::min(h,359./360.);color_=QColor::fromHsvF(hue_->h,shade_->s,shade_->v);sync(false);};
    shade_->changed=[this](double s,double v){color_=QColor::fromHsvF(hue_->h,s,v);sync(false);};
    sync(true);
  }
protected:
  bool submit() override {
    const QColor entered(hex_->text());if(hex_->text().size()!=7||!entered.isValid())return false;
    commit_(entered);return true;
  }
private:
  QColor color_;
  std::function<void(QColor)> commit_;
  AppearanceColorField *shade_{},*hue_{};
  QLabel* sample_{};QLineEdit* hex_{};std::array<QSpinBox*,3> rgb_{};
  void sync(bool use_hue) {
    if(use_hue&&color_.hsvHueF()>=0)hue_->h=color_.hsvHueF();
    shade_->h=hue_->h;shade_->s=color_.hsvSaturationF();shade_->v=color_.valueF();
    hue_->update();shade_->update();hex_->setText(color_.name());
    const int values[]{color_.red(),color_.green(),color_.blue()};
    for(int i=0;i<3;++i){const QSignalBlocker block(rgb_[i]);rgb_[i]->setValue(values[i]);}
    sample_->setStyleSheet(QStringLiteral("background:%1;border:1px solid palette(mid);").arg(color_.name()));
  }
};
}
