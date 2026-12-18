#include <vector>
#include <cassert>
#include <utility>
#include <algorithm>
#include <tuple>

#include "subset_interval_merger_cursor.hpp"
#include "cursor_merger.hpp"
#include "interval.hpp"


SubsetInterval SubsetIntervalMergerCursor::next(){
    assert(more());

    auto [codepoint, record] = next_endpoint();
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


std::pair<uint32_t, std::vector<std::pair<size_t, int>>> SubsetIntervalMergerCursor::next_endpoint() {
    assert(merger_.more());

    std::vector<std::pair<size_t, int>> record;
    auto [endpoint, _] = merger_.next();
    int count = (endpoint.is_start) ? 1 : -1;
    for (size_t state : endpoint.target_state_set) record.emplace_back(std::make_pair(state, count));

    // 处理重合端点
    while (merger_.more() && merger_.get_next().first.codepoint == endpoint.codepoint) {
        auto [e, __] = merger_.next();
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


SubsetInterval SubsetIntervalMergerCursor::push_subset_interval() const {
    std::vector<size_t> target_state_set;
    target_state_set.reserve(refcount_.size());
    for (auto c: refcount_){
        target_state_set.push_back(c.first);
    }
    return SubsetInterval(current_start_, current_end_, std::move(target_state_set));
}


std::vector<std::tuple<size_t, size_t, int>> SubsetIntervalMergerCursor::refresh_refcount(
    const std::vector<std::pair<size_t, int>>& record
){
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


void SubsetIntervalMergerCursor::insert_refcount(const std::vector<std::tuple<size_t, size_t, int>>& insert_record){
    auto l_idx = refcount_.size()-1;
    // 记录 refcount_ 原来的大小 
    auto original_size = refcount_.size();
    refcount_.resize(refcount_.size() + insert_record.size());
    int n = insert_record.size() - 1;
    auto r_idx = refcount_.size() - 1;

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
}


void SubsetIntervalMergerCursor::clear_zero_refcount(){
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
}


