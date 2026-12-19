#include "Automata.h"

#include <algorithm>
#include <fstream>
#include <iomanip>
#include <map>
#include <sstream>
#include <utility>

namespace minic::lex{
    namespace{
        //每个正则子树产生一个单入口、单出口的片段，父节点通过 ε 边连接各片段
        struct Fragment{
            int start;
            int end;
        };

        class ThompsonBuilder{
            private:
            Nfa nfa_;

            //新状态追加到数组末尾，它的下标恰好等于追加前的数组长度
            int state(){
                const int id=static_cast<int>(nfa_.states.size());
                nfa_.states.emplace_back();
                return id;
            }
            //ε 边允许自动机直接换状态，输入游标保持不动
            //NfaEdge 的三个字段依次为目标状态、字符集合和是否为 ε 边
            void epsilon(int from,int to){
                nfa_.states[from].edges.push_back({to,{},true});
            
            }

            //按正则树的节点类型递归拼图。每次返回的 start 和 end 都属于 nfa_.states
            Fragment construct(const RegexNode& node){
                if(node.kind ==RegexKind::Characters){
                    //普通字符和字符集都只消耗一个字符
                    const int start =state();
                    const int end =state();
                    nfa_.states[start].edges.push_back({end,node.characters,false});
                    return {start,end};
                }
                if(node.kind ==RegexKind::Concatenate){
                    auto result =construct(*node.children.front());
                    for(std::size_t i=1;i<node.children.size();++i){
                        const auto next =construct(*node.children[i]);
                        epsilon(result.end,next.start);
                        result.end=next.end;
                    }   
                    return result;
                }
                //选择和重复需要额外的入口与出口，分别负责分流、汇合或绕过子片段
                const int start=state();
                const int end=state();

                if(node.kind ==RegexKind::Alternate){
                    //对 a|bc，从同一入口分出两条 ε 边，分别进入 a 和 bc
                    //任意一个分支走完，都能经 ε 边到达同一出口
                    for(const auto& child:node.children){
                        const auto branch =construct(*child);
                        epsilon(start,branch.start);
                        epsilon(branch.end,end);
                    }
                }
                else{
                    //剩余三种节点只有一个子表达式 R 先建立经过 R 一次的基本路径
                    // R* 可跳过、可重复，R+ 只可重复，R? 只可跳过
                    const auto child=construct(*node.children.front());
                    epsilon(start,child.start);
                    epsilon(child.end,end);
                    if(node.kind ==RegexKind::Star||node.kind ==RegexKind::Optional){
                        //直接从入口到出口，对应 R 出现零次
                        epsilon(start,end);
                    }
                    if(node.kind ==RegexKind::Star||node.kind ==RegexKind::Plus){
                        epsilon(child.end,child.start);
                    }
                }
                return {start,end};
            }



            public:
            //所有规则并列接在公共起点下，接受态记录规则下标，匹配等长时下标小者优先
            Nfa build(const std::vector<std::unique_ptr<RegexNode>>& patterns){
                nfa_.start=state();
                //从公共起点出发，不消耗字符就能进入任意一条规则的片段
                for (std::size_t i=0;i<patterns.size();++i){
                    //各片段的出口分别标记规则编号，后面才能区分 KW_INT、IDENT 和 %skip 等
                    const auto fragment=construct(* patterns[i]);
                    epsilon(nfa_.start,fragment.start);
                    nfa_.states[fragment.end].acceptingRule=static_cast<int>(i);
                }
                //构造器只使用一次，将整个状态表的所有权交给调用者
                return std::move(nfa_);
            }
        };

        //ε-closure(S) 包含从 S 出发，经过零条或多条 ε 边能到达的全部状态
        std::vector<int> closure(const Nfa& nfa,const std::vector<int>& seeds){
            std::vector<bool> visited(nfa.states.size(),false);
            std::vector<int> pending;
            //走零条边也算可达，所以先将去重后的种子本身放入结果
            for(int s:seeds){
                if(!visited[s]){
                    visited[s]=true;
                    pending.push_back(s);
                }
            }
            //pending 同时充当队列和结果。i 指向待展开的状态，新发现的状态追加到末尾
            //每个状态入队时立刻标记，即使 ε 边形成环，也不会重复展开同一状态
            for(std::size_t i=0;i<pending.size();++i){
                for(const auto& edge:nfa.states[pending[i]].edges){
                    if(edge.epsilon && !visited[edge.target]){
                        visited[edge.target]=true;
                        pending.push_back(edge.target);
                    }
                }
            }
            //用 vector 作为 map 的键。排序后 {2, 1} 和 {1, 2} 才会对应同一个键
            std::sort(pending.begin(),pending.end());
            return pending;
        }

