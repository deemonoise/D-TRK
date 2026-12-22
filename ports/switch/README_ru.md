# D-TRK для Nintendo Switch

Нативный homebrew-порт (`.nro`) трекера **D-TRK** для взломанных консолей Nintendo Switch (Atmosphère / Horizon OS), собранный через `devkitA64`, `libnx` и `switch-sdl2`. Включает мультитач-интерфейс **Studio Deck (`1280×720`, 16:9)** и нативный вывод звука `audout` (48 кГц) на выделенном ядре CPU.

## Установка

1. Скопируйте `d-trk.nro` на карту microSD:
   ```text
   sdmc:/switch/d-trk/d-trk.nro
   ```
2. Запустите **D-TRK** из **Homebrew Menu** (рекомендуется режим **Title Override** — удерживайте **R** при запуске любой игры, хотя в Applet Mode трекер тоже работает).
3. Проекты, сэмплы, пресеты, рендеры и настройки хранятся в:
   ```text
   sdmc:/switch/d-trk/userdata/
   ```
   Передавать WAV-сэмплы и проекты можно через **DBI (MTP Responder)**, **Hekate USB** или **FTPD**.

### Дополнительно: ярлык в списке игр (NSP Forwarder)

- **Прямо на Switch (Sphaira)**: выберите **D-TRK** в Sphaira → нажмите **X** (Options) → **Install Forwarder**.
- **Через ПК / браузер**: сгенерируйте forwarder `.nsp` на путь `/switch/d-trk/d-trk.nro` (например, через [nsp-forwarder.n8.io](https://nsp-forwarder.n8.io/) с вашим `prod.keys`) и установите `.nsp` через **DBI**. При обновлениях достаточно просто заменить файл `sdmc:/switch/d-trk/d-trk.nro`.

## Интерфейс Studio Deck (`1280×720` / `1920×1080` в доке)

- **Трекер (`900×600`, точный `3:2`)**: гладкий рендер `960×640 HD` и полноценный тачскрин (тапы по шагам, фейдеры, рисование волновых таблиц, маркеры сэмплов).
- **Нижняя панель (`900×120`) — 8 мультитач-пэдов**:
  - **PERF**: 8 punch-in эффектов с мультитачем, **LATCH** и **CLEAR**.
  - **MUTE**: быстрый **Mute** / **Solo** дорожек (`1–8` / `9–16`) с любого экрана.
  - **PADS**: игровые пэды по ладу (**OCT −/+**) или драм-пэды **KIT** (`1–8` / `9–16`) с живой записью при активном **REC**.
- **Правая панель (`380×720`) — Performance Deck**:
  - **PLAY / STOP**, **REC**, **FILL** (удержание), **UNDO**, **LATCH** и **FULL** (`1080×720` на весь экран; возврат — тап по полоске **DECK** справа).
  - **Кроссфейдер сцен (`A1 ◄═══●═══► B2`)** и выбор сцен `A`/`B`.
  - **XY PAD / KNOBS**: двухосевой XY-пад эффектов и 4 вертикальных слайдера (**CUT**, **RES**, **DEC**, **SND**) с живым отображением автоматизации и записью **Motion REC**.

## Управление (Joy-Con / Pro Controller)

- **Крестовина / Левый стик**: навигация и изменение значений
- **Правый стик / R3**: управление **XY PAD** (отклонить для активации, **R3** — фиксация/сброс) и **KNOBS** (**R3** в центре переключает XY PAD ↔ KNOBS, Влево/Вправо выбирает `CUT`/`RES`/`DEC`/`SND`, Вверх/Вниз меняет значение)
- **A**: подтвердить / вставить ноту / удержание + крестовина для редактирования
- **B**: назад / отмена / **− + B** — Undo
- **X**: контекстное меню (`DICE` в `PROJ`, `PREVIEW` в `INST`, **− + X** — `PRESET`)
- **Y**: клик энкодера / режим редактирования
- **L / R**: переключение вкладок (`GRID / SONG / TRACK / MIX / INST / PROJ / BANK / FILE`)
- **ZL / ZR**: страницы / виды / дорожки (**− + ZL/ZR** — смена дорожки)
- **− (Minus)**: Shift / крупный шаг ×8–×10
- **+ (Plus)**: Play / Stop
- **HOME**: корректный выход в Horizon OS

## Сборка из исходников

Через официальный Docker-образ `devkitpro/devkita64` (в нём уже есть `libnx` и `switch-sdl2`):

```bash
docker run --rm --platform linux/amd64 -v "$PWD:/work" -w /work \
  devkitpro/devkita64 make -C ports/switch -j"$(nproc)"
```

Готовый файл собирается в `target/switch/d-trk.nro`. Отправка на Switch по Wi-Fi через NetLoader (клавиша **Y** в Homebrew Menu):

```bash
docker run --rm --platform linux/amd64 -v "$PWD:/work" \
  devkitpro/devkita64 /opt/devkitpro/tools/bin/nxlink -a <IP_КОНСОЛИ> /work/target/switch/d-trk.nro
```
