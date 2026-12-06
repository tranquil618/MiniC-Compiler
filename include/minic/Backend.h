#pragma once

#include <minic/Diagnostic.h>
#include <filesystem>

namespace minic {

enum class OptimizationLevel { O0, O1, O2, O3 };
class Backend {
public:
    bool optimize(const std::filesystem::path& inputIR,
                  const std::filesystem::path& outputIR,
                  OptimizationLevel level, Diagnostics& diagnostics);
    bool generateAssembly(const std::filesystem::path& inputIR,
                          const std::filesystem::path& outputASM,
                          Diagnostics& diagnostics);
    bool generateObject(const std::filesystem::path& inputIR,
                        const std::filesystem::path& outputObject,
                        Diagnostics& diagnostics);
    bool link(const std::filesystem::path& objectFile,
              const std::filesystem::path& executableFile,
              Diagnostics& diagnostics);
};

} // namespace minic
