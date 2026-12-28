# D-TRK OS для TrimUI Brick

Автономная Linux-прошивка на microSD, превращающая **TrimUI Brick** (Allwinner A133P / `tg3040`) в выделенный грувбокс **D-TRK** с быстрым стартом — без каких-либо изменений во внутренней памяти eMMC.

## Возможности

- **Быстрый прямой старт (~5 секунд)** сразу в D-TRK (вся ОС в `dtrkos.sqsh` занимает **~17 МБ**, без EmulationStation, Wayland, PipeWire и SDL2).
- **100% на microSD**: внутренняя eMMC не затрагивается — достаточно вынуть карту, чтобы вернуться в сток или KNULLI.
- **Нативный `/dev/fb0` (1024×768)**: 1:1 HD-рендер 960×640 с высокими фейдерами в `MIX`, нижняя музыкальная панель 30 FPS (живой осциллограф, стерео VU-метр L/R с peak-hold/CLIP и 16-шаговая линейка с номером прохода — `FULL` / `SCOPE+VU` / `STEPS+VU`) и все аппаратные настройки Brick OS прямо в `FILE → SYSTEM`.
- **Прямой ALSA `hw:0,0`**: 44.1 кГц / 16-бит / период 256 сэмплов (5.8 мс) в потоке реального времени `SCHED_FIFO` (приоритет 80), мгновенный бесщелчковый Mute, автопереключение динамик ↔ наушники, аппаратные кнопки `Vol+`/`Vol-`.
- **23 адресных RGB-светодиода**: Beat Sync, Static Glow или Off с выбором из 10 цветов (включая живой `THEME` в тон теме трекера), плюс пульсация в режиме USB Drive.
- **Физический боковой тумблер `Fn`** (`SW_TABLET_MODE`): настраивается в `FILE → SYSTEM` (`Mute Audio`, `Perf Mode`, `LEDs Off`, `Dim Screen`, `Shift Lock`).
- **Режим USB Drive (`DTRKDATA`)**: безопасно размонтирует пользовательский FAT32-раздел (автоматически расширяется на всю карту при первом старте) и отдаёт его компьютеру по нижнему USB-C.
- **USB Audio + USB MIDI (`D-TRK Audio`)**: кастомный одноэндпоинтный `usb_f_uac2.ko` + `usb_f_midi.ko` под ядро Brick `4.9.191` — стерео-вывод 44.1 кГц в Mac/ПК/iPad + двусторонний USB MIDI по нижнему USB-C (верхний USB-C остаётся Host для внешних MIDI-клавиатур).
- **Нативный BLE MIDI Central (без BlueZ/D-Bus/PipeWire)**: напрямую через Linux `AF_BLUETOOTH` (HCI + L2CAP ATT CID 4) на чипе XR829 с ленивым запуском — поиск и подключение беспроводных BLE-MIDI клавиатур, пэдов и синтов прямо из `FILE → SYSTEM → MIDI devices...` (параллельно с USB MIDI на верхнем и нижнем портах).
- **Wi-Fi + SSH + OTA-обновления с GitHub**: встроенный сканер Wi-Fi и ввод пароля прямо в `FILE → SYSTEM → Wi-Fi...` (или через `/userdata/settings/wifi.conf`), Dropbear SSH (`root` / `dtrk`) и обновление прошивки в один клик по HTTPS (`FILE → SYSTEM → OS update...`) с проверкой SHA-256 и атомарным применением `/boot/boot/dtrkos.update` в `initramfs`.

## Аппаратное управление

