# MOEX Monitor

Консольное приложение на C++17 для мониторинга котировок акций Московской
биржи, поиска связанных новостей в RSS/Atom и отправки уведомлений при
существенном изменении цены.

## Возможности

- получение `LAST` и `LASTTOPREVPRICE` через MOEX ISS;
- автоматическая загрузка всех акций рынка MOEX с пагинацией;
- повтор сетевых запросов с экспоненциальной задержкой;
- раздельные потоки котировок, новостей и уведомлений;
- фильтрация RSS/Atom по тикеру и ключевым словам;
- сохранение последних цен в JSON между запусками;
- уведомления Windows и консольный fallback;
- журналирование в файл и корректная остановка по `Ctrl+C`.

## Простой запуск

Дважды щелкните `run.cmd` в Проводнике или выполните в терминале:

```powershell
.\run.cmd
```

Скрипт сам найдет CMake, Ninja и MSVC из установленной Visual Studio,
подготовит локальную копию vcpkg в каталоге `build`, установит зависимости,
соберет программу и запустит ее. При первом запуске это может занять несколько
минут.

Для остановки нажмите `Ctrl+C`. Повторный запуск будет значительно быстрее,
поскольку готовые зависимости и объектные файлы сохраняются в `build`.

Дополнительные команды:

```powershell
# Только собрать, без запуска
.\run.ps1 -BuildOnly

# Полностью пересобрать и запустить
.\run.ps1 -Clean
```

## Требования

- Windows 10/11;
- Visual Studio 2022 или новее с компонентом **Desktop development with C++**;
- Git for Windows.

Отдельно устанавливать CMake и vcpkg не требуется. Зависимости (`curl`,
`nlohmann-json`, `pugixml`) перечислены в `vcpkg.json`.

## Сборка через CMake Presets

В PowerShell задайте путь к установленному vcpkg:

```powershell
$env:VCPKG_ROOT = "C:\src\vcpkg"
cmake --preset windows-vcpkg
cmake --build --preset release
```

Исполняемый файл будет создан в `build\Release\moex-monitor.exe`.

## Сборка без Presets

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 `
  -DCMAKE_TOOLCHAIN_FILE="$env:VCPKG_ROOT\scripts\buildsystems\vcpkg.cmake"
cmake --build build --config Release
```

Открыть проект в Visual Studio можно через **File > Open > Folder** и выбрать
корень репозитория. Visual Studio прочитает `CMakeLists.txt`.

## Ручной запуск

Запускайте программу из каталога, где лежит `config.json`:

```powershell
.\build\Release\moex-monitor.exe
```

Можно передать другой файл конфигурации:

```powershell
.\build\Release\moex-monitor.exe .\config.production.json
```

При первом успешном опросе программа только сохраняет базовые цены.
Уведомления начинаются со следующего изменения. Для остановки нажмите
`Ctrl+C`.

## Конфигурация

```json
{
  "monitor_all_market": true,
  "tickers": [],
  "alert_threshold_percent": 1.0,
  "poll_interval_seconds": 60,
  "news_poll_interval_seconds": 300,
  "news_sources": [
    "https://rssexport.rbc.ru/rbcnews/news/30/full.rss",
    "https://www.interfax.ru/rss.asp"
  ],
  "keywords": {
    "SBER": ["Сбербанк", "Сбер", "Sberbank"]
  },
  "state_file": "prices.json",
  "log_file": "log.txt",
  "retry": {
    "max_attempts": 3,
    "initial_backoff_ms": 500
  }
}
```

- `monitor_all_market`: `true` включает автоматический мониторинг всего рынка
  акций MOEX. Список обновляется самим MOEX ISS при каждом цикле.
- `tickers`: ручной список тикеров. Используется только при
  `monitor_all_market: false`.
- `alert_threshold_percent`: абсолютный порог изменения относительно цены
  предыдущего успешного опроса.
- `poll_interval_seconds`: интервал обновления котировок.
- `news_poll_interval_seconds`: интервал обновления всех новостных лент.
- `news_sources`: RSS 2.0 или Atom URL.
- `keywords`: дополнительные варианты названия компании для каждого тикера.
- `state_file`: JSON-файл последних цен.
- `log_file`: текстовый журнал.
- `retry`: число сетевых попыток и начальная задержка в миллисекундах.

При режиме всего рынка в мониторинг попадают все инструменты раздела акций,
для которых MOEX возвращает `LAST` или расчетную рыночную цену. Тикеры,
приостановленные или не имеющие доступной цены, пропускаются до следующего
цикла.

## Структура

```text
include/             Заголовочные файлы и модели
src/                 Реализация модулей и main.cpp
CMakeLists.txt       Цели сборки
CMakePresets.json    Пресет Visual Studio + vcpkg
vcpkg.json           Manifest зависимостей
config.json          Пример конфигурации
```

Windows-реализация использует `Windows.UI.Notifications` из Windows Runtime.
Если toast недоступен для текущего пользовательского сеанса, событие остается
полностью выведенным в консоль и фиксируется в журнале.
