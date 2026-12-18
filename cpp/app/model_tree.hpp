#pragma once

#include <QTreeWidget>

namespace zima::app {
// The file owns model history. Tool groups are independent top-level rows.
inline QTreeWidgetItem* model_tree_root(const QTreeWidget* tree) {
    for(int i=tree->topLevelItemCount()-1;i>=0;--i) {
        auto* item=tree->topLevelItem(i);
        const auto role=item->data(0,Qt::UserRole+3).toString();
        if(role=="part-result-body"||role=="assembly-model-group")return item;
    }
    return nullptr;
}

inline QTreeWidgetItem* model_tree_sections(const QTreeWidget* tree) {
    auto* root=model_tree_root(tree);
    if(!root)return nullptr;
    // A passive top-level assembly may not present its own Origin.
    const int position=root->child(0)&&root->child(0)->data(0,Qt::UserRole+3)=="document-origin"?1:0;
    auto* group=root->child(position);
    return group&&group->data(0,Qt::UserRole+3)=="document-sections"?group:nullptr;
}
} // namespace zima::app
