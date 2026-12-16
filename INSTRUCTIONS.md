# First Person Lying Position — инструкции для разработчика

Текущая версия проекта: **0.5.1**. Версия F4SE берётся из `project(... VERSION ...)` в `CMakeLists.txt`; при выпуске версии синхронизируйте её также в `vcpkg.json` и документации. F4SE получает версию DLL из CMake-сгенерированного `Version.h`.

## Требования

- Windows x64, VS Code и расширение CMake Tools.
- Visual Studio 2026 (18) с workload **Desktop development with C++**.
- CMake 4.2+, Git и vcpkg (`VCPKG_ROOT`).
- Creation Kit для Fallout 4 — только для сборки Papyrus и ESP.
- В игре: F4SE, MCM и CommonLibF4RD Runtime Database.

Дополнительные расширения VS Code не нужны для C++ сборки. Установленные C/C++ расширения, C/C++ Dev Tools, C/C++ Extension Pack, C/C++ Themes и CMake Tools подходят.

## Сборка DLL в VS Code

1. Откройте корень проекта в VS Code и убедитесь, что подмодуль CommonLibF4RD инициализирован:

   ```powershell
   git submodule update --init --recursive
   ```

2. Установите `VCPKG_ROOT` для терминала, заменив путь на фактическую папку vcpkg:

   ```powershell
   $env:VCPKG_ROOT = "C:\Program Files\Microsoft Visual Studio\18\Community\VC\vcpkg"
   ```

   Чтобы сохранить переменную для новых терминалов Windows:

   ```powershell
   [Environment]::SetEnvironmentVariable("VCPKG_ROOT", "C:\Program Files\Microsoft Visual Studio\18\Community\VC\vcpkg", "User")
   ```

   После сохранения переменной перезапустите VS Code.

3. В палитре команд выберите **CMake: Select Configure Preset** → **Visual Studio 2026 x64 with vcpkg**.
4. Выполните **CMake: Configure**. При первой конфигурации vcpkg загрузит зависимости.
5. Выберите build preset **vs2026-release**, затем выполните **CMake: Build**.

Preset собирает в `build\vs2026`; этот каталог отделён от старого `build\vs2022`.

## Подготовка Papyrus

Исходник native-глобальной функции находится в `PapyrusSource\FirstPersonLyingPosition.psc`. Он нужен компилятору Papyrus, чтобы создать `FirstPersonLyingPosition.pex`; реализация функции зарегистрирована в DLL, поэтому скрипту не нужен прикреплённый к объекту экземпляр.

1. Установите Creation Kit для Fallout 4 и его Papyrus compiler.
2. Запускайте компилятор из корня проекта в режиме каталога с `-all`. Не передавайте путь к `.psc` отдельным аргументом: Papyrus Compiler может принять каталоги пути за имя скрипта и выдать `filename does not match script name`.
3. Используйте `Institute_Papyrus_Flags.flg` и vanilla imports из `<Fallout 4>\Data\Scripts\Source\Base` и `User`.
4. Скомпилируйте исходник в отдельную папку сборки и скопируйте полученный `.pex` в `<Fallout 4>\Data\Scripts\`.

Пример запуска из PowerShell (укажите фактические пути; команда рассчитана на запуск из корня проекта):

```powershell
$game = "F:\SteamLibrary\steamapps\common\Fallout 4"
$compiler = "$game\Papyrus Compiler\PapyrusCompiler.exe"
$sourceRoot = (Resolve-Path ".\PapyrusSource").Path
$output = Join-Path (Get-Location).Path "build\papyrus"
$flags = "$game\Data\Scripts\Source\Base\Institute_Papyrus_Flags.flg"
$imports = @(
  "$game\Data\Scripts\Source\User",
  "$game\Data\Scripts\Source\Base",
  $sourceRoot
) -join ';'
New-Item -ItemType Directory -Force -Path $output | Out-Null
$pex = Join-Path $output "FirstPersonLyingPosition.pex"
if (Test-Path $pex) { Remove-Item -LiteralPath $pex -Force }

& $compiler $sourceRoot -all "-f=$flags" "-i=$imports" "-o=$output"
if ($LASTEXITCODE -ne 0) { throw "Papyrus compilation failed." }

if (-not (Test-Path $pex)) { throw "Compiler did not create $pex." }
Copy-Item $pex "$game\Data\Scripts\FirstPersonLyingPosition.pex" -Force
```

## Создание ESP-маркера

ESP нужен MCM как признак установленного мода; игровая логика и назначение горячей клавиши находятся в DLL и MCM. Не добавляйте ESP-зависимости в C++ код.

1. В Creation Kit загрузите `Fallout4.esm` и создайте новый активный плагин.
2. Создайте одну `Global`-форму с уникальным EditorID, например `FLP_MCMMarker`, типом `Short` и значением `0`. Форма-маркер не используется скриптами.
3. Сохраните плагин строго как `FirstPersonLyingPosition.esp`, без дополнительных мастеров, затем включите его в менеджере модов.
4. Убедитесь, что имя совпадает с `pluginRequirements` в `Data\MCM\Config\FirstPersonLyingPosition\config.json`.

Для этого ESP не нужно создавать или прикреплять Papyrus-скрипт.

## Установка и проверка

Скопируйте в папку игры:

```text
Data\
  F4SE\Plugins\FirstPersonLyingPosition.dll
  F4SE\Plugins\f4rd-runtime.bin
  MCM\Config\FirstPersonLyingPosition\config.json
  MCM\Config\FirstPersonLyingPosition\keybinds.json
  Scripts\FirstPersonLyingPosition.pex
  FirstPersonLyingPosition.esp
```

`f4rd-runtime.bin` распространяется отдельно: установите его из Runtime Database для [CommonLibF4RD на Nexus Mods](https://www.nexusmods.com/fallout4/mods/108394). Запустите игру через F4SE, активируйте ESP, откройте MCM и назначьте клавишу. Проверка: переключение доступно только от первого лица; положение понижает камеру и скорость, повышает стабильность оружия, восстанавливает прежнее положение при повторном нажатии и выключается при переходе к виду от третьего лица.

По умолчанию назначается клавиша Z. При первом запуске DLL добавляет её в `Data\MCM\Settings\Keybinds.json`, только если для этого мода ещё нет назначения; существующие пользовательские назначения и бинды других модов сохраняются. После этого клавишу можно менять штатно через MCM.

Режим не меняет стойку игрока. При включении из стоячего положения камера смещается вниз на двойную величину стандартного перепада до положения сидя; при включении из сидячего — на один такой перепад. Это приводит к одинаковой конечной высоте при ванильном перепаде 42 игровых единицы. Камера смещается через `FirstPersonState::GetTranslation`. Руки и оружие двигаются отдельным узлом над `Chest` (или `SPINE2`, если `Chest` отсутствует); вектор сдвига рассчитывается по направлению «вниз» текущего узла камеры и переводится в локальные координаты родителя. Благодаря этому положение рига следует за камерой при изменении направления взгляда. Корень `PlayerCharacter::firstPerson3D` не перемещается. Изменение стойки через ванильное красться автоматически деактивирует режим лёжа. Числовое значение FOV не меняется.

Сборка не копирует файлы в игру и не требует задавать путь к установленной игре.
