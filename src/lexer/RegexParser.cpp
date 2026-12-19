#include "RegexParser.h"

#include <utility>

namespace minic::lex{
    namespace{
        class RegexParser{
            public:
                RegexParser(const std::string& pattern,std::string& error)
                    : pattern_(pattern),error_(error){}

                //表达式入口：从最低优先级的“选择”开始，最终消耗全部输入
                std::unique_ptr<RegexNode> parse(){
                    error_.clear();
                    auto root =alternate();
                    if(!root) return NULL;
                    if(position_ !=pattern_.size()) return fail("Unexpected closing parenthesis");
                    return root;
                }
            private:
                const std::string& pattern_;//待解析原文
                std::string& error_;//首个错误，逐层传递
                std::size_t position_=0;//当前解析位置（下标）
                std::size_t depth_=0;//当前括号嵌套深度

                //向前提前查看一个字符
                bool at(char c) const{
                    return position_ <pattern_.size() &&pattern_[position_] ==c;
                }

                //记录错误并返回空指针，便于树构造函数直接写 return fail(...)
                std::unique_ptr<RegexNode> fail(const std::string& message){
                    if(error_.empty()){
                        error_ ="regex column "+std::to_string(position_ +1) +": "+ message;
                    }
                    return NULL;
                }

                //解析“选择”（|）操作
                std::unique_ptr<RegexNode> alternate(){
                    auto first =concatenate();
                    if (!first) return NULL;
                    // 没有选择运算符就直接返回，不创建只有一个分支的 Alternate 节点
                    if (!at('|')) return first;
                    auto node =std::make_unique<RegexNode>();
                    node->kind =RegexKind::Alternate;
                    //move 把 first 管理的子树交给父节点，first 随后为空
                    node->children.push_back(std::move(first));
                    while(at('|')){
                        // 消耗当前 '|'，再读取它右侧的完整连接表达式
                        ++position_;
                        auto child =concatenate();
                        if (!child) return NULL;
                        node->children.push_back(std::move(child));
                    }
                    return node;
                }

                //解析“连接”（串联）操作
                std::unique_ptr<RegexNode> concatenate(){
                    auto node =std::make_unique<RegexNode>();
                    node->kind =RegexKind::Concatenate;
                    // 三种停止条件：到末尾；遇到上层负责的 '|'；遇到分组结束的 ')'
                    while(position_ <pattern_.size() &&!at('|') &&!at(')')){
                        // repeat 会先把一个原子及其后面的量词组合起来，保证量词优先于连接。
                        auto child =repeat();
                        if (!child) return NULL;
                        node->children.push_back(std::move(child));
                    }
                    //禁止空的表达式
                    if (node->children.empty()) return fail("expected a non-empty expression");
                    //只有一个子节点时直接把它取出，不额外保留一层没有意义的连接节点
                    if (node->children.size() ==1) return std::move(node->children.front());
                    return node;
                }

                //解析“重复”（量词）操作
                std::unique_ptr<RegexNode> repeat(){
                    auto child =atom();
                    if (!child) return NULL;
                    //下一个字符不是量词，则这个原子本身就是本层的结果
                    if (!at('*')&& !at('+')&& !at('?')) return child;
                    //读取量词，前移游标，用相应节点包住刚才解析出的原子
                    auto node =std::make_unique<RegexNode>();
                    const char op=pattern_[position_++];
                    //*对应0次或多次；+对应1次或多次；?对应0次或1次
                    node->kind = (op=='*'? RegexKind::Star:(op=='+'?RegexKind::Plus:RegexKind::Optional));
                    node->children.push_back(std::move(child));
                    //不支持直接叠加量词
                    if (at('*')|| at('+')||at('?')) return fail("repeated quantifier");
                    return node;
                }

