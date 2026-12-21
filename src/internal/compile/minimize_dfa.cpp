#include <vector>
#include <cassert>
#include <utility>
#include <numeric>
#include <unordered_set>
#include <queue>

#include "compile.hpp"
#include "state_set_ops.hpp"
#include "dfa.hpp"
#include "interval.hpp"
#include "dfa_interval_cursor.hpp"
#include "subset_interval_cursor.hpp"
#include "cursor_merger.hpp"
#include "merger_cursor.hpp"

namespace{

    class ReverseTransitionBuilder{
    // ReverseTransition 的构造器, feed 接口接受端点流, 出现区间时会往 target_ 推入区间;
    // 目前未出现区间终点时， current_end_ = 0;
    public:
        ReverseTransitionBuilder() = delete;

        ReverseTransitionBuilder(SubsetIntervalSet &target):
            target_(target), current_start_(0), current_end_(0), refcount_({}){};

        void feed(DFAEndpoint &endpoint, size_t source_state){
            if (refcount_.empty()){
                // refcount_ 为空时, 新接受到的下一个端点只能是起点
                assert(endpoint.is_start);
                current_start_ = endpoint.codepoint;
                refcount_.emplace_back(std::make_pair(source_state, 1));
                return ;
            }

            if (endpoint.is_start){
                // it 记录可能出现的新计数的插入点
                auto it = refcount_.begin();
                while (it != refcount_.end()){
                    if (it->first < source_state) ++it;
                    // 出现区间终点信号，跳出，交给下一步处理
                    else if (it->first > source_state) break;
                    else{ // it->first == source_state
                        ++it->second;
                        return ;
                    }
                }

                // 存在重合区间起点的情况
                if (endpoint.codepoint == current_start_){
                    refcount_.emplace(it, std::make_pair(source_state, 1));
                    return ;
                }
                
                // 能从上一个 while 循环跳出来都是出现了区间终点信号
                // 出现区间终点信号，推出区间，更新当前区间信息;
                if (current_end_ != 0){
                    push_interval();
                    refcount_.emplace(it, std::make_pair(source_state, 1));
                    clear_zero_refcount();
                    // 插入新的端点计数前，refcount 不为空, 那么current_end_ 和 输入的 endpoint 之间还存在一个区间
                    if (refcount_.size() > 1){
                        current_start_ = current_end_;
                        current_end_ = endpoint.codepoint;
                        push_interval();
                    }
                    current_start_ = endpoint.codepoint;
                    current_end_ = 0;
                }
                else{ // current_end_ == 0 
                    current_end_ = endpoint.codepoint;
                    push_interval();
                    refcount_.emplace(it, std::make_pair(source_state, 1));
                    current_start_ = endpoint.codepoint;
                    current_end_ = 0;
                }
                return ;

            }
            else{ // !endpoint.is_start 
                auto it = refcount_.begin();
                if (current_end_ != 0){
                    // 出现下一个区间的终点，把目前区间推出，更新当前区间信息
                    // 另外, 如果存在重合端点的情况交给下的代码处理
                    if (current_end_ != endpoint.codepoint){
                        push_interval();
                        current_start_ = current_end_;
                        current_end_ = 0;
                    }
                }
                while (it != refcount_.end()){
                    if (it->first < source_state) ++it;
                    else if (it->first > source_state){
                        // 理论上不会出现一个终点类型的端点在 refcount_ 上没有计数
                        assert(false);
                    }
                    else{
                        --it->second;
                        // 非重合终点情况, 更新 current_end_
                        if (it->second == 0){
                            if (current_end_ == 0) current_end_ = endpoint.codepoint;
                        }
                        return;
                    }
                }
                assert(false); // endpoint.target_state 不可能在 refcount_ 中没有计数 
            }
                
        }

        // 检查 refcount 中的所有计数是否清零 (端点流输入完毕, refcount_ 所有计数都应该清零);
        // 推出最后一个区间.
        void finish() {
            if (current_start_ != 0) {
                assert(current_end_ != 0);
                push_interval();
                clear_zero_refcount();
                assert(refcount_.empty());
            }

        };

    private:
        // 被构建的目标
        SubsetIntervalSet &target_;
        uint32_t current_start_;
        uint32_t current_end_;
        // 用于记录输入的端点流中, target state 的出现次数;
        // 在 refcount 的所有操作过程中, 保持按照 target state 的值的正序排列
        std::vector<std::pair<size_t, int>> refcount_;

