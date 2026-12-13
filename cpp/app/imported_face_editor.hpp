#pragma once
#include "resource_icon.hpp"
#include "sketch_confirmation_controls.hpp"
#include <zima/ui/properties_subwindow.hpp>
#include <zima/viewer/mesh_view.hpp>
#include <QDialogButtonBox>
#include <QMouseEvent>
#include <QPushButton>
#include <QToolButton>
#include <QVBoxLayout>

namespace zima::app {
class ImportedFaceEditor final : public ui::PropertiesSubWindow {
    using Candidate=viewer::ViewerCandidate;
    using Keys=std::set<std::string>;
public:
    ImportedFaceEditor(viewer::MeshView* view,std::string owner,std::string instance,
            std::function<bool(const Keys&)> commit,QWidget* parent)
        : PropertiesSubWindow(tr("Edit imported faces"),parent),view_(view),
          owner_(std::move(owner)),instance_(std::move(instance)),commit_(std::move(commit)) {
        setObjectName("importedFaceEditor");
        setAttribute(Qt::WA_DeleteOnClose);
        const auto tool=[&](const QString& name,const QIcon& icon,const QString& text) {
            auto* b=new QToolButton(this);b->setObjectName(name);
            b->setIcon(icon);b->setText(text);b->setToolTip(text);
            b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
            b->setCheckable(true);b->setAutoExclusive(true);return b;
        };
        auto* row=new QHBoxLayout;
        auto* select=tool("selectImportedFace",resource_icon("select"),tr("Select face"));
        select->setChecked(true);row->addWidget(select);
        erase_=tool("eraseImportedFace",resource_icon("dialog-cancel"),tr("Delete face"));
        row->addWidget(erase_);row->addStretch();
        content_layout()->addLayout(row);
        info_=new QLabel(this);info_->setWordWrap(true);
        content_layout()->addWidget(info_);update_info();
        set_initial_size({380,170});
        connect(erase_,&QToolButton::clicked,this,[this]{erase_selected();});
        // Use the same in-view confirmation controls and submission path as Sketcher.
        for(bool accept:{true,false}) {
            auto* b=buttons()->button(accept?QDialogButtonBox::Ok:QDialogButtonBox::Cancel);
            auto* action=new QAction(b->text(),this);
            connect(action,&QAction::triggered,b,&QPushButton::click);
            auto* overlay=new SketchViewActionButton(action,accept,view_);
            overlay->setObjectName(accept?"importFaceOk":"importFaceCancel");
            (accept?ok_:cancel_)=overlay;
            overlay->show();overlay->raise();
        }
        position_buttons();
        old_filter_=view_->selection_filter();
        view_->clear_selection();
        arm();
        view_->installEventFilter(this);
        connect(this,&QDialog::finished,this,[this] {
            view_->removeEventFilter(this);
            for(auto* button:{ok_,cancel_}) {button->hide();button->deleteLater();}
            view_->set_candidate_filter({});view_->set_inspected_faces({});
            view_->set_result_face_selection(false);view_->set_selection_filter(old_filter_);
        });
    }
private:
    viewer::MeshView* view_;
    std::string owner_,instance_;
    std::function<bool(const Keys&)> commit_;
    QToolButton* erase_{};
    QLabel* info_{};
    SketchViewActionButton *ok_{},*cancel_{};
    viewer::SelectionFilter old_filter_{};
    std::optional<Candidate> selected_;
    Keys removed_;

    void position_buttons() {
        ok_->move(view_->width()-144,12);cancel_->move(view_->width()-76,12);
    }
    void arm() {
        view_->set_selection_contract({viewer::CandidateKind::Face});
        view_->set_result_face_selection(true);
        view_->set_selection_filter(viewer::SelectionFilter::Faces);
        view_->set_candidate_filter([this](const Candidate& c){
            return c.kind==viewer::CandidateKind::Face&&c.owner_id==owner_&&
                c.instance_path==instance_&&!c.semantic_key.empty()&&!removed_.contains(c.semantic_key)&&
                c.geometry==viewer::CandidateGeometry::Display;
        },false);
    }
    void update_info() {
        info_->setText(tr("Faces to delete: %1. An open body becomes a surface.").arg(removed_.size()));
    }
    void erase_selected() {
        if(!selected_)return;
        // Only the display packet is filtered. OK operates on exact archive identities.
        auto scene=view_->mesh();
        if(scene.triangle_references.size()*3!=scene.triangles.size())return;
        kernel::FaceReferenceArray refs;
        std::size_t dst=0;
        bool remains=false;
        for(std::size_t i=0;i<scene.triangle_references.size();++i) {
            const auto& face=scene.triangle_references[i];
            if(face.owner_id==owner_&&face.instance_path==instance_) {
                if(face.semantic_key==selected_->semantic_key)continue;
                remains=true;
            }
            refs.push_back(face);
            for(int j=0;j<3;++j)scene.triangles[dst++]=scene.triangles[3*i+j];
        }
        if(!remains) {info_->setText(tr("At least one face must remain."));return;}
        if(dst==scene.triangles.size())return;
        scene.triangles.resize(dst);scene.triangle_references=std::move(refs);
        removed_.insert(selected_->semantic_key);selected_.reset();
        view_->set_inspected_faces({});view_->set_mesh(std::move(scene),false);
        arm();update_info();
    }
    bool eventFilter(QObject* object,QEvent* event) override {
        if(object==view_) {
            if(event->type()==QEvent::Resize)position_buttons();
            if(event->type()==QEvent::KeyPress) {
                const auto key=static_cast<QKeyEvent*>(event)->key();
                if(key==Qt::Key_Escape){reject();return true;}
                if(key==Qt::Key_Delete){erase_selected();return true;}
            }
            if(event->type()==QEvent::MouseButtonPress||event->type()==QEvent::MouseButtonRelease||
                    event->type()==QEvent::MouseButtonDblClick) {
                auto* mouse=static_cast<QMouseEvent*>(event);
                if(mouse->button()==Qt::LeftButton) {
                    if(event->type()==QEvent::MouseButtonPress) {
                        auto choices=view_->selection_candidates_at(mouse->position());
                        selected_.reset();
                        if(!choices.empty())selected_=choices.front();
                        view_->set_inspected_faces(selected_?std::vector{*selected_}:std::vector<Candidate>{});
                        if(erase_->isChecked())erase_selected();
                    }
                    return true;
                }
            }
        }
        return PropertiesSubWindow::eventFilter(object,event);
    }
    bool submit() override {
        if(removed_.empty())return true;
        try {if(commit_(removed_))return true;}catch(const std::exception&){}
        show_submission_error(tr("Cannot delete these faces. Check the body and its references."));
        return false;
    }
};
}
