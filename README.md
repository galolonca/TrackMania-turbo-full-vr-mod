# Native OpenXR 6DoF VR Mod for Trackmania Turbo

[English](#english) | [Русский](#русский)

---

## English

Full native C++ **OpenXR 6DoF VR mod** for **Trackmania Turbo** (`Canyon`, `Valley`, `Lagoon`, and `Stadium`).  
Trackmania Turbo's built-in VR mode is severely restricted and inconvenient — this standalone 32-bit `d3d11.dll` proxy automatically suppresses it and unlocks the **entire game** in full 6DoF VR: all 200 Campaign tracks, Online, Double Driver, Trackbuilder, and Replays.  
No external injectors and no game file patching required. When no VR headset is connected, the game runs normally in flat desktop mode.

### Features

- **Full Game Unlocked & Native VR Suppressed:** Automatically disables Trackmania Turbo's limited built-in VR checks (`NativeVrDetect`, Oculus, OpenVR) so the whole game runs cleanly under OpenXR.
- **Simultaneous Dual-Eye & AER Stereo via OpenXR (x86):** Native same-frame L+R rendering (**Dual-Eye**) with live runtime toggle to **Alternate Eye Rendering (AER)** across Virtual Desktop (VDXR), SteamVR, and Oculus/Meta OpenXR, plus optional **OpenXR Depth Submission (`SSW`/`ASW`)** (`[EXP]`).
- **Native VR Resolution, Upscaling & Performance:** Renders at the headset's native VR resolution with live scaling, optional **AMD FSR 1.0**, **NVIDIA NIS**, **AMD CAS** sharpening, **Hidden FOV Edge Crop** (`[EXP]`), stabilized Desktop Mirror (`Stabilized` / `Single Eye` / `Raw` / `Off` + zoom), and floating **Perf Monitor (`FPS` / `CPU` / `GPU` ms)**.
- **Automatic Per-Mode Profiles (`Canyon`, `Valley`, `Lagoon`, `Stadium`):** Detects each Trackmania Turbo environment (plus custom car models) and saves individually to `Documents\TrackmaniaTurbo\tmturbo_vr.ini`:
  - Camera preset, `horizonLock`, and `X/Y/Z` seat offsets for all 5 presets
  - Standard 2D game HUD quad placement (`distance`, `width`, `height`, `head-locked`) & hide toggle
  - All 7 modular 3D Race HUD panels (poses, sizes, and visibility toggles)
  - Virtual Air Steering Wheel position, tilt, and radius
  - Virtual 3D Rearview Mirror toggle, pose, and rear camera offset
  - One-click **Export / Import (`cars_profiles.ini`)**
- **Virtual Air Steering Wheel & Persistent XInput Controller Bridge:** Interactive 3D cockpit wheel with animated **3D VR Hands** (tunable `Pitch` / `Yaw` / `Roll`), 1- or 2-hand Grip steering, automatic rotation matching front wheels when released, sticky grip, 8-LED RPM/Shift/Turbo bar, Grab-to-Place positioning, **4-channel FFB / Driving Haptics** (`Surface`, `Drift`, `Impacts`, `Shifts/Turbo`), and a persistent virtual XInput pad with `WM_DEVICECHANGE` auto-wakeup and controller pose grace period so controllers stay responsive.
- **Modular 7-Panel Race HUD & Waypoint Compass:** **Speed / RPM / Gear / Turbo / FPS**, **Timer / Laps / Respawns**, **Checkpoints / Split**, **Rank / Medals**, **4-Wheel Grip / Slip / Surface**, **3D Next-CP / Finish Compass** (reading Trackmania Turbo's native `Landmarks`), and **Pop-up Split Delta Bar** — each repositionable by hand in VR (Grab-to-Place), with auto-restoring suppression of the game's standard 2D HUD.
- **In-Game VR Settings UI (`F5` / `Hold A`):** Bilingual (`EN` / `RU`) dashboard featuring **Quick Start** 1-click presets (`Comfort`, `Balanced`, `Max FPS`), **Simple / All** complexity toggle, mouse-wheel & VR right-stick scrolling, live hover tooltips, full keyboard/controller rebinding, and a **Compact (60%/80% TKL)** keybind preset.
- **Lighting, Shadows & Cockpit Fixes:** Closed-cockpit **Anti-Blowout Auto-Exposure**, **Distant Car Shadows** (extends native PSSM shadow distance), Windshield Glass hiding in Cockpit/Hood views, and Stunt Car visibility fix.
- **Comfort & Immersion (`[EXP]`):** Comfort Vignette, Smooth Transition Fade, stereo-safe G-Force head inertia, Look-to-Apex, Haptic Race Cues, **Virtual 3D Rearview Mirror** (movable quad + tunable rear camera `X/Y/Z/Pitch`), and **Replay Tabletop Diorama**.
- **VR Trackbuilder / Map Editor:** 6DoF camera orbit/pan/zoom/pinch navigation, direct VR hand placement rays, switchable `Wrist` / `Desk` / `Full` UI panels, controller hints card, and seamless Editor ↔ Test Drive transitions.

### Installation & Uninstall

1. Download `d3d11.dll` from [Releases](https://github.com/galolonca/TrackMania-full-vr-mod/releases).
2. Copy `d3d11.dll` into your Trackmania Turbo directory next to `TrackmaniaTurbo.exe` (typically `Steam\steamapps\common\Trackmania Turbo\`).
3. Start your 32-bit OpenXR runtime (Virtual Desktop / SteamVR / Meta Link) and launch Trackmania Turbo normally.

Configuration and logs are stored in:
- `Documents\TrackmaniaTurbo\tmturbo_vr.ini`
- `Documents\TrackmaniaTurbo\vr_mod.log`

**Uninstall:** Simply delete `d3d11.dll` from the game directory.

### Controls

All keyboard bindings and VR controller shortcuts can be customized inside the in-game **VR Settings (`F5` / `Hold A`)** menu, including a **Compact (60%/80%)** preset (`Alt + Arrows / W / S / R`) for keyboards without a Numpad.

#### Keyboard (Default)

| Key | Action |
| :--- | :--- |
| `F5` | Open / close in-game VR Settings menu |
| `F6` | Cycle VR resolution (`1.0x` → `1.25x` → `0.85x` → Desktop) |
| `F7` | Toggle Cockpit ↔ Game Cam Default |
| `F8` | Recenter VR pose, menu, and HUD |
| `F9` | Toggle `Auto (6DoF + UI)` ↔ `Quad (Cinema)` mode |
| `F10` | Cycle camera presets (`LHD` → `RHD` → `Center` → `Hood` → `Default`) |
| `F11` | Cycle horizon lock (`0%` / `35%` / `70%` / `100%`) |
| `F12` | Toggle 2D Race HUD anchor (`Cockpit-Fixed` ↔ `Head-Locked`) |
| `Numpad 4 / 6` | Shift camera left / right |
| `Numpad 8 / 2` | Shift camera up / down |
| `Numpad + / -` | Shift camera forward / backward |
| `Numpad 5` | Reset camera offset for current preset |

#### VR Controllers (Default)

| Context & Input | Action |
| :--- | :--- |
| **Anytime:** `Hold A` (`0.35s`, `Tap = A`) | Open / close VR Settings menu (customizable in **Controllers**) |
| **Menu / Settings:** Laser + `R-Stick` / Mouse Wheel | Point & click UI, scroll long settings pages |
| **Racing:** Left Stick or `Grip` Air Wheel | Steer (Thumbstick or 1/2-hand 3D cockpit wheel with 3D hands) |
| **Racing:** `R-Trig` / `L-Trig` & `R-Stick` | Accelerate / Brake & D-Pad |
| **Racing:** `L3` / `Y` / `R3` | Recenter / `Cockpit` ↔ `Default Cam` / Cycle preset (customizable) |
| **Trackbuilder / Editor:** `L/R-Stick`, `1 Grip`, `2 Grips` | Move / Orbit, Drag World, Pinch Zoom (`R3` cycles UI mode) |
| **Trackbuilder / Editor:** `R-Trig` / `L-Trig`, `A/B`, `X/Y` | Place / Delete, Rotate / Test Drive, Undo / Redo |

### Requirements & Compatibility

- Tested on Steam **Trackmania Turbo (`x86`, Version `70987`)** + Virtual Desktop (OpenXR).
- Requires an active 32-bit OpenXR runtime.

### Building from Source

- **Requirements:** Windows, Visual Studio 2022 (Desktop development with C++, `vcvars32.bat`, `ml`, Windows SDK).
- Run `build.bat` from the repository root; the compiled x86 proxy is written to `bin\d3d11.dll`.

### Developers & License

- **Developers:** [galolonca](https://github.com/galolonca) & **Antigravity** (Google DeepMind)
- Based on [Native-OpenXR-TM2-SM-Storm-for-ManiaPlanet](https://github.com/galolonca/Native-OpenXR-TM2-SM-Storm-for-ManiaPlanet).
- Released under the [MIT License](LICENSE).
- Uses [MinHook](https://github.com/TsudaKageyu/minhook) (BSD-2-Clause) and Khronos [OpenXR SDK headers](https://github.com/KhronosGroup/OpenXR-SDK) (Apache-2.0).
- Embedded 3D controller geometry (`src/vr_controller_mesh_data.h`) is derived from Unity XR Interaction Toolkit Starter Assets (`UniversalController.fbx`), and embedded 3D hand geometry (`src/vr_hand_mesh_data.h`) is derived from Unity OpenXR Integration SDK (`Hand_L.fbx`), under the Unity Companion License.

---

## Русский

Полноценный нативный C++ **OpenXR 6DoF VR-мод** для **Trackmania Turbo** (`Canyon`, `Valley`, `Lagoon` и `Stadium`).  
Встроенный в Trackmania Turbo VR-режим сильно ограничен и неудобен — этот автономный 32-битный прокси `d3d11.dll` автоматически отключает его и открывает **всю игру целиком** в полном 6DoF VR: все 200 трасс кампании, онлайн, Double Driver, редактор трасс и повторы.  
Без сторонних инъекторов и без патчинга файлов игры. Если VR-шлем не подключён, игра запускается в обычном плоском режиме.

### Основные возможности

- **Вся игра в VR и отключение штатного ограниченного VR:** автоматически подавляет встроенные проверки VR в Trackmania Turbo (`NativeVrDetect`, Oculus, OpenVR), чтобы игра работала напрямую через OpenXR.
- **Стерео-рендер Dual-Eye и AER через OpenXR (x86):** синхронный рендер обоих глаз в одном кадре (**Dual-Eye**) с переключением на лету в поочерёдный режим (**AER**) в Virtual Desktop (VDXR), SteamVR и Oculus/Meta OpenXR, плюс опциональная отправка буфера глубины **OpenXR Depth (`SSW`/`ASW`)** (`[EXP]`).
- **Нативное VR-разрешение, апскейлеры и производительность:** рендер в разрешении шлема со сменой масштаба на лету, `[EXP]` **AMD FSR 1.0**, **NVIDIA NIS**, резкость **AMD CAS** и **обрезка невидимых краёв FOV**, стабилизированное зеркало на монитор (`Стабильный` / `Один глаз` / `Сырой` / `Выкл` + зум) и плавающий **монитор FPS / CPU / GPU мс**.
- **Автоматические профили для каждого режима (`Canyon`, `Valley`, `Lagoon`, `Stadium`):** автоматически определяет окружение (и кастомные модели машин) и сохраняет отдельно в `Documents\TrackmaniaTurbo\tmturbo_vr.ini`:
  - Пресет камеры, `horizonLock` и смещения сиденья `X/Y/Z` для всех 5 пресетов
  - Позицию и размеры стандартного 2D HUD игры (`distance`, `width`, `height`, `head-locked`) и переключатель скрытия
  - Все 7 модульных 3D-панелей гоночного HUD (позиции, размеры и включение/выключение каждой панели)
  - Позицию, наклон и радиус виртуального воздушного руля
  - Переключатель, позицию и настройку камеры 3D-зеркала заднего вида
  - **Экспорт / Импорт (`cars_profiles.ini`)** в один клик
- **Виртуальный воздушный руль и постоянный XInput-мост контроллеров:** интерактивный 3D-руль в салоне с анимированными **3D-руками** (настройка углов `Накл/Пов/Крен`), хват одной/двумя руками, автоповорот за передними колёсами, прилипающий хват, 8-LED полоска RPM/Turbo, ручное размещение (Grab-to-Place), **4-канальная виброотдача / FFB** (`Грунт`, `Занос`, `Удары`, `Передачи/Turbo`) и стабильный виртуальный XInput-геймпад с пробуждением через `WM_DEVICECHANGE` и защитой от кратковременного пропадания трекинга.
- **Модульный гоночный HUD (7 панелей) и 3D-компас:** **Скорость/RPM**, **Таймер/Круги**, **Чекпоинты/Сплит**, **Позиция/Медали**, **4 колеса/грунт**, **3D-компас до чекпоинта/финиша** (читает нативные `Landmarks` Trackmania Turbo) и **Всплывающий сплит** — любую панель можно переставлять рукой в VR, плюс скрытие стандартного 2D HUD с авто-возвратом.
- **Внутриигровое меню настроек VR (`F5` / `Удерж. A`):** двуязычный (`RU` / `EN`) интерфейс с пресетами **Быстрый старт** (`Комфорт`, `Баланс`, `Макс. FPS`), режимом **Базовый / Все опции**, прокруткой правым стиком/колёсиком мыши, подсказками при наведении, полным переназначением клавиш и пресетом **Компакт (60%/80% TKL)**.
- **Фиксы освещения, теней и кокпита:** **Анти-пересвет салона**, **Тени дальних машин** (расширение каскадов PSSM), скрытие стёкол в салоне/с капота и фикс скрытия машины при трюках.
- **Комфорт и погружение (`[EXP]`):** виньетка комфорта, плавное затемнение при переходах, инерция головы (G-Force), взгляд в апекс, вибросигналы старта/сплитов, **3D-зеркало заднего вида** (настраиваемое `X/Y/Z/Наклон`) и **Стол-диорама в повторах**.
- **VR-адаптация редактора трасс:** 6DoF-обзор, перемещение и зум руками, прямое наведение лучом, режимы панели UI (`На руке` / `Стол` / `Полный`), карточка подсказок и плавные переходы Редактор ↔ Тест-драйв.

### Установка и удаление

1. Скачать `d3d11.dll` из [Releases](https://github.com/galolonca/TrackMania-full-vr-mod/releases).
2. Скопировать `d3d11.dll` в папку с `TrackmaniaTurbo.exe` (обычно `Steam\steamapps\common\Trackmania Turbo\`).
3. Запустить 32-битный OpenXR-рантайм (Virtual Desktop / SteamVR / Meta Link) и игру обычным способом.

Конфиг и логи сохраняются в:
- `Documents\TrackmaniaTurbo\tmturbo_vr.ini`
- `Documents\TrackmaniaTurbo\vr_mod.log`

**Удаление:** просто удалить `d3d11.dll` из папки с игрой.

### Управление

Все клавиши и кнопки VR-контроллеров переназначаются прямо в меню **Настроек VR (`F5` / `Удерж. A`)**, включая пресет **Компакт (60%/80%)** (`Alt + Стрелки / W / S / R`) для клавиатур без Numpad.

#### Клавиатура (по умолчанию)

| Клавиша | Действие |
| :--- | :--- |
| `F5` | Открыть / закрыть меню настроек VR |
| `F6` | Цикл VR-разрешения (`1.0x` → `1.25x` → `0.85x` → Desktop) |
| `F7` | Переключение `Салон` ↔ `Стандартная камера` |
| `F8` | Рецентрирование позы VR, меню и HUD |
| `F9` | Переключение `Auto (6DoF + UI)` ↔ `Quad (киноэкран)` |
| `F10` | Переключение пресетов камеры (`LHD` → `RHD` → `Center` → `Hood` → `Default`) |
| `F11` | Цикл фиксации горизонта (`0%` / `35%` / `70%` / `100%`) |
| `F12` | Переключение якоря 2D HUD (`В кабине` ↔ `За взглядом`) |
| `Numpad 4 / 6` | Сдвиг камеры влево / вправо |
| `Numpad 8 / 2` | Сдвиг камеры вверх / вниз |
| `Numpad + / -` | Сдвиг камеры вперёд / назад |
| `Numpad 5` | Сброс смещения камеры для текущего пресета |

#### VR-контроллеры (по умолчанию)

| Режим и ввод | Действие |
| :--- | :--- |
| **Всегда:** `Удерж. A` (`0.35с`, клик = `A`) | Открыть / закрыть меню настроек VR (настраивается в **Контроллеры**) |
| **Меню / Настройки:** Лазер + `П.Стик` / Колесо мыши | Клик по интерфейсу и прокрутка длинных списков |
| **Гонка:** Левый стик или `Grip` возд. руля | Руль (стик или 3D-руль в салоне с 3D-руками) |
| **Гонка:** `П.Курок` / `Л.Курок` и `П.Стик` | Газ / Тормоз и D-Pad |
| **Гонка:** `L3` / `Y` / `R3` | Рецентр / `Салон` ↔ `Стандарт` / Смена пресета (настраивается) |
| **Редактор трасс:** `Стики`, `1 Grip`, `2 Grips` | Движение / орбита, тащить сцену, зум руками (`R3` — режим UI) |
| **Редактор трасс:** `П/Л Курок`, `A/B`, `X/Y` | Ставить / удалить, поворот / тест-драйв, отмена / повтор |

### Требования и совместимость

- Протестировано на Steam-версии **Trackmania Turbo (`x86`, Version `70987`)** + Virtual Desktop (OpenXR).
- Требуется активный 32-битный OpenXR-рантайм.

### Сборка из исходников

- **Требования:** Windows, Visual Studio 2022 (Desktop development with C++, `vcvars32.bat`, `ml`, Windows SDK).
- Запустить `build.bat` в корне репозитория; готовый x86 прокси соберётся в `bin\d3d11.dll`.

### Разработчики и лицензия

- **Разработчики:** [galolonca](https://github.com/galolonca) и **Antigravity** (Google DeepMind)
- Основан на [Native-OpenXR-TM2-SM-Storm-for-ManiaPlanet](https://github.com/galolonca/Native-OpenXR-TM2-SM-Storm-for-ManiaPlanet).
- Распространяется под лицензией [MIT License](LICENSE).
- Использует [MinHook](https://github.com/TsudaKageyu/minhook) (BSD-2-Clause) и заголовки Khronos [OpenXR SDK](https://github.com/KhronosGroup/OpenXR-SDK) (Apache-2.0).
- Встроенная 3D-геометрия контроллеров (`src/vr_controller_mesh_data.h`) основана на ассете `UniversalController.fbx` из Unity XR Interaction Toolkit Starter Assets, а встроенная 3D-геометрия рук (`src/vr_hand_mesh_data.h`) — на ассете `Hand_L.fbx` из Unity OpenXR Integration SDK (Unity Companion License).
