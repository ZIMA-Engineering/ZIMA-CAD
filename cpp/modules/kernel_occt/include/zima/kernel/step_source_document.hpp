#pragma once

#include <exception>
#include <memory>
#include <stop_token>
#include <string>

class STEPCAFControl_Reader;
class TDocStd_Document;

namespace zima::kernel {

// Cancellation discards the entire private import, even when invalid
// components may be skipped. It is not a geometry error.
struct StepImportCancelled final : std::exception {
    const char* what() const noexcept override { return "STEP import cancelled"; }
};
inline void check_step_cancelled(const std::stop_token& stop) {
    if (stop.stop_requested()) throw StepImportCancelled{};
}

// One explicit import owns one transferred source document. Inspection and
// source capture may share it; it never becomes a persistent filename cache.
class StepSourceDocument final {
public:
    explicit StepSourceDocument(std::string path,
        const char* failure_message = "OCCT STEP product structure import failed",
        std::stop_token stop = {});
    ~StepSourceDocument();
    StepSourceDocument(const StepSourceDocument&) = delete;
    StepSourceDocument& operator=(const StepSourceDocument&) = delete;
    StepSourceDocument(StepSourceDocument&&) noexcept;
    StepSourceDocument& operator=(StepSourceDocument&&) noexcept;
    void check_cancelled() const;
    [[nodiscard]] const std::string& source_path() const;
    [[nodiscard]] const STEPCAFControl_Reader& reader() const;
    [[nodiscard]] TDocStd_Document* document() const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}
