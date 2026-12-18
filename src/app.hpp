#pragma once

namespace gitarist {

// Version string, set at build time from the CMake project version.
const char* version();

// CLI entry point. Returns the process exit code.
// Factored out of main() so tests can drive the whole CLI.
int run(int argc, char** argv);

}  // namespace gitarist
