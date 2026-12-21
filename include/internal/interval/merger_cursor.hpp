#pragma once

#include <utility>
#include <vector>
#include <tuple>
#include <cassert>
#include <algorithm>

#include "interval.hpp"
#include "cursor_merger.hpp"

template<typename T>
class MergerCursor;

using SubsetIntervalMergerCursor = MergerCursor<SubsetIntervalCursorMerger>;
using DFAIntervalMergerCursor = MergerCursor<DFAIntervalCursorMerger>;


template<typename T>
class MergerCursor{
// 归并多个区间;
// next() 按照区间的正序推出新的区间.
public:
    MergerCursor() = delete;
    MergerCursor(T &merger):
    merger_(merger), refcount_({}), current_end_(0)
    {
        if (merger_.more()) {
            auto [codepoint, record] = next_endpoint(merger_);
            refcount_ = std::move(record);
            current_start_ = codepoint;
            assert(check() && "初始 refcount_ 不能出现负计数");
        }
    };

    // 由 merger_ 获取正序的端点流，处理端点流并更新 refcount_, 根据 refcount_ 的更新情况判断是否出现新区间
    // 并返回新区间;
    // 出现起点端点时，端点内的目标状态集 (endpoint.target_state_set) 在 refcount_ 的内对应的计数 +1, 出现
    // refcount_ 未计数的元素插入对应的状态的一次计数;
    // 出现终点端点时, 端点内的目标状态集 (endpoint.target_state_set) 在 refcount_ 的内对应的计数 -1, 理论
    // 上来说, 此时不会存在状态在 refcount_ 上未有计数;
    SubsetInterval next() {
        assert(more());

        auto [codepoint, record] = next_endpoint(merger_);
        if (refcount_.empty()) {
            refcount_ = std::move(record);
            current_start_ = codepoint;
            // 检查 refcount_ 是否出现负计数.
            assert(check());
            return next();
        }

        auto insert_record = refresh_refcount(record);
        if (insert_record.empty()) {
            if (check_zero_refcount()) {
                current_end_ = codepoint;
                auto result = push_subset_interval();
                current_start_ = codepoint;
                clear_zero_refcount();
                return result;
            }
            return next();
        }
        else {
            current_end_ = codepoint;
            auto result = push_subset_interval();
            current_start_ = codepoint;
            insert_refcount(insert_record);
            clear_zero_refcount();
            return result;
        }
    };

    bool more() const {return merger_.more();};

private:
    T &merger_;
    // refcount_ 用于反向目标状态的计数;
    // refcount_ 在所有操作过程中保持按照反向目标状态的数值大小正序排列.
    std::vector<std::pair<size_t, int>> refcount_;
    // 记录当前区间的起点;
    uint32_t current_start_;
    // 记录已经出现的可能的区间终点, 如果未出现可能的的区间终点, current_end_ = 0
    uint32_t current_end_;

    SubsetInterval push_subset_interval() const {
        std::vector<size_t> target_state_set;
        target_state_set.reserve(refcount_.size());
        for (auto c: refcount_){
            target_state_set.push_back(c.first);
        }
        return SubsetInterval(current_start_, current_end_, std::move(target_state_set));
    };

    // 根据 next_endpoint() 返回的 record 更新 refcount_;
    // 返回需要插入计数的记录;
    // 返回结果记录需要插入元素和需要插入 refcount_ 位置的索引;
    // tuple 的第一个元素为 需要插入的元素, 第二个元素为需要插入 refcount_ 位置的索引, 第三个元素
    // 为需要插入的计数值;
    // 需要插入的元素需要插入的位置在记录的 refcount_ 的插入位置的后面;
    std::vector<std::tuple<size_t, size_t, int>> refresh_refcount(const std::vector<std::pair<size_t, int>>& record) {
        // i 是 record 的索引, j 是 refcount_ 的索引
        int i = 0, j = 0;
        // 记录需要插入元素和需要插入 refcount_ 位置的索引;
        // pair 的第一个元素为 需要插入的元素, 第二个元素为需要插入 refcount_ 位置的索引, 第三个元素为需要插入的计数值;
        // 需要插入的元素后续插入的位置在记录的 refcount 的插入位置的前面;
        std::vector<std::tuple<size_t, size_t, int>> insert_record;
        while (i < record.size() && j < refcount_.size()){
            if (record[i].first < refcount_[j].first){
                insert_record.emplace_back(std::make_tuple(record[i].first, j, record[i].second));
                ++i;
            }
            else if (record[i].first > refcount_[j].first){
                ++j;
            }
            else{ // record[i].first == refcount_[j].first
                refcount_[j].second += record[i].second;
                ++i, ++j;
            }
        }
        for (; i < record.size(); ++i){
            insert_record.emplace_back(std::make_tuple(record[i].first, refcount_.size(), record[i].second));
        }
        return insert_record;
    };
    
