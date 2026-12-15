#pragma once
#include "resource_icon.hpp"
#include "sketch_confirmation_controls.hpp"
#include <QDialog>
#include <QPointer>
#include <QActionGroup>
#include <QScopedValueRollback>
#include <QKeyEvent>
#include <zima/viewer/mesh_view.hpp>
#include <QMouseEvent>
#include <QToolButton>

namespace zima::app {
// The command strip participates in the workspace edit guard. Its only
// visible children are the same two View actions used by Sketcher.
class ImportedFaceEditor final : public QDialog {
    using Candidate=viewer::ViewerCandidate;
    using Keys=std::set<std::string>;
public:
    ImportedFaceEditor(viewer::MeshView* view,std::string owner,std::string instance,
            std::function<bool(const Keys&)> commit)
        : QDialog(view,Qt::SubWindow|Qt::FramelessWindowHint),view_(view),
          owner_(std::move(owner)),instance_(std::move(instance)),commit_(std::move(commit)) {
        setObjectName("importedFaceEditor");
        setWindowTitle(tr("Edit imported faces"));
        setAttribute(Qt::WA_DeleteOnClose);
        setAttribute(Qt::WA_NoSystemBackground);
        setFixedSize(140,64);
        commands_=new QActionGroup(this);
        const auto tool=[&](const QString& name,const QIcon& icon,const QString& text) {
            auto* action=commands_->addAction(icon,text);
            action->setObjectName(name);action->setCheckable(true);return action;
        };
        tool("selectImportedFace",resource_icon("select"),tr("Select face"))->setChecked(true);
        erase_=tool("eraseImportedFace",resource_icon("dialog-cancel"),tr("Delete face"));
        connect(erase_,&QAction::triggered,this,[this]{erase_selected();});
        for(bool confirm:{true,false}) {
            auto* action=new QAction(resource_icon(confirm?"active-check":"dialog-cancel"),
                confirm?tr("OK"):tr("Zrušit"),this);
            connect(action,&QAction::triggered,this,[this,confirm]{if(confirm)accept();else reject();});
            auto* button=new SketchViewActionButton(action,confirm,this);
            button->setObjectName(confirm?"importFaceOk":"importFaceCancel");
            button->move(confirm?0:76,0);
        }
        position_buttons();
        old_filter_=view_->selection_filter();
        view_->clear_selection();
        arm();
        view_->installEventFilter(this);
        connect(this,&QDialog::finished,this,[this] {
            view_->removeEventFilter(this);
            view_->set_candidate_filter({});view_->set_inspected_faces({});
            view_->set_result_face_selection(false);view_->set_selection_filter(old_filter_);
        });
    }
    QList<QAction*> commands()const{return commands_->actions();}
    void bind_status(QLabel* status){info_=status;update_info();}
    void accept() override {
        if(submitting_)return;
        QScopedValueRollback guard(submitting_,true);
        if(!removed_.empty()) {
            bool committed=false;
            try {committed=commit_(removed_);} catch(const std::exception&) {}
            if(!committed){message(tr("Cannot delete these faces. Check the body and its references."));return;}
        }
        QDialog::accept();
    }
private:
    viewer::MeshView* view_;
    std::string owner_,instance_;
    std::function<bool(const Keys&)> commit_;
    QActionGroup* commands_{};
    QAction* erase_{};
    QPointer<QLabel> info_;
    bool submitting_{};
    viewer::SelectionFilter old_filter_{};
    std::optional<Candidate> selected_;
    Keys removed_;

    void position_buttons() {
        move(std::max(0,view_->width()-width()-22),22);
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
    void message(const QString& text){if(info_)info_->setText(text);}
    void update_info() {
        message(tr("Faces to delete: %1. An open body becomes a surface.").arg(removed_.size()));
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
        if(!remains) {message(tr("At least one face must remain."));return;}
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
                if(mouse->button()==Qt::MiddleButton&&event->type()==QEvent::MouseButtonDblClick) {
                    accept();return true;
                }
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
        return QDialog::eventFilter(object,event);
    }
};
}
