#include<string>
#include<vector>
#include<algorithm>
#include<sstream>
#include<utility>
#include<filesystem>
#include<fstream>
#include<ostream>
#include<system_error>
#include<set>
#include<minic/Diagnostic.h>
#include<minic/Token.h>
#include<map>
#include<cstddef>
#include<variant>
#include<minic/AST.h>
#include<minic/Parser.h>
#include<minic/ParserGenerator.h>


namespace minic{
    // 一条产生式，例如 Program -> StatementList。
    struct Production{
        std::string lhs;                // 左部是一个非终结符。
        std::vector<std::string> rhs;  // 按规则顺序保存右部符号，空列表表示 EPSILON。
    };

    // 从规则文件读取的文法，以及生成分析表时所需的增广信息。
    struct Grammar{
        std::string start;                  // %start 指定的原始开始符号。
        std::vector<Production> productions; // 产生式列表，用户规则按文件顺序保存。
        std::set<std::string> nonterminals;   // 所有产生式左部的符号集合。
        std::set<std::string> terminals;      // 右部出现的终结符，不含 EPSILON 和 EOF。
        std::string augmentGrammar;          // 增广时引入的新开始符号，增广前为空。
    };

    // 一个 LR(1) 项目由产生式、圆点位置和先行符确定。
    struct LR1Item{
        std::size_t productionIndex;      // 产生式在grammar.productions中的下标
        std::size_t dot;                  // 圆点左边已经经过的右部符号的个数
        std::string lookahead;            // 这条产生式完成后可能看到的终结符

        // 运算符<的定义
        bool operator<(const LR1Item&other) const{
            if(productionIndex!=other.productionIndex){
                return productionIndex<other.productionIndex;
            }

            if(dot!=other.dot){
                return dot<other.dot;
            }

            return lookahead<other.lookahead;
        }
        
        // 运算符==的定义
        bool operator==(const LR1Item&other) const{
            return productionIndex==other.productionIndex &&
                dot==other.dot &&
                lookahead==other.lookahead;
        }
    };

    // 语法分析器的整张状态转移图
    struct LR1Automaton{
        std::vector<std::set<LR1Item>>states;      // 状态i包含的所有LR(1)项目，一个std::set<LR1Item>
        std::vector<std::map<std::string,std::size_t>>transitions;   // 从状态i出发的所有边，键是文法符号，值是目标状态编号
    };

    // LR(1)表的三种动作
    enum class ActionKind{Shift,Reduce,Accept};

    // LR(1)表的动作
    struct Action{
        ActionKind kind;
        std::size_t index;   // shift时是目标状态编号，reduce时是生产式下标，
                             // accept不读取这个字段
    };

    // LR(1)的action-goto表
    struct LR1Table{
        std::vector<std::map<std::string,Action>> actions;
        std::vector<std::map<std::string,std::size_t>> gotos;
    };

    // 解析一行产生式，提取左部和按顺序排列的右部符号。
    // 若右部只有 EPSILON，就存为空列表。格式错误时返回 false。
    static bool parseProductionLine(const std::string& line,Production& result)
    {
        std::istringstream input(line);
        Production production;
        std::string arrow;

        // 第一次读先拿到左部和箭头，如果没拿到返回false
        if(!(input>>production.lhs>>arrow)|| arrow!="->"){
            return false;
        }
        // 按规则中的顺序把右部符号存入 rhs。
        std::string symbol;
        while(input>>symbol){
            production.rhs.push_back(symbol);
        }

        // 空产生式必须显式写 EPSILON，因此缺少右部时返回 false。
        if(production.rhs.empty()){
            return false;
        }

        // 左部不能出现EOF或者EPSILON，以及右部不能出现EOF因为这个是增广文法当中人为加上去的，不应当存在
        if (production.lhs == "EOF" || production.lhs == "EPSILON" ||
            std::find(production.rhs.begin(), production.rhs.end(), "EOF") != production.rhs.end()) {
            return false;
        }

        // epsilon处理
        const auto epsilon=std::find(production.rhs.begin(),production.rhs.end(),"EPSILON");

        // 如果epsilon在右部
        if(epsilon!=production.rhs.end()){
            // 如果有epsilon但是还有其他元素，返回false表示写错了
            if(production.rhs.size()!=1){
                return false;
            }
            // 如果没有其他元素，则清空列表把右部变成空列表
            production.rhs.clear();
        }

        result=std::move(production);
        return true;
    }

