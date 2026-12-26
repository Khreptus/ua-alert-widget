# Тривога UA — карта повітряних тривог України

**Віджет для Windows, Linux та macOS.** Виберіть свій район або місто, щоб бачити його стан і отримувати сповіщення. На карті можна переглядати повітряні цілі, наближати окремі райони й переміщувати карту мишею.

**[Збірки для Windows та Linux](https://github.com/AdvaScript/ua-alert-widget/releases/latest)** · [Інструкції та залежності](Desktop/README.md) · [Завантажити для macOS](https://github.com/Khreptus/ua-alert-widget/releases/latest/download/UA-Alert.dmg)

![Віджет Qt із картою України, вибраним Києвом і демонстраційними позначками цілей](Desktop/preview.png)

*На зображенні вигадані дані.*

> [!WARNING]
> Віджет не замінює офіційні сповіщення та сирени. Дані можуть надходити із затримкою або бути неповними. Відсутність позначки на карті не підтверджує відбій.

## Встановлення для Windows та Linux

**Нове у v0.4.2.** Харків, Липецька громада та Нікополь мають окремі контури й сповіщення. Тривога району не зафарбовує ці зони. Обласна тривога поширюється і на них. Після оновлення перевірте вибраний район або місто в налаштуваннях.

[Випуск v0.4.2](https://github.com/AdvaScript/ua-alert-widget/releases/tag/v0.4.2) · [Вихідний код](https://github.com/AdvaScript/ua-alert-widget/releases/download/v0.4.2/ua-alert-source.zip) · [Контрольні суми SHA-256](https://github.com/AdvaScript/ua-alert-widget/releases/download/v0.4.2/SHA256SUMS.txt)

| Платформа | Завантажити | Як запустити |
|---|---|---|
| Windows 10 / 11 x64 | [ZIP](https://github.com/AdvaScript/ua-alert-widget/releases/download/v0.4.2/ua-alert-Windows-x64.zip) | Розпакуйте весь архів і запустіть `ua-alert.exe`. Залиште DLL та вкладені папки поруч із програмою. |
| Arch Linux x86_64 | [Пакет для pacman](https://github.com/AdvaScript/ua-alert-widget/releases/download/v0.4.2/ua-alert-widget-0.4.2-1-x86_64.pkg.tar.zst) | У папці завантажень виконайте `sudo pacman -U ./ua-alert-widget-0.4.2-1-x86_64.pkg.tar.zst`. |
| KDE Plasma 6 | [Plasmoid](https://github.com/AdvaScript/ua-alert-widget/releases/download/v0.4.2/UA-Alert.plasmoid) | Встановіть віджет за інструкцією нижче. |
| GNOME Shell 45–50 | [Розширення](https://github.com/AdvaScript/ua-alert-widget/releases/download/v0.4.2/UA-Alert-gnome.zip) | Виконайте `gnome-extensions install ./UA-Alert-gnome.zip`, повторно увійдіть у сеанс та ввімкніть **UA Alert** у Extensions. |
| Cinnamon | [Desklet](https://github.com/AdvaScript/ua-alert-widget/releases/download/v0.4.2/UA-Alert-cinnamon.zip) | Розпакуйте архів у `~/.local/share/cinnamon/desklets/`. Виберіть **Desklets → Manage → UA Alert → +**. |
| Ubuntu 24.04 x64 | [DEB](https://github.com/AdvaScript/ua-alert-widget/releases/download/v0.4.2/ua-alert-Ubuntu-24.04-amd64.deb) · [TAR.GZ](https://github.com/AdvaScript/ua-alert-widget/releases/download/v0.4.2/ua-alert-Ubuntu-24.04-x64.tar.gz) | Для DEB виконайте `sudo apt install ./ua-alert-Ubuntu-24.04-amd64.deb`. Для ручного встановлення дивіться [залежності Qt](https://github.com/AdvaScript/ua-alert-widget/blob/desktop/windows-linux/Desktop/README.md#встановлення). |
| Xfce | [Збірка з коду](https://github.com/AdvaScript/ua-alert-widget/blob/desktop/windows-linux/Desktop/README.md#віджети-linux) | Модуль панелі також входить до пакета Ubuntu. Відкрийте **Panel → Add New Items → UA Alert**. |

### KDE Plasma 6, зокрема Arch Linux

Якщо системний пакет уже встановив віджет, перейдіть до режиму редагування. Для окремого встановлення завантажте файл `UA-Alert.plasmoid` і в його папці виконайте

```sh
kpackagetool6 -t Plasma/Applet -i ./UA-Alert.plasmoid
```

Для оновлення замініть `-i` на `-u`. На робочому столі відкрийте **Edit Mode → Add or Manage Widgets**, знайдіть **UA Alert** і перетягніть його на стільницю. Вийдіть із режиму редагування.

Натисніть кнопку з повзунками або відкрийте **Configure UA Alert → Карта та сповіщення**. Виберіть область і район, увімкніть потрібні сповіщення та натисніть **Apply**. Київ і Севастополь доступні в групі **Міста**.

Віджети Plasma, GNOME та Cinnamon працюють самостійно. Щоб не бачити дві карти, закрийте окреме вікно Qt через **••• → Вийти**.

## Керування картою

| Дія | Керування |
|---|---|
| Вибрати район | Клацніть лівою кнопкою на карті. |
| Змінити масштаб від 1× до 12× | Прокрутіть колесо над потрібною точкою. |
| Перемістити карту | Затисніть колесо й перетягніть карту. |
| Скинути масштаб | Натисніть **1×** у віджеті оболонки або двічі натисніть колесо у Qt чи Plasma. |
| Відкрити параметри Qt | Натисніть ⚙ або **Ctrl+,**. Можна також запустити `ua-alert --settings`. |

У віджетах оболонок Linux сповіщення й звук початково вимкнені. Увімкніть їх у налаштуваннях потрібного віджета. Вікно Qt має окремі параметри автозапуску й розташування.

## Джерела даних у Windows та Linux

- **Тривоги** оновлюються приблизно кожні 6 секунд. Основне джерело — UkraineAlarm. Якщо запит не вдався, віджет послідовно перевіряє Dimap і RadarUA. Тривога в одній громаді може забарвити весь район.
- **Повітряні цілі** надходять із Dimap приблизно щосекунди. UkraineAlarm і Neptun доповнюють дані. Коли Dimap недоступний, відображаються лише збіги двох інших джерел. Позначки цілей не змінюють колір району.
- **«н/д»** означає, що даних про цілі бракує. Час у віджеті показує, коли отримано відповідь про тривоги.

## Збірка з коду

Для розробки портів Windows та Linux використовується гілка `desktop/windows-linux` у форку AdvaScript.

```sh
git clone --branch desktop/windows-linux --single-branch https://github.com/AdvaScript/ua-alert-widget.git
cd ua-alert-widget
```

[Посібник для Windows та Linux](Desktop/README.md#збірка-з-кореня-репозиторію) містить залежності, команди CMake та тести. Щоб зібрати лише пакети для Plasma, GNOME та Cinnamon, встановіть Python 3 і `glib-compile-schemas`, а потім виконайте

```sh
python3 Desktop/shells/package.py build/shells
```

## macOS

Оригінальна версія [Khreptus/ua-alert-widget](https://github.com/Khreptus/ua-alert-widget) містить застосунок у рядку меню, сирену для обраного міста та віджети WidgetKit. Завантажте [UA-Alert.dmg](https://github.com/Khreptus/ua-alert-widget/releases/latest/download/UA-Alert.dmg), відкрийте образ і перетягніть **UA Alert** у «Програми». Дозвольте сповіщення, щоб отримувати банери. Докладніше у [випусках для macOS](https://github.com/Khreptus/ua-alert-widget/releases/latest).

Збірка macOS використовує XcodeGen з [конфігурацією проєкту](project.yml). [GitHub Actions](.github/workflows/build.yml) генерує проєкт, збирає застосунок і публікує образ диска після змін коду в `main`.
