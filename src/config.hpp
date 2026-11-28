#pragma once

#include <filesystem>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace bundler
{

  namespace fs = std::filesystem;

  class ConfigError : public std::runtime_error
  {
  public:
    using std::runtime_error::runtime_error;
  };

  struct Config
  {
    fs::path    root;       // absolute project folder to scan
    fs::path    output_dir; // absolute folder the bundle is written to
    std::string output_name = "project_source_bundle";
    std::size_t max_kb      = 0; // 0 = single output file
    std::size_t max_file_kb = 512;

    std::set<std::string>    extensions;        // lowercase, with leading dot
    std::set<std::string>    names;             // exact file names
    std::vector<std::string> excluded_prefixes; // lowercase, matched against lowercase file name
    std::set<std::string>    excluded_names;    // lowercase exact file names (generated CMake files, ...)
    std::set<std::string>    skip_dirs;         // lowercase directory names
    std::vector<std::string> skip_dir_prefixes;
    std::vector<std::string> secret_patterns; // lowercase

    bool secret_scan            = true;
    bool log_files              = true;
    bool dry_run                = false;
    bool skip_cmake_build_trees = true; // never enter a folder that contains CMakeCache.txt
    bool follow_cmake_cache     = true; // if root is a build tree, switch root to its CMAKE_HOME_DIRECTORY
  };

  // Built-in defaults (same as the shipped bundler.json); root and output_dir = base_dir.
  Config default_config(const fs::path& base_dir);

  // Defaults overlaid with the values found in the JSON file. Throws ConfigError.
  Config load_config(const fs::path& file);

} // namespace bundler
