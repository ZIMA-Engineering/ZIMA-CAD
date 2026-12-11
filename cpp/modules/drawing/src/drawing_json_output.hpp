#pragma once
#include <nlohmann/json.hpp>
#include <algorithm>
#include <array>
#include <cstring>
#include <memory>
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
    void flush() {
        if(!used_)return;
        stream_.write(buffer_.data(),static_cast<std::streamsize>(used_));
        if(!stream_)throw std::runtime_error("Cannot write Drawing document");
        used_=0;
    }
private:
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
    void finish(){output_->flush();}
private:
    std::shared_ptr<BufferedDrawingJsonOutput> output_;
    nlohmann::detail::serializer<nlohmann::json> serializer_;
};
inline void write_drawing_json(std::ostream& stream,const nlohmann::json& value) {
    DrawingJsonWriter writer(stream);writer.value(value);writer.finish();
}
}
