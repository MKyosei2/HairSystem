#pragma once

namespace experiment {
// Shared C++ command entry; returns the original tool exit code.
int runCommandLine(int argc, wchar_t** argv);
}