        //一个子集中的状态都已读过相同长度的输入，因此这里只解决等长匹配的优先级
        int acceptingRule(const Nfa& nfa,const std::vector<int>& subset){
            int best =-1;
            for(int s:subset){
                const int rule =nfa.states[s].acceptingRule;
                if(rule>=0&&(best<0||rule<best)){
                    best =rule;
                }
            }
            return best;
        }

        //转义字符串中的特殊字符，使其能在 DOT 格式中正确显示
        std::string dotEscape(const  std::string& value){
            std::string result;
            for(char c:value){
                if(c=='\\'||c=='"') result +='\\';
                result +=c;
            }
            return result;
        }

        //把字节转换为人能读懂的边标签
        std::string characterLabel(std::size_t c){
            if (c == '\n') return "\\n";
            if (c == '\r') return "\\r";
            if (c == '\t') return "\\t";
            if (c >= 32 && c < 127) return std::string(1, static_cast<char>(c));
            std::ostringstream out;
            out << "\\x" << std::hex << std::setw(2) << std::setfill('0') << c;
            return out.str();
        }

        //逐位检查字符集合，将连续可打印字符压缩为区间标签（如 A-Z），其余以逗号分隔
        std::string setLabel(const CharacterSet& characters){
            std::string label;
            std::size_t c = 0;
            while(c < AlphabetSize){
                if(!characters.test(c)){
                    ++c;
                    continue;
                }
                std::size_t end = c;
                if(c >= 32 && c < 127){
                    while(end + 1 < 127 && characters.test(end + 1)){
                        ++end;
                    }
                }
                if(!label.empty()) label += ',';
                if(end >= c + 2){
                    label += characterLabel(c) + "-" + characterLabel(end);
                }
                else if(end == c + 1){
                    label += characterLabel(c) + "," + characterLabel(end);
                }
                else{
                    label += characterLabel(c);
                }
                c = end + 1;
            }
            return label;
        }

        //rankdir=LR 让图从左向右排列。额外的点 start 只用于画出指向初态的箭头
        void dotStart(std::ostream& out,int start){
            out<< "digraph Automaton {\n  rankdir=LR;\n  start [shape=point];\n"
            << "  start -> s" << start << ";\n";
        }

        //普通状态画单圆，接受状态画双圆并标出规则名，便于检查关键字和标识符的优先级
        void dotState(std::ostream& out,int id,int rule,const std::vector<LexerRule>& rules){
            out<< "  s" << id << " [shape=" << (rule < 0 ? "circle" : "doublecircle")
            << ", label=\"" << id;
            if(rule >=0) out <<": "<<dotEscape(rules[rule].name);
            out << "\"];\n";
        }

        //完成 DOT 图的生成，关闭文件并返回结果
        bool finishDot(std::ofstream& out,const std::filesystem::path& file,std::string& error){
            out<<"}\n";
            out.close();
            if(!out){
                error="cannot write automaton DOT file: "+file.u8string();
                return false;
            }
            return true;
        }
    }

    //每次生成都使用全新的构造器，保证状态编号和规则编号只对应本次传入的正则树
    Nfa buildNfa(const std::vector<std::unique_ptr<RegexNode>>& patterns){
        return ThompsonBuilder().build(patterns);
    }

    //子集构造法
    Dfa determinize(const Nfa& nfa){
        Dfa dfa;
        if(nfa.states.empty()) return dfa;
        //两张表方向相反。subsets[i] 查出 DFA 状态 i 代表哪些 NFA 状态
        std::vector<std::vector<int>> subsets{closure(nfa,{nfa.start})};
        std::map<std::vector<int>,int> ids;

        ids.emplace(subsets.front(),0);
        dfa.states.emplace_back();
        dfa.states[0].acceptingRule =acceptingRule(nfa,subsets[0]);

        //新发现的集合会追加到 subsets。循环随之延长，只处理从初态实际可达的集合
        for(std::size_t i=0; i<subsets.size();++i){
            //每个集合对应一个 DFA 状态
            const auto subset=subsets[i];
            for(std::size_t c=0;c<AlphabetSize; ++c) {
                std::vector<int> moved;
                for (int s : subset) {
                    for (const auto& edge : nfa.states[s].edges) {
                        if (!edge.epsilon && edge.characters.test(c)) moved.push_back(edge.target);
                    }
                }
                if (moved.empty()) continue;
                auto next = closure(nfa, moved);
                const int nextId = static_cast<int>(subsets.size());
                const auto inserted = ids.emplace(next, nextId);
                if (inserted.second) {
                    dfa.states.emplace_back();
                    dfa.states.back().acceptingRule = acceptingRule(nfa, next);
                    subsets.push_back(std::move(next));
                }
                dfa.states[i].transitions[c] = inserted.first->second;
            }
        }
        return dfa;
    }

