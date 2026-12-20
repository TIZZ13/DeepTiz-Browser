<p align="center">
  <img src="assets/logo-256.png" width="112" alt="Логотип DeepTiz Browser">
</p>

<h1 align="center">DeepTiz Browser</h1>

<p align="center">
  Спокойный, приватный браузер с открытым исходным кодом на Chromium (Qt 6 WebEngine) —<br>
  матовый интерфейс в стиле Liquid Glass, живые обои, виджеты и нулевая телеметрия.
</p>

<p align="center">
  <a href="README.md">English</a> · <b>Русский</b>
</p>

<p align="center">
  <a href="https://github.com/TIZZ13/DeepTiz-Browser/actions/workflows/ci.yml"><img alt="CI" src="https://github.com/TIZZ13/DeepTiz-Browser/actions/workflows/ci.yml/badge.svg"></a>
  <img alt="Платформы" src="https://img.shields.io/badge/platform-Linux%20%7C%20Windows%2010%2F11-2f6f8f">
  <img alt="Лицензия" src="https://img.shields.io/badge/license-GPL--3.0--or-later-success">
  <img alt="Qt" src="https://img.shields.io/badge/Qt-6.8%2B-41CD52">
  <img alt="Телеметрия" src="https://img.shields.io/badge/telemetry-none-4a658e">
  <img alt="Языки" src="https://img.shields.io/badge/languages-28-7a6fa8">
  <img alt="Создан с помощью ИИ" src="https://img.shields.io/badge/AI--assisted-yes-8a63d2">
  <img alt="Автор не умеет кодить" src="https://img.shields.io/badge/maintainer-non--coder-f2a65a">
</p>