    // 读取规则文件，检查 %start 和各条产生式，并收集终结符与非终结符。
    // 全部检查通过后才把文法写入 result。失败时追加诊断并返回 false。
    static bool loadGrammar(const std::filesystem::path& rulesFile, Grammar& result, Diagnostics& diagnostics)
    {
        std::ifstream file(rulesFile);    // 打开规则文件
        if(!file){                        // 打开失败则追加一条诊断，并返回false
            diagnostics.push_back({
                CompileStage::ParserGenerator,
                Severity::Error,
                "Cannot open grammar rules file: "+rulesFile.string(),
                std::nullopt
            });
            return false;    // 文件打开失败
        }

        std::string line;
        std::size_t lineNumber=0;
        Grammar grammar;

        while(std::getline(file,line)){      // 逐行读入临时文法，getline取出整行，lineNumber记录规则文件行号
            ++lineNumber;
            // line是当前这一整行，不包含末尾的换行符
            std::istringstream words(line);
            std::string first;
            Production production;

            if(!(words>>first)){       // 先读第一个词，读不到就说明是空白行，continue跳过
                // 当前行为空，或者只有空白
                continue;
            }
            else if(first=="%start"){     //处理%start，存在重复声明、缺少参数与多余参数这三种情况，分别进行处理
                std::string startSymbol;
                std::string extra;
                // 重复声明
                if(!grammar.start.empty()){
                    diagnostics.push_back({
                        CompileStage::ParserGenerator,
                        Severity::Error,
                        rulesFile.string()+":"+std::to_string(lineNumber)+": duplicate %start directive",
                        std::nullopt
                    });
                    return false;
                }
                // 缺少参数
                if(!(words>>startSymbol)){
                    diagnostics.push_back({
                        CompileStage::ParserGenerator,
                        Severity::Error,
                        rulesFile.string()+":"+std::to_string(lineNumber)+": missing start symbol",
                        std::nullopt
                    });
                    return false;
                }
                // 多余参数
                if(words>>extra){
                    diagnostics.push_back({
                        CompileStage::ParserGenerator,
                        Severity::Error,
                        rulesFile.string()+":"+std::to_string(lineNumber)+": unexpected argument after start symbol",
                        std::nullopt
                    });
                    return false;
                }
                // 成功后存下开始符号
                grammar.start=std::move(startSymbol);
                continue;
            }

            // 将原始整行交给 parseProductionLine，以便从左部开始解析。
            if(parseProductionLine(line,production)){
                grammar.productions.push_back(std::move(production));
            }
            else{
                diagnostics.push_back({
                    CompileStage::ParserGenerator,
                    Severity::Error,
                    rulesFile.string()+":"+std::to_string(lineNumber)+": invalid production",
                    std::nullopt
                });
                return false;
            }
        }

        // 读完后做整份文法的检查
        // 先用file.bad()检查读取错误
        if(file.bad()){
            diagnostics.push_back({
                CompileStage::ParserGenerator,
                Severity::Error,
                rulesFile.string()+": error reading grammar rules file",
                std::nullopt
            });
            return false;
        }
        // 再确认有%start
        if(grammar.start.empty()){
            diagnostics.push_back({
                CompileStage::ParserGenerator,
                Severity::Error,
                rulesFile.string()+": missing %start directive",
                std::nullopt
            });
            return false;
        }
        // 开始符号必须在某条产生式的左部定义。
        bool startDefined=false;
        for(const Production& production:grammar.productions){
            if(production.lhs==grammar.start){
                startDefined=true;
                break;
            }
        }

        if(!startDefined){
            diagnostics.push_back({
                CompileStage::ParserGenerator,
                Severity::Error,
                rulesFile.string()+": undefined start symbol '"+grammar.start+"'",
                std::nullopt
            });
            return false;
        }
        // 先收集所有左部，右部引用的非终结符可能在后面的规则才定义。
        for (const Production& production : grammar.productions) {
            grammar.nonterminals.insert(production.lhs);
        }
        for (const Production& production : grammar.productions) {
            for (const std::string& symbol : production.rhs) {
                if (grammar.nonterminals.count(symbol) == 0) {
                    grammar.terminals.insert(symbol);
                }
            }
        }

        result=std::move(grammar);
        return true;
    }

    // 为已读取的文法选一个不重名的新开始符号。
    // 追加一条从新开始符号推出原开始符号的产生式，供 LR(1) 分析器判断接受。
    static void augmentGrammar(Grammar& grammar)
    {
        std::string candidate="@Start";

        // 增广开始符号需要避开文法中的终结符和非终结符。
        while(grammar.nonterminals.count(candidate)!=0||grammar.terminals.count(candidate)!=0){
            candidate+="_";
        }

        grammar.augmentGrammar=candidate;
        grammar.nonterminals.insert(candidate);
        grammar.productions.push_back({candidate,{grammar.start}});
    }

    // 计算所有能推出空串的非终结符。
    // 反复扫描产生式，直到一整轮没有发现新的可空符号。
    static std::set<std::string> computeNullable(const Grammar& grammar)
    {
        std::set<std::string> nullable;
        bool changed;

        do{
            changed=false;

            for(const Production& production:grammar.productions){
                // 空右部不进入内层循环，因此直接视为可空。
                bool rhsNullable=true;

                // 右部的每个符号都必须已知可空，左部才能加入集合。
                for (const std::string&symbol:production.rhs){
                    if(nullable.count(symbol)==0){
                        rhsNullable=false;
                        break;
                    }
                }

                // 只有首次插入才安排下一轮，让前面扫过的规则也能用到新结果。
                if(rhsNullable&&nullable.insert(production.lhs).second){
                    changed=true;
                }
            }
        }while(changed);

        return nullable;
    }

