#pragma once
#include <zima/interchange/history_recovery.hpp>
#include <zima/interchange/step_model.hpp>
#include <zima/kernel/step_source_document.hpp>
#include <zima/kernel/occt_kernel.hpp>
#include <TopoDS_Shape.hxx>
#include <Standard_Failure.hxx>
#include <stdexcept>

namespace zima::interchange::recovery {
using namespace zima::document;
using namespace zima::sketcher;

inline void require(bool value) {
    if(!value) throw std::invalid_argument("unsupported history");
}

// All reconstruction occurs on a private candidate. Only the import transaction
// can publish it, after the last operation matches the independently read BRep.
class Candidate {
    std::string body;
    std::stop_token stop;
    std::vector<kernel::BodyResult> boundaries;
public:
    PartDocument doc;
    HistoryRecovery report;
    Candidate(const PartDocument&,const std::filesystem::path&,std::stop_token);
    void append(HistoryContainer,std::optional<Sketch> = {});
    const kernel::BodyResult& calculate();
    const kernel::BodyResult& current() const;
    void verify(const TopoDS_Shape&);
    StepImportedPart finish(const PartDocument&,const std::vector<kernel::BodyResult>&,
        const TopoDS_Shape&,HistoryRecovery&);
};

// Infer only a verified native extrusion from a single saved body.
std::optional<StepImportedPart> infer_prism(const PartDocument&,const std::vector<kernel::BodyResult>&,
    const std::filesystem::path&,const kernel::FrozenStepComponent&,std::stop_token,HistoryRecovery&);

template<class Build>
std::optional<StepImportedPart> attempt(std::stop_token stop, Build build) {
    try {return build();}
    catch(const kernel::StepImportCancelled&) {throw;}
    catch(const std::bad_alloc&) {throw;}
    catch(const Standard_Failure&) {}
    catch(const std::exception&) {}
    kernel::check_step_cancelled(stop);
    return std::nullopt;
}
}
