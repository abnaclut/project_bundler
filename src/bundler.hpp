#pragma once

#include <cstddef>
#include <filesystem>
#include <vector>

#include "config.hpp"

namespace bundler
{

  struct Result
  {
    std::size_t           files           = 0;
    std::size_t           skipped         = 0;
    std::size_t           bytes           = 0;
    std::size_t           secret_warnings = 0;
    std::vector<fs::path> written; // empty for a dry run
  };

  // If cfg.root is itself a CMake build tree (contains CMakeCache.txt), the project sources live elsewhere.
  // With cfg.follow_cmake_cache the root is switched to CMAKE_HOME_DIRECTORY from the cache (output_dir is kept);
  // otherwise a warning is logged. Returns true if the root was changed.
  bool redirect_from_build_tree(Config& cfg);

  // Scans cfg.root and writes the bundle. Logs every step. Throws std::runtime_error on I/O failure.
  Result run(const Config& cfg);

} // namespace bundler
