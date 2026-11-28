#include "config.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <sstream>

#include "json.hpp"
#include "logger.hpp"

namespace bundler
{

  namespace
  {

    std::string to_lower(std::string s)
    {
      std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
      return s;
    }

    fs::path resolve(const fs::path& base, const std::string& value)
    {
      fs::path p = fs::u8path(value);
      if (p.is_relative())
        p = base / p;
      p = fs::absolute(p).lexically_normal();
      if (!p.has_filename() && p.has_parent_path())
        p = p.parent_path(); // drop trailing slash
      return p;
    }

    [[noreturn]] void bad_type(const std::string& key, const char* expected)
    {
      throw ConfigError("config key \"" + key + "\" must be " + expected);
    }

    std::string as_string(const json::Value& v, const std::string& key)
    {
      if (v.type != json::Value::Type::String)
        bad_type(key, "a string");
      return v.string;
    }

    bool as_bool(const json::Value& v, const std::string& key)
    {
      if (v.type != json::Value::Type::Bool)
        bad_type(key, "true or false");
      return v.boolean;
    }

    std::size_t as_size(const json::Value& v, const std::string& key)
    {
      if (v.type != json::Value::Type::Number || v.number < 0 ||
          v.number != static_cast<double>(static_cast<std::size_t>(v.number)))
        bad_type(key, "a non-negative whole number");
      return static_cast<std::size_t>(v.number);
    }

    std::vector<std::string> as_string_list(const json::Value& v, const std::string& key)
    {
      if (v.type != json::Value::Type::Array)
        bad_type(key, "an array of strings");
      std::vector<std::string> out;
      for (const auto& item : v.array)
      {
        if (item.type != json::Value::Type::String)
          bad_type(key, "an array of strings");
        out.push_back(item.string);
      }
      return out;
    }

  } // namespace

  Config default_config(const fs::path& base_dir)
  {
    Config c;
    c.root       = base_dir;
    c.output_dir = base_dir;
    c.extensions = {".c",    ".cc",   ".cpp",  ".cxx",   ".h",     ".hh",  ".hpp",   ".hxx",     ".inl",    ".ipp",
                    ".tpp",  ".ixx",  ".cppm", ".proto", ".cmake", ".in",  ".json",  ".jsonc",   ".json5",  ".yml",
                    ".yaml", ".toml", ".ini",  ".cfg",   ".conf",  ".xml", ".props", ".targets", ".natvis", ".mk",
                    ".py",   ".sh",   ".bash", ".zsh",   ".ps1",   ".bat", ".cmd",   ".md",      ".txt",    ".rst"};

    c.names = {"Makefile",    "Dockerfile",     "Doxyfile",      "CODEOWNERS",        ".editorconfig",
               ".gitignore",  ".gitattributes", ".gitmodules",   ".dockerignore",     ".clang-format",
               ".clang-tidy", ".clangd",        ".cmake-format", ".cmake-format.yaml"};

    c.excluded_prefixes = {"license", "licence", "copying"};

    c.excluded_names = {"cmakecache.txt",
                        "ctesttestfile.cmake",
                        "cmake_install.cmake",
                        "cpackconfig.cmake",
                        "cpacksourceconfig.cmake",
                        "compile_commands.json",
                        "install_manifest.txt",
                        "vsinheritenvironments.txt",
                        ".gitignore",
                        ".gitattributes",
                        ".clangd"};

    c.skip_dirs = {".git",          "build",   "out",    ".cache",       ".vcpkg", "vcpkg",       "vcpkg_installed",
                   "__pycache__",   ".venv",   "venv",   "node_modules", ".vs",    ".idea",       ".mypy_cache",
                   ".pytest_cache", "testing", ".cmake", "cmakefiles",   "_deps",  ".ccls-cache", ".git",
                   ".github",       ".vs",     ".vscode"};

    c.skip_dir_prefixes = {"cmake-build-"};
    c.secret_patterns   = {"begin rsa private key",
                           "begin private key",
                           "begin openssh private key",
                           "password=",
                           "passwd=",
                           "api_key",
                           "apikey",
                           "secret_key",
                           "ghp_",
                           "akia"};
    return c;
  }

  Config load_config(const fs::path& file)
  {
    std::ifstream in(file, std::ios::binary);
    if (!in)
      throw ConfigError("cannot open config file: " + file.string());
    std::ostringstream buffer;
    buffer << in.rdbuf();

    json::Value doc;
    try
    {
      doc = json::parse(buffer.str());
    }
    catch (const json::ParseError& e)
    {
      throw ConfigError(file.string() + ": " + e.what());
    }
    if (doc.type != json::Value::Type::Object)
      throw ConfigError("config root must be a JSON object");

    // Relative paths in the config are resolved against the current working directory,
    // which is also the default project directory.
    const fs::path base           = fs::current_path();
    Config         c              = default_config(base);
    bool           output_dir_set = false;

    for (std::size_t i = 0; i < doc.keys.size(); ++i)
    {
      const std::string& key = doc.keys[i];
      const json::Value& v   = doc.members[i];

      if (key == "project_dir" || key == "root")
        c.root = resolve(base, as_string(v, key));
      else if (key == "output_dir")
      {
        c.output_dir   = resolve(base, as_string(v, key));
        output_dir_set = true;
      }
      else if (key == "output_name")
        c.output_name = as_string(v, key);
      else if (key == "max_kb")
        c.max_kb = as_size(v, key);
      else if (key == "max_file_kb")
        c.max_file_kb = as_size(v, key);
      else if (key == "dry_run")
        c.dry_run = as_bool(v, key);
      else if (key == "log_files")
        c.log_files = as_bool(v, key);
      else if (key == "secret_scan")
        c.secret_scan = as_bool(v, key);
      else if (key == "extensions")
      {
        c.extensions.clear();
        for (auto e : as_string_list(v, key))
        {
          e = to_lower(e);
          if (e.empty() || e[0] != '.')
            e.insert(e.begin(), '.');
          c.extensions.insert(e);
        }
      }
      else if (key == "names")
      {
        auto l  = as_string_list(v, key);
        c.names = {l.begin(), l.end()};
      }
      else if (key == "skip_dirs")
      {
        c.skip_dirs.clear();
        for (auto& d : as_string_list(v, key))
          c.skip_dirs.insert(to_lower(d));
      }
      else if (key == "excluded_names")
      {
        c.excluded_names.clear();
        for (auto& n : as_string_list(v, key))
          c.excluded_names.insert(to_lower(n));
      }
      else if (key == "skip_cmake_build_trees")
        c.skip_cmake_build_trees = as_bool(v, key);
      else if (key == "follow_cmake_cache")
        c.follow_cmake_cache = as_bool(v, key);
      else if (key == "skip_dir_prefixes")
        c.skip_dir_prefixes = as_string_list(v, key);
      else if (key == "excluded_prefixes")
      {
        c.excluded_prefixes = as_string_list(v, key);
        for (auto& p : c.excluded_prefixes)
          p = to_lower(p);
      }
      else if (key == "secret_patterns")
      {
        c.secret_patterns = as_string_list(v, key);
        for (auto& p : c.secret_patterns)
          p = to_lower(p);
      }
      else
        logger::warn("unknown config key ignored: \"" + key + "\"");
    }

    if (!output_dir_set)
      c.output_dir = c.root;
    if (c.output_name.empty())
      throw ConfigError("config key \"output_name\" must not be empty");
    return c;
  }

} // namespace bundler
