#pragma once
#include <zima/document/print_study.hpp>
#include <zima/cam/print_job.hpp>
#include <functional>
#include <memory>
class QAction;
class QWidget;
class QDialog;
#include <QString>
class QTreeWidgetItem;
namespace zima::document {struct BrakeStudy;}
namespace zima::app {
class AssemblyWorkspaceWindow;
class PrintWorkspace {
public:
    using Window=AssemblyWorkspaceWindow;
    static const document::PrintStudy* active(Window&);
    static void leave(Window&);
    static void toolbar(Window&,const std::function<void(QAction*)>&);
    static void activate(Window&,const std::string&,const QString& role);
    static void edit(Window&,const std::string&,bool remove=false);
    static void simulation(Window&,const std::string&,bool remove=false);
    static void brake(Window&,const std::string&);
    static const document::BrakeStudy* active_brake(Window&);
    static kernel::ViewerMesh scene(Window&);
private:
    friend class AssemblyWorkspaceWindow;
    std::string owner_,id_,sim_id_,brake_id_;
    std::shared_ptr<const cam::printing::Job> job_;
    std::shared_ptr<const int> identity_;
    std::optional<kernel::BodySnapshot> input_;
    std::vector<kernel::ViewerEdge> support_edges_;
    std::stop_source stop_;
    bool running_{};
    static void select(Window&,std::string,std::string sim={},std::string brake={});
    static const document::PrintSimulation* selected(Window&);
    static void refresh(Window&);
    static void plate(Window&);
    static void options(Window&,bool);
    static void compute(Window&,bool);
    static void playback(Window&);
    static bool commit(Window&,const document::PrintStudy&,bool remove=false);
    static void show(Window&,QDialog*,bool placement=false);
};
} // namespace zima::app