    // 计算各符号可能推出的首个终结符。空串由 nullable 单独记录。
    static std::map<std::string,std::set<std::string>>computeFirst(const Grammar& grammar,const std::set<std::string>& nullable)
    {
        std::map<std::string,std::set<std::string>>first;

        // 终结符的 FIRST 集只包含它自己。
        for(const std::string& terminal:grammar.terminals){
            first[terminal].insert(terminal);
        }

        // 非终结符从空集合开始，随后根据产生式补充。
        for(const std::string& nonterminal:grammar.nonterminals){
            first[nonterminal]={};
        }

        bool changed;

        // 反复传播 FIRST 集，直到一整轮没有新增终结符。
        do{
            changed=false;
            // 从左到右合并右部符号的 FIRST 集。只有当前符号可空，才能继续向右。
            for(const Production& production:grammar.productions){
                for(const std::string& symbol:production.rhs){
                    for(const std::string& terminal:first.at(symbol)){
                        if(first.at(production.lhs).insert(terminal).second){
                            changed=true;
                        }
                    }

                    if(nullable.count(symbol)==0){
                        break;
                    }
                }
            }

        }while(changed);
        // LR(1) 的先行符可能是 EOF，因此也把它登记到 FIRST 查找表。
        first["EOF"].insert("EOF");

        return first;
    }

    // 用已计算好的 FIRST 表求符号序列可能以哪些终结符开头。
    // LR(1) 的闭包会用它计算 FIRST(βa)，其中 a 是当前项目的先行符。
    static std::set<std::string> firstOfSequence(const std::vector<std::string>& sequence,
        const std::map<std::string,std::set<std::string>>&first,const std::set<std::string>& nullable)
    {
        std::set<std::string> result;

        for(const std::string& symbol:sequence){
            for(const std::string& terminal:first.at(symbol)){
                result.insert(terminal);
            }
            if(nullable.count(symbol)==0){
                break;
            }
        }

        return result;
    }

    // 保留输入项目，并反复展开圆点后的非终结符，直到集合不再增长。
    static std::set<LR1Item> closure(std::set<LR1Item> items,const Grammar& grammar,
        const std::map<std::string,std::set<std::string>>& first,const std::set<std::string>& nullable)
    {
        bool changed;
        do{
            changed=false;
            // 遍历本轮开始时的集合，本轮新增的项目留到下一轮展开。
            const auto currentItems=items;
            for(const LR1Item& item:currentItems){
                // 找到当前所指向的生产式
                const Production& production=grammar.productions.at(item.productionIndex);

                // 如果当前的元素已经指向了末尾
                if(item.dot>=production.rhs.size()){
                    continue;     // 圆点已经到达末尾，没有下一个符号了
                }

                // 当前圆点后面的一个元素
                const std::string& nextSymbol=production.rhs[item.dot];
                if(grammar.nonterminals.count(nextSymbol)==0){
                    continue;    // 圆点后面是终结符，无需展开
                }
                // β 是待展开符号之后的右部后缀，末尾追加当前项目的先行符 a。
                std::vector<std::string> suffixWithLookAhead;
                for(std::size_t i=item.dot+1;i<production.rhs.size();++i){
                    suffixWithLookAhead.push_back(production.rhs[i]);
                }
                suffixWithLookAhead.push_back(item.lookahead);
                // FIRST(βa) 给出新项目可能使用的先行符。
                const auto lookaheads=firstOfSequence(suffixWithLookAhead,first,nullable);
                for(std::size_t productionIndex=0;productionIndex<grammar.productions.size();productionIndex++){
                    const Production& candidate=grammar.productions[productionIndex];

                    // 如果该生产式的左部不是圆点右边紧跟着的非终结符
                    if(candidate.lhs!=nextSymbol){
                        continue;
                    }
                    // 针对每个先行符加入一个圆点在开头的项目。
                    for(const auto& lookahead:lookaheads){
                        LR1Item newItem{productionIndex,0,lookahead};
                        if(items.insert(newItem).second){
                            changed=true;
                        }
                    }
                }

            }
        }while(changed);

        return items;
    }

    // 计算项目集读入 symbol 后能到达的新项目集。
    // 将圆点越过 symbol，保留各项目的先行符，再对移点后的集合求闭包。
    static std::set<LR1Item> gotoItems(const std::set<LR1Item>& items,const std::string& symbol,
        const Grammar& grammar,const std::map<std::string,std::set<std::string>>&first,
        const std::set<std::string>& nullable)
    {
        std::set<LR1Item> shifted;
        for(const LR1Item& item:items){
            Production production=grammar.productions[item.productionIndex];
            // 已完成的项目没有圆点后的符号，无法沿 symbol 转移。
            if(item.dot>=production.rhs.size()){
                continue;
            }

            if(production.rhs[item.dot]!=symbol){
                continue;
            }

            shifted.insert({item.productionIndex,item.dot+1,item.lookahead});
        }

        // 移点可能露出新的非终结符。合并所有移点结果后统一求闭包。
        return closure(std::move(shifted),grammar,first,nullable);
    }

    // 从增广开始项目出发，枚举所有可达的 LR(1) 状态并记录转移。
    static LR1Automaton buildLRAutomaton(const Grammar& grammar,const std::map<std::string,
        std::set<std::string>>& first,const std::set<std::string>& nullable)
    {
        LR1Automaton automaton;

        // 增广产生式追加在列表末尾，圆点从0开始，先行符是EOF
        const LR1Item initial{grammar.productions.size()-1,0,"EOF"};
        automaton.states.push_back(closure({initial},grammar,first,nullable));

        // 状态与出边表使用相同的编号。
        automaton.transitions.emplace_back();

        // 每次检查当前状态数，遍历过程中发现的新状态也会被展开。
        for(std::size_t stateIndex=0;stateIndex<automaton.states.size();++stateIndex){
            // 同一符号可能出现在多个项目的圆点后，每个符号只求一次 GOTO。
            std::set<std::string> symbols;
            for(const LR1Item& item:automaton.states[stateIndex]){
                Production production=grammar.productions[item.productionIndex];
                if(item.dot<production.rhs.size()){
                    symbols.insert(production.rhs[item.dot]);
                }
            }

            for(const std::string& symbol:symbols){
                const auto targetItems=gotoItems(automaton.states[stateIndex],symbol,grammar,first,nullable);

                // 比较完整项目集，先行符不同的项目集分别编号。
                std::size_t targetIndex=0;
                while(targetIndex<automaton.states.size() && !(automaton.states[targetIndex]==targetItems)){
                    ++targetIndex;
                }

                if(targetIndex==automaton.states.size()){
                    automaton.states.push_back(targetItems);
                    automaton.transitions.emplace_back();
                }
                // 记录当前状态沿 symbol 的一条边，目标可以是已有状态。
                automaton.transitions[stateIndex][symbol]=targetIndex;
            }
        }

        return automaton;
    }

