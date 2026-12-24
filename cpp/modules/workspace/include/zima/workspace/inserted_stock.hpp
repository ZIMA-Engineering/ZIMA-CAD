#pragma once
#include <zima/workspace/workspace.hpp>
#include <zima/kernel/occt_kernel.hpp>

namespace zima::workspace {
struct StockChoice {
    std::string id,label;
    std::vector<kernel::ViewerEdge> preview;
};
struct StockSelection {
    std::filesystem::path file;
    std::string document_id;
    std::vector<StockChoice> choices;
};
// Read only the published source packet for selection. The kernel is used
// exclusively on explicit insertion or regeneration.
StockSelection stock_choices(const Workspace&,const std::filesystem::path&);
std::string insert_stock(Workspace&,const kernel::OcctKernel&,const std::string& part_id,
                         const StockSelection&,const std::string& choice,
                         std::optional<document::HistoryContainer> draft={});
void calculate_stock_regions(document::PartDocument&,const kernel::BodyResult&,
                             const std::vector<kernel::HistoryOperation>&);
void refresh_inserted_stock(const Workspace&,document::PartDocument&,const std::filesystem::path&);
}
