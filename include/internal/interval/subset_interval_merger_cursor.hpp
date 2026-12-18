#pragma once

#include <utility>
#include <vector>
#include <tuple>

#include "interval.hpp"
#include "cursor_merger.hpp"


class SubsetIntervalMergerCursor{
// 归并多个 SubsetIntervalSet;
// next() 按照区间的正序推出新 SubIntervalSet 的区间.
public:
    SubsetIntervalMergerCursor() = delete;
    SubsetIntervalMergerCursor(SubsetIntervalCursorMerger &merger):
    merger_(merger), refcount_({}), current_end_(0)
    {
        assert(merger.more());
        auto [codepoint, record] = next_endpoint();
        refcount_ =std::move(record);
        current_start_ = codepoint;
        assert(check() && "初始 refcount_ 不能出现负计数");
    };

    // 由 merger_ 获取正序的端点流，处理端点流并更新 refcount_, 根据 refcount_ 的更新情况判断是否出现新区间
    // 并返回新区间;
    // 出现起点端点时，端点内的目标状态集 (endpoint.target_state_set) 在 refcount_ 的内对应的计数 +1, 出现
    // refcount_ 未计数的元素插入对应的状态的一次计数;
    // 出现终点端点时, 端点内的目标状态集 (endpoint.target_state_set) 在 refcount_ 的内对应的计数 -1, 理论
    // 上来说, 此时不会存在状态在 refcount_ 上未有计数;
    SubsetInterval next();

    inline bool more() const {return merger_.more();};

private:
    SubsetIntervalCursorMerger &merger_;
    // refcount_ 用于反向目标状态的计数;
    // refcount_ 在所有操作过程中保持按照反向目标状态的数值大小正序排列.
    std::vector<std::pair<size_t, int>> refcount_;
    // 记录当前区间的起点;
    uint32_t current_start_;
    // 记录已经出现的可能的区间终点, 如果未出现可能的的区间终点, current_end_ = 0
    uint32_t current_end_;
    // 目前接收的端点的码点位置;
    uint32_t current_;

    SubsetInterval push_subset_interval() const;

    // 根据 next_endpoint() 返回的 record 更新 refcount_;
    // 返回需要插入计数的记录;
    // 返回结果记录需要插入元素和需要插入 refcount_ 位置的索引;
    // tuple 的第一个元素为 需要插入的元素, 第二个元素为需要插入 refcount_ 位置的索引, 第三个元素
    // 为需要插入的计数值;
    // 需要插入的元素需要插入的位置在记录的 refcount_ 的插入位置的后面;
    std::vector<std::tuple<size_t, size_t, int>> refresh_refcount(const std::vector<std::pair<size_t, int>>& record);
    
    // 推进 merger_ 一个端点并返回端点的码点值和状态计算记录;
    // 可以处理 merger_ 推出的多个重合端点情况, 把多个重合的端点的计数合并;
    // 状态计数结果按照 state 数值大小正序排序.
    std::pair<uint32_t, std::vector<std::pair<size_t, int>>> next_endpoint();

    void insert_refcount(const std::vector<std::tuple<size_t, size_t, int>> &insert_record);

    // 清除 refcount_ 内计数为 0 的元素.
    void clear_zero_refcount();

    // 检查 refcount_ 是否存在计数为 0 的元素.
    inline bool check_zero_refcount() const {
        for (auto c: refcount_){
            if (c.second == 0) return true;
        }
        return false;
    }

    // 检查 refcount_ 的正确性 (不能出现负数的计数)
    inline bool check() const {
        for (auto& c : refcount_) if (c.second < 0) return false;
        return true;
    };
};
