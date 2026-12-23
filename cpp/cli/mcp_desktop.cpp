// SPDX-License-Identifier: GPL-3.0-or-later
#include "mcp_desktop.hpp"
#include "mcp_automation.hpp"
#include <liveconnection.hpp>
#include <zima/kernel/occt_kernel.hpp>
#include <QJsonDocument>
#include <QUuid>
#include <atomic>
#include <chrono>
#include <future>

namespace zima::cli {
namespace {
using Clock=std::chrono::steady_clock;
using CadAi::Live::failure;
using Session=CadAi::CommandSession;
using Stamp=std::pair<std::shared_ptr<const int>,std::uint64_t>;
std::vector<Stamp> inputs(const workspace::Workspace& ws){
    std::vector<Stamp> result;
    for(const auto& item:ws.documents())result.push_back(std::visit([](const auto& value)->Stamp{
        if constexpr(requires{value.session;})return {value.runtime_identity,value.session.data_generation()};
        else return {value.runtime_identity,value.data_generation()};
    },item));
    return result;
}
std::uint64_t revision(const workspace::DocumentState& state){
    return std::visit([](const auto& value){
        if constexpr(requires{value.session;})return value.session.revision();
        else return value.revision();
    },state);
}
QJsonObject comparable(const QJsonObject& snapshot){
    auto context=CadAi::pointingContext(snapshot);
    context["selection"]=snapshot["cad"].toObject()["selection"];
    return context;
}

// Everything below belongs to a private native workspace. No GUI methods,
// document listeners, live reservations or output files on the worker thread.
struct Calculation {
    workspace::Workspace draft;
    Settings settings;
    QJsonObject initial;
    std::vector<Stamp> sources;
    std::atomic<int> completed{};
    std::atomic<bool> cancel{};
    Calculation(const workspace::Workspace& ws,const QString& config,QJsonObject snapshot)
        :draft(ws),initial(std::move(snapshot)),sources(inputs(ws)){
        draft.file_reservation={};
        if(!config.isEmpty())settings.config_layers.emplace_back(config.toStdU16String());
        // Discard any copied callbacks into the live workspace. Native lookup
        // installs private interceptors when a session is actually accessed.
        for(auto& state:draft.documents())std::visit([](auto& value){
            if constexpr(requires{value.session;})value.session.commit_interceptor={};
            if constexpr(requires{value.session.metadata_commit_interceptor;})value.session.metadata_commit_interceptor={};
        },state);
    }

    Session::Reply run(const QString& name,const QJsonObject& args,bool writable){
        try {
            kernel::OcctKernel kernel;
            std::filesystem::path directory(initial["currentDirectory"].toString().toStdU16String());
            command_host::Host host(draft,kernel,directory);
            auto execute=[&](const QString& text){
                return host.with_write_check([](const auto&){return false;},
                    [&]{return host.execute_text(text.toStdString());});
            };
            auto snapshot=[&]{
                auto local=initial;
                auto query=[&](const char* command){
                    auto result=host.execute_text(command);
                    if(!result.ok)throw std::runtime_error("context_unavailable");
                    return QJsonDocument::fromJson(QByteArray::fromStdString(result.data.dump()));
                };
                local["cad"]=query("context").object();
                local["documents"]=query("documents").array();
                return local;
            };
            Session session(execute,snapshot,[writable]{
                return writable?CadAi::Access::WorkingDirectory:CadAi::Access::ReadOnly;
            },[&](const QString& text,const Session::WriteCheck&){return execute(text);});
            session.begin();
            McpAutomation tools(draft,session,writable,settings);
            tools.cancellation=&cancel;
            tools.progress=[this](int count){completed=count;return !cancel.load();};
            return tools.call(name,args);
        } catch(...) {return failure("live_execution_failed");}
    }
};
}

struct DesktopTools::Job {
    QString id,tool,root;
    QJsonObject args;
    bool writable{};
    Clock::time_point started=Clock::now();
    std::shared_ptr<Calculation> work;
    std::future<Reply> future;
    Reply result;
    int steps{};
    qint64 elapsed{};

