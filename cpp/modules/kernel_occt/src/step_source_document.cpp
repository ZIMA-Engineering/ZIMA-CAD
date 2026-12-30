#include <zima/kernel/step_source_document.hpp>

#include <STEPCAFControl_Reader.hxx>
#include <Message_ProgressIndicator.hxx>
#include <TDocStd_Document.hxx>
#include <XCAFApp_Application.hxx>
#include <stdexcept>
#include <utility>
#include <chrono>
#include <cstdio>
#include <cstdlib>

namespace zima::kernel {

namespace {
class StepTransferProgress final : public Message_ProgressIndicator {
public:
    explicit StepTransferProgress(std::stop_token stop) : stop_(std::move(stop)) {}
    bool UserBreak() override { return stop_.stop_requested(); }
    void Show(const Message_ProgressScope&, bool) override {}
private:
    std::stop_token stop_;
};
}

struct StepSourceDocument::Impl {
    std::stop_token stop;
    StepImportProgress* progress{};
    std::string path;
    Handle(TDocStd_Document) document;
    STEPCAFControl_Reader reader;
    ~Impl() {
        if(!document.IsNull())XCAFApp_Application::GetApplication()->Close(document);
    }
};

StepSourceDocument::StepSourceDocument(std::string path,const char* failure_message,std::stop_token stop,StepImportProgress* progress_sink)
    : impl_(std::make_unique<Impl>()) {
    impl_->stop=std::move(stop);
    impl_->progress=progress_sink;
    if(progress_sink)progress_sink->publish(StepImportProgress::Phase::Reading);
    check_cancelled();
    impl_->path=std::move(path);
    const bool profile=std::getenv("ZIMA_CPP_IMPORT_PROFILE")!=nullptr;
    auto started=std::chrono::steady_clock::now();
    XCAFApp_Application::GetApplication()->NewDocument("BinXCAF",impl_->document);
    const auto status=impl_->reader.ReadFile(impl_->path.c_str());
    check_cancelled();
    if(status!=IFSelect_RetDone)
        throw std::runtime_error(failure_message);
    if(profile)std::fprintf(stderr,"STEP source reading: %.3f ms\n",std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count());
    started=std::chrono::steady_clock::now();
    impl_->reader.ChangeReader().SetSystemLengthUnit(1.0);
    Handle(Message_ProgressIndicator) progress;
    if(impl_->stop.stop_possible())progress=new StepTransferProgress(impl_->stop);
    if(progress_sink)progress_sink->publish(StepImportProgress::Phase::Transfer);
    const bool transferred=impl_->reader.Transfer(impl_->document,Message_ProgressIndicator::Start(progress));
    check_cancelled();
    if(!transferred)throw std::runtime_error(failure_message);
    if(progress_sink)progress_sink->publish(StepImportProgress::Phase::Structure);
    if(profile)std::fprintf(stderr,"STEP source OCCT transfer: %.3f ms\n",std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count());
}
void StepSourceDocument::report_geometry(std::size_t done,std::size_t total) const {
    if(impl_->progress)impl_->progress->publish(StepImportProgress::Phase::Geometry,done,total);
}
void StepSourceDocument::check_cancelled() const { check_step_cancelled(impl_->stop); }
StepSourceDocument::~StepSourceDocument()=default;
StepSourceDocument::StepSourceDocument(StepSourceDocument&&) noexcept=default;
StepSourceDocument& StepSourceDocument::operator=(StepSourceDocument&&) noexcept=default;
const std::string& StepSourceDocument::source_path() const { return impl_->path; }
const STEPCAFControl_Reader& StepSourceDocument::reader() const { return impl_->reader; }
TDocStd_Document* StepSourceDocument::document() const { return impl_->document.get(); }

}