    // 构造LR表
    static bool buildLR1Table(const LR1Automaton& automaton,
        const Grammar& grammar,LR1Table& result,Diagnostics& diagnostics)
    {
        LR1Table table;
        table.actions.resize(automaton.states.size());    // 给每个状态建一行
        table.gotos.resize(automaton.states.size());

        // 遍历状态和转移边
        // 外层循环选择状态，内层循环读取每条边
        for(std::size_t stateIndex=0;stateIndex<automaton.transitions.size();++stateIndex){
            for(const auto& [symbol,target]:automaton.transitions[stateIndex]){
                // 如果是终结符
                if(grammar.terminals.count(symbol)!=0){
                    table.actions[stateIndex].emplace(symbol,Action{ActionKind::Shift,target});
                }
                else{   // 如果是非终结符
                    table.gotos[stateIndex].emplace(symbol,target);
                }
            }
        }

        // 记下增广生产式的下标
        const std::size_t augmentedIndex=grammar.productions.size()-1;
        // 记下短if的完整右部，后面处理else冲突的时候，同时检查production.lhs=="IfStmt"和production.rhs==shorIfRhs
        // 只看左部分不出来，带else的长规则左部也叫IfStmt
        const std::vector<std::string> shortIfRhs{
            "KW_IF","LPAREN","Expr","RPAREN","Statement"
        };


        for(std::size_t stateIndex=0;stateIndex<automaton.states.size();++stateIndex){
            auto& actions=table.actions[stateIndex];

            for(const LR1Item& item:automaton.states[stateIndex]){
                const Production& production=grammar.productions.at(item.productionIndex);

                // 圆点到达右部末尾时，才生成Reduce或Accept
                if(item.dot!=production.rhs.size()){
                    continue;
                }

                // 增广生产式追加在产生式列表的末尾
                const Action candidate=item.productionIndex==augmentedIndex?Action{ActionKind::Accept,0}:Action{ActionKind::Reduce,item.productionIndex};

                const auto[existing,inserted]=actions.emplace(item.lookahead,candidate);

                if(inserted){
                    continue;
                }

                // emplace发现action格子里面已经有动作时执行，判断各自里的旧动作能不能直接保留，可以就continue，处理下一条LR(1)项目，判断都没通过的话后面的代码就会报冲突
                const Action& previous=existing->second;   // existing指向map里面的第一个键值对，existing->first是列名，eexisting->second是这格里已有的Action
                // 新旧动作相同，保留已有的。先要求两者的kind相同，再看index
                // 两个reduce必须归约统一生产式，所以index要相同；两个accept都表示接受输入，index没有实际含义，无需比较
                if(previous.kind==candidate.kind&&(candidate.kind==ActionKind::Accept||
                    previous.index==candidate.index)){
                    continue;
                }
                // 新旧动作不同，但如果是约定好的else的话则例外
                // 遇到else时继续移进，使它与最近的未匹配if配对，保留旧的shift
                if(item.lookahead=="KW_ELSE" && previous.kind==ActionKind::Shift &&
                    candidate.kind==ActionKind::Reduce && production.lhs=="IfStmt" &&
                    production.rhs==shortIfRhs){
                    continue;
                }
                // 把一条LR(1)建表冲突记录到diagnostics里
                diagnostics.push_back({
                    CompileStage::ParserGenerator,
                    Severity::Error,
                    "LR(1) action conflict in state "+std::to_string(stateIndex)+" on '"+item.lookahead+"'",
                    std::nullopt
                });
                return false;
            }
        }

        result=std::move(table);
        return true;
    }

    using SematicValue=std::variant<Token,ASTPtr,std::vector<ASTPtr>>;

