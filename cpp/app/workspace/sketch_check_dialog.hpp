#pragma once
#include "workspace_internal.hpp"
#include <zima/sketcher/sketch_check.hpp>
#include <zima/ui/properties_subwindow.hpp>
#include <zima/ui/reference_cell.hpp>
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QHeaderView>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QSignalBlocker>
#include <QTableWidget>
#include <QToolButton>
#include <QVBoxLayout>

namespace zima::app {

class SketchCheckDialog final : public ui::PropertiesSubWindow {
    using Check = sketcher::SketchCheck;
    using Action = Check::Action;
    using Kind = viewer::CandidateKind;
    Check check_;
    viewer::MeshView* view_;
    std::function<bool(const sketcher::Sketch&)> commit_;
    QTableWidget* table_{};
    QLabel* status_{};
    std::set<std::string> involved_;
    std::vector<QToolButton*> eyes_;
    std::vector<std::set<std::string>> supports_;
    std::vector<Kind> old_contract_;
    std::function<bool(const viewer::ViewerCandidate&)> old_filter_;

    void inspect(int index) {
        for (int i = 0; i < table_->rowCount(); ++i) {
            const QSignalBlocker blocker(eyes_[i]);
            eyes_[i]->setChecked(i == index);
            static_cast<ui::ReferenceCellItem*>(table_->item(i, 2))->set_inspected(i == index);
        }
        table_->viewport()->update();
        if (index < 0) {
            view_->clear_selection();
            view_->set_sketch_relation_highlights({});
            return;
        }
        table_->setCurrentCell(index, 2);
        table_->scrollToItem(table_->item(index, 2), QAbstractItemView::EnsureVisible);
        const auto& key = check_.rows[index].key;
        const auto& owner = check_.original.id;
        view_->confirm_reference(owner, key, {}, key.starts_with("dimension:") ? Kind::Dimension : Kind::SketchConstraint);
        std::set<viewer::EdgeKey> highlights;
        const auto add = [&](const auto& items) {
            for (const auto& item : items) {
                const auto& ref = item.reference;
                if (ref.owner_id != owner) continue;
                for (const auto& id : supports_[index])
                    if (!id.empty() && (ref.semantic_key == id || ref.semantic_key.ends_with(":" + id)))
                        highlights.insert({owner, ref.semantic_key, ref.instance_path});
            }
        };
        add(view_->mesh().edges);
        add(view_->mesh().points);
        add(view_->mesh().axes);
        view_->set_sketch_relation_highlights(std::move(highlights));
    }

    void update_status() {
        const bool ok = check_.solution.has_value();
        involved_.insert(check_.conflict.begin(), check_.conflict.end());
        int visible = 0;
        buttons()->button(QDialogButtonBox::Ok)->setEnabled(ok);
        status_->setText(ok ? tr("Degrees of freedom remaining: %1").arg(check_.status.remaining_degrees_of_freedom)
                            : tr("Resolve the highlighted conflict to keep the new relation."));
        for (int i = 0; i < table_->rowCount(); ++i) {
            const auto& r = check_.rows[i];
            const bool conflict = check_.conflict.contains(r.key);
            const bool removed = r.action == Action::Remove;
            const bool hidden = check_.pending && !involved_.contains(r.key);
            table_->setRowHidden(i, hidden);
            if (!hidden) table_->item(i, 0)->setText(QString::number(++visible));
            auto* item = table_->item(i, 2);
            auto font = item->font();
            font.setBold(conflict);
            font.setStrikeOut(removed);
            item->setFont(font);
            table_->cellWidget(i, 1)->setEnabled(!removed);
            if (auto* box = table_->cellWidget(i, 3)) {
                box->setEnabled(!removed);
                auto* toggle = box->findChild<QCheckBox*>();
                const QSignalBlocker guard(toggle);
                toggle->setChecked(r.action == Action::Reference);
            }
            table_->cellWidget(i, 5)->setEnabled(r.action != Action::Keep);
        }
    }

