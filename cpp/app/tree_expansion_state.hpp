#pragma once
#include <QSignalBlocker>
#include <array>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <map>

namespace zima::app {
// Each level retains the original (role, object, occurrence) key. Share
// prefixes instead of rebuilding and comparing every ancestor at every row.
struct TreeExpansionState {
    using Key=std::array<QString,3>;
    std::map<Key,TreeExpansionState> children;
    bool expanded{};
    bool empty() const { return children.empty(); }
};
inline TreeExpansionState::Key tree_expansion_key(QTreeWidgetItem* item) {
    return {item->data(0,Qt::UserRole+3).toString(),item->data(0,Qt::UserRole).toString(),
        item->data(0,Qt::UserRole+1).toString()};
}
inline TreeExpansionState capture_tree_expansion(QTreeWidget* tree) {
    TreeExpansionState state;
    const auto visit=[&](auto&& self,QTreeWidgetItem* parent,const QModelIndex& index,TreeExpansionState& branch)->void {
        for(int i=0;i<parent->childCount();++i) {
            auto* item=parent->child(i);
            const auto row=tree->model()->index(i,0,index);
            auto [entry,inserted]=branch.children.try_emplace(tree_expansion_key(item));
            if(inserted)entry->second.expanded=tree->isExpanded(row);
            if(item->childCount())self(self,item,row,entry->second);
        }
    };
    visit(visit,tree->invisibleRootItem(),{},state);
    return state;
}
inline void restore_tree_expansion(QTreeWidget* tree,const TreeExpansionState& state) {
    const QSignalBlocker blocker(tree);
    const auto visit=[&](auto&& self,QTreeWidgetItem* parent,const QModelIndex& index,const TreeExpansionState& branch)->void {
        if(branch.empty())return;
        for(int i=0;i<parent->childCount();++i) {
            auto* item=parent->child(i);
            const auto entry=branch.children.find(tree_expansion_key(item));
            if(entry==branch.children.end())continue;
            const auto row=tree->model()->index(i,0,index);
            if(tree->isExpanded(row)!=entry->second.expanded)tree->setExpanded(row,entry->second.expanded);
            if(item->childCount())self(self,item,row,entry->second);
        }
    };
    visit(visit,tree->invisibleRootItem(),{},state);
}
} // namespace zima::app
