#pragma once

#include <QTreeWidget>

namespace zima::app {
// Tools and the model group share the displayed file. Library documents
// with a specialized root retain their existing Part ownership.
inline QTreeWidgetItem* model_tree_groups(const QTreeWidget* tree) {
    auto* file=tree->topLevelItem(0);
    return file&&file->data(0,Qt::UserRole+3)=="model-file"?file:tree->invisibleRootItem();
}
inline QTreeWidgetItem* model_tree_simulations(const QTreeWidget* tree) {
    auto* groups=model_tree_groups(tree);
    for(int i=0;i<groups->childCount();++i)
        if(auto* item=groups->child(i);item->data(0,Qt::UserRole+3)=="document-simulations")return item;
    return nullptr;
}
inline QTreeWidgetItem* model_tree_root(const QTreeWidget* tree) {
    auto* groups=model_tree_groups(tree);
    for(int i=groups->childCount()-1;i>=0;--i) {
        auto* item=groups->child(i);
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
