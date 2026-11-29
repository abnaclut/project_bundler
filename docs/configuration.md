# Configuration reference

The config is a JSON file. Every key is optional; missing keys use the built-in defaults, which are
identical to the shipped `bundler.json`. `//` and `/* */` comments and trailing commas are accepted.
Unknown keys are ignored with a warning. A wrong value type is a configuration error (exit code 1).

Relative paths are resolved against the **current working directory** (the folder the executable is run in; when started from Visual Studio, that is the build folder), not against the config file's location.
**List values replace the defaults - they are not merged.**

## Paths and output

| Key | Type | Default | Description |
|-----|------|---------|-------------|
| `project_dir` | string | current working directory | Optional. Project folder to scan. May be absolute or relative to the working directory. (`root` is accepted as an older name.) |
| `output_dir` | string | the project directory | Folder the bundle is written to (created if missing). |
| `output_name` | string | `"project_source_bundle"` | Output name without extension. Files in the project starting with this name are never bundled. |
| `max_kb` | integer | `0` | Split into parts of about this size (the manifest counts toward the first part). `0` = a single file. A file is never cut in the middle, so a part can exceed the limit if one file is larger. |
| `max_file_kb` | integer | `512` | Single files larger than this are skipped. |
| `dry_run` | bool | `false` | Log what would be included but write nothing. |
| `log_files` | bool | `true` | Log every included/skipped file and directory. Set `false` for a short log. |

## File selection

A file is included when its name does **not** start with `output_name` or any `excluded_prefixes` entry,
and either its extension is in `extensions` or its exact name is in `names`.

| Key | Type | Description |
|-----|------|-------------|
| `extensions` | string[] | Case-insensitive; the leading dot is optional (`"cpp"` = `".cpp"`). |
| `names` | string[] | Exact, case-sensitive file names such as `Makefile` or `.clang-format`. |
| `excluded_prefixes` | string[] | Case-insensitive file name prefixes to leave out (default: `license`, `licence`, `copying`). |
| `excluded_names` | string[] | Case-insensitive exact file names that are never bundled. Default: generated CMake files (`CMakeCache.txt`, `cmake_install.cmake`, `CTestTestfile.cmake`, `CPack*Config.cmake`, `compile_commands.json`, `install_manifest.txt`, `VSInheritEnvironments.txt`). |
| `skip_dirs` | string[] | Case-insensitive directory names that are never entered, at any depth. Defaults include `build`, `out`, `.cmake` (CMake File API replies), `CMakeFiles`, `_deps` (FetchContent), `vcpkg`, `Testing`, `.vs`, `.git`, ... |
| `skip_dir_prefixes` | string[] | Directories whose name starts with one of these are never entered (default: `cmake-build-`). |

### CMake build trees

| Key | Type | Default | Description |
|-----|------|---------|-------------|
| `skip_cmake_build_trees` | bool | `true` | A folder containing `CMakeCache.txt` is a build tree and is never entered, whatever its name (`out/build/x64-Debug`, `build-release`, `cmake-build-*`). |
| `follow_cmake_cache` | bool | `true` | If the project directory itself is a build tree - typical when the executable is started from Visual Studio, whose working directory is the build folder - the project directory is switched to `CMAKE_HOME_DIRECTORY` read from its `CMakeCache.txt`. The bundle is still written to `output_dir`, i.e. the build folder unless configured otherwise. With `false` only a warning is logged. |

Symbolic links to directories are not followed. Within a folder, files come first (sorted by name), then
sub-folders (sorted by name).

Files are skipped (and listed under "Skipped" in the manifest) when they are too large, unreadable, contain
NUL bytes in the first 8 KB (binary), or are not valid UTF-8. Trailing whitespace at the end of each file is
trimmed.

## Secret scan

| Key | Type | Default | Description |
|-----|------|---------|-------------|
| `secret_scan` | bool | `true` | Warn when an included file contains one of the patterns. Files are still bundled. |
| `secret_patterns` | string[] | see `bundler.json` | Case-insensitive substrings to look for. |

## Examples

Only C++ files, split into ~400 KB parts, short log:

```json
{
  "extensions": [".cpp", ".hpp", ".h"],
  "names": [],
  "max_kb": 400,
  "log_files": false
}
```

Bundle a project that lives elsewhere, writing the bundle to a different folder:

```json
{ "project_dir": "C:/Users/me/source/repos/my_project", "output_dir": "C:/temp", "output_name": "my_project_bundle" }
```
