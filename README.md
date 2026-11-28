# project_bundler

A small C++17 / CMake command-line tool that bundles a project's text files (sources, build files,
configs, docs) into **one `.txt` file** (or several parts) so you can upload it to an AI assistant.
It is a C++ port of `bundle_sources.py` (same output format) with extra CMake-aware defaults.

* No interactive input - behaviour is controlled by a JSON config file.
* Every action is logged to the console (`stdout` for info, `stderr` for warnings and errors).
* No third-party dependencies (a tiny JSON reader is included).

## Build

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build          # optional: dry-run smoke tests
cmake --install build --prefix <dir>   # optional: installs the executable and an example bundler.json
```

Requires CMake >= 3.16 and a C++17 compiler (GCC 8+, Clang 8+, MSVC 2019+).

## Run

```sh
project_bundler                 # uses ./bundler.json if present, otherwise built-in defaults
project_bundler my_config.json  # explicit config
project_bundler --help
```

**Running from Visual Studio:** VS starts the executable in its build folder (`out/build/<config>`). The tool detects
the `CMakeCache.txt` there and automatically bundles the project's source folder instead (the bundle is written
to the build folder). Set `"project_dir"` / `"output_dir"` in a `bundler.json` to control this explicitly.

**Project directory:** by default the tool bundles the *current working directory* (the folder the executable is
run in). To bundle another folder, set the optional `"project_dir"` in `bundler.json`; relative paths in the config
are resolved against the working directory.

Typical workflow: run `project_bundler` from the project folder, or keep a `bundler.json` anywhere, set
`"project_dir"` to the project path and pass the config as an argument.

Output: `claude_bundle.txt` (or `claude_bundle_1.txt`, `_2.txt`, ... when `max_kb` is set).
The bundle starts with a manifest, then every file as:

```
===== relative/path =====
<file contents>
```

## What is included

C/C++ sources and headers, CMake, build/CI/config files, scripts, docs and well-known dotfiles.
Excluded: `LICENSE`/`COPYING` files, build output, generated CMake files (`CMakeCache.txt`,
`cmake_install.cmake`, `CMakeFiles/`, the `.cmake/api` File API replies, `_deps/`, `compile_commands.json`, ...),
any folder containing a `CMakeCache.txt`, vcpkg folders, virtual environments, binaries,
non-UTF-8 files, files over `max_file_kb`, and earlier bundles. The exact lists are configurable, see
[docs/configuration.md](docs/configuration.md).

## Example log

```
[17:08:24] [INFO ] project_bundler 1.0.0 started
[17:08:24] [INFO ] loading config: ./bundler.json
[17:08:24] [INFO ] project: /home/me/project
[17:08:24] [INFO ] scanning project files...
[17:08:24] [INFO ] skip dir   build/
[17:08:24] [INFO ] include     src/main.cpp  (42 lines)
[17:08:24] [WARN ] skip file  assets/logo.xml  (larger than 512 KB)
[17:08:24] [WARN ] possible secret in deploy.ini (matches "password=") - review before uploading
[17:08:24] [INFO ] 31 file(s), 118 KB, 1 skipped
[17:08:24] [INFO ] wrote /home/me/project/claude_bundle.txt (119 KB)
[17:08:24] [INFO ] Done.
```

## Secret scan

With `"secret_scan": true` (default) each included file is searched, case-insensitively, for the
configured `secret_patterns` and a warning is logged. This is a simple substring check - it never blocks
a file and will have false positives (it even flags `bundler.json`, which lists the patterns). Always review
the bundle before uploading.

## Exit codes

| Code | Meaning |
|------|---------|
| 0 | success (also for a dry run) |
| 1 | bad command line or configuration error |
| 2 | runtime error (e.g. project directory missing, cannot write output) |

## Project layout

```
CMakeLists.txt       build, install and CTest rules
bundler.json         example / default configuration
src/main.cpp         entry point, argument handling, exit codes
src/config.*         Config struct, built-in defaults, JSON config loader
src/bundler.*        directory walk, filtering, manifest, splitting, output
src/json.hpp         minimal JSON parser (comments and trailing commas allowed)
src/logger.hpp       console logger
tests/sample/        tiny project used by the CTest dry run
docs/                configuration reference
```
