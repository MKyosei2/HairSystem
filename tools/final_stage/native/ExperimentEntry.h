#pragma once
#include <string_view>

namespace experiment {
// Shared C++ command entry; returns the original tool exit code.
bool isExperimentCommand(std::wstring_view command) noexcept;
int runCommandLine(int argc, wchar_t** argv);
}