    //用等价状态划分法最小化 determinize 产生的 DFA
    Dfa minimize(const Dfa& dfa) {
        if (dfa.states.empty()) return {};

        auto states = dfa.states;
        const int dead = static_cast<int>(states.size());
        states.emplace_back();
        for (auto& state : states) {
            for (int& target : state.transitions) if (target < 0) target = dead;
        }
        std::vector<int> groups(states.size());
        std::map<int, int> initialGroups;
        for (std::size_t i = 0; i < states.size(); ++i) {
            const auto entry = initialGroups.emplace(states[i].acceptingRule,
                                                static_cast<int>(initialGroups.size()));
            groups[i] = entry.first->second;
        }
        for (;;) {
            std::map<std::array<int, AlphabetSize + 1>, int> signatures;
            std::vector<int> refined(states.size());
            for (std::size_t i = 0; i < states.size(); ++i) {
                std::array<int, AlphabetSize + 1> signature{};
                signature[0] = states[i].acceptingRule;
                for (std::size_t c = 0; c < AlphabetSize; ++c) {
                    signature[c + 1] = groups[states[i].transitions[c]];
                }
                const auto entry = signatures.emplace(signature, static_cast<int>(signatures.size()));
                refined[i] = entry.first->second;
            }
            if (refined == groups) break;
            groups = std::move(refined);
        }

        const int groupCount = *std::max_element(groups.begin(), groups.end()) + 1;
        std::vector<int> representative(groupCount, -1);
        for (std::size_t i = 0; i < states.size(); ++i) representative[groups[i]] = static_cast<int>(i);
        const int deadGroup = groups[dead];
        const int startGroup = groups[dfa.start];
        std::vector<int> remap(groupCount, -1);
        Dfa result;
        for (int group = 0; group < groupCount; ++group) {
            if (group == deadGroup && group != startGroup) continue;
            remap[group] = static_cast<int>(result.states.size());
            result.states.emplace_back();
        }
        result.start = remap[startGroup];
        for (int group = 0; group < groupCount; ++group) {
            if (remap[group] < 0) continue;
            const auto& original = states[representative[group]];
            auto& output = result.states[remap[group]];
            output.acceptingRule = original.acceptingRule;
            for (std::size_t c = 0; c < AlphabetSize; ++c) {
                const int targetGroup = groups[original.transitions[c]];
                if (targetGroup != deadGroup) output.transitions[c] = remap[targetGroup];
            }
        }
        return result;
    }

    //导出 NFA 时逐条保留出边。同一个字符可能通向多个目标
    bool exportDot(const Nfa& nfa, const std::vector<LexerRule>& rules,
               const std::filesystem::path& file, std::string& error) {
        error.clear();
        std::ofstream out(file, std::ios::binary);
        if (!out) {
            error = "cannot open automaton DOT file: " + file.u8string();
            return false;
        }
        dotStart(out, nfa.start);
        for (std::size_t i = 0; i < nfa.states.size(); ++i) {
            dotState(out, static_cast<int>(i), nfa.states[i].acceptingRule, rules);
            for (const auto& edge : nfa.states[i].edges) {
                out << "  s" << i << " -> s" << edge.target << " [label=\""
                    << dotEscape(edge.epsilon ? "eps" : setLabel(edge.characters)) << "\"];\n";
            }
        }
        return finishDot(out, file, error);
    }

    //确定化后的 DFA 和最小化后的 DFA 使用相同结构
    bool exportDot(const Dfa& dfa, const std::vector<LexerRule>& rules,
               const std::filesystem::path& file, std::string& error) {
        error.clear();
        std::ofstream out(file, std::ios::binary);
        if (!out) {
            error = "cannot open automaton DOT file: " + file.u8string();
            return false;
        }
        dotStart(out, dfa.start);
        for (std::size_t i = 0; i < dfa.states.size(); ++i) {
            dotState(out, static_cast<int>(i), dfa.states[i].acceptingRule, rules);
            //转移表按字符查目标，画图时反过来按目标收集字符
            std::map<int, CharacterSet> edges;
            for (std::size_t c = 0; c < AlphabetSize; ++c) {
                const int target = dfa.states[i].transitions[c];
                if (target >= 0) edges[target].set(c);
            }
            for (const auto& edge : edges) {
                out << "  s" << i << " -> s" << edge.first << " [label=\""
                    << dotEscape(setLabel(edge.second)) << "\"];\n";
            }
        }
        return finishDot(out, file, error);
    }
}