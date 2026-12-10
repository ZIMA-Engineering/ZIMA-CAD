#include <zima/ui/decimal_spin_box.hpp>
#include "appearance_dialog.hpp"
#include "appearance_color_picker.hpp"
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QGroupBox>
#include <QImage>
#include <QFile>
#include <QDir>
#include <QCryptographicHash>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPainter>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSlider>
#include <QSpinBox>
#include <QTableWidget>
#include <QToolButton>
#include <QUuid>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>
#include <string_view>
#include <zima/ui/reference_cell.hpp>
namespace zima::app {
namespace {
bool tread_preset(std::string_view id) {
  return id=="texture-teardrop"||id=="texture-quintet";
}
QString palette_name(const kernel::NamedStyle& value,bool builtin) {
  if(value.id=="plastic-clear")return QObject::tr("Čirý");
  if(value.id=="plastic-smoked")return QObject::tr("Kouřový");
  if(value.category=="Textury"&&value.id.starts_with("texture-"))return QObject::tr(value.name.c_str());
  return builtin?QObject::tr(value.name.c_str()):QString::fromStdString(value.name);
}
QString swatch(const kernel::SurfaceStyle &s) {
  return "background:" + QString::fromStdString(s.color) +
         ";border:1px solid #70757a;border-radius:3px;min-width:28px;";
}
QIcon style_icon(const kernel::SurfaceStyle &s) {
  if(s.texture) {
    const auto& image=*s.texture->image;
    const QImage source(image.rgb.data(),image.width,image.height,image.width*3,QImage::Format_RGB888);
    QIcon result(QPixmap::fromImage(source.scaled(44,44,Qt::IgnoreAspectRatio,Qt::SmoothTransformation)));
    result.addPixmap(result.pixmap(44,44),QIcon::Selected);return result;
  }
  QPixmap p(44, 44);
  p.fill(Qt::transparent);
  QPainter painter(&p);
  painter.setRenderHint(QPainter::Antialiasing);
  QRadialGradient g(17, 13, 30);
  QColor c(QString::fromStdString(s.color));
  g.setColorAt(0, c.lighter(s.roughness < .3 ? 220 : 135));
  g.setColorAt(.4, c);
  g.setColorAt(1, c.darker(210));
  painter.setBrush(g);
  painter.setPen(Qt::NoPen);
  painter.drawEllipse(3, 3, 38, 38);
  QIcon icon(p);
  icon.addPixmap(p,QIcon::Selected);
  return icon;
}
kernel::ViewerMesh sphere_mesh() {
  kernel::ViewerMesh mesh;
  constexpr unsigned rows = 48, cols = 96;
  constexpr double pi = 3.141592653589793;
  for (unsigned y = 0; y <= rows; ++y)
    for (unsigned x = 0; x <= cols; ++x) {
      double v = pi * y / rows, u = 2 * pi * x / cols;
      mesh.vertices.push_back(
          {std::sin(v) * std::cos(u), std::sin(v) * std::sin(u), std::cos(v)});
    }
  for (unsigned y = 0; y < rows; ++y)
    for (unsigned x = 0; x < cols; ++x) {
      auto a = y * (cols + 1) + x, b = a + cols + 1;
      mesh.triangles.insert(mesh.triangles.end(),
                            {a, b, a + 1, a + 1, b, b + 1});
      mesh.triangle_references.push_back({"preview", "sphere", {}});
      mesh.triangle_references.push_back({"preview", "sphere", {}});
    }
  return mesh;
}
} // namespace
std::vector<kernel::NamedStyle> texture_surface_palette(const QString& folder) {
  // Only immutable decoded image data are retained. The source bytes are
  // hashed on opening the palette so changed library content cannot go stale.
  static std::map<QByteArray,std::shared_ptr<const kernel::SurfaceImage>> cache;
  std::vector<kernel::NamedStyle> result;
  for(const auto& [id,name]:{std::pair{"spruce",QT_TR_NOOP("Smrk")},{"oak",QT_TR_NOOP("Dub")},
      {"beech",QT_TR_NOOP("Buk")},{"osb",QT_TR_NOOP("OSB")},
      {"carbon",QT_TR_NOOP("Carbon weave")},{"teardrop",QT_TR_NOOP("Teardrop tread")},
      {"quintet",QT_TR_NOOP("Five-bar tread")}}) {
    QFile file(QDir(folder).filePath(QString::fromUtf8(id)+".png"));
    if(!file.open(QIODevice::ReadOnly))throw std::runtime_error(QObject::tr("Nelze načíst texturu: %1").arg(file.fileName()).toStdString());
    const auto bytes=file.readAll();const auto key=QCryptographicHash::hash(bytes,QCryptographicHash::Sha256);
    auto found=cache.find(key);
    if(found==cache.end()) {
      const auto source=QImage::fromData(bytes,"PNG");
      if(source.isNull()||source.width()>2048||source.height()>2048)throw std::runtime_error(QObject::tr("Neplatný obrázek textury: %1").arg(file.fileName()).toStdString());
      auto image=source.convertToFormat(QImage::Format_RGB888);
      if(source.hasAlphaChannel()) {
        // White is the neutral multiplier for the shared View/render color map.
        // Composite the factory overlay once, then embed the ordinary RGB map.
        // Transparent texels preserve the authored base color, not body opacity.
        image.fill(Qt::white);QPainter painter(&image);painter.drawImage(0,0,source);
      }
      std::vector<std::uint8_t> rgb(std::size_t(image.width())*image.height()*3);
      for(int y=0;y<image.height();++y)std::copy_n(image.constScanLine(y),image.width()*3,rgb.data()+std::size_t(y)*image.width()*3);
      if(cache.size()>=8)cache.erase(cache.begin());
      found=cache.emplace(key,document::make_surface_image(image.width(),image.height(),std::move(rgb))).first;
    }
    kernel::SurfaceStyle style{"#FFFFFF",.8,0};style.texture.emplace();style.texture->image=found->second;
    if(std::string_view(id)=="carbon") {style.texture->size_mm={40,40};style.roughness=.35;}
    if(std::string_view(id)=="teardrop"||std::string_view(id)=="quintet")style.texture->size_mm={60,60};
    result.push_back({std::string("texture-")+id,name,"Textury",std::move(style)});
  }
  return result;
}
AppearanceDialog::AppearanceDialog(
    kernel::Appearance value, std::string body_id,
    std::vector<kernel::NamedStyle> palette, Preview preview,
    std::function<void(const kernel::Appearance &,
                       const std::vector<kernel::NamedStyle> &)>
        commit,
    std::function<void(const std::vector<std::string> &)> inspect,
    QWidget *parent,bool whole_parts,std::size_t builtin_count)
    : PropertiesSubWindow(tr("Barvy a vzhled"), parent),
      value_(std::move(value)), initial_(value_), body_id_(std::move(body_id)),
      palette_(std::move(palette)), preview_(std::move(preview)),
      commit_(std::move(commit)), inspect_(std::move(inspect)),whole_parts_(whole_parts) {
  builtin_count_=std::min(builtin_count,palette_.size());
  setObjectName("bodyColorPropertiesDialog");
  set_initial_size({600, 760});
  setMinimumSize(480, 500);
  auto *top = new QHBoxLayout;
  auto *left = new QVBoxLayout;
  categories_ = new QComboBox(this);
  categories_->setObjectName("appearanceCategory");
  for (const auto *c : {QT_TR_NOOP("Základní barvy"), QT_TR_NOOP("Plasty"), QT_TR_NOOP("Laky"), QT_TR_NOOP("Kovy"), QT_TR_NOOP("RAL"), QT_TR_NOOP("Textury"), QT_TR_NOOP("Vlastní")})
    categories_->addItem(tr(c), QString::fromUtf8(c));
  for (const auto &p : palette_)
    if (categories_->findData(QString::fromStdString(p.category)) < 0)
      categories_->addItem(QString::fromStdString(p.category), QString::fromStdString(p.category));
  left->addWidget(categories_);
  palette_list_ = new QListWidget(this);
  palette_list_->setObjectName("appearancePalette");
  palette_list_->setViewMode(QListView::IconMode);
  palette_list_->setIconSize({44, 44});
  palette_list_->setGridSize({86, 64});
  palette_list_->setSpacing(0);
  palette_list_->setResizeMode(QListView::Adjust);
  palette_list_->setMinimumHeight(165);
  left->addWidget(palette_list_);
  top->addLayout(left, 2);
  sphere_ = new viewer::MeshView(this);
  sphere_->setObjectName("appearanceSpherePreview");
  sphere_->setMinimumSize(150, 150);
  sphere_->setMaximumSize(205, 205);
  sphere_->set_display_mode(viewer::DisplayMode::Shaded);
  sphere_->set_mesh(sphere_mesh());
  top->addWidget(sphere_, 1);
  content_layout()->addLayout(top);
  auto *editor = new QFormLayout;
  name_ = new QLineEdit(this);
  name_->setObjectName("appearanceName");
  color_ = new QLineEdit(this);
  color_->setObjectName("appearanceColor");
  color_->setMaxLength(7);
  gloss_ = new QSlider(Qt::Horizontal, this);
  gloss_->setObjectName("appearanceGloss");
  gloss_->setRange(0, 96);
  metal_ = new QSlider(Qt::Horizontal, this);
  metal_->setObjectName("appearanceMetallic");
  metal_->setRange(0, 100);
  editor->addRow(tr("Název vzhledu"), name_);
  auto* color_row=new QHBoxLayout;
  color_row->addWidget(color_);
  auto* choose_color=new QPushButton(tr("Vybrat barvu…"),this);
  choose_color->setObjectName("appearanceChooseColor");
  color_row->addWidget(choose_color);
  editor->addRow(tr("Barva (#RRGGBB)"), color_row);
  connect(choose_color,&QPushButton::clicked,this,[this] {
    auto* picker=new AppearanceColorPicker(QColor(color_->text()),[this](QColor color) {
      color_->setText(color.name(QColor::HexRgb));editor_changed();
    },parentWidget());
    picker->setAttribute(Qt::WA_DeleteOnClose);
    setEnabled(false);
    connect(picker,&QDialog::finished,this,[this]{setEnabled(true);raise();});
    connect(this,&QObject::destroyed,picker,&QWidget::close);
    picker->show();
  });
  auto* transparency_row=new QHBoxLayout;
  transparency_=new QSlider(Qt::Horizontal,this);
  transparency_->setObjectName("appearanceTransparency");
  transparency_->setRange(0,100);
  transparency_value_=new QSpinBox(this);
  transparency_value_->setObjectName("appearanceTransparencyValue");
  transparency_value_->setRange(0,100);
  transparency_value_->setSuffix(" %");
  transparency_->setToolTip(tr("0 % = neprůhledné, 100 % = zcela průhledné"));
  transparency_value_->setToolTip(transparency_->toolTip());
  transparency_row->addWidget(transparency_,1);
  transparency_row->addWidget(transparency_value_);
  editor->addRow(tr("Průhlednost"),transparency_row);
  editor->addRow(tr("Lesk: matný → leštěný"), gloss_);
  editor->addRow(tr("Kovový charakter"), metal_);
  content_layout()->addLayout(editor);
  texture_editor_=new QGroupBox(tr("Textura"),this);
  auto* texture_form=new QFormLayout(texture_editor_);
  const auto number=[&](const char* name,double minimum,double maximum,const QString& suffix) {
    auto* value=new ui::DecimalDoubleSpinBox(texture_editor_);value->setObjectName(name);
    value->setDecimals(3);value->setRange(minimum,maximum);value->setSuffix(suffix);
    connect(value,&QDoubleSpinBox::valueChanged,this,[this,value]{texture_changed(value);});return value;
  };
  texture_width_=number("textureWidth",.001,1e9," mm");texture_height_=number("textureHeight",.001,1e9," mm");
  auto* size=new QHBoxLayout;size->addWidget(texture_width_);size->addWidget(new QLabel("×",this));size->addWidget(texture_height_);
  texture_form->addRow(tr("Velikost vzoru"),size);
  texture_rotation_=number("textureRotation",-360,360,QString::fromUtf8("°"));
  texture_plane_=new QComboBox(texture_editor_);texture_plane_->setObjectName("texturePlane");texture_plane_->addItems({"XY","XZ","YZ"});
  texture_plane_->setToolTip(tr("Rovinné promítání v souřadnicích dílu. Na zakřivené ploše se vzor promítá, nerozbaluje."));
  connect(texture_plane_,&QComboBox::currentIndexChanged,this,[this]{texture_changed(texture_plane_);});
  auto* orientation=new QHBoxLayout;orientation->addWidget(texture_rotation_);orientation->addWidget(texture_plane_);
  texture_form->addRow(tr("Natočení a rovina"),orientation);
  texture_u_=number("textureOffsetU",-1e9,1e9," mm");texture_v_=number("textureOffsetV",-1e9,1e9," mm");
  auto* offset=new QHBoxLayout;offset->addWidget(texture_u_);offset->addWidget(texture_v_);
  texture_form->addRow(tr("Posun U / V"),offset);
  auto* remove_texture=new QPushButton(tr("Odebrat texturu"),texture_editor_);remove_texture->setObjectName("removeTexture");
  connect(remove_texture,&QPushButton::clicked,this,[this]{target_style().texture.reset();load_editor();refresh_groups();publish();});
  texture_form->addRow(remove_texture);content_layout()->addWidget(texture_editor_);
  auto *save_row = new QHBoxLayout;
  save_category_ = new QComboBox(this);
  save_category_->setObjectName("appearanceSaveCategory");
  save_category_->setEditable(true);
  for (int i = 0; i < categories_->count(); ++i)
    save_category_->addItem(categories_->itemText(i), categories_->itemData(i));
  save_category_->setCurrentText(tr("Vlastní"));
  save_row->addWidget(save_category_);
  auto *save = new QPushButton(tr("Přidat do palety"), this);
  save->setObjectName("appearanceAddColor");
  save_row->addWidget(save);
  content_layout()->addLayout(save_row);
  auto* palette_actions=new QHBoxLayout;
  update_color_=new QPushButton(tr("Uložit změny barvy"),this);
  update_color_->setObjectName("appearanceUpdateColor");
  update_color_->setToolTip(tr("Upravit vybranou vlastní barvu v paletě. Uložené díly se nezmění."));
  remove_color_=new QPushButton(tr("Smazat z palety"),this);
  remove_color_->setObjectName("appearanceRemoveColor");
  remove_color_->setToolTip(tr("Odebrat pouze vzorek z palety. Barvy uložené v dílech zůstanou zachovány."));
  palette_actions->addWidget(update_color_);palette_actions->addWidget(remove_color_);
  content_layout()->addLayout(palette_actions);
  body_button_ = new QPushButton(whole_parts_?tr("Vybrané díly — společný vzhled"):tr("Těleso — základní vzhled"), this);
  body_button_->setObjectName("appearanceBody");
  auto* defaults=new QPushButton(tr("Obnovit vzhled tělesa"),this);
  defaults->setObjectName("appearanceDefaults");
  defaults->setToolTip(tr("Obnovit základní vzhled tělesa a odstranit jeho skupiny ploch. Paleta se nezmění."));
  auto* body_row=new QHBoxLayout;body_row->addWidget(body_button_,1);body_row->addWidget(defaults);
  content_layout()->addLayout(body_row);
  auto *header = new QHBoxLayout;
  header->addWidget(new QLabel(tr("Skupiny ploch"), this));
  header->addStretch();
  content_layout()->addLayout(header);
  groups_ = new QTableWidget(this);
  groups_->setObjectName("appearanceGroups");
  groups_->setColumnCount(6);
  groups_->setHorizontalHeaderLabels({tr("Č."),QString{},tr("Název"),tr("Vzhled"),
                                      tr("Plochy — kliknutím vybírat"),tr("Oko")});
  groups_->setSelectionMode(QAbstractItemView::NoSelection);
  groups_->setEditTriggers(QAbstractItemView::CurrentChanged|QAbstractItemView::SelectedClicked|QAbstractItemView::EditKeyPressed);
  groups_->verticalHeader()->hide();
  groups_->horizontalHeader()->setSectionResizeMode(4, QHeaderView::Stretch);
  groups_->setColumnWidth(0,35);groups_->setColumnWidth(1,42);
  groups_->setColumnWidth(2,125);groups_->setColumnWidth(3,60);groups_->setColumnWidth(5,42);
  for(const int column:{0,1,3,5})groups_->horizontalHeader()->setSectionResizeMode(column,QHeaderView::Fixed);
  for(const int column:{0,3,5})
    groups_->setColumnWidth(column,std::max(groups_->columnWidth(column),
        groups_->fontMetrics().horizontalAdvance(groups_->horizontalHeaderItem(column)->text())+18));
  groups_->setMinimumHeight(120);
  ui::install_reference_cell_delegate(groups_);
  content_layout()->addWidget(groups_);
  if(whole_parts_) {
    for(int i=0;i<header->count();++i)if(auto* widget=header->itemAt(i)->widget())widget->hide();
    groups_->hide();defaults->hide();defaults->setEnabled(false);
  }
  connect(categories_, &QComboBox::currentTextChanged, this,
          [this] { refresh_palette(); });
  connect(palette_list_, &QListWidget::itemClicked, this,
          [this](QListWidgetItem *item) {
            const auto index = item->data(Qt::UserRole).toInt();
            palette_selection_=palette_.at(index).id;
            if(std::size_t(index)<builtin_count_&&tread_preset(palette_selection_))
              target_style().texture=palette_.at(index).style.texture;
            else target_style() = palette_.at(index).style;
            name_->setText(palette_name(palette_[index],index<builtin_count_));
            save_category_->setCurrentIndex(save_category_->findData(QString::fromStdString(palette_[index].category)));
            update_palette_controls();
            load_editor();
            publish();
            refresh_groups();
          });
  connect(color_, &QLineEdit::textEdited, this, [this] { editor_changed(); });
  connect(gloss_, &QSlider::valueChanged, this, [this] { editor_changed(); });
  connect(metal_, &QSlider::valueChanged, this, [this] { editor_changed(); });
  connect(transparency_,&QSlider::valueChanged,transparency_value_,&QSpinBox::setValue);
  connect(transparency_value_,&QSpinBox::valueChanged,transparency_,&QSlider::setValue);
  connect(transparency_,&QSlider::valueChanged,this,[this]{editor_changed();});
  connect(body_button_, &QPushButton::clicked, this, [this] {
    target_.clear();
    armed_ = false;
    load_editor();
    refresh_groups();
  });
  connect(save, &QPushButton::clicked, this, [this] { store_palette_color(false); });
  connect(update_color_, &QPushButton::clicked, this, [this] { store_palette_color(true); });
  connect(remove_color_, &QPushButton::clicked, this, [this] { remove_palette_color(); });
  palette_list_->setContextMenuPolicy(Qt::CustomContextMenu);
  connect(palette_list_,&QListWidget::customContextMenuRequested,this,[this](QPoint at) {
    auto* item=palette_list_->itemAt(at);if(!item)return;
    const auto index=item->data(Qt::UserRole).toUInt();
    const auto id=palette_.at(index).id;
    QMenu menu(this);auto* remove=menu.addAction(tr("Smazat z palety"));
    remove->setObjectName("appearanceRemoveColorAction");remove->setEnabled(index>=builtin_count_);
    if(menu.exec(palette_list_->viewport()->mapToGlobal(at))==remove) {
      palette_selection_=id;remove_palette_color();
    }
  });
  connect(defaults,&QPushButton::clicked,this,[this] {
    std::erase_if(value_.groups,[this](const auto& g){return g.body_id==body_id_;});
    target_.clear();
    if(body_id_.empty())value_.body={};else value_.bodies.erase(body_id_);
    reset_draft_group();end_entry();load_editor();refresh_groups();publish();
  });
  connect(groups_, &QTableWidget::itemChanged, this,
          [this](QTableWidgetItem *item) {
            if (refreshing_ || item->column() != 2)
              return;
            const auto id = item->data(Qt::UserRole).toString().toStdString();
            if(id==draft_group_.id&&!item->text().trimmed().isEmpty())draft_group_.name=item->text().trimmed().toStdString();
            for (auto &g : value_.groups)
              if (g.id == id && !item->text().trimmed().isEmpty())
                g.name = item->text().trimmed().toStdString();
          });
  connect(groups_, &QTableWidget::cellClicked, this, [this](int row, int col) {
    if (col != 4)
      return;
    target_ =
        groups_->item(row, 2)->data(Qt::UserRole).toString().toStdString();
    armed_ = true;
    refresh_groups();
    load_editor();
  });
  groups_->setContextMenuPolicy(Qt::CustomContextMenu);
  connect(groups_,&QTableWidget::customContextMenuRequested,this,[this](QPoint at) {
    const int row=groups_->rowAt(at.y());if(row<0)return;
    const auto id=groups_->item(row,2)->data(Qt::UserRole).toString().toStdString();
    if(id==draft_group_.id)return;
    QMenu menu(this);auto* remove=menu.addAction(tr("Smazat skupinu"));
    if(menu.exec(groups_->viewport()->mapToGlobal(at))==remove)remove_group(id);
  });
  connect(this, &QDialog::rejected, this, [this] {
    end_entry();
    if (preview_)
      preview_(initial_);
  });
  reset_draft_group();refresh_palette();
  load_editor();
  refresh_groups();
}
kernel::SurfaceStyle &AppearanceDialog::target_style() {
  if(!target_.empty()&&target_==draft_group_.id)return draft_group_.style;
  if (!target_.empty())
    for (auto &g : value_.groups)
      if (g.id == target_)
        return g.style;
  if (body_id_.empty())
    return value_.body;
  return value_.bodies.try_emplace(body_id_, value_.body).first->second;
}
void AppearanceDialog::load_editor() {
  refreshing_ = true;
  const auto s = target_style();
  const QColor color(QString::fromStdString(s.color));
  color_->setText(color.name(QColor::HexRgb));
  transparency_->setValue(qRound((1-color.alphaF())*100));
  gloss_->setValue(qRound((1 - s.roughness) * 100));
  metal_->setValue(qRound(s.metallic * 100));
  texture_editor_->setVisible(s.texture.has_value());
  if(s.texture) {
    texture_width_->setValue(s.texture->size_mm[0]);texture_height_->setValue(s.texture->size_mm[1]);
    texture_rotation_->setValue(s.texture->rotation_degrees);texture_plane_->setCurrentIndex(s.texture->plane);
    texture_u_->setValue(s.texture->offset_mm[0]);texture_v_->setValue(s.texture->offset_mm[1]);
  }
  preview_style();
  body_button_->setIcon(
      style_icon(body_id_.empty() ? value_.body : value_.bodies.at(body_id_)));
  refreshing_ = false;
}
void AppearanceDialog::editor_changed() {
  if (refreshing_)
    return;
  QColor color(color_->text());
  if (!color.isValid())
    return;
  auto &s = target_style();
  const QColor previous(QString::fromStdString(s.color));
  color.setAlpha(previous.alpha());
  if(transparency_->value()!=qRound((1-previous.alphaF())*100))
    color.setAlpha(qRound(255*(100-transparency_->value())/100.0));
  // Changing one control must not round untouched values from CLI/native data.
  if (QColor(QString::fromStdString(s.color)) != color)
    s.color = color.name(QColor::HexArgb).toStdString();
  if (gloss_->value() != qRound((1-s.roughness)*100))
    s.roughness = 1-gloss_->value()/100.0;
  if (metal_->value() != qRound(s.metallic*100))
    s.metallic = metal_->value()/100.0;
  preview_style();
  body_button_->setIcon(
      style_icon(body_id_.empty() ? value_.body : value_.bodies.at(body_id_)));
  refresh_groups();
  publish();
}
void AppearanceDialog::publish() {
  if (preview_)
    preview_(value_);
}
void AppearanceDialog::preview_style() {
  auto style=target_style();
  if(style.texture)style.texture->frame={150,0,0,0,0,150,0,0,0,0,150,0};
  sphere_->set_body_surface_styles(std::move(style));
}
void AppearanceDialog::texture_changed(QObject* control) {
  if(refreshing_||!target_style().texture)return;
  auto& t=*target_style().texture;
  if(control==texture_width_)t.size_mm[0]=texture_width_->value();
  if(control==texture_height_)t.size_mm[1]=texture_height_->value();
  if(control==texture_rotation_)t.rotation_degrees=texture_rotation_->value();
  if(control==texture_plane_)t.plane=texture_plane_->currentIndex();
  if(control==texture_u_)t.offset_mm[0]=texture_u_->value();
  if(control==texture_v_)t.offset_mm[1]=texture_v_->value();
  preview_style();refresh_groups();publish();
}
void AppearanceDialog::refresh_palette() {
  palette_list_->clear();
  for (std::size_t i = 0; i < palette_.size(); ++i) {
    const auto &p = palette_[i];
    if (QString::fromStdString(p.category) != categories_->currentData().toString())
      continue;
    auto *item = new QListWidgetItem(
        style_icon(p.style), palette_name(p,i<builtin_count_), palette_list_);
    item->setData(Qt::UserRole, static_cast<int>(i));
    auto tooltip=palette_name(p,i<builtin_count_);
    if(i<builtin_count_&&tread_preset(p.id))
      tooltip+='\n'+tr("Adds the pattern while preserving the current color and finish.");
    tooltip+='\n'+(i<builtin_count_?tr("Výchozí barva — lze ji použít nebo přidat vlastní kopii."):tr("Vlastní barva — lze ji upravit nebo smazat z palety."));
    if(p.category=="RAL") {
      tooltip+='\n'+tr("Approximate screen color. Use a physical RAL sample for paint matching.");
      if(p.id=="ral-3024")tooltip+='\n'+tr("Fluorescent appearance is not simulated.");
    }
    item->setToolTip(tooltip);
    if(p.id==palette_selection_)palette_list_->setCurrentItem(item);
  }
  if(!palette_list_->currentItem())palette_selection_.clear();
  update_palette_controls();
}
void AppearanceDialog::update_palette_controls() {
  const auto found=std::ranges::find(palette_,palette_selection_,&kernel::NamedStyle::id);
  const bool custom=found!=palette_.end()&&std::size_t(found-palette_.begin())>=builtin_count_;
  update_color_->setEnabled(custom);remove_color_->setEnabled(custom);
}
void AppearanceDialog::store_palette_color(bool replace) {
  if(name_->text().trimmed().isEmpty()||save_category_->currentText().trimmed().isEmpty()||!QColor(color_->text()).isValid())return;
  const auto found=std::ranges::find(palette_,palette_selection_,&kernel::NamedStyle::id);
  if(replace&&(found==palette_.end()||std::size_t(found-palette_.begin())<builtin_count_))return;
  const auto label=save_category_->currentText().trimmed();
  const auto index=save_category_->findText(label);
  const auto category=index>=0?save_category_->itemData(index).toString():label;
  kernel::NamedStyle color{replace?found->id:QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString(),
      name_->text().trimmed().toStdString(),category.toStdString(),target_style()};
  const auto id=color.id;
  if(replace)*found=std::move(color);else palette_.push_back(std::move(color));
  if(categories_->findData(category)<0)categories_->addItem(label,category);
  if(save_category_->findData(category)<0)save_category_->addItem(label,category);
  categories_->setCurrentIndex(categories_->findData(category));
  palette_selection_=id;refresh_palette();
}
void AppearanceDialog::remove_palette_color() {
  const auto found=std::ranges::find(palette_,palette_selection_,&kernel::NamedStyle::id);
  if(found==palette_.end()||std::size_t(found-palette_.begin())<builtin_count_)return;
  palette_.erase(found);palette_selection_.clear();refresh_palette();
}
void AppearanceDialog::refresh_groups() {
  refreshing_ = true;
  groups_->setRowCount(0);
  for (std::size_t index=0;index<=value_.groups.size();++index) {
    const auto& g=index==value_.groups.size()?draft_group_:value_.groups[index];
    if (g.body_id != body_id_)
      continue;
    const int row = groups_->rowCount();
    groups_->insertRow(row);
    auto* number=new QTableWidgetItem(QString::number(row+1));number->setFlags(Qt::ItemIsEnabled);groups_->setItem(row,0,number);
    auto* indicator=ui::build_reference_row_indicator([this,id=g.id]{remove_group(id);});
    indicator->setObjectName("appearanceGroupIndicator");
    indicator->setToolTip(g.faces.empty()?tr("Plochy — kliknutím vybírat"):tr("Smazat skupinu včetně přiřazení ploch."));
    if(auto* remove=indicator->findChild<QPushButton*>())remove->setToolTip(tr("Smazat skupinu včetně přiřazení ploch."));
    ui::set_reference_row_populated(indicator,!g.faces.empty());
    groups_->setCellWidget(row,1,ui::centered_cell_widget(indicator));
    groups_->setRowHeight(row,40);
    auto *label = new QTableWidgetItem(QString::fromStdString(g.name));
    label->setData(Qt::UserRole, QString::fromStdString(g.id));
    groups_->setItem(row, 2, label);
    auto *color = new QPushButton(groups_);
    color->setStyleSheet(swatch(g.style));
    if(g.style.texture)color->setIcon(style_icon(g.style));
    connect(color, &QPushButton::clicked, this, [this, id = g.id] {
      target_ = id;
      armed_ = false;
      load_editor();
      refresh_groups();
    });
    groups_->setCellWidget(row, 3, color);
    auto *references =
        new ui::ReferenceCellItem(tr("%1 ploch · vybrat…").arg(g.faces.size()));
    references->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
    if(!g.faces.empty())references->set_reference(QString::fromStdString(g.id));
    references->set_active_input(armed_ && target_ == g.id);
    references->set_inspected(inspected_.contains(g.id));
    groups_->setItem(row, 4, references);
    auto *eye = ui::build_reference_inspection_button(
        !g.faces.empty(), inspected_.contains(g.id),
        [this, id = g.id](bool on) {
          if (on)
            inspected_.insert(id);
          else
            inspected_.erase(id);
          inspect_groups();
          refresh_groups();
        });
    groups_->setCellWidget(row, 5, ui::centered_cell_widget(eye));
  }
  refreshing_ = false;
}
void AppearanceDialog::reset_draft_group() {
  draft_group_={};draft_group_.id=QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString();
  const auto count=std::ranges::count(value_.groups,body_id_,&kernel::SurfaceGroup::body_id);
  draft_group_.name=tr("Skupina %1").arg(count+1).toStdString();draft_group_.body_id=body_id_;
  const auto body=value_.bodies.find(body_id_);draft_group_.style=body==value_.bodies.end()?value_.body:body->second;
}
void AppearanceDialog::remove_group(const std::string& id) {
  if(id==draft_group_.id)return;
  std::erase_if(value_.groups,[&](const auto& g){return g.id==id;});inspected_.erase(id);
  if(target_==id){target_.clear();armed_=false;}
  refresh_groups();inspect_groups();load_editor();publish();
}
void AppearanceDialog::select_face(const viewer::ViewerCandidate &face) {
  if (whole_parts_ || !armed_ || target_.empty() || face.kind != viewer::CandidateKind::Face ||
      face.geometry != viewer::CandidateGeometry::Display)
    return;
  const auto key = face.owner_id + "::" + face.semantic_key;
  if(target_==draft_group_.id){value_.groups.push_back(draft_group_);reset_draft_group();}
  for (auto &g : value_.groups)
    std::erase(g.faces, key);
  for (auto &g : value_.groups)
    if (g.id == target_)
      g.faces.push_back(key);
  refresh_groups();
  inspect_groups();
  publish();
}
void AppearanceDialog::inspect_groups() {
  std::vector<std::string> faces;
  for (const auto &g : value_.groups)
    if (inspected_.contains(g.id))
      faces.insert(faces.end(), g.faces.begin(), g.faces.end());
  if (inspect_)
    inspect_(faces);
}
void AppearanceDialog::end_entry() {
  armed_ = false;
  inspected_.clear();
  inspect_groups();
  refresh_groups();
}
bool AppearanceDialog::submit() {
  if (!QColor(color_->text()).isValid())
    throw std::invalid_argument("Neplatná barva");
  document::validate_appearance(value_);
  commit_(value_, palette_);
  end_entry();
  return true;
}
} // namespace zima::app
