// SPDX-License-Identifier: GPL-3.0-or-later
// One shared set of live native documents, two independent editing contexts.
namespace {
class EditorWindowEvents final : public QObject {
public:
    using QObject::QObject;
    std::function<bool(QObject*,QEvent*)> handle;
    bool eventFilter(QObject* target,QEvent* event) override {
        return handle(target,event);
    }
};

QString editor_revision(const workspace::Workspace& editor) {
    const auto revision=[&](const std::string& id) {
        const auto* state=editor.find(id);
        if(!state)return QString{};
        return std::visit([](const auto& value) {
            const auto generation=[&] {
                if constexpr(requires {value.session;})return value.session.data_generation();
                else return value.data_generation();
            }();
            return QString::number(reinterpret_cast<quintptr>(value.runtime_identity.get()))+
                '/'+QString::number(generation);
        },*state);
    };
    return revision(editor.displayed_document_id())+' '+revision(editor.active_document_id());
}
}

bool AssemblyWorkspaceWindow::editor_busy() const {
    if(properties_dialog_||!active_sketch_id_.empty()||component_drag_document_||
       (inline_dimension_edit_&&inline_dimension_edit_->isVisible())||
       status_activity_token_||document_display_transition_||console_executing_)return true;
    for(auto* dialog:findChildren<QDialog*>())if(dialog->isVisible())return true;
    return false;
}

void AssemblyWorkspaceWindow::synchronize_editor() {
    auto* peer=main_editor_?main_editor_.data():second_editor_.data();
    if(!peer||syncing_editor_||peer->syncing_editor_||editor_busy()||peer->editor_busy())return;
    QScopedValueRollback guard(syncing_editor_,true);
    const auto& current=std::as_const(workspace_);
    const bool lost=!current.find(current.displayed_document_id())||
                    !current.find(current.active_document_id());
    if(lost) {
        workspace_=peer->workspace_.editor_view();
        const auto& id=workspace_.displayed_document_id();
        if(workspace_.find(id))workspace_.activate(id);
    }
    const auto revision=editor_revision(workspace_);
    const bool changed=property("editorRevision").toString()!=revision;
    refresh_tabs();
    if(!active_file_manager_&&!active_browser_&&!active_preview_&&!active_render_page_&&
       (changed||lost)) {
        if(!lost)remember_document_camera(false);
        refresh_document_display();
    }
    setProperty("editorRevision",revision);
}

void AssemblyWorkspaceWindow::install_editor_switching() {
    if(!main_editor_)return;
    // The filter belongs to the second window and only exists while it is open.
    // A pending command may own pointers into live history until OK or Cancel.
    auto* filter=new EditorWindowEvents(this);
    filter->handle=[this](QObject* target,QEvent* event) {
        const auto type=event->type();
        if(type!=QEvent::WindowActivate&&type!=QEvent::MouseButtonPress&&
           type!=QEvent::MouseButtonDblClick&&type!=QEvent::KeyPress&&
           type!=QEvent::Shortcut)return false;
        auto* main=main_editor_.data();
        if(!main||main->second_editor_.data()!=this||!isVisible())return false;
        auto* widget=qobject_cast<QWidget*>(target);
        if(!widget)return false;
        auto* owner=widget->window();
        if(owner!=this&&owner!=main)return false;
        auto* editor=owner==this?this:main;
        auto* peer=editor==this?main:this;
        if(type==QEvent::WindowActivate) {
            if(widget==owner)editor->synchronize_editor();
            return false;
        }
        if(!peer->editor_busy())return false;
        editor->state_->setText(tr("Nejprve dokončete nebo zrušte otevřenou úpravu modelu."));
        peer->raise();
        peer->activateWindow();
        return true;
    };
    qApp->installEventFilter(filter);
}

void AssemblyWorkspaceWindow::detach_document(const QString& id,const QPoint& global) {
    if(editor_busy()||!std::as_const(workspace_).find(id.toStdString()))return;
    auto* other=main_editor_?main_editor_.data():second_editor_.data();
    if(other&&other->editor_busy())return;
    if(!other) {
        other=new AssemblyWorkspaceWindow(QString::fromStdString(document::path_to_utf8(working_directory_)),{},this);
        second_editor_=other;
        other->setAttribute(Qt::WA_DeleteOnClose);
        other->setObjectName("secondEditorWindow");
    }
    const auto select=[](AssemblyWorkspaceWindow* editor,const QString& name) {
        for(int i=0;i<editor->tabs_->count();++i)
            if(editor->tabs_->tabData(i).toString()==name) {
                editor->tabs_->setCurrentIndex(i);
                return;
            }
    };
    other->synchronize_editor();
    select(other,id);
    if(tabs_->tabData(tabs_->currentIndex()).toString()==id) {
        for(int i=0;i<tabs_->count();++i) {
            const auto candidate=tabs_->tabData(i).toString();
            if(candidate!=id&&std::as_const(workspace_).find(candidate.toStdString())) {
                select(this,candidate);
                break;
            }
        }
    }
    setProperty("editorRevision",editor_revision(workspace_));
    other->setProperty("editorRevision",editor_revision(other->workspace_));
    auto* destination=global.isNull()?nullptr:QGuiApplication::screenAt(global);
    if(!destination&&!other->isVisible()) {
        for(auto* candidate:QGuiApplication::screens())
            if(candidate!=screen()){destination=candidate;break;}
        if(!destination)destination=screen();
    }
    if(destination&&(!other->isVisible()||destination!=other->screen())) {
        const auto area=destination->availableGeometry();
        const auto size=other->size().boundedTo(area.size());
        other->resize(size);
        other->move(area.center()-QPoint(size.width()/2,size.height()/2));
    }
    if(other->isMinimized())other->showNormal();
    else other->show();
    other->raise();
    other->activateWindow();
}
