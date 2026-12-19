#include "RuleReader.h"

#include <fstream>
#include <utility>

namespace minic::lex{
namespace{

    // 判断规则文件中用于缩进、分隔名称与正则的横向空白
    bool horizontalSpace(char c){
        return c == ' '|| c == '\t' ||c =='\v'||c =='\f'; 
    }

    //判断规则名称的首字符是否合法，首字符必须是 ASCII 字母或下划线，不能是数字
    bool nameStart(char c){
        return (c>='A'&&c<='Z')||(c>='a'&&c<='z')||c=='_';
    }

    //检查名称形式：普通名称遵循 [A-Za-z_][A-Za-z0-9_]*
    bool validName(const std::string& name){
        //%skip 是特许名称，允许单独使用
        if(name=="%skip") return true;
        if(name.empty()|| !nameStart(name.front())) return false;
        for (char c: name){
            if (!nameStart(c)&& !(c>='0'&&c<='9')) return false;
        }
        return true;
    }

    //报告错误
    void error(Diagnostics& diagnostics,const std::filesystem::path& file,std::size_t line,const std::string& message){
        diagnostics.push_back({CompileStage::LexerGenerator,Severity::Error,file.u8string()+
        (line ? ":" + std::to_string(line) :"")+":"+message,std::nullopt});
    }
}

//对外入口。输入路径和诊断数组由调用者提供，规则数组通过引用接收读取结果
bool readRules(const std::filesystem::path& file,std::vector<LexerRule>& rules,Diagnostics& diagnostics){
    std::ifstream input(file,std::ios::binary);
    if(!input){
        error(diagnostics,file,0,"cannot open lexer rules");
        return false;
    }

    std::vector<LexerRule> result;
    std::string line; //当前整行内容
    std::size_t lineNumber =0;//每读一行加 1，空行也计入文件行号
    while(std::getline(input,line)){
        ++lineNumber;
        if(!line.empty()&& line.back()=='\r') line.pop_back();
        //begin指向规则名的第一个字符，允许一行规则前面有空格或制表符缩进
        std::size_t begin=0;
        while(begin < line.size() && horizontalSpace(line[begin])) ++begin;
        //整行都是空白时不产生规则
        if (begin == line.size()) continue;
        //end指向规则名之后的第一个分隔空白，或行尾
        std::size_t end=begin;
        while(end < line.size() && !horizontalSpace(line[end])) ++end;
        const std::string name =line.substr(begin,end -begin);
        if (!validName(name)||name =="EOF"){
            error(diagnostics,file,lineNumber,"invalid or reserved rule name:"+name);
            return false;
        }
        //从规则名末尾继续跳过分隔空白，找到正则的第一个字符
        std::size_t patternBegin =end;
        while (patternBegin <line.size() &&horizontalSpace(line[patternBegin])) ++patternBegin;
        if(patternBegin ==line.size()){
            error(diagnostics,file,lineNumber,"missing regular expression");
            return false;
        }

        result.push_back({name,line.substr(patternBegin),lineNumber});
    }
    if(input.bad()){
        error(diagnostics,file,lineNumber,"failed while reading lexer rules");
        return false;
    }
    if(result.empty()){
        error(diagnostics,file,0,"no lexer rules defined");
        return false;
    }
    rules =std::move(result);
    return true;
}

}