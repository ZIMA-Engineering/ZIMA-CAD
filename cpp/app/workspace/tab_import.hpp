// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QThreadPool>
#include <QTimer>
#include <QTabBar>
#include <QTemporaryDir>
#include <QVariant>
#include <future>
#include <stop_token>

namespace zima::app::tab_import {
// The exchange readers can already parallelize internally. Queue independent
// imports on one worker, leaving the global pool available for foreground work.
inline std::future<void> submit(std::function<void()> work,std::stop_token stop={}) {
    static QThreadPool pool;
    static const bool configured=[] {pool.setMaxThreadCount(1);return true;}();
    (void)configured;
    auto task=std::make_shared<std::packaged_task<void()>>(
        [work=std::move(work),stop]{if(!stop.stop_requested())work();});
    auto result=task->get_future();
    pool.start([task]{(*task)();});
    return result;
}

inline QTimer* pending(QObject* window,const QString& id) {
    for(auto* task:window->findChildren<QTimer*>("documentImportTask",Qt::FindDirectChildrenOnly))
        if(task->property("target").toString()==id)return task;
    return nullptr;
}

inline void notify(QTabBar* tabs,const QString& id,const QString& text) {
    auto alerts=tabs->property("importAlerts").toMap();
    alerts.insert(id,text);tabs->setProperty("importAlerts",alerts);
    for(int i=0;i<tabs->count();++i)if(tabs->tabData(i).toString()==id){
        tabs->setTabToolTip(i,text);tabs->setTabTextColor(i,QColor(225,128,40));
    }
}
inline void clear_marker(QTabBar* tabs,const QString& id) {
    for(int i=0;i<tabs->count();++i)if(tabs->tabData(i).toString()==id){
        auto label=tabs->tabText(i);
        if(label.startsWith("… "))tabs->setTabText(i,label.mid(2));
    }
}
// A converted STEP may be temporary. Tie the directory to the calculation
// itself so closing the originating tab cannot remove an input in use.
inline void retain_input(QObject* window,const QString& id,const std::shared_ptr<QTemporaryDir>& input){
    if(auto* timer=pending(window,id);timer&&input)
        QObject::connect(timer,&QObject::destroyed,[input]{});
}
}