    // 在弹栈前读取右部的值，构造或传递 MiniC 归约结果。
    static SematicValue reduceMiniCAST(const Production& production,
                                      std::vector<SematicValue>& valueStack,
                                      std::size_t rhsBegin,
                                      const SourceLocation& programLocation)
    {
        // 准备一个空指针，用来接住这次规约得到的节点
        ASTPtr reducedNode;
        // 这次规约的规则，是不是"带初始化的变量声明"
        const bool hasInitializer=production.lhs=="VarDecl"&&production.rhs==std::vector<std::string>{
            "KW_INT","IDENT","ASSIGN","Expr","SEMICOLON"
        };
        if (hasInitializer ||
            (production.lhs=="VarDecl" &&
             production.rhs==std::vector<std::string>{"KW_INT", "IDENT", "SEMICOLON"})) {
            const Token& keyword=std::get<Token>(valueStack[rhsBegin]);
            const Token& name=std::get<Token>(valueStack[rhsBegin+1]);
            auto identifier=std::make_unique<ASTNode>();
            identifier->type=ASTNodeType::Identifier;
            identifier->value=name.lexeme;
            identifier->location=name.location;

            reducedNode=std::make_unique<ASTNode>();
            reducedNode->type=ASTNodeType::VarDecl;
            reducedNode->value=keyword.lexeme;
            reducedNode->location=keyword.location;
            reducedNode->children.push_back(std::move(identifier));

            if (hasInitializer) {
                auto& initializer = std::get<ASTPtr>(valueStack[rhsBegin + 3]);
                reducedNode->children.push_back(std::move(initializer));
            }
        }
        else if(production.lhs=="Statement" && production.rhs.size()==1 &&
            (production.rhs[0]=="VarDecl" || production.rhs[0]=="AssignStmt" ||
             production.rhs[0]=="ReadStmt" || production.rhs[0]=="WriteStmt" ||
             production.rhs[0]=="CompoundStmt" || production.rhs[0]=="WhileStmt" || production.rhs[0]=="IfStmt")){
            reducedNode=std::move(std::get<ASTPtr>(valueStack[rhsBegin]));
        }
        else if(production.lhs=="Factor" && production.rhs==std::vector<std::string>{"NUMBER"}){
            const Token& number=std::get<Token>(valueStack[rhsBegin]);

            reducedNode=std::make_unique<ASTNode>();
            reducedNode->type=ASTNodeType::Number;
            reducedNode->value=number.lexeme;
            reducedNode->location=number.location;
        }
        else if(production.rhs.size()==1 && ((production.lhs=="Term" && production.rhs[0]=="Factor")||
            (production.lhs=="AddExpr"&&production.rhs[0]=="Term")||
            (production.lhs=="RelExpr"&&production.rhs[0]=="AddExpr")||
            (production.lhs=="Expr"&&production.rhs[0]=="RelExpr"))){
                reducedNode=std::move(std::get<ASTPtr>(valueStack[rhsBegin]));
            }
        else if(production.lhs=="Factor" && production.rhs==std::vector<std::string>{"IDENT"}){
            const Token& name=std::get<Token>(valueStack[rhsBegin]);
            reducedNode=std::make_unique<ASTNode>();
            reducedNode->type=ASTNodeType::Identifier;
            reducedNode->value=name.lexeme;
            reducedNode->location=name.location;
        }
        else if(production.lhs=="Factor" && production.rhs==std::vector<std::string>{"LPAREN","Expr","RPAREN"}){
            reducedNode=std::move(std::get<ASTPtr>(valueStack[rhsBegin+1]));
        }
        else if(production.rhs.size()==3 &&
                ((production.lhs=="AddExpr" &&
                production.rhs[0]=="AddExpr" &&
                (production.rhs[1]=="PLUS" || production.rhs[1]=="MINUS") &&
                production.rhs[2]=="Term") ||
                (production.lhs=="Term" &&
                production.rhs[0]=="Term" &&
                (production.rhs[1]=="STAR" || production.rhs[1]=="SLASH") &&
                production.rhs[2]=="Factor") ||
                (production.lhs=="RelExpr" &&
                production.rhs[0]=="AddExpr" &&
                production.rhs[2]=="AddExpr" &&
                (production.rhs[1]=="LT" || production.rhs[1]=="GT" ||
                production.rhs[1]=="EQ" || production.rhs[1]=="NE" ||
                production.rhs[1]=="LE" || production.rhs[1]=="GE")))){
            const Token& op=std::get<Token>(valueStack[rhsBegin+1]);

            reducedNode=std::make_unique<ASTNode>();
            reducedNode->type=ASTNodeType::BinaryExpr;
            reducedNode->value=op.lexeme;
            reducedNode->location=op.location;

            reducedNode->children.push_back(
                std::move(std::get<ASTPtr>(valueStack[rhsBegin]))
            );
            reducedNode->children.push_back(
                std::move(std::get<ASTPtr>(valueStack[rhsBegin+2]))
            );
        }
        else if(production.lhs=="AssignStmt" && production.rhs==std::vector<std::string>{"IDENT","ASSIGN","Expr","SEMICOLON"}){
            const Token& name=std::get<Token>(valueStack[rhsBegin]);

            auto identifier=std::make_unique<ASTNode>();
            identifier->type=ASTNodeType::Identifier;
            identifier->value=name.lexeme;
            identifier->location=name.location;

            reducedNode=std::make_unique<ASTNode>();
            reducedNode->type=ASTNodeType::Assign;
            reducedNode->location=name.location;
            reducedNode->children.push_back(std::move(identifier));
            reducedNode->children.push_back(
                std::move(std::get<ASTPtr>(valueStack[rhsBegin+2]))
            );
        }
        else if(production.lhs=="ReadStmt" && production.rhs==std::vector<std::string>{
            "KW_READ","LPAREN","IDENT","RPAREN","SEMICOLON"
        }){
            const Token& keyword=std::get<Token>(valueStack[rhsBegin]);
            const Token& name=std::get<Token>(valueStack[rhsBegin+2]);

            auto identifier=std::make_unique<ASTNode>();
            identifier->type=ASTNodeType::Identifier;
            identifier->value=name.lexeme;
            identifier->location=name.location;

            reducedNode=std::make_unique<ASTNode>();
            reducedNode->type=ASTNodeType::Read;
            reducedNode->location=keyword.location;
            reducedNode->children.push_back(std::move(identifier));
        }
        else if(production.lhs=="WriteStmt" && production.rhs==std::vector<std::string>{
            "KW_WRITE","LPAREN","Expr","RPAREN","SEMICOLON"
        }){
            const Token& keyword=std::get<Token>(valueStack[rhsBegin]);
            reducedNode=std::make_unique<ASTNode>();
            reducedNode->type=ASTNodeType::Write;
            reducedNode->location=keyword.location;
            reducedNode->children.push_back(
                std::move(std::get<ASTPtr>(valueStack[rhsBegin+2]))
            );
        }
        else if(production.lhs=="CompoundStmt" && production.rhs==std::vector<std::string>{"LBRACE","StatementList","RBRACE"}){
            const Token& openingBrace=std::get<Token>(valueStack[rhsBegin]);

            reducedNode=std::make_unique<ASTNode>();
            reducedNode->type=ASTNodeType::Block;
            reducedNode->location=openingBrace.location;
            reducedNode->children=std::move(std::get<std::vector<ASTPtr>>(valueStack[rhsBegin+1]));
        }
        else if(production.lhs=="WhileStmt" && production.rhs==std::vector<std::string>{"KW_WHILE","LPAREN","Expr","RPAREN","Statement"}){
            const Token& keyword=std::get<Token>(valueStack[rhsBegin]);

            reducedNode=std::make_unique<ASTNode>();
            reducedNode->type=ASTNodeType::While;
            reducedNode->location=keyword.location;
            reducedNode->children.push_back(std::move(std::get<ASTPtr>(valueStack[rhsBegin+2])));
            reducedNode->children.push_back(std::move(std::get<ASTPtr>(valueStack[rhsBegin+4])));
        }
        else if(production.lhs=="IfStmt" && (production.rhs==std::vector<std::string>{
            "KW_IF","LPAREN","Expr","RPAREN","Statement"
        } ||
        production.rhs==std::vector<std::string>{
            "KW_IF","LPAREN","Expr","RPAREN","Statement","KW_ELSE","Statement"
        })){
            const Token& keyword=std::get<Token>(valueStack[rhsBegin]);

            reducedNode=std::make_unique<ASTNode>();
            reducedNode->type=ASTNodeType::If;
            reducedNode->location=keyword.location;
            reducedNode->children.push_back(std::move(std::get<ASTPtr>(valueStack[rhsBegin+2])));
            reducedNode->children.push_back(std::move(std::get<ASTPtr>(valueStack[rhsBegin+4])));

            if(production.rhs.size()==7){
                reducedNode->children.push_back(std::move(std::get<ASTPtr>(valueStack[rhsBegin+6])));
            }
        }

        SematicValue reducedValue=std::move(reducedNode);

        if(production.lhs=="StatementList" && production.rhs.empty()){
            // StatementList->EPSILON
            reducedValue=std::vector<ASTPtr>{};
        }
        else if(production.lhs=="StatementList" && production.rhs==std::vector<std::string>{"Statement","StatementList"}){
            // 右部第一项是当前语句，第二项是后续语句列表
            auto& statement=std::get<ASTPtr>(valueStack[rhsBegin]);
            auto statements=std::move(std::get<std::vector<ASTPtr>>(valueStack[rhsBegin+1]));

            statements.insert(statements.begin(),std::move(statement));
            reducedValue=std::move(statements);
        }
        else if(production.lhs=="Program" && production.rhs==std::vector<std::string>{"StatementList"}){
            auto root=std::make_unique<ASTNode>();
            root->location=programLocation;
            root->children=std::move(std::get<std::vector<ASTPtr>>(valueStack[rhsBegin]));

            reducedValue=std::move(root);
        }

        return reducedValue;
    }

