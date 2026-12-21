#pragma once
#include <zima/workspace/body_link_operations.hpp>
#include <zima/workspace/model_calculation.hpp>

namespace zima::workspace {
document::HistoryContainer create_part_block();
void select_block_source(document::HistoryContainer&,const BodyLinkSource&);
const document::HistoryContainer* block_owner(const document::PartDocument&,const std::string&);
bool commit_part_block(Workspace&,const kernel::OcctKernel&,const std::string&,
    document::HistoryContainer,const BodyLinkSource* source=nullptr);
bool explode_part_block(Workspace&,const std::string&,const std::string&);
void refresh_part_blocks(const Workspace&,document::PartDocument&,const std::filesystem::path&);
}
