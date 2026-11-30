# README_ai — контекст проекта для ИИ-агента

Короткая и точная карта: что это, где лежит, как запускать, как проверять на железе и где грабли.
Читать целиком перед любой правкой. Всё остальное — в коде и в `README.md` upstream.

---

## 1. Что это

**PopkaStudio-HA** — форк [PopaSpinka/PopkaStudio](https://github.com/PopaSpinka/PopkaStudio) (MIT) с двумя
добавлениями:

1. **плата GUITION ESP32-4848S040** (7-я плата; отдельным PR #9 в upstream);
2. **Home Assistant**: слой-плитка (`tile`) в редакторе + MQTT-клиент в прошивке.

PopkaStudio — редактор экранов/циферблатов для ESP32 в браузере: страница (HTML/JS) + локальный Python-хелпер,
который собирает прошивку arduino-cli и заливает по USB. Превью в браузере — **тот же код прошивки, собранный в
WebAssembly**, поэтому «в редакторе = на плате» пиксель в пиксель.

| Что | Где |
|---|---|
| Наш репозиторий (разработка) | `megane999/PopkaStudio-HA` |
| Рабочая копия | `~/PopkaStudio` (git) |
| Ветка разработки | **`ha-tile`** |
| Upstream (обновления автора) | remote `origin` → `PopaSpinka/PopkaStudio` |
| Форк для PR #9 | remote `fork` → `megane999/PopkaStudio` |
| Сервер приложения | `http://localhost:8466` |

```bash
cd ~/PopkaStudio
git fetch origin && git merge origin/main   # обновления автора
git push ha main                             # своя версия
git push fork guition-4848s040               # дотолкать PR (ветка только для него, HA в неё не тащить)
```

## 2. Железо

**GUITION ESP32-4848S040** — квадратная панель 4″, 480×480.

- ESP32-S3 (rev v0.2), 16 МБ flash, 8 МБ PSRAM (embedded), USB **через CH340** (`1A86:7523`, `/dev/cu.wchusbserial…`).
  Своего USB у чипа нет: GPIO19/20 заняты I2C тача.
- Панель ST7701 на 16-битной RGB-шине, тач GT911 (I2C, 0x5D или 0x14, **без линий reset/INT**).
- **GPIO0 — это R4 шины RGB, а не кнопка BOOT.** `pinMode(0, INPUT_PULLUP)` делает все чёрные пиксели тёмно-красными.
  Кнопки BOOT/PWR для прошивки нет (в коде порта — `HALO_NO_BOOT`).

| Что | GPIO |
|---|---|
| Панель (3-wire SPI): CS / SCK / MOSI | 39 / 48 / 47 |
| RGB: DE / VSYNC / HSYNC / PCLK | 18 / 17 / 16 / 21 |
| RGB данные (B0-B4, G0-G5, R0-R4) | 4,5,6,7,15 · 8,20,3,46,9,10 · 11,12,13,14,0 |
| Подсветка (PWM 150 Гц, 10 бит, высокий = светит) | 38 |
| I2C тача: SDA / SCL | 19 / 45 |

Нет батареи, чипа питания, кодека, микрофонов, IMU. Есть microSD (SPI 48/41/47/CS42) — портом не используется.

Прошивка: `esp32:esp32:esp32s3:FlashSize=16M,PSRAM=opi,FlashMode=qio,PartitionScheme=app3M_fat9M_16MB,UploadSpeed=460800`,
дефайн `-DHALO_BOARD_GUITION4848`.

## 3. Запуск

```bash
cd ~/PopkaStudio
./bin/popkastudio-ha start     # поднять на 8466 (гасит старый экземпляр), open браузера
./bin/popkastudio-ha stop
./bin/popkastudio-ha restart
./bin/popkastudio-ha status    # какая ветка/коммит
./bin/popkastudio-ha log 80    # build/ha.log
```

Порт меняется `POPKA_PORT=8470`.

**Когда что перезапускать:**

| Правили | Нужно |
|---|---|
| `studio.py` (Python-хелпер) | `restart` сервера |
| `studio/web/js/*.js`, CSS | только `Cmd+R` (статика отдаётся с `no-store`) |
| `lib/Halo/**`, `firmware/PopkaWatch/**` | пересборка движка (см. ниже) + `Load` в редакторе |
| `boards/*/board.json` | `restart` сервера (паспорта читаются при старте) |

## 4. Сборка и заливка

**Движок предпросмотра (wasm)** — после любой правки C++:

```bash
cd ~/PopkaStudio
PATH="/opt/homebrew/bin:$PATH" PY="$PWD/.venv/bin/python" \
  ./studio/engine/build.sh guition4848 build/guition4848 square HALO_BOARD_GUITION4848
# → studio/web/build/guition4848/PopkaWatch.{js,wasm}
```

**Прошивка на плату** — правильный путь: в редакторе выбрать проект платы GUITION и нажать **Load**.
Из терминала (как это делаю я):

```bash
.venv/bin/python - <<'PY'
import sys, subprocess
sys.argv = ["studio.py"]; sys.path.insert(0, "studio")
import studio as S
S.write_sketch(S.read_project("<id-проекта>"), S.SKETCH, {"pid": "<id>", "rev": 1})  # генерит layers.h/config.h/etc
for cmd in S.load_commands("/dev/cu.wchusbserial1130", "guition4848"):
    print(subprocess.run(cmd, cwd=S.ROOT, capture_output=True, text=True).returncode)
PY
```

**Важно:** `write_sketch` копирует `firmware/PopkaWatch/*` в `build/PopkaStudio/PopkaWatch`. Если править `.h` и
запускать только `load_commands`, изменения **не попадут** в сборку — всегда вызывать `write_sketch` первым.

## 5. Архитектура (что где живёт)

```
studio.py            Python-хелпер: проекты, паспорта плат, генерация layers.h/config.h, шрифты и иконки,
                     сборка (arduino-cli), заливка (esptool), API для страницы (/api/*), MQTT-настройки
studio/web/          страница редактора: state.js (модель), panels.js (палитра/панели), stage.js (холст),
                     engine.js (мост в wasm), start.js (стартовое окно)
studio/engine/       halo_web.cpp (железо-заглушки для браузера), studio_api.h (JSON проекта → FaceLayer[]),
                     build.sh (em++)
lib/Halo/src/        сам движок: рисование, пружины, навигация (face.h, halo_*.cpp)
lib/Halo/src/ports/  «железная половина» на плату: s3_guition4848 (наш), s3_lcd4b, s3_amoled175, ...
firmware/PopkaWatch/ скетч: face.h (слои, экраны), tile.h (плитки), ha.h (MQTT), gallery.h, settings.h ...
boards/<id>/         паспорт платы (board.json) + hardware.md
tools/halo_assets.py генератор шрифтов/иконок (подмножества символов!) + превью
```

Поток: проект (JSON) → `studio.py:write_sketch` → `layers.h` + `assets/halo.conf` → `tools/halo_assets.py` →
`src/halo_assets.*` → arduino-cli. Страница в браузере получает тот же проект в `_studio_set` (wasm) и те же
шрифты через `/api/font`.

Ключевые API хелпера: `GET /api/boards`, `GET/PUT /api/project?p=<id>`, `POST /api/projects`, `POST /api/font`,
`POST /api/flash` (+ опрос `GET /api/job`), `POST /api/restart`.

## 6. Что уже сделано (ветка `ha-tile`)

| Коммит | Что |
|---|---|
| `b3edb38` | плата GUITION: порт Halo `lib/Halo/src/ports/s3_guition4848/`, паспорт `boards/guition4848/`, USB-иды из паспортов в `usb_ports()`, страница предпросмотра |
| `9dccf34` | HA по MQTT: `firmware/PopkaWatch/ha.h`, `secrets/mqtt.json` → `mqtt_net.h`, `docs/home-assistant/mqtt.md`, команда `ha` |
| `3b8b503`…`3214d86` | `firmware/TileDemo/` — отдельный скетч-демо (Linen → Sage, сетка 2×2, пружины) |
| `c6c306d` | **слой `tile` в редакторе**: `tile.h`, `FL_TILE` в `face.h`, `studio.py` (KINDS, шрифты, `layers.h`, `C3`), JS (палитра, панель, движок), паспорт |
| `5b406a6` | **цвет страницы проекта** (`bg`): `halo_page()`/`halo_page_px` в Halo, `PAGE_COLOR` в `layers.h`, панель «Page → Background» |
| `07d3146` | `bin/popkastudio-ha` + категория **Layers → Tiles** в палитре |
| `589f8d6` | фикс: `strtoul("#RRGGBB")` → чёрный предпросмотр; новый цвет страницы вызывает `halo_damage_all()` |
| `97bbe4f` | **русский текст**: `clean_layer` не режет Unicode, `CHARS["tile"]` + `+else=Nunito`, `.notdef`-детект в `tools/halo_assets.py` |

## 7. Home Assistant (MQTT)

Настройки — `studio/secrets/mqtt.json` (**на этом Mac, в git не попадает**), при сборке → `mqtt_net.h`:

```json
{"host": "homeassistant.local", "port": 1883, "user": "…", "password": "…",
 "prefix": "homeassistant", "entities": ["fan.ac_fan"]}
```

- **Состояния** берутся из HA `mqtt_statestream`: `homeassistant/<domain>/<object>/state` (`on`/`off`) и
  `…/attributes` (`percentage`, `brightness`).
- **Команды** — публикация `popka/<domain>/<object>/set` (`ON`/`OFF`); на стороне HA нужна автоматизация
  (готовый YAML в `docs/home-assistant/mqtt.md`): она вызывает `fan.turn_on` / `light.turn_on` / `switch.turn_on`.
- Без брокера плитки работают на демо-данных (70 %), чтобы проект что-то показывал.
- Консольные команды по serial (115200): `ha`, `ha add fan.ac_fan`, `ha on fan.ac_fan`, `ha off fan.ac_fan`,
  `ha pub <topic> <payload>`.

## 8. Слой `tile` (плитка)

Одна карточка — одно устройство. Стиль взят у [Fluvy](https://github.com/acosta290/fluvy) (GPL-3.0 — **код копировать
нельзя**, только воспроизводим дизайн своими примитивами; палитры — числа).

- Свойства слоя: `text` (имя), `subtitle` (**entity_id**), `icon` (глиф Font Awesome), `color` = accent,
  `color2` = ink, `color3` = фон карточки, `size`/`size2` (имя/состояние), `scale` (1.0 = 220×220).
- Рисование: `firmware/PopkaWatch/tile.h: tile_draw()` — прямо в кадр (без HaloItem): иконка в круге, тумблер,
  имя, `On · 70 %`, шкала из 9 рисок с ручкой.
- Тап — включить/выключить (и `ha_set`), протяжка по шкале — уровень. Пружины `HALO_M3_FAST`/`HALO_M3_DEFAULT`,
  damage только своей карточки.
- **Ограничение:** палец ловится только на домашнем экране (screen 0), на других экранах плитка рисуется, но не
  нажимается.

Палитра: **ADD → Layers → Tiles → Tile**. Категория видна только платам, у которых `tile` есть в `board.json:layers`.

## 9. Чек-лист «добавить новый тип слоя»

1. `studio/studio.py`: `KINDS[<kind>] = N` (следующий свободный), `DEFAULTS[<kind>]`, при необходимости `CHARS`,
   `font_spec`/`font2_spec`, `icon_set`, `C3_KINDS` (если нужен `color3`), `layer_numbers` (p2/p3), строка в
   генерации `layers.h`, `live_key` (если в слое есть строки).
2. `firmware/PopkaWatch/face.h`: `FL_<KIND>` в enum **в конец** (номер должен совпасть с `KINDS`), ветка в
   `screen_draw` (рисование), при необходимости `face_base_x/y` (место по умолчанию), `face_update` (палец),
   `face_tick` (анимация). Новый `.h` добавить в список копирования в `studio.py:write_sketch`.
3. `studio/web/js/state.js`: `KINDS.<kind>` (дефолты), `KIND_INDEX.<kind>`, при новом глифе — `ICONS`.
4. `studio/web/js/panels.js`: **SHELVES** — категория палитры (без этого карточки в палитре не будет!), `ICON.<kind>`,
   блок свойств в `layerProps`.
5. `studio/web/js/engine.js`: `fontKey`/`font2Key`/`iconsKey`, `P2`/`P3` (если нужны).
6. Шрифты: набор символов в `CHARS` + (если шрифт без нужных букв) `+else=Nunito.ttf:700`.
7. Пересобрать wasm, вызвать `write_sketch`, скомпилировать, залить, снять скриншот (см. §10).
8. Проверить, что другие платы собираются (`lcd4b` хотя бы): правки в `face.h`/Halo общие.

## 10. Проверка на железе без глаз

Плата отдаёт кадр по serial (115200) — команда **`shot`**:

```
→ "shot\n"
← "SHOT 480 480\n" + 480*480*2 байт (RGB565 little-endian) + "\nSHOT END <сумма>\n"
```

Снимать надо **одной сессией** с `dtr=False, rts=False` до `open()` (иначе открытие порта дёргает RTS→EN и плата
перезагружается). Кадр 460 КБ идёт ~40 с.

Синтетические жесты Halo (удобно для тестов): `tap X Y`, `press X Y [ms]`, `drag X0 Y0 X1 Y1 [ms]`,
`swipe up|down|left|right [edge]`, `fling …`. Ещё полезные команды: `sys`, `lcd`, `lcd nowrite`, `ha`, `bright N`.

Полезные лог-строки после загрузки:

```
display: ST7701 480 x 480 ok (set up in 242 ms), RGB 16 MHz from bounce buffers of 16 rows, 3 band buffers
touch: GT911 ok
halo: started, free internal ~174 KB, psram ~7709 KB
PopkaWatch: N fps drawn of 57 ...
```

## 11. Грабли (проверено на своей шкуре)

- **GPIO0 = R4.** Не делать его input/input-pullup: фон станет красным. В порте `HALO_NO_BOOT`.
- **Шрифты — подмножества.** Нет буквы в `CHARS` → на экране ничего (или `.notdef`). Google Sans Flex *врёт* в
  cmap: кириллица есть в карте, а глиф — квадрат. Поэтому в `halo_assets.py` сравнение с `.notdef` и `+else=Nunito`.
- **`clean_layer`** в `studio.py` валидирует текст: раньше резал всё вне ASCII (`" " <= c <= "~"`), теперь
  `isprintable()` + лимит `TEXT_LEN` (40 байт UTF-8 ≈ 19 русских букв).
- **Палитра = `SHELVES`**, а не `KINDS[...].group`. Новый слой без категории в `SHELVES` не появится в ADD.
- **`BOARD.layers`** (паспорт) фильтрует палитру: `tile` виден только у плат с `tile` в списке.
- **`write_sketch` обязателен** перед компиляцией (иначе правишь `firmware/…`, а собирается старая копия).
- **Смена `studio.py`** требует перезапуска сервера; JS — нет (`no-store`).
- **Порт 8466** — один экземпляр; `bin/popkastudio-ha start` сам гасит старый.
- **Пиксели:** `halo_page_px` — фон полос; `halo_damage*` — что перерисовать; без damage анимация «замрёт».
- **Пальцы:** `halo_finger_claim` даёт `owner`, но `owner` может сброситься к отпусканию — проверять свою переменную,
  а не `f.owner` (на этом уже потеряли тапы плиток).
- **USB:** CH340, `usb_ports()` в `studio.py` теперь берёт иды из паспортов (`1A86:7523`); на хабе 460800 бывает
  сбоит — лучше прямо в Mac.
- **Fluvy (GPL-3.0):** код/ассеты копировать в MIT-проект нельзя; дизайн воспроизводим своими примитивами.

## 12. Текущий статус и TODO

Работает: плата, Load, тач, плитки с демо-данными, цвет страницы, русские имена, `bin/popkastudio-ha`.

Не сделано / следующие шаги:

1. **Дать брокер** (`studio/secrets/mqtt.json`) → проверить живой `fan.ac_fan` (состояние + команды) и задержки.
2. Плитки на всех экранах (сейчас палец только на screen 0).
3. Тёмная палитра Fluvy + палитры как пресеты (linen/sage/…).
4. Вторая карточка (light/switch/climate) — сейчас одна универсальная.
5. `tile` в паспорта остальных плат (сейчас только GUITION).
6. Прошивка: `halo_page` есть у всех 5 портов — upstream-совместимо, можно предложить автору отдельным PR.

## 13. Правила для агента

- Работать только в `~/PopkaStudio`, ветка `ha-tile`; upstream-PR (#9, ветка `guition-4848s040`) не смешивать с HA.
- Перед «готово»: `write_sketch` → compile (exit 0) → upload → `shot` → глазами на PNG.
- Не коммитить: `build/`, `projects/`, `studio/secrets/`, `.venv/`, `.tools/` (всё в `.gitignore`).
- Секреты (Wi-Fi, MQTT, токены) в код и в git не попадают — только `studio/secrets/*.json`.
- Язык UI проекта — английский (как в upstream), общение с пользователем — русский.
