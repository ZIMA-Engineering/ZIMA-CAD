#pragma once
#include <functional>
#include <set>
#include <zima/document/appearance.hpp>
#include <zima/ui/properties_subwindow.hpp>
#include <zima/viewer/mesh_view.hpp>
class QComboBox;
class QListWidget;
class QLineEdit;
class QSlider;
class QSpinBox;
class QDoubleSpinBox;
class QGroupBox;
class QTableWidget;
class QPushButton;
namespace zima::app {
std::vector<kernel::NamedStyle> texture_surface_palette(const QString& folder);
class AppearanceDialog final : public ui::PropertiesSubWindow {
public:
  using Preview = std::function<void(const kernel::Appearance &)>;
  AppearanceDialog(
      kernel::Appearance value, std::string body_id,
      std::vector<kernel::NamedStyle> palette, Preview preview,
      std::function<void(const kernel::Appearance &,
                         const std::vector<kernel::NamedStyle> &)>
          commit,
      std::function<void(const std::vector<std::string> &)> inspect,
      QWidget *parent,bool whole_parts=false,std::size_t builtin_count=0);
  void select_face(const viewer::ViewerCandidate &face);
  void end_entry();
  const kernel::Appearance &pending() const { return value_; }

protected:
  bool submit() override;

private:
  kernel::Appearance value_, initial_;
  kernel::SurfaceGroup draft_group_;
  std::string body_id_, target_;
  bool armed_{}, refreshing_{}, whole_parts_{};
  std::vector<kernel::NamedStyle> palette_;
  std::size_t builtin_count_{};
  std::string palette_selection_;
  Preview preview_;
  std::function<void(const kernel::Appearance &,
                     const std::vector<kernel::NamedStyle> &)>
      commit_;
  std::function<void(const std::vector<std::string> &)> inspect_;
  std::set<std::string> inspected_;
  QComboBox *categories_{}, *save_category_{};
  QListWidget *palette_list_{};
  QLineEdit *name_{}, *color_{};
  QSlider *gloss_{}, *metal_{}, *transparency_{};
  QSpinBox *transparency_value_{};
  QGroupBox *texture_editor_{};
  QDoubleSpinBox *texture_width_{}, *texture_height_{}, *texture_rotation_{}, *texture_u_{}, *texture_v_{};
  QComboBox *texture_plane_{};
  QTableWidget *groups_{};
  QPushButton *body_button_{}, *update_color_{}, *remove_color_{};
  viewer::MeshView *sphere_{};
  kernel::SurfaceStyle &target_style();
  void load_editor();
  void editor_changed();
  void texture_changed(QObject* control);
  void preview_style();
  void refresh_palette();
  void update_palette_controls();
  void store_palette_color(bool replace);
  void remove_palette_color();
  void refresh_groups();
  void reset_draft_group();
  void remove_group(const std::string& id);
  void publish();
  void inspect_groups();
};
} // namespace zima::app