        // 按照目前的 current_start_, current_end_ 和 refcount_ 生成 SubsetInterval 推到 target_ 末端;
        void push_interval(){
            std::vector<size_t> target_state_set;
            for (auto it = refcount_.begin(); it != refcount_.end(); ++it){
                target_state_set.push_back(it->first);
            }
            target_.emplace_back(SubsetInterval{current_start_, current_end_, std::move(target_state_set)});
        }
        
        // 清除 refcount_ 内计数为 0 的元素
        void clear_zero_refcount(){
            auto it = refcount_.begin();
            while (it != refcount_.end()){
                if (it->second == 0){
                    // 记录需要移除的元素的迭代器
                    auto remove_it = it;
                    ++it;
                    while (it != refcount_.end()){
                        if (it->second != 0){
                            *remove_it = std::move(*it);
                            ++remove_it;
                        }
                        ++it;
                    }
                    refcount_.erase(remove_it, refcount_.end());
                    break;
                }
                ++it;
            }
        }
        
    };


    // 构建反向转移表 (reverse transition table)
    // 反向转移表结构为 std::vector<SubsetInterval>
    // 具体表现为一个目标状态由码点区间可映射多个起始状态 
    std::vector<SubsetIntervalSet> build_reverse_transition_table(
        const std::vector<DFAIntervalSet> &transition_table
    ){

        std::vector<DFAIntervalCursor> cursors;
        // 构建 cursor 列表
        // 0 为 "死" 状态, 索引从 1 开始 
        // cursor 的 label 为 i, 即为 dfa 的起始状态
        for (int i = 1; i < transition_table.size(); ++i){
            if (!transition_table[i].empty()) {
                cursors.emplace_back(DFAIntervalCursor(transition_table[i], i));
            }

        }

        DFAIntervalCursorMerger merger = DFAIntervalCursorMerger(cursors);
        std::vector<SubsetIntervalSet> ans(transition_table.size());
        std::vector<ReverseTransitionBuilder> builders;
        for (size_t i = 0; i < ans.size(); ++i){
            builders.emplace_back(ReverseTransitionBuilder(ans[i]));
        }

        while (merger.more()){
            auto [endpoint, label] = merger.next();
            builders[endpoint.target_state].feed(endpoint, label);
        }

        for (int i=0; i < builders.size(); ++i) builders[i].finish();
        
        return ans;
    };


}