    // 状态栈只负责查表和转移，移进和归约的附加操作由调用者提供。
    template <typename OnShift, typename OnReduce>
    static bool runLRParser(const std::vector<Token>& tokens,
                            const Grammar& grammar, const LR1Table& table,
                            Diagnostics& diagnostics, OnShift onShift, OnReduce onReduce)
    {
        std::vector<std::size_t> stateStack{0};
        std::size_t tokenIndex=0;

        while(tokenIndex<tokens.size()){
            const Token& token=tokens[tokenIndex];
            const auto& row=table.actions.at(stateStack.back());
            const auto entry=row.find(token.type);
            // 如果当前状态没有针对token的这个动作，程序有问题，并且可以定位
            if(entry==row.end()){
                diagnostics.push_back({
                    CompileStage::Parser,
                    Severity::Error,
                    "Unexpected token '"+token.type+"'",
                    token.location
                });
                return false;
            }
            // 查到动作之后
            const Action& action=entry->second;
            switch(action.kind){
                case ActionKind::Shift:{
                    stateStack.push_back(action.index);
                    onShift(token);
                    ++tokenIndex;
                    break;
                }
                case ActionKind::Reduce:{
                    // Reduce的index是生产式下标
                    const Production& production=grammar.productions.at(action.index);
                    const std::size_t popCount=production.rhs.size();
                    if (popCount >= stateStack.size()) {
                        diagnostics.push_back({
                            CompileStage::Parser, Severity::Error,
                            "Invalid LR reduction: state stack underflow", token.location
                        });
                        return false;
                    }
                    if (!onReduce(action.index, production, token)) {
                        return false;
                    }

                    // 弹出右部对应的状态，保留栈底的初始状态
                    stateStack.resize(stateStack.size()-popCount);

                    // 用弹栈后露出的状态和产生式左部查GOTO
                    const std::size_t previousState=stateStack.back();
                    const std::size_t nextState=table.gotos.at(previousState).at(production.lhs);
                    stateStack.push_back(nextState);
                    break;
                }
                case ActionKind::Accept:{
                    if(tokenIndex+1!=tokens.size()){
                        diagnostics.push_back({
                            CompileStage::Parser,
                            Severity::Error,
                            "Unexpected token after EOF",
                            tokens[tokenIndex+1].location
                        });
                        return false;
                    }
                    return true;
                }
            }
        }

        diagnostics.push_back({
            CompileStage::Parser,
            Severity::Error,
            "Unexpected end of token stream: missing EOF",
            std::nullopt,
        });

        return false;
    }

