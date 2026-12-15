#pragma once
#include <nlohmann/json.hpp>
#include <zima/document/compressed_block.hpp>
#include <streambuf>
#include <algorithm>
#include <array>
#include <cstring>
#include <memory>
#include <future>
#include <sstream>
#include <thread>
#include <ostream>
#include <stdexcept>

namespace zima::drawing::detail {
// Reuse the pinned JSON serializer (including its float and UTF-8 rules), with
// bounded writes. The ordinary ostream adapter calls put/write for each token;
// dumping to a string instead duplicates the whole, potentially >2 GiB payload.
class BufferedDrawingJsonOutput final : public nlohmann::detail::output_adapter_protocol<char> {
public:
    explicit BufferedDrawingJsonOutput(std::ostream& stream):stream_(stream){}
    void write_character(char c) override {
        if(used_==buffer_.size())flush();
        buffer_[used_++]=c;
    }
    void write_characters(const char* data,std::size_t length) override {
        while(length) {
            if(used_==buffer_.size())flush();
            const auto count=std::min(length,buffer_.size()-used_);
            std::memcpy(buffer_.data()+used_,data,count);
            used_+=count;data+=count;length-=count;
        }
    }
    void begin_blocks() {
        flush();
        stream_.put('[');
        block_.reserve(document::native_block_size);
        first_=true;packing_=true;
    }
    void end_blocks() {
        flush();
        if(!block_.empty())emit_block();
        stream_.put(']');
        if(!stream_)throw std::runtime_error("Cannot write Drawing document");
        packing_=false;
    }
    void flush() {
        if(!used_)return;
        if(packing_) {
            block_.append(buffer_.data(),used_);used_=0;
            if(block_.size()==document::native_block_size)emit_block();
            return;
        }
        stream_.write(buffer_.data(),static_cast<std::streamsize>(used_));
        if(!stream_)throw std::runtime_error("Cannot write Drawing document");
        used_=0;
    }
private:
    // Each 4 MiB block is an integral number of the 64 KiB output buffers.
    // The final block ends at the exact end of a single source's JSON value.
    void emit_block() {
        const auto text=document::encode_native_block(block_);
        if(!first_)stream_.put(',');
        first_=false;
        stream_<<'['<<std::to_string(block_.size())<<",\""<<text<<"\"]";
        if(!stream_)throw std::runtime_error("Cannot write Drawing document");
        block_.clear();
    }
    std::string block_;
    bool packing_{},first_{};
    std::ostream& stream_;
    std::array<char,64*1024> buffer_;
    std::size_t used_{};
};
class DrawingJsonWriter {
public:
    explicit DrawingJsonWriter(std::ostream& stream):output_(std::make_shared<BufferedDrawingJsonOutput>(stream)),serializer_(output_,' '){}
    void value(const nlohmann::json& item){serializer_.dump(item,false,false,0);}
    template<class Write> void object(const nlohmann::json& item,const Write& write) {
        output_->write_character('{');bool first=true;
        for(auto it=item.begin();it!=item.end();++it) {
            if(!first)output_->write_character(',');first=false;
            value(it.key());output_->write_character(':');write(it.key(),it.value());
        }
        output_->write_character('}');
    }
    template<class Range,class Write> void array(const Range& items,const Write& write) {
        output_->write_character('[');bool first=true;
        for(const auto& item:items){if(!first)output_->write_character(',');first=false;write(item);}
        output_->write_character(']');
    }
    // Large independent rows are formatted in bounded batches. Each worker
    // owns its serializer and releases each row immediately. Only the caller
    // writes to the stream, in exactly the original order.
    template<class Range,class Encode> void rows(const Range& items,const Encode& encode) {
        constexpr std::size_t chunk=1024;
        const auto workers=std::min(4u,std::thread::hardware_concurrency());
        if(items.size()<2*chunk||workers<2) {
            array(items,[&](const auto& item){value(encode(item));});
            return;
        }
        output_->write_character('[');
        for(std::size_t start=0;start<items.size();) {
            std::array<std::future<std::string>,4> batch;
            unsigned count=0;
            while(count<workers&&start<items.size()) {
                const auto end=std::min(start+chunk,items.size());
                batch[count++]=std::async(std::launch::async|std::launch::deferred,[&,start,end] {
                    std::ostringstream stream;
                    DrawingJsonWriter writer(stream);
                    for(auto i=start;i<end;++i) {
                        if(i)writer.output_->write_character(',');
                        writer.value(encode(items[i]));
                    }
                    writer.finish();
                    return std::move(stream).str();
                });
                start=end;
            }
            for(unsigned i=0;i<count;++i) {
                const auto bytes=batch[i].get();
                output_->write_characters(bytes.data(),bytes.size());
            }
        }
        output_->write_character(']');
    }
    template<class Write> void source(const Write& write) {
        output_->begin_blocks();
        write();
        output_->end_blocks();
    }
    void finish(){output_->flush();}
private:
    std::shared_ptr<BufferedDrawingJsonOutput> output_;
    nlohmann::detail::serializer<nlohmann::json> serializer_;
};
// Decode only one bounded block at a time. JSON parsing spans block
// boundaries, including boundaries inside multibyte names and numeric tokens.
class DrawingBlockInput final : public std::streambuf {
public:
    explicit DrawingBlockInput(const nlohmann::json& blocks):blocks_(blocks) {
        if(!blocks.is_array()||blocks.empty())invalid();
    }
private:
    [[noreturn]] static void invalid(){throw std::runtime_error("Invalid compressed document data.");}
    int_type underflow() override {
        if(next_==blocks_.size())return traits_type::eof();
        const auto& row=blocks_.at(next_++);
        if(!row.is_array()||row.size()!=2||!row[0].is_number_unsigned()||!row[1].is_string())invalid();
        const auto bytes=row[0].get<std::uint64_t>();
        if(bytes>document::native_block_size||(next_<blocks_.size()&&bytes!=document::native_block_size))invalid();
        decoded_=document::decode_native_block(row[1].get_ref<const std::string&>(),static_cast<std::size_t>(bytes));
        setg(decoded_.data(),decoded_.data(),decoded_.data()+decoded_.size());
        return traits_type::to_int_type(*gptr());
    }
    const nlohmann::json& blocks_;
    std::size_t next_{};
    std::string decoded_;
};
inline nlohmann::json read_drawing_blocks(const nlohmann::json& blocks) {
    DrawingBlockInput input(blocks);
    std::istream stream(&input);
    return nlohmann::json::parse(stream);
}
inline void write_drawing_json(std::ostream& stream,const nlohmann::json& value) {
    DrawingJsonWriter writer(stream);writer.value(value);writer.finish();
}
}
