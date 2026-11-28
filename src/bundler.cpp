#include "bundler.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <utility>

#include "logger.hpp"

namespace bundler
{

  namespace
  {

    struct Block
    {
      std::string rel;
      std::string text;
      std::size_t lines;
    };

    std::string to_lower(std::string s)
    {
      std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
      return s;
    }

    bool starts_with(const std::string& s, const std::string& prefix)
    {
      return s.size() >= prefix.size() && s.compare(0, prefix.size(), prefix) == 0;
    }

    // Strict UTF-8 check (no overlongs, no surrogates, max U+10FFFF).
    bool valid_utf8(const std::string& s)
    {
      const auto*       p = reinterpret_cast<const unsigned char*>(s.data());
      const std::size_t n = s.size();
      std::size_t       i = 0;
      while (i < n)
      {
        unsigned char c = p[i];
        std::size_t   len;
        std::uint32_t cp;
        if (c < 0x80)
        {
          ++i;
          continue;
        }
        else if ((c & 0xE0) == 0xC0)
        {
          len = 2;
          cp  = c & 0x1F;
        }
        else if ((c & 0xF0) == 0xE0)
        {
          len = 3;
          cp  = c & 0x0F;
        }
        else if ((c & 0xF8) == 0xF0)
        {
          len = 4;
          cp  = c & 0x07;
        }
        else
          return false;
        if (i + len > n)
          return false;
        for (std::size_t k = 1; k < len; ++k)
        {
          if ((p[i + k] & 0xC0) != 0x80)
            return false;
          cp = (cp << 6) | (p[i + k] & 0x3F);
        }
        if ((len == 2 && cp < 0x80) || (len == 3 && cp < 0x800) || (len == 4 && cp < 0x10000))
          return false;
        if (cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF))
          return false;
        i += len;
      }
      return true;
    }

    std::string rstrip(const std::string& s)
    {
      std::size_t end = s.size();
      while (end > 0 && std::isspace(static_cast<unsigned char>(s[end - 1])))
        --end;
      return s.substr(0, end);
    }

    bool wanted(const Config& cfg, const std::string& name)
    {
      const std::string lower = to_lower(name);
      if (starts_with(name, cfg.output_name))
        return false; // earlier bundles
      if (cfg.excluded_names.count(lower) > 0)
        return false; // generated CMake files
      for (const auto& p : cfg.excluded_prefixes)
      {
        if (starts_with(lower, p))
          return false; // LICENSE / COPYING files
      }
      const std::string ext = to_lower(fs::path(name).extension().u8string());
      return (!ext.empty() && cfg.extensions.count(ext) > 0) || cfg.names.count(name) > 0;
    }

    bool is_cmake_build_tree(const fs::path& dir)
    {
      std::error_code ec;
      return fs::is_regular_file(dir / "CMakeCache.txt", ec);
    }

    // Returns a reason if the directory must not be entered, otherwise an empty string.
    std::string dir_skip_reason(const Config& cfg, const fs::path& dir)
    {
      const std::string name = dir.filename().u8string();
      if (cfg.skip_dirs.count(to_lower(name)) > 0)
        return "excluded name";
      for (const auto& p : cfg.skip_dir_prefixes)
      {
        if (starts_with(name, p))
          return "excluded prefix";
      }
      if (cfg.skip_cmake_build_trees && is_cmake_build_tree(dir))
        return "CMake build tree";
      return "";
    }

    std::string rel_path(const Config& cfg, const fs::path& p)
    {
      return p.lexically_relative(cfg.root).generic_u8string();
    }