    // 按执行顺序记录用户产生式的下标，接受后才交付完整轨迹。
    [[maybe_unused]] static bool traceReductions(const std::vector<Token>& tokens,
                                                  const Grammar& grammar,
                                                  const LR1Table& table,
                                                  Diagnostics& diagnostics,
                                                  std::vector<std::size_t>& result)
    {
        std::vector<std::size_t> trace;
        const bool accepted = runLRParser(
            tokens, grammar, table, diagnostics, [](const Token&) {},
            [&](std::size_t index, const Production&, const Token&) {
                trace.push_back(index);
                return true;
            });
        if (accepted) {
            result = std::move(trace);
        }
        return accepted;
    }

    // MiniC 语义值栈和状态栈同步更新，接受后交付唯一的 Program 根节点。
    static bool recognizeTokens(const std::vector<Token>& tokens,
                                const Grammar& grammar, const LR1Table& table,
                                Diagnostics& diagnostics, ASTPtr& result)
    {
        std::vector<SematicValue> valueStack;
        const bool accepted = runLRParser(
            tokens, grammar, table, diagnostics,
            [&](const Token& token) { valueStack.emplace_back(token); },
            [&](std::size_t, const Production& production, const Token& lookahead) {
                const std::size_t rhsBegin = valueStack.size() - production.rhs.size();
                auto reducedValue =
                    reduceMiniCAST(production, valueStack, rhsBegin, tokens.front().location);
                const auto* node = std::get_if<ASTPtr>(&reducedValue);
                if (node && !*node) {
                    diagnostics.push_back({
                        CompileStage::Parser, Severity::Error,
                        "No MiniC AST action for production with left side '" + production.lhs + "'",
                        lookahead.location
                    });
                    return false;
                }
                valueStack.resize(rhsBegin);
                valueStack.emplace_back(std::move(reducedValue));
                return true;
            });
        if (!accepted) {
            return false;
        }

        auto* root = valueStack.size() == 1 ? std::get_if<ASTPtr>(&valueStack.back()) : nullptr;
        if (!root || !*root || (*root)->type != ASTNodeType::Program) {
            diagnostics.push_back({
                CompileStage::Parser, Severity::Error,
                "Expected a MiniC Program root", tokens.front().location
            });
            return false;
        }
        result = std::move(*root);
        return true;
    }

    // 持有已生成的文法和分析表，可重复分析不同的 Token 序列。
    class LRParser final:public Parser{
        public:
            LRParser(Grammar grammar,LR1Table table)
                : grammar_(std::move(grammar)),table_(std::move(table)){}

            ASTPtr parse(const std::vector<Token>& tokens,Diagnostics& diagnostics) const override{
                ASTPtr root;
                if(!recognizeTokens(tokens,grammar_,table_,diagnostics,root)){
                    return nullptr;
                }
                return root;
            }

            std::vector<std::string> terminals() const override{
                return {grammar_.terminals.begin(),grammar_.terminals.end()};
            }

        private:
            Grammar grammar_;
            LR1Table table_;
    };

    // 按产生式右部的顺序输出符号，圆点也可能位于右部末尾。
    static void writeLR1Item(std::ostream& out, const Grammar& grammar, const LR1Item& item)
    {
        const Production& production = grammar.productions.at(item.productionIndex);
        out << '[' << production.lhs << " ->";
        for (std::size_t i = 0; i <= production.rhs.size(); ++i) {
            if (i == item.dot) {
                out << " ·";
            }
            if (i < production.rhs.size()) {
                out << ' ' << production.rhs[i];
            }
        }
        out << ", " << item.lookahead << "]\n";
    }

    static bool dumpLR1Items(const std::filesystem::path& directory,
                             const Grammar& grammar,
                             const LR1Automaton& automaton,
                             Diagnostics& diagnostics)
    {
        std::error_code error;
        std::filesystem::create_directories(directory, error);
        if (error) {
            diagnostics.push_back({
                CompileStage::ParserGenerator, Severity::Error,
                "Cannot create LR dump directory '" + directory.string() + "': " + error.message(),
                std::nullopt
            });
            return false;
        }

        const auto path = directory / "lr_items.txt";
        std::ofstream out(path);
        if (out) {
            for (std::size_t i = 0; i < automaton.states.size(); ++i) {
                out << "State " << i << '\n';
                for (const LR1Item& item : automaton.states[i]) {
                    writeLR1Item(out, grammar, item);
                }
                out << '\n';
            }
            out.close();
            if (out) {
                return true;
            }
        }

        diagnostics.push_back({
            CompileStage::ParserGenerator, Severity::Error,
            "Cannot write LR items file: " + path.string(), std::nullopt
        });
        return false;
    }