    Reply status() const {
        const auto state=work?(work->cancel?"cancelling":"running"):
            result.success?"completed":result.data["code"]=="cancelled"?"cancelled":"failed";
        QJsonObject data{{"ok",true},{"job_id",id},{"state",state},{"tool",tool},
            {"elapsed_ms",work?std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now()-started).count():elapsed}};
        if(tool=="cad_batch"||tool=="cad_script"||tool=="cad_dry_run"||tool=="cad_parametric_test"){
            data["completed_steps"]=work?work->completed.load():steps;
            if(tool=="cad_batch"||tool=="cad_dry_run")data["total_steps"]=args["commands"].isArray()?args["commands"].toArray().size():1;
        }
        if(!work){
            auto details=result.data;
            if(details.contains("images"))data["images"]=details.take("images");
            data["result"]=details;
        }
        return {data,true};
    }
};

DesktopTools::DesktopTools(workspace::Workspace* workspace,QString config,Session::Snapshot snapshot,
                           std::function<bool()> ready,std::function<void()> changed)
    :workspace_(workspace),config_(std::move(config)),snapshot_(std::move(snapshot)),
     ready_(std::move(ready)),changed_(std::move(changed)){}

// A status request is the publication boundary. A disconnected client can
// resume here. Once finished, even another start can only read the result.
DesktopTools::Reply DesktopTools::finish(Job& job,Session& session){
    auto& work=*job.work;
    auto reply=job.future.valid()?job.future.get():work.run(job.tool,job.args,job.writable);
    if(work.cancel)return failure("cancelled");
    if(!reply.success||!reply.data["committed"].toBool())return reply;
    auto& live=*workspace_;
    const auto id=live.active_document_id();
    auto* before=live.find(id);
    const auto* after=work.draft.find(id);
    if(!job.writable||!before||!after||work.draft.active_document_id()!=id||
       !session.can_restore_active()||live.part_read_only(id)||
       comparable(work.initial)!=comparable(snapshot_())||work.sources!=inputs(live))
        return failure("context_changed");
    if(revision(*before)!=revision(*after)){
        McpAutomation::publish_edit(*before,*after);
        // From here the edit has committed. A presentation failure must not
        // change its reported outcome or cause another attempt to apply it.
        try{
            if(changed_)changed_();
            session.begin();
            if(history_)history_->record_command({},reply);
        }catch(...){session.cancel();reply.data["refresh_required"]=true;}
    }
    return reply;
}

