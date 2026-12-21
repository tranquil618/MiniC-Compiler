#include <minic/Backend.h>
#include <cerrno>
#include <string>
#include <system_error>
#include <vector>
#ifdef _WIN32
#include <process.h>
#else
#include <spawn.h>
#include <sys/wait.h>
extern char** environ;
#endif

#ifndef MINIC_CLANG
#define MINIC_CLANG "clang"
#endif

namespace minic {
namespace fs = std::filesystem;
namespace {
bool samePath(const fs::path& input, const fs::path& output) {
    std::error_code ec;
    if (fs::exists(input, ec) && fs::exists(output, ec) && fs::equivalent(input, output, ec)) {
        return true;
    }
    return fs::weakly_canonical(input, ec) == fs::weakly_canonical(output, ec) && !ec;
}

bool rejectSamePath(const char* stage, const fs::path& input, const fs::path& output, Diagnostics& diagnostics) {
    if (!samePath(input, output)) return true;
    diagnostics.push_back({CompileStage::Backend, Severity::Error,
        std::string(stage) + ": input and output paths must differ", std::nullopt});
    return false;
}

bool run(const char* stage, std::vector<fs::path> args, const fs::path& output, Diagnostics& diagnostics) {
    auto fail = [&](const std::string& reason) {
        diagnostics.push_back({CompileStage::Backend, Severity::Error,
            std::string(stage) + ": " + reason, std::nullopt});
        return false;
    };
    args.insert(args.begin(), fs::u8path(MINIC_CLANG));
    args.emplace_back("-o");
    args.push_back(fs::absolute(output));
#ifdef _WIN32
    // Windows 下给带空格的路径加引号
    std::vector<std::wstring> quoted;
    for (const auto& arg : args) quoted.push_back(L"\"" + arg.wstring() + L"\"");
    std::vector<const wchar_t*> argv;
    for (const auto& arg : quoted) argv.push_back(arg.c_str());
    argv.push_back(nullptr);
    const auto code = _wspawnvp(_P_WAIT, args.front().c_str(), argv.data());
    if (code == -1) return fail("cannot start clang, check LLVM 17+ installation");
#else
    std::vector<char*> argv;
    for (auto& arg : args) argv.push_back(const_cast<char*>(arg.c_str()));
    argv.push_back(nullptr);
    pid_t pid;
    if (posix_spawnp(&pid, argv[0], nullptr, nullptr, argv.data(), environ))
        return fail("cannot start clang, check LLVM 17+ installation");
    int status;
    while (waitpid(pid, &status, 0) < 0)
        if (errno != EINTR) return fail("waitpid failed");
    if (!WIFEXITED(status)) return fail("clang terminated unexpectedly");
    const int code = WEXITSTATUS(status);
#endif
    if (code) return fail("clang exited with code " + std::to_string(code));
    if (!fs::is_regular_file(output) || !fs::file_size(output)) return fail("missing output");
    return true;
}
}

bool Backend::optimize(const fs::path& in, const fs::path& out, OptimizationLevel level, Diagnostics& d) {
    if (!rejectSamePath("optimize", in, out, d)) return false;
    const auto flag = "-O" + std::to_string(static_cast<int>(level));
    return run("optimize", {"-S", "-emit-llvm", flag, "-Wno-override-module", "-x", "ir", fs::absolute(in)}, out, d);
}

bool Backend::generateAssembly(const fs::path& in, const fs::path& out, Diagnostics& d) {
    if (!rejectSamePath("assembly", in, out, d)) return false;
    return run("assembly", {"-S", "-Wno-override-module", "-x", "ir", fs::absolute(in)}, out, d);
}

bool Backend::generateObject(const fs::path& in, const fs::path& out, Diagnostics& d) {
    if (!rejectSamePath("object", in, out, d)) return false;
    return run("object", {"-c", "-Wno-override-module", "-x", "ir", fs::absolute(in)}, out, d);
}

bool Backend::link(const fs::path& object, const fs::path& executable, Diagnostics& d) {
    if (!rejectSamePath("link", object, executable, d)) return false;
    std::vector<fs::path> args;
#ifdef MINIC_OSX_SYSROOT
    const auto sysroot = fs::u8path(MINIC_OSX_SYSROOT);
    if (fs::exists(sysroot)) {
        args.emplace_back("-isysroot");
        args.push_back(sysroot);
    }
#endif
    args.push_back(fs::absolute(object));
    args.push_back(fs::u8path(MINIC_RUNTIME));
    return run("link", std::move(args), executable, d);
}
}
