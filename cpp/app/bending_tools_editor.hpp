#pragma once
#include <zima/document/bending_tools.hpp>
#include <zima/ui/properties_subwindow.hpp>
#include <QString>
#include <functional>
class QComboBox;
class QDoubleSpinBox;
class QLineEdit;
class QLabel;
class QTableWidget;
namespace zima::app {
class BendingToolPicker final:public QWidget {
public:
    using Changed=std::function<void(std::optional<document::BendingToolRecord>)>;
    BendingToolPicker(document::BendingCatalogue,QString language,
        std::optional<document::BendingToolRecord>,Changed,QWidget* parent);
    void set_context(double thickness,double radius,double k_factor,double angle,bool preserve_radius);
    void set_selection(std::optional<document::BendingToolRecord>);
    [[nodiscard]] const auto& selection()const{return selected_;}
private:
    void refresh();
    document::BendingCatalogue catalogue_;
    QString language_;
    std::optional<document::BendingToolRecord> selected_;
    Changed changed_;
    QComboBox *groups_{},*tools_{};
    QLabel* description_{};
    double thickness_{1},radius_{1},k_factor_{.5},angle_{90};
    bool preserve_radius_{};
    std::vector<document::BendingToolRecord> choices_;
};
[[nodiscard]] document::BendingCatalogue read_bending_catalogue(const QString& directory);
void write_bending_catalogue(const QString& directory,const document::BendingCatalogue&);
[[nodiscard]] QString bending_group_name(const document::BendingMaterialGroup&,const QString& language);
class BendingToolsEditor final:public ui::PropertiesSubWindow {
public:
    BendingToolsEditor(document::BendingCatalogue initial,QString language,
        std::function<void(const document::BendingCatalogue&)> commit,QWidget* parent);
private:
    bool eventFilter(QObject*,QEvent*)override;
    bool submit()override;
    void refresh_groups(const std::string& selected={});
    void refresh_thicknesses(double selected=0);
    void refresh_tools();
    void add_tool(bool copy);
    document::BendingMaterialGroup* group();
    document::BendingCatalogue pending_;
    QString language_;
    std::function<void(const document::BendingCatalogue&)> commit_;
    QComboBox *groups_{},*thicknesses_{};
    QLineEdit* group_name_{};
    QDoubleSpinBox* new_thickness_{};
    QTableWidget* table_{};
};
}
