#pragma once
#include <QPainter>
#include <QTreeView>

namespace zima::app {
// Draw over the native branch background, leaving disclosure arrows clear.
inline void draw_tree_branch_guides(const QTreeView& tree,QPainter* painter,
        const QRect& rect,const QModelIndex& index,int extra_top=0) {
    painter->save();
    const int top=rect.top()-extra_top;
    auto guides=rect;
    guides.setTop(top);
    painter->setClipRect(guides);
    auto color=tree.palette().color(QPalette::Text);color.setAlpha(150);
    // One logical pixel follows display scaling. Cover the row boundary
    // as well, so adjacent strokes cannot leave dotted physical-pixel gaps.
    QPen pen(color,1,Qt::SolidLine);
    painter->setPen(pen);painter->setRenderHint(QPainter::Antialiasing,false);
    const int step=tree.indentation();
    const bool rtl=tree.isRightToLeft();
    int x=rtl?rect.left()+step/2:rect.right()-step/2+1;
    auto current=index;
    bool first=true;
    while(current.isValid()&&current!=tree.rootIndex()&&x>=rect.left()&&x<=rect.right()) {
        const bool sibling=current.row()+1<tree.model()->rowCount(current.parent());
        if(current.parent()!=tree.rootIndex()) {
            if(first) {
                const int center=rect.center().y();
                const int gap=tree.model()->hasChildren(current)?4:0;
                painter->drawLine(x,top-1,x,center-gap);
                if(sibling)painter->drawLine(x,center+gap,x,rect.bottom()+1);
                painter->drawLine(x+(rtl?-gap:gap),center,
                    rtl?rect.left():rect.right(),center);
            } else if(sibling) painter->drawLine(x,top-1,x,rect.bottom()+1);
        }
        first=false;current=current.parent();x+=rtl?step:-step;
    }
    painter->restore();
}
} // namespace zima::app
