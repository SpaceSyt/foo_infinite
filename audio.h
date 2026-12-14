#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <memory>
#include <numeric>
#include <stdexcept>
#include <string>
#include <unordered_map>

namespace infinite {
using Embedding = std::array<float,200>;
using Audio = std::shared_ptr<const Embedding>;

inline std::string audioKey(std::string name) {
    if (name.starts_with("file://")) name.erase(0,7);
    for (char& c : name) {
        if (c=='/') c='\\';
        else if (c>='A' && c<='Z') c += 32;
    }
    return name;
}

class AudioIndex {
    struct Record {
        uint64_t size, stamp;
        std::shared_ptr<Embedding> vec;
    };
    std::unordered_map<std::string, Record> records;
public:
    // Little endian, IEEE float32. Reject the entire file on malformed records.
    explicit AudioIndex(std::istream& in) {
        auto read = [&](void* out, size_t bytes) {
            if (!in.read(static_cast<char*>(out),bytes)) throw std::runtime_error("truncated audio index");
        };
        char magic[8];
        uint32_t count;
        read(magic,8); read(&count,4);
        if (std::string(magic,8)!="INFMUS01" || count>5000000) throw std::runtime_error("invalid audio index");
        std::array<double,200> sum{};
        for (uint32_t i=0;i<count;++i) {
            Record r;
            uint32_t length;
            read(&length,4); read(&r.size,8); read(&r.stamp,8);
            if (!length || length>131072) throw std::runtime_error("invalid index path");
            std::string name(length,'\0');
            read(name.data(),length);
            r.vec=std::make_shared<Embedding>();
            read(r.vec->data(),sizeof(Embedding));
            double norm=0;
            for (size_t j=0;j<sum.size();++j) {
                double x=(*r.vec)[j];
                sum[j]+=x;
                norm+=x*x;
            }
            if (!std::isfinite(norm) || std::abs(norm-1)>0.005) throw std::runtime_error("invalid audio vector");
            records.emplace(audioKey(name),std::move(r));
        }
        if (in.peek()!=EOF || records.size()!=count) throw std::runtime_error("invalid index records");
        // Remove the common direction of the library before cosine comparison.
        if (count>=3) for (auto& [key,r] : records) {
            Embedding centered;
            double norm=0;
            for (size_t j=0;j<sum.size();++j) {
                centered[j]=float((*r.vec)[j]-sum[j]/count);
                norm+=centered[j]*centered[j];
            }
            if (norm<1e-10) { r.vec.reset(); continue; }
            auto scale=float(1/std::sqrt(norm));
            for (size_t j=0;j<sum.size();++j) (*r.vec)[j]=centered[j]*scale;
        }
    }
    Audio find(const std::string& path,uint64_t size,uint64_t stamp) const {
        auto it=records.find(audioKey(path));
        if (it==records.end()) return {};
        const auto& r=it->second;
        if ((size!=UINT64_MAX && r.size!=size) || (stamp && r.stamp!=stamp)) return {};
        return r.vec;
    }
};
} // namespace infinite
