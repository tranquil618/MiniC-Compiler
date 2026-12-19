#include <minic/Lexer.h>

#include <fstream>
#include <locale>
#include <system_error>

namespace minic {
    namespace{
        //只转义写入文件的词素。传给语法分析器的 Token 仍保留完整原文。
        void writeLexeme(std::ostream& out,const std::string& lexeme){
            constexpr char hex[]="0123456789ABCDEF";
            for(unsigned char c:lexeme){
                switch (c) {
                    case '\\': out<<"\\\\"; break;
                    case '\n': out<<"\\n"; break;
                    case '\r': out<<"\\r"; break;
                    case '\t': out<<"\\t"; break;
                    default:
                        if(c< 0x20 || c >= 0x7f){
                            out<<"\\x"<<hex[c>>4]<<hex[c & 0xF];
                        }
                        else{
                            out.put(static_cast<char>(c));
                        }
                }
            }
        }
    }
    
    bool exportTokens(const std::vector<Token>& tokens,const std::filesystem::path& outputFile, Diagnostics& diagnostics) {
        const auto fail = [&](const std::string& reason) {
            diagnostics.push_back({CompileStage::Lexer, Severity::Error,outputFile.u8string() + ": " + reason, std::nullopt});
            return false;
        };
        //成功扫描空源码也有 EOF，空向量代表扫描失败，不能导出成成功结果
        if (tokens.empty()) return fail("cannot export an empty token stream");
        const auto parent = outputFile.parent_path();
        if (!parent.empty()) {
            std::error_code ec;
            std::filesystem::create_directories(parent, ec);
            if (ec) return fail("cannot create output directory: " + ec.message());
        }
        // 无表头，每行五列，EOF 的第二列为空
        std::ofstream out(outputFile, std::ios::binary | std::ios::trunc);
        if (!out) return fail("cannot open token output");
        out.imbue(std::locale::classic());
        for (const auto& token : tokens) {
            out << token.type << '\t';
            writeLexeme(out, token.lexeme);
            out << '\t' << token.location.line << '\t' << token.location.column<< '\t' << token.location.offset << '\n';
            if (!out) break;
        }
        //缓冲区可能直到关闭文件时才真正写入磁盘
        out.close();
        if (!out) return fail("cannot write token output");
        return true;
    }
}