                //解析“原子”操作：单个字符、字符类、分组
                std::unique_ptr<RegexNode> atom(){
                    if (at('(')){
                        //递归调用完整表达式解析,限制256层括号嵌套深度，防止栈溢出
                        if(++depth_ >256) return fail("parenthesis nesting exceeds 256");
                        // 消耗 '('，从其后的第一个字符开始解析整个括号内部
                        ++position_;
                        auto node =alternate();
                        if(!node) return NULL;
                        //内部 concatenate 遇到 ')' 停止，对应分组结束符
                        if(!at(')')) return fail("missing closing parenthesis");
                        ++position_;
                        //一组括号完整结束后，深度-1
                        --depth_;
                        return node;
                    }
                    if(at('[')) return characterClass();
                    if (at('*')||at('+')||at('?')||at(']')) return fail("unexpected metacharacter");
                    unsigned char c=0;
                    if(!character(c)) return NULL;
                    auto node =std::make_unique<RegexNode>();
                    //普通字符用只有一位为 1 的字符集合表示，统一后续 NFA 构造逻辑
                    node->characters.set(c);
                    return node;
                }

                //解析单个字符，包括转义字符
                bool character(unsigned char& value){
                    //边界检查
                    if(position_ ==pattern_.size()){
                        fail("incomplete character or escape");
                        return false;
                    }
                    value =static_cast<unsigned char>(pattern_[position_++]);
                    if (value =='\\'){
                        //\必须有后继字符,单个\结束属于错误
                        if(position_ ==pattern_.size()){
                            fail("trailing backslash");
                            return false;
                        }
                        //消耗 \后面的字符，并把支持的字母转义转换成对应控制字符
                        value =static_cast<unsigned char>(pattern_[position_++]);
                        if(value=='t') value ='\t';
                        else if(value=='n') value ='\n';
                        else if(value=='r') value ='\r';
                        //除 t/r/n 外，不把字母或数字转义当作普通字符
                        else if((value >='a' &&value<='z')||(value>='A'&&value<='Z')||(value>='0'&&value<='9')){
                            fail("unsupported escape");
                            return false;
                        }
                        //其他 ASCII非字母数字字符在转义后按字面解释。
                    }
                    if(value>= AlphabetSize){
                        fail("character code exceeds alphabet size");
                        return false;
                    }
                    return true;
                }

                //解析字符集
                std::unique_ptr<RegexNode> characterClass(){
                    //确认当前是 '['，先消耗[,对应代码110行
                    ++position_;
                    if(at('^')) return fail("negated character classes are not supported");
                    auto node =std::make_unique<RegexNode>();
                    // 未转义的 ']' 结束字符集；若想把它作为集合成员，可写 \]
                    while(position_ <pattern_.size() &&!at(']')){
                        unsigned char first=0;
                        //同时支持普通字符和转义
                        if(!character(first)) return NULL;
                        // first 后紧跟'-'，且'-'后还有一个非结束符字符时，解释为范围
                        if(at('-') &&position_+1<pattern_.size() &&pattern_[position_+1]!=']'){
                            //消耗范围运算符，再读取上界
                            ++position_;
                            unsigned char last=0;
                            if(!character(last)) return NULL;
                            //拒绝反向范围
                            if(first>last) return fail("reversed character range");
                            //将闭区间 [first, last] 的每个字符都加入集合
                            for(unsigned int c=first;c<=last;++c) node->characters.set(c);
                        }
                        else{
                            node->characters.set(first);
                        }
                    }
                    //如果循环因到达文本末尾而结束，说明少写了右方括号
                    if (!at(']'))return fail("unterminated character class");
                    ++position_;
                    if(node->characters.none()) return fail("empty character class");
                    return node;
                }
        };
    }

    std::unique_ptr<RegexNode> parseRegex(const std::string& pattern,std::string& error){
        return RegexParser(pattern,error).parse();
    }
    //递归判断正则的空串性质
    bool nullable(const RegexNode& node){
        switch(node.kind){
            //字符集必须消耗一个字符，因此不能匹配空串
            case RegexKind::Characters: return false;
            //*闭包和?可匹配空串
            case RegexKind::Star:
            case RegexKind::Optional: return true;
            //+闭包至少出现一次
            case RegexKind::Plus: return nullable(*node.children.front());
            //连接需要依次匹配全部子节点。只要其中一个不可为空，整体就不可为空
            case RegexKind::Concatenate:
                for (const auto& child : node.children) if (!nullable(*child)) return false;
                return true;
            //选择只要有一个子节点可为空，整体就可为空
            case RegexKind::Alternate:
                for (const auto& child : node.children) if (nullable(*child)) return true;
                return false;
        }
        //兜底
        return false;
    }
}