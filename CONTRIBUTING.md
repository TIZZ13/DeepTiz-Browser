# Участие в разработке

Спасибо, что хотите помочь DeepTiz Browser!

## Сборка
Linux (Qt 6.8+, CMake 3.21+, Ninja):
```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DDEEPTIZ_BUILD_TESTS=ON
cmake --build build -j$(nproc)
ctest --test-dir build --output-on-failure
```
Windows 10/11: Visual Studio 2022 + Qt 6 (MSVC 2022 x64, компоненты WebEngine) или MinGW; CMake:
```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DCMAKE_PREFIX_PATH="C:\Qt\6.8.3\msvc2022_64" -DDEEPTIZ_BUILD_TESTS=ON
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```
Готовые workflow: `.github/workflows/ci.yml` и `release.yml`.

## Правила
- Не отключайте песочницу Chromium и не добавляйте `--disable-features=Vulkan` — на NVIDIA/Wayland это ломает вывод WebEngine.
- Все пользовательские строки добавляйте в `resources/i18n.json` и `resources/scripts/i18n-data.js` (или используйте существующие ключи `I18n::t` / `DT.t`).
- Настройки по умолчанию добавляйте в `Settings::defaults()` и валидируйте в `coerce()`.
- PR должен проходить `ctest` и не ломать приватные окна/безопасность моста.
- Стиль: C++20, Qt6, без лишних зависимостей; интерфейс — спокойное матовое стекло в тон темам.
