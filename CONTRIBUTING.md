# Contributing

Thanks for helping DeepTiz Browser!

> **AI-assisted, non-coder-maintained project.** Code, UI, docs, tests, media, and translations are written with AI coding agents. The owner (TIZZ13) does not program or write code manually and coordinates the project with AI assistance. Experienced developers are especially welcome to review, refactor, audit, and contribute. See [AI_DISCLOSURE.md](AI_DISCLOSURE.md).

## Build & test
Linux (Qt 6.12+, CMake 3.21+, Ninja):
```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DDEEPTIZ_BUILD_TESTS=ON
cmake --build build -j$(nproc)
ctest --test-dir build --output-on-failure
```
Windows 10/11 (Visual Studio 2022 + Qt 6 MSVC 2022 x64 with WebEngine):
```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DCMAKE_PREFIX_PATH="C:\Qt\6.12.1\msvc2022_64" -DDEEPTIZ_BUILD_TESTS=ON
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```
CI workflows: `.github/workflows/ci.yml` and `.github/workflows/release.yml`.

## Rules
- Do not disable the Chromium sandbox and do not add `--disable-features=Vulkan` (breaks WebEngine output on NVIDIA/Wayland).
- Add user-facing strings to `resources/i18n.json`, then run `python3 tools/build_i18n.py` to regenerate `resources/i18n/<lang>.json` and `resources/scripts/i18n/<lang>.js`; or reuse existing keys via `I18n::t` / `DT.t`.
- Add new settings keys to `Settings::defaults()` and validate them in `coerce()`.
- PRs must pass `ctest` and keep private windows and the internal bridge secure.
- Be respectful about AI-assisted development: contributors may use AI tools, but must review and understand their changes.
- Style: C++20, Qt 6, minimal dependencies; UI stays calm matte glass matching the theme palette.
- Use conventional, clear commit messages; attach screenshots for UI changes.