    // 推进 merger_ 一个端点并返回端点的码点值和状态计算记录;
    // 可以处理 merger_ 推出的多个重合端点情况, 把多个重合的端点的计数合并;
    // 状态计数结果按照 state 数值大小正序排序.
    std::pair<uint32_t, std::vector<std::pair<size_t, int>>> next_endpoint(SubsetIntervalCursorMerger& merger) {
        assert(merger.more());

        std::vector<std::pair<size_t, int>> record;
        auto [endpoint, _] = merger.next();
        int count = (endpoint.is_start) ? 1 : -1;
        for (size_t state : endpoint.target_state_set) record.emplace_back(std::make_pair(state, count));

        // 处理重合端点
        while (merger.more() && merger.get_next().first.codepoint == endpoint.codepoint) {
            auto [e, __] = merger.next();
            count = (e.is_start) ? 1 : -1;
            for (size_t state : e.target_state_set) {
                // 线性扫描更新计数.
                auto it = record.begin();
                while (true) {
                    if (it == record.end()) {
                        record.emplace_back(std::make_pair(state, count));
                        break;
                    }
                    if (it->first == state) {it->second += count; break;}
                    ++it;
                }
            }
        }

        // 清除计数为零的记录.
        auto it = record.begin();
        auto erase_p = record.end();
        while (it != record.end()) {
            if (it->second == 0) {
                erase_p = it;
                ++it;
                while (it != record.end()) {
                    if (it->second != 0) {std::swap(*it, *erase_p); ++erase_p;}
                    ++it; 
                }
                break;
            }
            ++it;
        }
        record.erase(erase_p, record.end());

        // record 内元素按照 state 数值大小排序.
        std::sort(record.begin(), record.end(), [](std::pair<size_t, int>& first, std::pair<size_t, int>& second) -> bool {
            return first .first <= second.first;
        });
        return {endpoint.codepoint, record};
    };

    std::pair<uint32_t, std::vector<std::pair<size_t, int>>> next_endpoint(DFAIntervalCursorMerger& merger) {
        assert(merger.more());

        std::vector<std::pair<size_t, int>> record;
        auto [endpoint, _] = merger.next();
        record.emplace_back(std::make_pair(endpoint.target_state, (endpoint.is_start) ? 1 : -1));

        // 处理重合端点
        while (merger.more() && merger.get_next().first.codepoint == endpoint.codepoint) {
            auto [e, __] = merger.next();
            // 线性扫描更新计数.
            auto it = record.begin();
            int count = (e.is_start) ? 1 : -1;
            while (true) {
                if (it == record.end()) {
                    record.emplace_back(std::make_pair(e.target_state, count));
                    break;
                }
                if (it->first == e.target_state) {it->second += count; break;};
                ++it;
            }
        }

        // 消除计数为零的记录.
        auto it = record.begin();
        auto erase_p = record.end();
        while (it != record.end()) {
            if (it->second == 0) {
                erase_p = it;
                ++it;
                while (it != record.end()) {
                    if (it->second != 0) {std::swap(*it, *erase_p); ++erase_p;}
                    ++it;
                }
                break;
            }
            ++it;
        }
        record.erase(erase_p, record.end());

        // record 内元素按照 state 数值大小排序.
        std::sort(record.begin(), record.end(), [](std::pair<size_t, int>& first, std::pair<size_t, int>& second) -> bool {
            return first .first <= second.first;
        });
        return {endpoint.codepoint, record};
    };


    void insert_refcount(const std::vector<std::tuple<size_t, size_t, int>> &insert_record) {
        int l_idx = static_cast<int>(refcount_.size()) - 1;
        // 记录 refcount_ 原来的大小 
        int original_size = static_cast<int>(refcount_.size());
        refcount_.resize(refcount_.size() + insert_record.size());
        int n = static_cast<int>(insert_record.size()) - 1;
        int r_idx = static_cast<int>(refcount_.size()) - 1;

        // 插入点最末尾的情况.
        while (n >= 0 && std::get<1>(insert_record[n]) == original_size){
            assert(std::get<2>(insert_record[n]) > 0 && "确保需要插入的计数值大于 0");
            refcount_[r_idx] = std::make_pair(std::get<0>(insert_record[n]), std::get<2>(insert_record[n]));
            --r_idx;
            --n;
            assert(r_idx >= 0);
        }

        while (l_idx >= 0 && n >= 0){
            if (l_idx == std::get<1>(insert_record[n])){
                refcount_[r_idx] = refcount_[l_idx];
                --r_idx, --l_idx;
                while (n >= 0 && l_idx == std::get<1>(insert_record[n])-1){
                    assert(std::get<2>(insert_record[n]) > 0 && "确保需要插入的计数值大于 0");
                    refcount_[r_idx] = std::make_pair(std::get<0>(insert_record[n]), std::get<2>(insert_record[n]));
                    --r_idx, --n;
                }
            }
            else{ // l_idx != insert_record[n].second
                refcount_[r_idx] = refcount_[l_idx];
                --r_idx, --l_idx;
            }
        }
    };

    // 清除 refcount_ 内计数为 0 的元素.
    void clear_zero_refcount() {
        auto it = refcount_.begin();
        while (it != refcount_.end()){
            if (it->second != 0) ++it;
            else{
                // 需要删除的元素的起点位置
                auto it2 = it;
                ++it;
                while (it != refcount_.end()){
                    if (it->second != 0){
                        *it2 = *it;
                        ++it, ++it2;
                    }
                    else{
                        ++it;
                    }
                }
                refcount_.erase(it2, refcount_.end());
                return ;
            }
        }
        return ;
    };

    // 检查 refcount_ 是否存在计数为 0 的元素.
    bool check_zero_refcount() const {
        for (auto c: refcount_){
            if (c.second == 0) return true;
        }
        return false;
    }

    // 检查 refcount_ 的正确性 (不能出现负数的计数)
    bool check() const {
        for (auto& c : refcount_) if (c.second < 0) return false;
        return true;
    };
};
