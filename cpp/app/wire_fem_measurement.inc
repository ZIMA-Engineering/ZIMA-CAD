// A point is attached to the authored node or member, never to a display
// vertex. Editing a point cannot change the stiffness matrix or the loads.
using Measurement=document::MemberMeasurement;
QString measurement_name(int i){return tr("Measurement point")+" "+QString::number(i+1);}
QString measurement_reference(const Measurement& p){
    const auto name=target(p.member,int(p.index));
    return p.member?name+" · "+number(p.fraction*100,7)+" %":name;
}
class MemberPointDialog final:public ui::PropertiesSubWindow {
    QTableWidget* ref_=new QTableWidget(1,3);
    ui::ReferenceCellItem* name_=new ui::ReferenceCellItem;
    QToolButton* eye_{};
    QLineEdit* station_=new QLineEdit;
    QCheckBox* remove_{};
    std::optional<Measurement> source_;
    void update_preview(){
        if(!preview)return;
        preview(pending(),eye_->isChecked());
    }
public:
    bool picking{true};
    const int editing;
    std::function<void(std::optional<Measurement>,bool)> preview;
    std::function<void(std::optional<Measurement>)> commit;
    MemberPointDialog(QWidget* parent,int edit):PropertiesSubWindow(tr("Measurement point"),parent),editing(edit){
        setObjectName("wireMeasurementPoint");setAttribute(Qt::WA_DeleteOnClose);set_initial_size({400,245});
        auto* hint=new QLabel(tr("Pick a node or a point along a member. Position is measured from the first end."));
        hint->setWordWrap(true);content_layout()->addWidget(hint);
        ref_->setObjectName("wirePointReference");ref_->setSelectionMode(QAbstractItemView::NoSelection);
        ref_->horizontalHeader()->hide();ref_->setEditTriggers(QAbstractItemView::NoEditTriggers);
        ref_->setColumnWidth(0,30);ref_->setColumnWidth(2,32);
        ref_->horizontalHeader()->setSectionResizeMode(1,QHeaderView::Stretch);
        ref_->setFixedHeight(ref_->rowHeight(0)+6);
        ui::install_reference_cell_delegate(ref_);
        ref_->setCellWidget(0,0,ui::build_reference_row_indicator([this]{pick({});}));
        ref_->setItem(0,1,name_);
        eye_=ui::build_reference_inspection_button(false,false,[this](bool on){
            name_->set_inspected(on);ref_->viewport()->update();update_preview();
        });
        ref_->setCellWidget(0,2,ui::centered_cell_widget(eye_));
        connect(ref_,&QTableWidget::cellClicked,this,[this](int,int col){
            if(col==1){picking=true;name_->set_active_input(true);ref_->viewport()->update();}
        });
        content_layout()->addWidget(ref_);
        auto* form=new QFormLayout;content_layout()->addLayout(form);
        station_->setObjectName("wirePointStation");form->addRow(tr("Position on member [%]"),station_);
        connect(station_,&QLineEdit::textChanged,this,[this]{update_preview();});
        if(edit>=0){
            remove_=new QCheckBox(tr("Remove measurement point"));remove_->setObjectName("wireRemovePoint");form->addRow(remove_);
            connect(remove_,&QCheckBox::toggled,this,[this](bool remove){
                ref_->setEnabled(!remove);station_->setEnabled(!remove&&source_&&source_->member);
                buttons()->button(QDialogButtonBox::Ok)->setEnabled(remove||source_.has_value());
                if(remove)end();
                update_preview();
            });
        }
        pick({});
    }
    void end(){picking=false;name_->set_active_input(false);ref_->viewport()->update();}
    void pick(std::optional<Measurement> p){
        source_=p;
        const QSignalBlocker block(station_);
        eye_->setChecked(false);eye_->setEnabled(bool(p));name_->set_inspected(false);
        if(p){
            const auto title=target(p->member,int(p->index));name_->set_reference(title);name_->setText(title);
        }else{name_->clear_reference();name_->setText({});}
        station_->setEnabled(p&&p->member);station_->setText(p&&p->member?number(100*p->fraction):QString{});
        station_->setModified(false);
        picking=!p;name_->set_active_input(picking);
        ui::set_reference_row_populated(ref_->cellWidget(0,0),bool(p));ref_->viewport()->update();
        buttons()->button(QDialogButtonBox::Ok)->setEnabled(bool(p));update_preview();
    }
    std::optional<Measurement> pending()const{
        if(!source_||(remove_&&remove_->isChecked()))return {};
        auto p=*source_;
        if(p.member&&station_->text()!=number(p.fraction*100)){
            QLocale locale;locale.setNumberOptions(QLocale::RejectGroupSeparator);
            bool ok=false;auto v=locale.toDouble(station_->text(),&ok);
            if(!ok)v=station_->text().toDouble(&ok);
            if(!ok||!(v>=0&&v<=100))return {};
            p.fraction=v/100.;
        }
        return p;
    }
    bool submit()override{
        const auto p=pending();
        if(!p&&!(remove_&&remove_->isChecked())){
            show_submission_error(tr("Enter a position between 0 and 100 %."));return false;
        }
        try{commit(p);return true;}
        catch(const std::exception&){show_submission_error(tr("The document changed. Reopen the truss inputs."));return false;}
    }
};