    // 输出最终分析表。Reduce 的编号对应产生式在规则列表中的下标。
    static bool dumpLR1Table(const std::filesystem::path& directory,
                             const LR1Table& table,
                             Diagnostics& diagnostics)
    {
        const auto path = directory / "lr_table.txt";
        std::ofstream out(path);
        if (out) {
            for (std::size_t i = 0; i < table.actions.size(); ++i) {
                out << "State " << i << '\n';
                for (const auto& [symbol, action] : table.actions[i]) {
                    out << "  ACTION " << symbol << ": ";
                    switch (action.kind) {
                        case ActionKind::Shift:
                            out << "Shift " << action.index;
                            break;
                        case ActionKind::Reduce:
                            out << "Reduce " << action.index;
                            break;
                        case ActionKind::Accept:
                            out << "Accept";
                            break;
                    }
                    out << '\n';
                }
                for (const auto& [symbol, target] : table.gotos[i]) {
                    out << "  GOTO " << symbol << ": " << target << '\n';
                }
                out << '\n';
            }
            out.close();
            if (out) {
                return true;
            }
        }

        diagnostics.push_back({
            CompileStage::ParserGenerator, Severity::Error,
            "Cannot write LR table file: " + path.string(), std::nullopt
        });
        return false;
    }

    std::unique_ptr<Parser> ParserGenerator::generate(
        const std::filesystem::path& rulesFile, Diagnostics& diagnostics)
    {
        return generate(rulesFile, ParserGeneratorOptions{}, diagnostics);
    }

    // 建表完成后按需导出调试文件，再交付可使用的分析器。
    std::unique_ptr<Parser> ParserGenerator::generate(
        const std::filesystem::path& rulesFile,
        const ParserGeneratorOptions& options,
        Diagnostics& diagnostics)
    {
        Grammar grammar;
        if(!loadGrammar(rulesFile,grammar,diagnostics)){
            return nullptr;
        }

        augmentGrammar(grammar);
        const auto nullable=computeNullable(grammar);
        const auto first=computeFirst(grammar,nullable);
        const auto automaton=buildLRAutomaton(grammar,first,nullable);

        LR1Table table;
        if(!buildLR1Table(automaton,grammar,table,diagnostics)){
            return nullptr;
        }

        if (!options.dumpDir.empty() &&
            (!dumpLR1Items(options.dumpDir, grammar, automaton, diagnostics) ||
             !dumpLR1Table(options.dumpDir, table, diagnostics))) {
            return nullptr;
        }

        return std::make_unique<LRParser>(std::move(grammar),std::move(table));
    }

    static const char* astNodeName(ASTNodeType type)
    {
        switch(type){
            case ASTNodeType::Program:        return "Program";
            case ASTNodeType::Block:          return "Block";
            case ASTNodeType::VarDecl:        return "VarDecl";
            case ASTNodeType::Assign:         return "Assign";
            case ASTNodeType::If:             return "If";
            case ASTNodeType::While:          return "While";
            case ASTNodeType::Read:           return "Read";
            case ASTNodeType::Write:          return "Write";
            case ASTNodeType::BinaryExpr:     return "BinaryExpr";
            case ASTNodeType::Identifier:     return "Identifier";
            case ASTNodeType::Number:         return "Number";
        }
        return "Unknown";
    }

    // 把节点值写进带引号的DOT标签，避免引号和反斜杠被当作语法
    static void writeDotLabelText(std::ostream& out,const std::string& text)
    {
        for(char ch:text){
            switch(ch){
                case '"':   out<<"\\\"";   break;
                case '\\':  out<<"\\\\";   break;
                case '\n':  out<<"\\n";    break;
                case '\r':  out<<"\\r";    break;
                default:    out<<ch;       break;
            }
        }
    }

    // 输出当前节点和它的子树，返回当前节点的编号
    static std::size_t writeASTNode(std::ostream& out,const ASTNode& node,std::size_t& nextId)
    {
        const std::size_t id=nextId++;
        out<<"  n"<<id<<" [label=\"" << astNodeName(node.type);

        if(!node.value.empty()){
            out<<"\\n";
            writeDotLabelText(out,node.value);
        }
        out<<"\"];\n";

        for(const ASTPtr& child:node.children){
            const std::size_t childId=writeASTNode(out,*child,nextId);
            out<<"  n"<<id<<" -> n"<<childId<<";\n";
        }

        return id;
    }

    bool exportAST(const ASTNode& root,const std::filesystem::path& outputFile,Diagnostics& diagnostics)
    {
        std::ofstream out(outputFile);
        if(!out){
            diagnostics.push_back({
                CompileStage::Parser,
                Severity::Error,
                "Cannot open AST output file: "+outputFile.string(),
                std::nullopt
            });
            return false;
        }

        std::size_t nextId=0;
        out<<"digraph AST {\n";
        writeASTNode(out,root,nextId);
        out<<"}\n";
        out.close();

        if(!out){
            diagnostics.push_back({
                CompileStage::Parser,
                Severity::Error,
                "Cannot write AST output file: "+outputFile.string(),
                std::nullopt
            });
            return false;
        }

        return true;
    }
} // namespace minic
