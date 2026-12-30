#pragma once

#include <exception>
#include <zima/kernel/step_import_progress.hpp>
#include <memory>
#include <stop_token>
#include <stdexcept>
#include <string>

class STEPCAFControl_Reader;
class TDocStd_Document;

namespace zima::kernel {

// A captured shape can also fail validation after its native B-Rep round trip.
// Assembly import may skip that definition, but must propagate unrelated errors.
struct InvalidStepShape final : std::runtime_error {
    InvalidStepShape() : std::runtime_error("STEP did not produce a valid shape") {}
};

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
        std::stop_token stop = {}, StepImportProgress* progress = nullptr);
    ~StepSourceDocument();
    StepSourceDocument(const StepSourceDocument&) = delete;
    StepSourceDocument& operator=(const StepSourceDocument&) = delete;
    StepSourceDocument(StepSourceDocument&&) noexcept;
    StepSourceDocument& operator=(StepSourceDocument&&) noexcept;
    void check_cancelled() const;
    void report_geometry(std::size_t done, std::size_t total) const;
    [[nodiscard]] const std::string& source_path() const;
    [[nodiscard]] const STEPCAFControl_Reader& reader() const;
    [[nodiscard]] TDocStd_Document* document() const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}
