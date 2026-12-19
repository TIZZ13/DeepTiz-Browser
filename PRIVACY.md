# Политика приватности DeepTiz Browser

DeepTiz Browser не собирает телеметрию, аналитику, отчёты о падениях и не передаёт идентификаторы пользователя.

## Что хранится локально
- `settings.json` — настройки браузера.
- `bookmarks.json`, `history.json` — закладки и история (история не ведётся в приватных окнах).
- `favicons/` — локальный кэш иконок сайтов.
- Профиль Chromium в каталоге данных (`~/.local/share/deeptiz-browser` на Linux, `%LOCALAPPDATA%\DeepTiz Browser` на Windows): cookies, кэш, локальное хранилище сайтов.

## Какие запросы уходят в сеть
- Запросы к открытым вами сайтам.
- Поисковые запросы к выбранной вами поисковой системе (Google или Яндекс).
- DNS/DoH-запросы к выбранному провайдеру (если включён DoH).
- Обновление списков блокировки рекламы (EasyList/EasyPrivacy/PGL/hosts), если включено обновление фильтров.
- При ручном импорте cookies из Firefox данные читаются только локально и никуда не отправляются.

## Что принудительно отключено в Chromium
metrics/metrics-reporting, crash-reporter, breakpad, domain reliability, component-update, field trial config, background networking, client-side phishing detection, NetworkTimeServiceQuerying, загрузка моделей Optimization Guide, sync, переводчик, `--no-pings`.

## Управление данными
Очистка кэша, cookie, истории и данных сайтов доступна в «Настройки → Данные и загрузки». Приватные окна используют отдельный временный профиль без сохранения данных.

Файлы проверяются локальной эвристикой (`src/filescanner.cpp`) и не отправляются в облако.
