// project_bundler - bundles a project's text files into one (or a few) .txt files.
// No interactive input: everything is controlled by a JSON config. All actions are logged to the console.
//
// Usage: project_bundler [config.json]
//   Without an argument, ./bundler.json is used if it exists, otherwise built-in defaults scan the current folder.
// Exit codes: 0 ok, 1 configuration error, 2 runtime/I-O error.

#include <cstring>
#include <exception>
#include <iostream>

#include "bundler.hpp"
#include "config.hpp"
#include "logger.hpp"

#ifndef PROJECT_BUNDLER_VERSION
#define PROJECT_BUNDLER_VERSION "dev"
#endif

namespace
{

  void print_usage()
  {
    std::cout << "project_bundler " PROJECT_BUNDLER_VERSION "\n"
                 "Bundle a project's text files into one file for uploading to an AI assistant.\n\n"
                 "Usage: project_bundler [config.json]\n"
                 "       project_bundler --help | --version\n\n"
                 "Without arguments ./bundler.json is used if present, otherwise built-in defaults\n"
                 "scan the current directory. See README.md and docs/configuration.md.\n";
  }

} // namespace

int main(int argc, char** argv)
{
  namespace fs = std::filesystem;

  if (argc > 2)
  {
    print_usage();
    return 1;
  }
  if (argc == 2)
  {
    if (!std::strcmp(argv[1], "--help") || !std::strcmp(argv[1], "-h"))
    {
      print_usage();
      return 0;
    }
    if (!std::strcmp(argv[1], "--version"))
    {
      std::cout << PROJECT_BUNDLER_VERSION << "\n";
      return 0;
    }
  }

  try
  {
    logger::info("project_bundler " PROJECT_BUNDLER_VERSION " started");

    bundler::Config cfg;
    if (argc == 2)
    {
      logger::info(std::string("loading config: ") + argv[1]);
      cfg = bundler::load_config(argv[1]);
    }
    else if (fs::is_regular_file("bundler.json"))
    {
      logger::info("loading config: ./bundler.json");
      cfg = bundler::load_config("bundler.json");
    }
    else
    {
      logger::info("no config given and ./bundler.json not found - using built-in defaults");
      cfg = bundler::default_config(fs::current_path());
    }

    bundler::redirect_from_build_tree(cfg);

    const bundler::Result r = bundler::run(cfg);

    if (r.secret_warnings > 0)
    {
      logger::warn(std::to_string(r.secret_warnings) +
                   " file(s) with possible secrets - check the bundle before uploading");
    }
    logger::info("Done.");
    return 0;
  }
  catch (const bundler::ConfigError& e)
  {
    logger::error(std::string("configuration error: ") + e.what());
    return 1;
  }
  catch (const std::exception& e)
  {
    logger::error(e.what());
    return 2;
  }
}