DesktopTools::Reply DesktopTools::call(Session& session,const QString& name,const QJsonObject& args,bool writable){
    if(name=="cad_help")return session.call(name,args);
    if(!workspace_||!snapshot_)return name=="cad_command"||name=="cad_context"?
        session.call(name,args):failure("desktop_unavailable");
    const bool queued=CadAi::Live::job_tool(name);
    const auto id=args["job_id"].toString();
    const auto snapshot=snapshot_();
    const auto root=snapshot["currentDirectory"].toString();
    if(!history_||writable!=writable_||directory_!=root){
        Settings settings;
        if(!config_.isEmpty())settings.config_layers.emplace_back(config_.toStdU16String());
        history_=std::make_shared<McpAutomation>(*workspace_,session,writable,settings);
        writable_=writable;directory_=root;
    }
    if(name=="cad_command"||name=="cad_context"){
        auto input=args;
        auto detail=name=="cad_context"?input.take("detail"):QJsonValue(QJsonValue::Undefined);
        if(!detail.isUndefined()&&detail!="compact"&&detail!="detailed")return failure("invalid_detail");
        auto reply=session.call(name,input);
        if(reply.success&&!detail.isUndefined())
            reply.data["model"]=QJsonDocument::fromJson(QByteArray::fromStdString(
                history_->summary({{"detail",detail.toString().toStdString()}}).dump())).object();
        if(reply.success&&name=="cad_command"&&history_)history_->record_command(args,reply);
        return reply;
    }
    if(CadAi::Live::history_tool(name)){
        if(!session.current())return failure("context_changed");
        if(ready_&&!ready_())return failure("live_busy");
        if(name=="cad_restore"&&session.has_points())return failure("clear_points_first");
        auto result=history_->call(name,args);
        if(result.success&&name=="cad_restore"&&result.data["changed"].toBool()){
            try{
                if(changed_)changed_();
                session.begin();
                if(history_)history_->record_command({},result);
            }catch(...){session.cancel();result.data["refresh_required"]=true;}
        }
        return result;
    }
    if(queued){
        const QUuid uuid(id);
        if(uuid.isNull()||uuid.toString(QUuid::WithoutBraces)!=id)return failure("invalid_job_id");
        for(auto& entry:jobs_)if(entry->id==id){
            auto& job=*entry;
            if(job.writable!=writable||job.root!=root)return failure("access_denied");
            if(name=="cad_job_start"){
                if(args["tool"]!=job.tool||args["arguments"].toObject()!=job.args||
                   (args.contains("arguments")&&!args["arguments"].isObject()))return failure("job_id_conflict");
                return job.status();
            }
            if(job.work){
                if(name=="cad_job_cancel")job.work->cancel=true;
                if(job.future.wait_for(std::chrono::seconds(0))==std::future_status::ready){
                    if(!job.work->cancel&&ready_&&!ready_())return failure("live_busy");
                    try{job.result=finish(job,session);}
                    catch(...){job.result=failure("live_execution_failed");}
                    job.elapsed=std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now()-job.started).count();
                    job.steps=job.work->completed;
                    job.work.reset();
                }
            }
            return job.status();
        }
        if(used_.contains(id))return failure("job_expired");
        if(name!="cad_job_start")return failure("unknown_job");
        if(used_.size()>=4096)return failure("job_limit");
        if(!jobs_.empty()&&jobs_.back()->work)return failure("job_pending");
        if(args.contains("arguments")&&!args["arguments"].isObject())return failure("invalid_arguments");
    }
    const auto tool=queued?args["tool"].toString():name;
    const auto options=queued?args["arguments"].toObject():args;
    if(!CadAi::Live::model_tool(tool)||CadAi::Live::history_tool(tool))return failure("invalid_job_tool");
    if(ready_&&!ready_())return failure("live_busy");
    if(!session.current())return failure("context_changed");
    // A direct inspection needs neither an editable copy nor a second host.
    // Trials (including a dependency what-if) always use a private workspace.
    if(!queued&&(tool=="cad_snapshot"||tool=="cad_validate"||tool=="cad_catalog"||
                 tool=="cad_components"||tool=="cad_topology"||
                 (tool=="cad_dependencies"&&!options.contains("what_if")))){
        auto inspector=history_;
        return inspector->call(tool,options);
    }
    if(tool=="cad_batch"||tool=="cad_script"){
        if(!options["atomic"].toBool(true)||!options["rollback_on_error"].toBool(true))return failure("atomic_required");
        if(!options["dry_run"].toBool()&&(!writable||!session.can_restore_active()))return failure("access_denied");
    }
    auto job=std::make_shared<Job>();
    job->root=root;job->id=id;job->tool=tool;job->args=options;job->writable=writable;
    job->work=std::make_shared<Calculation>(*workspace_,config_,snapshot);
    if(!queued)return finish(*job,session);
    job->future=std::async(std::launch::async,[work=job->work,tool,options,writable]{
        return work->run(tool,options,writable);
    });
    jobs_.push_back(job);
    used_.insert(id);
    if(jobs_.size()>8)jobs_.pop_front();
    return job->status();
}
}