    // Same order as os.walk: files of a folder first (sorted), then sub-folders (sorted).
    void collect(const Config& cfg, const fs::path& dir, std::vector<fs::path>& out)
    {
      std::vector<fs::path>  files, dirs;
      std::error_code        ec;
      fs::directory_iterator it(dir, ec);
      if (ec)
      {
        logger::warn("cannot read directory " + dir.string() + ": " + ec.message());
        return;
      }
      for (const fs::directory_iterator end; it != end; it.increment(ec))
      {
        if (ec)
          break;
        std::error_code e2;
        if (it->is_symlink(e2) && it->is_directory(e2))
          continue; // never follow directory links
        if (it->is_directory(e2))
          dirs.push_back(it->path());
        else if (it->is_regular_file(e2))
          files.push_back(it->path());
      }
      auto by_name = [](const fs::path& a, const fs::path& b)
      { return a.filename().u8string() < b.filename().u8string(); };
      std::sort(files.begin(), files.end(), by_name);
      std::sort(dirs.begin(), dirs.end(), by_name);

      for (const auto& f : files)
      {
        if (wanted(cfg, f.filename().u8string()))
          out.push_back(f);
      }
      for (const auto& d : dirs)
      {
        const std::string reason = dir_skip_reason(cfg, d);
        if (!reason.empty())
        {
          if (cfg.log_files)
            logger::info("skip dir   " + rel_path(cfg, d) + "/  (" + reason + ")");
          continue;
        }
        collect(cfg, d, out);
      }
    }

  } // namespace

  bool redirect_from_build_tree(Config& cfg)
  {
    if (!is_cmake_build_tree(cfg.root))
      return false;

    // Find CMAKE_HOME_DIRECTORY (the source folder) in the cache.
    fs::path          source;
    std::ifstream     in(cfg.root / "CMakeCache.txt", std::ios::binary);
    const std::string key = "CMAKE_HOME_DIRECTORY:INTERNAL=";
    for (std::string line; std::getline(in, line);)
    {
      while (!line.empty() && (line.back() == '\r' || line.back() == ' '))
        line.pop_back();
      if (starts_with(line, key))
      {
        source = fs::u8path(line.substr(key.size()));
        break;
      }
    }

    std::error_code ec;
    const bool      usable = !source.empty() && fs::is_directory(source, ec);
    if (cfg.follow_cmake_cache && usable)
    {
      logger::warn("project directory " + cfg.root.string() + " is a CMake build tree (contains CMakeCache.txt)");
      logger::warn("switching project directory to the project sources: " + source.string());
      logger::info("output stays in " + cfg.output_dir.string());
      cfg.root = fs::absolute(source).lexically_normal();
      if (!cfg.root.has_filename() && cfg.root.has_parent_path())
        cfg.root = cfg.root.parent_path();
      return true;
    }
    logger::warn("project directory " + cfg.root.string() +
                 " is a CMake build tree (contains CMakeCache.txt), not a project source folder");
    if (usable)
      logger::warn("the sources are at " + source.string() + " - set \"project_dir\" to that path");
    else
      logger::warn("could not find CMAKE_HOME_DIRECTORY in the cache - set \"project_dir\" to your project folder");
    return false;
  }

  Result run(const Config& cfg)
  {
    Result result;

    std::error_code ec;
    if (!fs::is_directory(cfg.root, ec))
      throw std::runtime_error("project directory does not exist or is not a directory: " + cfg.root.string());

    logger::info("project: " + cfg.root.string());
    logger::info("output: " + (cfg.output_dir / cfg.output_name).string() + "*.txt" +
                 (cfg.dry_run ? "  (dry run)" : ""));
    logger::info("scanning project files...");

    std::vector<fs::path> files;
    collect(cfg, cfg.root, files);
    logger::info("found " + std::to_string(files.size()) + " candidate file(s)");

    std::vector<Block>       blocks;
    std::vector<std::string> skipped;

    for (const auto& path : files)
    {
      const std::string rel  = rel_path(cfg, path);
      auto              skip = [&](const std::string& why)
      {
        skipped.push_back(rel + "  (" + why + ")");
        if (cfg.log_files)
          logger::warn("skip file  " + rel + "  (" + why + ")");
      };

      std::error_code size_ec;
      const auto      size = fs::file_size(path, size_ec);
      if (size_ec)
      {
        skip("unreadable");
        continue;
      }
      if (size > cfg.max_file_kb * 1024)
      {
        skip("larger than " + std::to_string(cfg.max_file_kb) + " KB");
        continue;
      }

      std::ifstream in(path, std::ios::binary);
      if (!in)
      {
        skip("unreadable");
        continue;
      }
      std::string data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());

      if (data.substr(0, 8192).find('\0') != std::string::npos)
      {
        skip("binary");
        continue;
      }
      if (!valid_utf8(data))
      {
        skip("not valid UTF-8");
        continue;
      }

      if (cfg.secret_scan && !cfg.secret_patterns.empty())
      {
        const std::string lower = to_lower(data);
        std::string       hits;
        for (const auto& pattern : cfg.secret_patterns)
        {
          if (!pattern.empty() && lower.find(pattern) != std::string::npos)
          {
            hits += (hits.empty() ? "\"" : ", \"") + pattern + "\"";
          }
        }
        if (!hits.empty())
        {
          logger::warn("possible secret in " + rel + " (matches " + hits + ") - review before uploading");
          ++result.secret_warnings;
        }
      }

      std::string       text  = rstrip(data);
      const std::size_t lines = static_cast<std::size_t>(std::count(text.begin(), text.end(), '\n')) + 1;
      if (cfg.log_files)
        logger::info("include     " + rel + "  (" + std::to_string(lines) + " lines)");
      blocks.push_back({rel, "===== " + rel + " =====\n" + text + "\n\n", lines});
      result.bytes += blocks.back().text.size();
    }

    result.files   = blocks.size();
    result.skipped = skipped.size();

    // Manifest
    std::string manifest = "===== MANIFEST =====\n";
    for (std::size_t i = 0; i < blocks.size(); ++i)
    {
      manifest += blocks[i].rel + "  (" + std::to_string(blocks[i].lines) + " lines)";
      if (i + 1 < blocks.size())
        manifest += "\n";
    }
    if (!skipped.empty())
    {
      manifest += "\n\nSkipped:\n";
      for (std::size_t i = 0; i < skipped.size(); ++i)
      {
        manifest += skipped[i];
        if (i + 1 < skipped.size())
          manifest += "\n";
      }
    }
    manifest += "\n\n";

    logger::info(std::to_string(result.files) + " file(s), " + std::to_string(result.bytes / 1024) + " KB" +
                 (result.skipped ? ", " + std::to_string(result.skipped) + " skipped" : ""));

    if (cfg.dry_run)
    {
      logger::info("Dry run: nothing was written.");
      return result;
    }

    // Split into parts
    std::vector<std::string> parts{manifest};
    const std::size_t        limit = cfg.max_kb * 1024;
    for (const auto& block : blocks)
    {
      if (limit && parts.back().size() + block.text.size() > limit && !parts.back().empty())
      {
        parts.emplace_back();
      }
      parts.back() += block.text;
    }

    fs::create_directories(cfg.output_dir, ec);
    if (ec)
      throw std::runtime_error("cannot create output directory " + cfg.output_dir.string() + ": " + ec.message());

    for (std::size_t i = 0; i < parts.size(); ++i)
    {
      const std::string name =
        parts.size() == 1 ? cfg.output_name + ".txt" : cfg.output_name + "_" + std::to_string(i + 1) + ".txt";
      const fs::path out = cfg.output_dir / fs::u8path(name);
      std::ofstream  file(out, std::ios::binary | std::ios::trunc);
      file.write(parts[i].data(), static_cast<std::streamsize>(parts[i].size()));
      file.close();
      if (!file)
        throw std::runtime_error("failed to write " + out.string());
      logger::info("wrote " + out.string() + " (" + std::to_string(parts[i].size() / 1024) + " KB)");
      result.written.push_back(out);
    }
    return result;
  }

} // namespace bundler
