#pragma once

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <future>
#include <span>
#include <thread>
#include <vector>

namespace zima::kernel::detail {
// Jobs read immutable Assembly leaves and own disjoint, preallocated
// result slots. Join before the caller publishes them in occurrence order.
// The caller participates and the futures also join during unwinding.
template<class Prepare>
std::size_t prepare_assembly_packets(std::span<const std::size_t> jobs,bool parallel,const Prepare& prepare) {
    if(!parallel||jobs.size()<2) {
        for(auto index:jobs)prepare(index);
        return jobs.empty()?0:1;
    }
    const auto workers=std::min<std::size_t>(jobs.size(),std::clamp(std::thread::hardware_concurrency(),2u,4u));
    std::atomic_size_t cursor{};
    const auto worker=[&] {
        for(;;) {
            const auto j=cursor.fetch_add(1,std::memory_order_relaxed);
            if(j>=jobs.size())return;
            prepare(jobs[j]);
        }
    };
    std::vector<std::future<void>> pending;
    for(std::size_t j=1;j<workers;++j)pending.push_back(std::async(std::launch::async,worker));
    worker();
    for(auto& task:pending)task.get();
    return workers;
}
} // namespace zima::kernel::detail