> [!IMPORTANT]
> **Проект создан с помощью ИИ, а его автор не умеет программировать.** Код, дизайн, документация и переводы DeepTiz Browser созданы с помощью ИИ-агентов. Автор, [TIZZ13](https://github.com/TIZZ13), не пишет код и не умеет программировать — проект придумывает, тестирует и использует человек, а реализацию выполняет ИИ. Подробнее: [AI_DISCLOSURE.md](AI_DISCLOSURE.md).

<p align="center">
  <img src="docs/media/newtab.png" alt="Новая вкладка DeepTiz Browser с живыми обоями Сакура и виджетами" width="900">
</p>

<p align="center">
  <img src="docs/media/live-wallpapers.gif" alt="Живые обои DeepTiz Browser" width="760">
</p>

---

## Почему DeepTiz?

DeepTiz Browser — полноценный настольный браузер с собственным интерфейсом, а не перекрашенная обёртка над Electron. Движок Chromium из Qt 6 WebEngine сочетается со спокойным матовым стеклянным интерфейсом, полезными встроенными инструментами и приватностью, включённой по умолчанию.

- **Нулевая телеметрия** — никакой аналитики, счётчиков, отчётов о падениях и фоновой синхронизации.
- **Красиво из коробки** — 5 тёмных тем, 8 статичных SVG-пейзажей и 7 анимированных обоев в реальном времени на Canvas.
- **Полезная новая вкладка** — перетаскиваемые виджеты с коллизиями, 3 визуальных стиля, предпросмотры и включение/выключение каждого виджета.
- **Удобство как в Firefox** — панель закладок с папками, вложенными папками, разделителями, переименованием и «призраком» при перетаскивании; панель загрузок в стиле Firefox; папки вкладок и закреплённые вкладки.
- **Мощные инструменты без лишнего шума** — командная палитра (Ctrl+K), Split View, скриншоты, экспорт в PDF, просмотр исходного кода и DevTools.
- **Говорит на твоём языке** — 28 языков, английский по умолчанию; переключить можно в настройках или в конце приветствия.
- **Персонализация** — 17 встроенных шрифтов, включая Terraria и Minecraft, анимации и звуки печати, плавная прокрутка с регулируемой чувствительностью и выбор поисковика прямо в строке поиска новой вкладки.
- **Открытый исходный код** — GPL-3.0-or-later, воспроизводимая сборка CMake, CI для Linux и Windows, модульные тесты.

## Раскрытие информации об ИИ

DeepTiz Browser — **проект с открытым кодом, созданный с помощью ИИ и поддерживаемый человеком, который не умеет программировать**:

- Код, дизайн интерфейса, тесты, упаковка, CI-workflow, медиа и документация созданы с помощью ИИ-агентов.
- Владелец репозитория **TIZZ13 не программист и не пишет код вручную**; задачи формулируются, проверяются в ежедневном использовании и дорабатываются вместе с ИИ.
- Сгенерированный ИИ код не гарантированно свободен от ошибок и уязвимостей. Отзывы, независимый аудит, баг-репорты и pull request от опытных разработчиков очень приветствуются.
- Полное заявление: [AI_DISCLOSURE.md](AI_DISCLOSURE.md).

## Что нового в 1.1.6

- **Исправлен запуск Linux AppImage.** Встроенный runtime теперь запускается без FUSE/libfuse2/fusermount: автоматически используется режим распаковки и запуска (флаг `--appimage-extract-and-run` не нужен). В AppImage добавлены Wayland-плагины Qt (`libqwayland-egl`/`libqwayland-generic`/`libqwayland`), shell/decoration-плагины и плагины Wayland EGL (`wayland-graphics-integration-client`) — работает на Wayland-only окружениях с аппаратным рендерингом, а сборка идёт на Ubuntu 22.04 с более низким требованием к glibc (Debian 12, Ubuntu 22.04+ и Fedora 36+).
- **Улучшен Flatpak-пакет.** Внутри `.flatpak` прописан адрес репозитория runtime Flathub, чтобы `flatpak install --user ./DeepTiz-Browser-1.1.6-linux-x64.flatpak` сам подтянул нужные runtime KDE и Qt WebEngine.
- **Исправлен ввод в Gemini:** убран плавающий дублирующий оверлей букв для `contenteditable`-редакторов и отключён typing-mirror для скрытых/заэкранных/прозрачных clipboard-textarea, которые используют rich-композиторы (Google AI Mode, Gemini/Quill). Анимация печати остаётся для видимых обычных `input`/`textarea`; чаты и поиск с ИИ теперь показывают обычный текст без плавающих или улетающих в левый верхний угол букв.
- **Исправлен вход в Google/YouTube:** обобщённая версия Chrome из QtWebEngine (`Chrome/134.0.0.0`) теперь отдаёт реалистичную ненулевую полную версию в high-entropy `navigator.userAgentData` / `Sec-CH-UA-Full-Version` (при обычной сокращённой строке UA), поэтому Google больше не блокирует вход ошибкой «This browser or app may not be secure».
- **Скорость на Windows 11:** локальный loopback-прокси теперь запускается только если установлено расширение с разрешением `proxy` (например, Browsec VPN); при обычном просмотре Chromium ходит в сеть напрямую, без релея каждого соединения через Qt-прокси. Также убрано блокирующее ожидание загрузки cookies при старте (до 450 мс) — окно и вкладки открываются заметно быстрее.
- **Вход в Google/YouTube на Windows:** Qt 6.8.3 WebEngine сообщает Chromium 122, который Google отклоняет как устаревший браузер. Эффективный User-Agent и client hints теперь нормализуются до современного сокращённого Chrome 140 с реалистичной полной версией в high-entropy значениях, поэтому вход в Google работает на Windows 11 (проверено на сценарии входа Google).
- **Исправлено автообновление на Windows:** официальные установщики сейчас без цифровой подписи; апдейтер принимает неподписанный установщик после совпадения SHA-256 из `SHA256SUMS` релиза (подделанная или недействительная подпись по-прежнему отклоняется). Пользователям 1.1.3 и старше нужно один раз вручную установить 1.1.4+, а пользователи 1.1.4/1.1.5 получат 1.1.6 автоматически по кнопке «Проверить обновления».
- **Быстрее открываются вкладки и страницы на Windows:** встроенный локальный прокси теперь резолвит DNS асинхронно с кэшем и включает TCP_NODELAY на сокетах релея — открытие вкладок больше не блокирует UI-поток синхронным DNS.
- **Исправлен вход в YouTube/Google:** убран автоматический импорт cookies из Firefox при первом запуске (только вручную), cookies авторизации Google/YouTube разрешены на всех их auth-переходах, устаревшие auth-cookies надёжно удаляются при `CookieMismatch` без бесконечного цикла повторов, а `userAgentData` теперь соответствует реальной платформе и версии Chrome на Windows и Linux.
- **Понятнее инструкция для Linux** ниже (папка загрузок, выбор Flatpak или `.deb`, права на AppImage).

## Что нового в 1.1.0

- **Расширения как в Chrome — по-настоящему.** Установка `.crx`/`.zip` и расширений по ID из Chrome Web Store, меню-пазл, закрепление кнопок на панели, полноценные popup и страницы настроек расширения. Страницы расширений теперь живут на отдельном origin `deeptiz://<id>/...` с правильными MIME-типами, иконками, локализацией manifest (`_locales` / `__MSG_*__`) и `chrome.i18n`, а также слоями совместимости `chrome.runtime`, `chrome.storage`, `chrome.tabs`, `chrome.alarms` и другими.
- **Фоновые страницы и реальные VPN-расширения.** DeepTiz запускает фоновые service worker/страницы расширений, передаёт сообщения и изменения storage между popup и фоном, поддерживает нативный `fetch` для страниц расширений без CORS-блокировок и понимает PAC-скрипты `chrome.proxy.settings` через встроенный локальный прокси (PAC на QJSEngine, DIRECT/HTTP/HTTPS upstream, TLS-туннели, Basic auth). **Browsec VPN реально работает**: при включении трафик браузера идёт через выбранный сервер Browsec и видимый IP меняется, при выключении — снова напрямую. Бесплатный гостевой режим проверен; премиум-локации требуют входа в аккаунт Browsec в popup расширения.
- **Капча и куки исправлены.** Капча поисковиков теперь загружается и проходится: reCAPTCHA, Cloudflare Turnstile/challenge-platform, hCaptcha, Arkose, GeeTest и Яндекс SmartCaptcha определяются и исключаются из анти-фингерпринтинга, stealth, подмены шрифтов и анимации ввода; их сторонние cookies разрешены; запросы challenge-фреймов больше не переписываются. Сохранение cookies между перезапусками проверено end-to-end. Общие или встроенные cookies не добавлялись.
- **Визуальные настройки применяются мгновенно.** Тема, акцент, шрифт, обои и виджеты меняются сразу при клике или перетаскивании слайдера; окно браузера и открытые новая вкладка/настройки получают push-обновления через `PageBridge::settingsChanged`, не дожидаясь опроса. Настройки применяются раньше сохранения на диск.
- **Безопасные обновления и новые форматы.** Обновления с контрольными суммами теперь распознают AppImage и Flatpak (Flatpak обновляется через `flatpak update`); добавлены **Linux AppImage** и **Linux Flatpak** вместе с `.deb`, `.tar.gz`, установщиком Windows `.exe` и портативным `.zip`.
- **Производительность и защита по сравнению с 1.0.0:** детерминированный Farble-антифингерпринтинг для Canvas/WebGL/Audio, переводы по языкам по требованию, адаптивные лимиты рендереров и выгрузка вкладок на слабых ПК, усиленная безопасность обновлений/расширений/настроек и более строгий CSP внутренних страниц.

## Скриншоты

| Боковая панель настроек | Командная палитра |
| --- | --- |
| ![Панель настроек](docs/media/settings.png) | ![Командная палитра](docs/media/command-palette.png) |

| Панель загрузок | Приветствие первого запуска |
| --- | --- |
| ![Загрузки](docs/media/downloads.png) | ![Приветствие](docs/media/welcome.png) |

<p align="center">
  <img src="docs/media/splash.png" alt="Заставка при запуске DeepTiz Browser" width="820">
</p>

## Возможности

### Оформление и новая вкладка
- 5 тёмных тем (**Бездна, Полночь, Графит, Океан, Уголь**) и 7 приглушённых акцентов.
- **Статичные обои**: 8 SVG-пейзажей + своё изображение (PNG/JPG/WebP/BMP до 30 МБ) + вариант без обоев.
- **Живые обои**: Сияние над озером, Лунные вершины, Туманный лес, Закатный прибой, Цветущая сакура, Тёплые дюны, Летний луг — плавные Canvas-сцены со звёздами, снегом, листьями, птицами, лепестками, пылью, караванами и семенами одуванчиков. Замирают в скрытой вкладке и уважают настройки анимаций и уменьшенного движения.
- **Виджеты новой вкладки**: Часы, Календарь, Цитата, Прогресс дня, Таймер фокуса (25 мин), Секундомер, Заметка, Обратный отсчёт до Нового года.
  - 3 стиля: **DeepTiz** (матовое тёмное стекло), **Apple Glass** (светлое матовое стекло), **Минимал**.
  - Перетаскивание с полупрозрачным «призраком», блокировка пересечений, отскок при столкновении, сдвиг с клавиатуры и сохранение раскладки.
  - Включение/выключение отдельных виджетов; живой предпросмотр в «Настройки → Внешний вид → Новая вкладка».
- **Выбор шрифта**: 17 шрифтов (Inter, Terraria, Minecraft, JetBrains Mono, Unbounded, Russo One, Play, Comfortaa, Caveat, Pacifico, Lobster, Oswald, Philosopher, Lora, Handjet, Press Start 2P, Pixelify Sans), выровнены по визуальному размеру и применяются к интерфейсу браузера, внутренним страницам, виджетам и сайтам.
- **Анимации и звуки печати**: 5 стилей анимации и 5 синтезированных звуков клавиш с регулируемой громкостью. Работают в адресной строке, поиске по странице, на новой вкладке, в заметке-виджете и в полях на любых сайтах (обход CSP через constructable stylesheets).
- **Заставка при запуске** с приветствием по времени суток (Доброе утро / день / вечер / ночи), анимированным пейзажем и настроением по местному времени.
- **Приветствие первого запуска**: 5 слайдов о возможностях, горячих клавишах и мыши, приватности и выборе языка (по умолчанию английский).

### Работа в браузере
- **Командная палитра** (`Ctrl+K` / `Ctrl+Shift+P`): поиск по открытым вкладкам, закладкам, истории, действиям браузера, адресам и запросам Google/Яндекс; управление с клавиатуры.
- **Split View**: две вкладки рядом с перетаскиваемым разделителем, плавным раскрытием и фокусом по клику; закрыть — `Alt+Ctrl+U`.
- **Вкладки**: папки вкладок, переименование, закрепление (Essentials), перетаскивание с «призраком», закрытие средней кнопкой, возврат закрытой вкладки, вертикальная боковая панель.
- **Панель закладок как в Firefox**: папки и вложенные папки, разделители `|`, вставка разделителя до/после любого элемента, переименование, перемещение в папку, перетаскивание; закладки открываются в новой вкладке.
- **Страница закладок** с поиском и быстрыми действиями; **страница истории** с поиском и группировкой; **страница загрузок** с поиском, цветными бейджами типов файлов, локальной проверкой, паузой/продолжением/отменой/удалением.
- **Панель загрузок в стиле Firefox**: открывается по кнопке загрузок на панели навигации; индикатор прогресса на самой кнопке; автооткрытие при старте скачивания; плавное появление и закрытие.
- **Подсказки в адресной строке** из истории и закладок через `QCompleter`.
- **Выбор поисковика** прямо в строке поиска новой вкладки (Google/Яндекс) с выпадающим меню; кнопка с лупой отправляет запрос. По умолчанию новая вкладка на английском, поисковик также меняется в «Настройки → Поиск».
- **Масштаб**: `Ctrl+=` / `Ctrl+-` / `Ctrl+0` и `Ctrl+колесо` с пилюлей процентов в стиле Firefox.
- **Шрифты, прокрутка и анимации**: плавная прокрутка на 60 fps (подача дельты каждые 8 мс, встроенный скролл-аниматор Chromium отключён), чувствительность колёсика 25–300%, плавные переходы по всему интерфейсу.
- **Инструменты**: скриншот страницы (`Ctrl+Shift+S`), сохранение в PDF, исходный код (`Ctrl+U`), DevTools (`F12` / `Ctrl+Shift+I`), командная палитра, экспорт/импорт закладок (Netscape HTML / JSON) и настроек (JSON).
- **Поведение при запуске**: новая вкладка, домашняя страница или восстановление сеанса; сеанс автоматически сохраняется каждые 20 секунд и при закрытии.

### Приватность и безопасность
- **Никакой телеметрии**: в Chromium отключены metrics, crash reporter, breakpad, domain reliability, component updater, field trials, background networking, client-side phishing detection, сетевые запросы времени и загрузка моделей Optimization Guide.
- Встроенный блокировщик рекламы и трекеров: hosts-список, EasyList/EasyPrivacy/PGL/hosts (необязательное обновление), сетевые правила Adblock Plus (`$third-party`, `$domain`, типы ресурсов, исключения), пользовательские фильтры.
- Режим «Только HTTPS», удаление tracking-параметров, обрезка Referer, DNT и Sec-GPC, блокировка аудита гиперссылок, переключатель DNS prefetch, DoH (Quad9/Cloudflare/Mullvad/свой), режимы прокси (HTTP/SOCKS5).
- Защита от отпечатков: детерминированный шум Canvas/Audio, нормализация WebGL/navigator, часовой пояс UTC, отключённый WebRTC.
- Строгие внутренние страницы: изолированная схема `deeptiz://`, строгий CSP и мост `QWebChannel`, проверяющий страницу и окно при каждом RPC-вызове.
- Локальный эвристический сканер загрузок (сигнатуры PE/ELF/Mach-O, двойные расширения, несоответствие MIME, макросы Office VBA, активный PDF, подозрительные скрипты, EICAR). Файлы никуда не отправляются.
- Приватные окна используют отдельный off-the-record профиль; опциональная очистка при выходе; переключатели блокировки рекламы/JS для каждого сайта.
- **Cookies только локально и дружелюбно к капче**: cookies не вшиваются в браузер и не передаются между пользователями; каждый профиль начинается чистым. Cookies сохраняются в профиле между перезапусками. Капча и challenge-фреймы (reCAPTCHA, Turnstile/Cloudflare, hCaptcha, Arkose, GeeTest, SmartCaptcha) определяются и пропускаются без подмен, а их cookies разрешаются — капча поисковиков проходит нормально.
- Одноклик **локальный** импорт собственных cookies Google/Яндекс из установленного Firefox (пути Windows и Linux); файлы не покидают компьютер. Исключение из блокировки сторонних cookies действует для доменов Google/YouTube, Яндекса и капча/challenge-провайдеров, чтобы работали вход и проверка капчи.

### Расширения
- Установка `.crx`/`.zip` и расширений по ссылке/ID Chrome Web Store; управление в меню-пазле как в Chrome, закрепление на панели, popup и настройки расширения.
- Страницы расширений загружаются с `deeptiz://<id-расширения>/...` с правильными MIME-типами, иконками, локализацией manifest `_locales` и `chrome.i18n.getMessage`.
- Фоновые service worker/страницы работают в отдельном runtime с обменом сообщениями `chrome.runtime`, обновлениями `chrome.storage`, будильниками, вкладками и другими API совместимости; `fetch` со страниц расширений идёт через нативный мост без CORS-ограничений.
- Прокси/VPN-расширения на PAC-скриптах `chrome.proxy.settings` работают через встроенный локальный прокси (DIRECT/HTTP/HTTPS upstream, TLS, Basic auth). Проверено на **Browsec VPN**: бесплатный гостевой режим меняет внешний IP; премиум-локации требуют входа в аккаунт Browsec.
- Пока не поддерживаются: native messaging, полноценный блокирующий `webRequest`/перезапись заголовков, динамический `declarativeNetRequest`, `chrome.identity`/OAuth, `chrome.cookies`, offscreen-документы, devtools/side panel и часть Chrome-специфичных внутренностей. Интерфейс расширений показывает неподдерживаемые возможности установленного расширения.

### Локализация
- **28 языков**: English (по умолчанию), Русский, Қазақша, Беларуская, Português, Deutsch, Українська, Español, Français, Italiano, Polski, Türkçe, 中文, 日本語, 한국어, العربية, हिन्दी, Bahasa Indonesia, Nederlands, Svenska, Čeština, Română, Eesti, Latviešu, Lietuvių, Tiếng Việt, فارسی, עברית.
- Названия языков всегда показываются на их родном языке. Выберите язык на последнем слайде приветствия или в **Настройки → Внешний вид → Язык браузера**. Применяется сразу к страницам, виджетам, меню и подсказкам.

## Установка

### Windows 10/11
Скачайте из [Releases](https://github.com/TIZZ13/DeepTiz-Browser/releases):
- **`DeepTiz-Browser-1.1.6-win64-setup.exe`** — установщик с ярлыками в меню «Пуск» и на рабочем столе, деинсталлятором и встроенным Qt WebEngine.
- **`DeepTiz-Browser-1.1.6-win64.zip`** — портативная сборка.

Требования: Windows 10/11 x64, GPU с WebGL, **2 ГБ ОЗУ**. Потребление памяти снижается автоматически: фоновые вкладки замораживаются и выгружаются с учётом свободной памяти, число процессов-рендереров ограничивается на слабых машинах, а переводы интерфейса загружаются только для активного языка.

### Linux
Перед командами открой терминал в папке, куда скачался файл (обычно `~/Downloads` или `~/Pobrane`), либо перетащи скачанный файл в терминал после набора команды. Выбери **один** формат:

- **Flatpak (рекомендуется для любого дистрибутива: Fedora, Arch, Debian, Ubuntu, openSUSE, Bazzite, SteamOS с Flatpak).**
  ```bash
  flatpak install --user ./DeepTiz-Browser-1.1.6-linux-x64.flatpak
  flatpak run io.github.tizz13.DeepTizBrowser
  ```
  В пакет встроен адрес runtime-репозитория Flathub; если Flatpak предложит установить runtime — подтверди (или заранее выполни `flatpak install --user flathub org.kde.Platform//6.8 io.qt.qtwebengine.BaseApp//6.8`). Обновления Flatpak приходят через `flatpak update` (встроенный апдейтер показывает подсказку и не трогает файлы Flatpak). Ошибка «Нет такого файла или каталога» означает, что `.flatpak` лежит в другой папке — сначала перейди в папку загрузок (`cd ~/Downloads` или `cd ~/Pobrane`).
- **AppImage (один файл, работает без FUSE/libfuse2; любой x64-дистрибутив с glibc 2.35+).**
  ```bash
  chmod +x DeepTiz-Browser-1.1.6-linux-x64.AppImage
  ./DeepTiz-Browser-1.1.6-linux-x64.AppImage
  ```
  Внутри AppImage собственный runtime, который распаковывает и запускает браузер без FUSE; если файловый менеджер открывает файл в текстовом редакторе вместо запуска — запусти командами из терминала выше.
- **`.deb` для Debian/Ubuntu (только там, где есть `apt`).**
  ```bash
  sudo apt install ./DeepTiz-Browser-1.1.6-linux-amd64.deb
  ```
  Устанавливает `/usr/bin/deeptiz-browser`, ярлык в меню приложений (desktop entry), иконки hicolor, метаданные AppStream и документацию. Зависимости: Qt 6 Widgets/WebEngine/WebChannel/Qml/Svg/Network/Concurrent/Sql. На Fedora/Arch/openSUSE используй Flatpak или AppImage — команды `apt` там нет.
- **`DeepTiz-Browser-1.1.6-linux-x64.tar.gz`** — портативный архив со структурой `usr/` (нужен системный Qt 6 WebEngine).

Ярлык создаётся в меню приложений; для установки только для текущего пользователя можно скопировать `assets/deeptiz-browser.desktop` в `~/.local/share/applications/`.

Требования: Linux x64, GPU с WebGL, **2 ГБ ОЗУ**.

## Сборка из исходников

Требования:
- CMake ≥ 3.21, Ninja, компилятор с C++20
- Qt 6.8+ с компонентами **Widgets, WebEngineWidgets, WebEngineCore, WebChannel, Qml, Svg, Network, Concurrent, Sql**
- Только Linux: `KF6WindowSystem` опционален (размытие/контраст KDE); без него приложение всё равно собирается и работает.
- Windows: Visual Studio 2022 x64 с Qt 6 MSVC 2022 x64 и модулем `qtwebengine`.

### Linux
```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DDEEPTIZ_BUILD_TESTS=ON
cmake --build build -j$(nproc)
ctest --test-dir build --output-on-failure
./build/deeptiz-browser
```
Упаковка:
```bash
BUILD_DIR=build DIST_DIR=dist ./packaging/linux/package.sh
# dist/DeepTiz-Browser-1.1.6-linux-x64.tar.gz
# dist/DeepTiz-Browser-1.1.6-linux-amd64.deb

# AppImage (linuxdeploy/appimagetool скачаются в build/appimage-tools при первом запуске)
BUILD_DIR=build DIST_DIR=dist ./packaging/linux/appimage.sh
# dist/DeepTiz-Browser-1.1.6-linux-x64.AppImage

# Flatpak-пакет (нужны flatpak-builder и org.kde.Platform/org.kde.Sdk/io.qt.qtwebengine.BaseApp 6.8)
flatpak-builder --user --force-clean --disable-rofiles-fuse --default-branch=stable \
  --repo=flatpak-repo build-flatpak packaging/flatpak/io.github.tizz13.DeepTizBrowser.yml
flatpak build-bundle --runtime-repo=https://dl.flathub.org/repo/flathub.flatpakrepo \
  flatpak-repo dist/DeepTiz-Browser-1.1.6-linux-x64.flatpak \
  io.github.tizz13.DeepTizBrowser stable
```

### Windows
```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 `
  -DCMAKE_PREFIX_PATH="C:\Qt\6.8.3\msvc2022_64" -DDEEPTIZ_BUILD_TESTS=ON
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
pwsh packaging/windows/package.ps1 -BuildDir build -Configuration Release
```
Скрипт запускает `windeployqt` и создаёт `dist/DeepTiz-Browser-1.1.6-win64.zip`. Скрипт Inno Setup `packaging/windows/deeptiz.iss` собирает установщик `.exe` с ярлыками в меню «Пуск» и на рабочем столе.

### Непрерывная интеграция и релизы
- `.github/workflows/ci.yml`: собирает и тестирует Linux и Windows на каждый push/PR, загружает пакеты.
- `.github/workflows/release.yml`: запускается по тегам `v*`, собирает Linux `.deb`/`.tar.gz`/`.AppImage`/`.flatpak` и Windows `.zip`/`setup.exe`, затем публикует GitHub Release с `SHA256SUMS`.

## Горячие клавиши

| Действие | Клавиши |
| --- | --- |
| Новая вкладка / окно / приватное окно | `Ctrl+T` / `Ctrl+N` / `Ctrl+Shift+N` |
| Закрыть вкладку / вернуть закрытую | `Ctrl+W` / `Ctrl+Shift+T` |
| Следующая / предыдущая вкладка | `Ctrl+Tab` / `Ctrl+Shift+Tab` |
| Выбрать вкладку 1–9 | `Ctrl+1…9` |
| Адресная строка | `Ctrl+L` или `F6` |
| Командная палитра | `Ctrl+K` или `Ctrl+Shift+P` |
| Найти на странице | `Ctrl+F` |
| Добавить страницу в закладки | `Ctrl+D` |
| История / Закладки / Загрузки | `Ctrl+H` / `Ctrl+Shift+O` / `Ctrl+J` |
| Настройки | `Ctrl+,` |
| Панель закладок | `Ctrl+Shift+B` |
| Закрыть Split View | `Alt+Ctrl+U` |
| Скриншот / PDF / Исходный код / DevTools | `Ctrl+Shift+S` / палитра / `Ctrl+U` / `F12` |
| Увеличить / уменьшить / сбросить масштаб | `Ctrl+=` / `Ctrl+-` / `Ctrl+0` |
| Масштаб мышью | `Ctrl + колесо` |
| Назад / Вперёд | `Alt+←` / `Alt+→` |
| Полный экран | `F11` |
| Выход | `Ctrl+Q` |

## Структура проекта

```
assets/            логотипы, иконки, Windows .rc/.ico, desktop entry, метаданные AppStream
docs/              архитектура и медиа для README (скриншоты, GIF)
packaging/         упаковка для Linux (.deb/tar.gz/AppImage/Flatpak) и Windows (windeployqt/Inno Setup)
resources/
  pages/           внутренние страницы deeptiz:// (newtab, settings, history, bookmarks, downloads, welcome, error)
  scripts/         typingfx.js, livewall.js, widgets.js, fontfx.js, i18n/<lang>.js, stealth/antifp
  i18n/            словари по языкам (meta.json + <lang>.json), генерируются tools/build_i18n.py
  fonts/           17 встроенных шрифтов (TTF + WOFF2) и уведомления OFL
  icons/ wallpapers/ sites/ images/
src/               исходники C++20 (окно, вкладки, мост, i18n, хранилища, темы, настройки, инструменты)
tests/             модульные тесты ядра (запуск через ctest)
tools/             вспомогательные скрипты (build_i18n.py пересобирает локализацию)
.github/           CI, релизный workflow, шаблоны issue/PR
```

Подробнее: [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).

## Документация
- [Архитектура](docs/ARCHITECTURE.md)
- [Участие в разработке](CONTRIBUTING.md)
- [Политика приватности](PRIVACY.md)
- [Политика безопасности](SECURITY.md)
- [История изменений](CHANGELOG.md)
- [Сторонние компоненты](THIRD_PARTY_NOTICES.md)
- [Поддержка](SUPPORT.md)

## Где хранятся данные
- **Linux**: `~/.config/deeptiz-browser/` (настройки, закладки, история, favicons, фильтры) и `~/.local/share/deeptiz-browser/` (профиль, кэш).
- **Windows**: `%APPDATA%\DeepTiz Browser\` и `%LOCALAPPDATA%\DeepTiz Browser\`.
- **Flatpak**: `~/.var/app/io.github.tizz13.DeepTizBrowser/` (`config/deeptiz-browser/` и `data/deeptiz-browser/`).

## Расширения, обновления и безопасность

- **Расширения.** В **Настройки → Расширения** можно установить `.crx`/`.zip` или вставить ссылку/ID из Chrome Web Store. Поддерживаются popup, страницы настроек, иконки, локализация manifest, content-скрипты/CSS, фоновые страницы, обмен сообщениями, storage, нативный fetch-мост и PAC-маршрутизация `chrome.proxy`. Проверенное поведение VPN и текущие ограничения API — в разделе «Расширения» выше.
- **Автообновления.** Фоновые проверки обновлений используют GitHub Releases и отключаются в **Настройки → О браузере**. Загрузки проверяются по SHA-256 из `SHA256SUMS` релиза; установщики Windows дополнительно проверяются по Authenticode. Поддерживаются установщик Windows, системный `.deb`, портативный `.tar.gz` и AppImage; сборки Flatpak обновляются через `flatpak update`. Пайплайн релиза создаёт контрольные суммы и, при настроенных секретах, GPG-подписи для Linux и Authenticode-подписи для Windows — см. [docs/CODE_SIGNING.md](docs/CODE_SIGNING.md).
- **Обновления безопасности Chromium/Qt.** `.github/qt-version` фиксирует сборку Qt 6.8 LTS WebEngine/Chromium. Еженедельный workflow (`.github/workflows/upstream-security.yml`) проверяет новые патчи Qt 6.8 и открывает PR после прохождения CI на Linux и Windows — см. [docs/UPSTREAM_UPDATES.md](docs/UPSTREAM_UPDATES.md).
- **Farble-защита от отпечатков.** Canvas, WebGL и AudioContext получают детерминированный микро-шум на сессию и сайт вместо блокировки — сайты продолжают работать, а отпечатки нельзя связать между сайтами и сессиями. Challenge/капча-фреймы пропускаются, чтобы ручная проверка работала.

## Известные ограничения
- Условия распространения встроенных сторонних шрифтов (например, Terraria/Minecraft) стоит проверить перед широкой публикацией; см. `THIRD_PARTY_NOTICES.md`.
- DRM-защищённые стримы (Widevine) не поставляются вместе с Qt WebEngine.
- Совместимость с расширениями Chrome широкая, но не полная: не реализованы native messaging, полноценные блокирующие движки `webRequest`/`declarativeNetRequest`, OAuth `chrome.identity`, `chrome.cookies`, offscreen-документы, devtools и часть Chrome-специфичных API. Расширения, сильно зависящие от них, могут работать частично или не работать.
- Синхронизация между устройствами, режим чтения и встроенный менеджер паролей пока не реализованы.
- Flatpak-сборки обновляются через `flatpak update`, а не встроенным апдейтером. AppImage и портативные сборки находят в последнем релизе GitHub подходящий тип файла.
- Провайдеры капчи могут менять свои проверки: если сайт не принимает капчу, попробуй приватное окно или очисти cookies поисковика.
- Переводы помимо основных терминов на английском/русском/немецком выиграют от вычитки носителями языка — PR приветствуются!

## Участие в проекте
Issues и pull request приветствуются. Сначала прочитайте [CONTRIBUTING.md](CONTRIBUTING.md) и [Кодекс поведения](CODE_OF_CONDUCT.md). По вопросам безопасности следуйте [SECURITY.md](SECURITY.md), а не открывайте публичный issue.

## Лицензия
DeepTiz Browser — свободное ПО под лицензией **GNU General Public License v3.0 или позднее** — см. [LICENSE](LICENSE). Сторонние компоненты сохраняют собственные лицензии; см. [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

<p align="center"><sub>Создано на Qt 6 WebEngine и C++20 с заботой о спокойном софте · © 2026 TIZZ13</sub></p>