DFA minimize_dfa(const DFA &dfa){

    const std::vector<DFAIntervalSet> &transition_table = dfa.transition_table_;
    size_t n = transition_table.size();

    // 构建反向转移表
    std::vector<SubsetIntervalSet> reverse_transition_table = build_reverse_transition_table(transition_table);

    // 划分等价状态集
    std::vector<size_t> final_state_set = dfa.final_state_set_;
    // dfa 内除 "死" 状态和最终状态外的所有状态
    std::vector<size_t> s;
    s.reserve(n - final_state_set.size() - 1);
    size_t i = 0;
    for (size_t j = 1; j < n; ++j){
        if (i < final_state_set.size() && j == final_state_set[i]) ++i;
        else s.push_back(j);
    }
    // block[0] 预留给 "死"状态 0.
    std::vector<std::vector<size_t>> blocks;
    if (!s.empty()) blocks = {{0}, std::move(s), final_state_set};
    else blocks = {{0}, final_state_set};
    // 状态对应状态集 (block) 的映射表
    std::vector<size_t> state_to_block(n, 0);
    //待处理的 state set
    std::queue<std::vector<size_t>> pending_state_set;
    pending_state_set.push(final_state_set);
    for (size_t idx = 1; idx < blocks.size(); ++idx) {
        for (size_t state: blocks[idx]) state_to_block[state] = idx;
    }
    // 用于快速判断一个状态集里有哪些状态和状态集 x 相交
    std::vector<size_t> in_x_stamp(n, 0);
    size_t current_stamp = 0;
    while (!pending_state_set.empty()){
        auto a_state_set = std::move(pending_state_set.front());
        pending_state_set.pop();
        std::vector<SubsetIntervalCursor> cursors;
        for (auto state: a_state_set){
            if (!reverse_transition_table[state].empty()) {
                cursors.emplace_back(SubsetIntervalCursor(reverse_transition_table[state], state));
            }
        }
        SubsetIntervalCursorMerger merger(cursors);
        SubsetIntervalMergerCursor merger_cursor(merger);
        // 记录已经遍历过的方向目标状态集
        std::unordered_set<std::vector<size_t>, StateSetHash> visited_state_set;
        while(merger_cursor.more()){
            
            std::vector<size_t> x = merger_cursor.next().target_state_set;
            if (visited_state_set.find(x) != visited_state_set.end()){
                // x 已经被遍历过, 跳过本次循环.
                continue;
            }

            visited_state_set.insert(x);
            // 用于记录和 x 用相交的块在 blocks 上的索引
            std::vector<size_t> intersected_blocks_idx;
            for (size_t state: x){
                state_set_insert(intersected_blocks_idx, state_to_block[state]);
            }

            // 更新时间戳
            ++current_stamp;
            // 用当前时间戳 current_stamp 更新 in_x_stamp;
            for (size_t state: x) in_x_stamp[state] = current_stamp;

            // 用 x 切分 blocks 内所有状态集并根据切分结果更新 blocks 和 pending_state_set
            for (size_t y_idx: intersected_blocks_idx){
                // 计算 y 被 x 切分的结果
                std::vector<size_t> y_diff_x;
                std::vector<size_t> y_ints_x;
                for (size_t state: blocks[y_idx]){
                    if (in_x_stamp[state] == current_stamp){
                        y_ints_x.push_back(state);
                    }
                    else{
                        y_diff_x.push_back(state);
                    }
                }
                
                if (!y_diff_x.empty() && !y_ints_x.empty()){

                    // 把大小更小的切分结果放入待处理队列
                    if (y_diff_x.size() < y_ints_x.size()){
                        pending_state_set.push(y_diff_x);
                    }
                    else{
                        pending_state_set.push(y_ints_x);
                    }

                    // 根据 y 的切分结果更新 blocks.
                    // 为避免索引 blocks 的其他元素索引产生变化, y 被原地替代成 y_diff_x.
                    blocks[y_idx] = std::move(y_diff_x);
                    blocks.push_back(std::move(y_ints_x));

                    // 根据切分结果更新 state_to_block
                    for (size_t state: blocks[y_idx]) state_to_block[state] = y_idx;
                    size_t idx = blocks.size() - 1;
                    for (size_t state: blocks[idx]) state_to_block[state] = idx; 
                }
            }
            
        }
    }

    // 根据切分的等价状态集 (blocks), 状态对应等价状态集状态集 (block) 的映射表 (state_to_block),
    // 归并原 DFA 的转移状态表, 构建最小化 DFA 的转移状态表.
    // 新状态值为 blocks 的索引值, 原状态可通过 state_to_block 检索出对应得新状态值;
    // 转移状态表的第一个元素固定留给 "死" 状态 0, "死" 状态的 DFAIntervalSet 为空.
    std::vector<DFAIntervalSet> minimization_transition_table(blocks.size(), DFAIntervalSet{});
    for (size_t idx = 0; idx < blocks.size(); ++idx){
        const std::vector<size_t> &block = blocks[idx];
        
        // 归并 block 内所有状态在原 DFA 里的转移状态数轴 (DFAIntervalSet)
        std::vector<DFAIntervalCursor> cursors;
        for (size_t state : block) {
            if (!transition_table[state].empty()) cursors.emplace_back(DFAIntervalCursor(transition_table[state], state));
        }
        if (cursors.empty()) continue;
        DFAIntervalCursorMerger merger = DFAIntervalCursorMerger(cursors);
        DFAIntervalMergerCursor merger_cursor = DFAIntervalMergerCursor(merger);
        
        // 构建最小化 DFA 状态转移表.
        while (merger_cursor.more()) {
            SubsetInterval t = merger_cursor.next();
            assert(!t.target_state_set.empty() && "目标状态集不能为空");
            minimization_transition_table[idx].emplace_back(
                DFAInterval{t.start, t.end, state_to_block[t.target_state_set[0]]}
            );
        }
    }

    // 计算最小化 DFA 的最终状态集.
    std::vector<size_t> minimization_final_state_set;
    for (size_t final_state : final_state_set) minimization_final_state_set.push_back(state_to_block[final_state]);
    std::sort(minimization_final_state_set.begin(), minimization_final_state_set.end());
    auto it = std::unique(minimization_final_state_set.begin(), minimization_final_state_set.end());
    minimization_final_state_set.erase(it, minimization_final_state_set.end());

    // 构建最小化 DFA.
    DFA minimization_dfa = DFA();
    minimization_dfa.transition_table_ = std::move(minimization_transition_table);
    minimization_dfa.final_state_set_ = std::move(minimization_final_state_set);
    minimization_dfa.initial_state_ = state_to_block[1];
    minimization_dfa.reset();

    return minimization_dfa;
};