    void change(int i, Action action) {
        auto& row = check_.rows[i];
        const auto before = row.action;
        row.action = action;
        try {
            check_.evaluate();
            if (!check_.solution && check_.conflict.empty())
                throw std::invalid_argument("Sketch constraint conflicts with existing geometry");
            show_submission_error({});
        } catch (const std::exception& e) {
            row.action = before;
            check_.evaluate();
            show_submission_error(QObject::tr(e.what()));
        }
        update_status();
        inspect(i);
    }

    bool submit() override {
        if (!check_.solution) return false;
        if (!check_.changed()) return true;
        try {
            if (commit_(*check_.solution)) return true;
            show_submission_error(tr("Sketch is no longer active"));
        } catch (const std::exception& error) {
            show_submission_error(QObject::tr(error.what()));
        }
        return false;
    }

    bool eventFilter(QObject* object, QEvent* e) override {
        // Keep the draft private while allowing camera navigation and inspection.
        auto* widget = qobject_cast<QWidget*>(object);
        if (isVisible() && parentWidget() && widget && widget != this && !isAncestorOf(widget) &&
            (widget == parentWidget() || parentWidget()->isAncestorOf(widget))) {
            if (e->type() == QEvent::KeyPress) {
                if (static_cast<QKeyEvent*>(e)->key() == Qt::Key_Escape) reject();
                return true;
            }
            if (e->type() == QEvent::ShortcutOverride) { e->accept(); return true; }
            if (e->type() == QEvent::MouseButtonPress || e->type() == QEvent::MouseButtonDblClick ||
                e->type() == QEvent::MouseButtonRelease) {
                const auto* mouse = static_cast<QMouseEvent*>(e);
                if (widget != view_) return true;
                if (mouse->button() == Qt::LeftButton) {
                    if (e->type() == QEvent::MouseButtonPress) {
                        auto choices = view_->selection_candidates_at(mouse->position());
                        if (auto offer = view_->offered_candidate(); offer)
                            if (auto found = std::ranges::find_if(choices, [&](const auto& c) {
                                    return c.semantic_key == offer->semantic_key && c.owner_id == offer->owner_id;
                                }); found != choices.end()) std::iter_swap(choices.begin(), found);
                        for (const auto& c : choices) {
                            if (c.owner_id != check_.original.id) continue;
                            auto row = std::ranges::find(check_.rows, c.semantic_key, &Check::Row::key);
                            if (row == check_.rows.end()) continue;
                            const int i = static_cast<int>(row - check_.rows.begin());
                            if (table_->isRowHidden(i)) continue;
                            inspect(i);
                            break;
                        }
                    }
                    return true;
                }
            }
        }
        return PropertiesSubWindow::eventFilter(object, e);
    }

public:
    SketchCheckDialog(QWidget* parent, viewer::MeshView* view, Check check,
                      std::function<QString(sketcher::ConstraintKind)> label,
                      std::function<bool(const sketcher::Sketch&)> commit)
        : PropertiesSubWindow(tr("Sketch check"), parent), check_(std::move(check)), view_(view),
          commit_(std::move(commit)), old_contract_(view->selection_contract()), old_filter_(view->candidate_filter()) {
        setObjectName("sketchCheckDialog");
        setAttribute(Qt::WA_DeleteOnClose);
        setProperty("expandBottomTable", true);
        set_initial_size({580, 400});
        if (check_.pending) {
            auto* message = new QLabel(check_.pending_dimension.empty() ?
                tr("New constraint pending") : tr("New dimension pending"), this);
            content_layout()->addWidget(message);
        }
        table_ = new QTableWidget(static_cast<int>(check_.rows.size()), 6, this);
        table_->setObjectName("sketchCheckTable");
        table_->setHorizontalHeaderLabels({"#", "", tr("Dimensions and constraints"), tr("Reference only"), "", ""});
        table_->verticalHeader()->hide();
        table_->verticalHeader()->setDefaultSectionSize(34);
        table_->setMinimumHeight(6 * table_->verticalHeader()->defaultSectionSize()
                                 + table_->horizontalHeader()->sizeHint().height() + 2 * table_->frameWidth());
        table_->horizontalHeader()->setSectionResizeMode(QHeaderView::Fixed);
        table_->horizontalHeader()->setSectionResizeMode(2,QHeaderView::Stretch);
        table_->setColumnWidth(0,40);
        table_->setColumnWidth(3,std::max(80,table_->horizontalHeader()->sectionSizeHint(3)));
        for (const int column : {1,4,5}) table_->setColumnWidth(column,36);
        table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
        table_->setSelectionMode(QAbstractItemView::NoSelection);
        ui::install_reference_cell_delegate(table_);
        const auto& source = check_.original;
        for (int i = 0; i < table_->rowCount(); ++i) {
            const auto& row = check_.rows[i];
            const auto id = row.key.substr(row.key.find(':') + 1);
            QString text;
            if (row.key.starts_with("dimension:")) {
                const auto& d = *std::ranges::find(source.dimensions, id, &sketcher::SketchDimension::id);
                text = workspace_detail::sketch_dimension_label(d,source.plane);
                supports_.push_back({d.geometry_id,d.second_geometry_id,d.third_geometry_id,d.first_point_id,d.second_point_id});
            } else if (row.key.starts_with("constraint:")) {
                const auto& c = *std::ranges::find(source.constraints, id, &sketcher::SketchConstraint::id);
                text = label(c.kind);
                supports_.push_back({c.geometry_id,c.second_geometry_id,c.first_point_id,c.second_point_id});
            } else {
                text = tr("Fixed point");
                supports_.push_back({id});
            }
            table_->setItem(i,0,new QTableWidgetItem(QString::number(i+1)));
            auto* indicator = ui::build_reference_row_indicator([this,i] { change(i,Action::Remove); });
            ui::set_reference_row_populated(indicator,true);
            indicator->findChild<QPushButton*>()->setToolTip(tr("Remove this relation from the draft"));
            table_->setCellWidget(i,1,ui::centered_cell_widget(indicator));
            auto* item = new ui::ReferenceCellItem(text);
            item->set_reference(QString::fromStdString(row.key));
            item->setData(Qt::UserRole,QString::fromStdString(row.key));
            item->setToolTip(text + " · " + QString::fromStdString(id));
            table_->setItem(i,2,item);
            if (row.can_reference) {
                auto* box = new QCheckBox;
                box->setToolTip(tr("Keep the dimension as a measurement"));
                connect(box,&QCheckBox::toggled,this,[this,i](bool on) { change(i,on ? Action::Reference : Action::Keep); });
                table_->setCellWidget(i,3,ui::centered_cell_widget(box));
            }
            auto* eye = ui::build_reference_inspection_button(true,false,[this,i](bool on) { inspect(on ? i : -1); });
            table_->setCellWidget(i,4,ui::centered_cell_widget(eye));
            eyes_.push_back(eye);
            auto* restore = new QToolButton;
            restore->setIcon(resource_icon("undo"));
            restore->setToolTip(tr("Restore this relation"));
            connect(restore,&QToolButton::clicked,this,[this,i] { change(i,Action::Keep); });
            table_->setCellWidget(i,5,ui::centered_cell_widget(restore));
        }
        connect(table_,&QTableWidget::cellClicked,this,[this](int row,int column) {
            if (column == 0 || column == 2) inspect(row);
        });
        content_layout()->addWidget(table_,1);
        status_ = new QLabel(this);
        status_->setObjectName("sketchCheckStatus");
        status_->setWordWrap(true);
        content_layout()->addWidget(status_);
        update_status();
        view_->set_selection_contract({Kind::Dimension,Kind::SketchConstraint});
        view_->set_candidate_filter([owner = source.id](const auto& c) { return c.owner_id == owner; });
        qApp->installEventFilter(this);
        connect(this,&QDialog::finished,this,[this] {
            qApp->removeEventFilter(this);
            view_->clear_selection();
            view_->set_sketch_relation_highlights({});
            view_->set_selection_contract(old_contract_);
            view_->set_candidate_filter(old_filter_);
        });
    }
};
} // namespace zima::app