| Кнопка / порт | Действие |
|---|---|
| `Menu` | Вкл / выкл **Live Pattern REC** (запись нот и автоматизации) |
| `F1` | Открыть / закрыть **Audio Recorder** (`MIC` / `LINE (USB)` / `RESAMPLE`) |
| `F2` | Открыть / закрыть **PERF Pad** с любого экрана |
| `Vol+` / `Vol-` | Аппаратная громкость ЦАП (запоминается раздельно для динамика и наушников) |
| Боковой тумблер `Fn` | Настраиваемое действие (`Mute`, блокировка `Perf`, `LEDs Off`, `Dim`, `Shift`) |
| `Power` коротко | Сон / пробуждение (`mem` standby) |
| `Power` долго (~1.5с) | Автосохранение проекта и чистое выключение |
| Нижний USB-C | Зарядка + **USB Drive** / **USB Audio + MIDI** к компьютеру |
| Верхний USB-C | USB Host (внешние USB MIDI-контроллеры) |

## Установка

1. Скачай `d-trk-os-brick.img.xz` из [GitHub Releases](https://github.com/deemonoise/D-TRK/releases/latest) (или собери `target/brick-os/d-trk-os-brick.img`) и запиши на microSD через BalenaEtcher, Raspberry Pi Imager (оба принимают `.img.xz` напрямую) или `xz -dc d-trk-os-brick.img.xz | sudo dd of=/dev/sdX bs=4M status=progress`.
2. Вставь карту в TrimUI Brick и включи. При первом запуске раздел `DTRKDATA` автоматически расширится на весь объём карты (на экране отобразится прогресс `FIRST BOOT SETUP`).

## Настройка Wi-Fi и OTA-обновления

Открой на консоли `FILE → SYSTEM → Wi-Fi...`, выбери **Scan networks...**, укажи сеть и введи пароль с экранной клавиатуры (или выбери **Enter SSID...** для скрытой сети). Настройки автоматически сохраняются в `/userdata/settings/wifi.conf`.

После подключения IP-адрес отобразится в строке `Wi-Fi...`, откроется SSH (`root@<ip>`, пароль `dtrk`), а в `FILE → SYSTEM → OS update...` можно в один клик проверять и устанавливать свежие релизы D-TRK OS прямо с GitHub.

Также можно заранее прописать Wi-Fi офлайн через **USB Drive** (`FILE → SYSTEM` → `USB Drive (PC)` → `A`), создав на диске `DTRKDATA` файл `settings/wifi.conf` (по образцу `settings/wifi.conf.example`):

```ini
ctrl_interface=/var/run/wpa_supplicant
network={
    ssid="ИМЯ_СЕТИ"
    psk="ПАРОЛЬ"
}
```

Безопасно извлеки `DTRKDATA`, нажми `B` на Brick и включи `Wi-Fi` в `FILE → SYSTEM`. IP-адрес отобразится прямо в строке `Wi-Fi`; SSH доступен по `root@<ip>` (пароль `dtrk`).

## Сборка из исходников

Проприетарные BSP-компоненты TrimUI Brick (`boot0.img`, `boot_package.fex`, `env.img`, донорский `boot.img`, `trimui_inputd`, `setalpha`, `brightness`, `xradio_*.ko`, прошивки XR829) **не** хранятся в репозитории — они раскладываются в `target/brick-os/donor/`, а исходники ядра `4.9.191` — в `target/brick-os/kernel-build/`.

```bash
# 1. Нативный ARM64 бинарник без SDL
docker run --rm --platform linux/arm64 -v "$PWD:/work" -w /work/ports/brick-os d-trk-knulli:24.04 make -j8

# 2. Модули ядра 4.9.191 для USB Audio (1 ISO EP) и USB MIDI
docker run --rm --platform linux/arm64 -v "$PWD:/work" d-trk-knulli:24.04 bash /work/ports/brick-os/os/build-kernel-modules.sh

# 3. Сборка squashfs, boot.img, bootlogo.bmp и загрузочного образа microSD
docker build --platform linux/arm64 -t d-trk-brick-os:24.04 ports/brick-os/os
docker run --rm --platform linux/arm64 -v "$PWD:/work" d-trk-brick-os:24.04 bash /work/ports/brick-os/os/build-image.sh
```

На выходе: `target/brick-os/d-trk-os-brick.img` (полный образ для записи) и `target/brick-os/dtrkos.sqsh` (файл для быстрого обновления / OTA).
