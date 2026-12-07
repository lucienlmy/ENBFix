# ENBFix

Makes **ENBSeries** work again in **GTA V Legacy** after the update that broke it.

*Возвращает работу **ENBSeries** в **GTA V Legacy** после обновления, из-за которого ENB перестал загружаться.*

[![Download](https://img.shields.io/badge/Download_/_Скачать-ENBFix.asi-2ea44f?style=for-the-badge)](https://github.com/w0rldgeek/ENBFix/releases/latest/download/ENBFix.asi)

**GTA V Legacy (DX11), Story Mode only / только сюжетный режим.** Tested on / Проверено на версии 1.0.3889.0. Not for / Не для Enhanced, GTA Online, FiveM or RAGE:MP.

[Steam installation guide / Пошаговая установка в Steam](https://steamcommunity.com/sharedfiles/filedetails/?id=3852244590)

**English** · [Русский](#русский)

---

## English

> ENBFix does not include ENB. Download ENBSeries itself from the official site: <http://enbdev.com/download_mod_gta5.htm>.

### Why ENB stopped working

ENBSeries for GTA V is a proxy `d3d11.dll` that you put in the game folder. The game used to load `d3d11.dll` by name only, so Windows looked next to `GTA5.exe` first and found ENB.

After one of the GTA V Legacy updates the game loads DirectX by its **full path**: `C:\Windows\System32\d3d11.dll`. The game folder is no longer searched, so ENB's `d3d11.dll` is simply never loaded. There is no error: the game starts as usual, just without ENB (no ENB text in the corner, `Shift+Enter` does nothing).

### What ENBFix does

1. It is loaded by the ASI loader when the game starts.
2. It loads ENB (`d3d11.dll` from the game folder) right away, the way the game itself used to.
3. It hooks `LoadLibraryExW`: when the game asks for the system `C:\Windows\System32\d3d11.dll`, it gets the already loaded ENB instead.
4. When ENB itself asks for the real DirectX, it gets the system `d3d11.dll` unchanged.
5. In 1.2 other modules explicitly requesting system DirectX receive it by default. In 1.2 only the Social Club temporary D3D11 window is routed around ENB at swap-chain creation. Ordinary swap chains remain on the ENB path.
6. It writes a detailed log, `ENBFix.log`, next to `GTA5.exe`.
7. If ScriptHookV is installed, it shows an in-game notification "Patched by bezsonnica" 3 seconds after loading, so you can see the plugin is working.

ENBFix does not modify any game files. To disable it, just delete `ENBFix.asi`.

### Requirements

- **GTA V Legacy** (DirectX 11). Tested on version 1.0.3889.0.
  The **Enhanced** edition is not supported: it runs on DirectX 12, while ENB for GTA V is built for DirectX 11.
- **An ASI loader**: `dinput8.dll` from [ScriptHookV](http://www.dev-c.com/gtav/scripthookv/) or [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader). Without it `ENBFix.asi` is not loaded.
- **ENBSeries for GTA V** from <http://enbdev.com/download_mod_gta5.htm> (`d3d11.dll`, `d3dcompiler_46e.dll`, `enblocal.ini`, `enbseries.ini` and so on), or any preset based on it.

### Installation

1. Install ENBSeries (or a preset) into the game folder as usual, so that ENB's `d3d11.dll` is next to `GTA5.exe`.
2. Make sure an ASI loader (`dinput8.dll`) is installed.
3. Download `ENBFix.asi` from [Releases](../../releases) and put it in the game folder next to `GTA5.exe`.
4. Start the game. If everything works, the ENB text appears in the top left corner and `Shift+Enter` opens the ENB menu.

### Limitations

- Story Mode only. **Do not use it in GTA Online**, FiveM or RAGE:MP: mods in online play can get you banned.
- GTA V Legacy (DX11) only, not Enhanced.
- A future game update may change how DirectX is loaded again, and the plugin may stop working.
- ENBFix does nothing if there is no `d3d11.dll` in the game folder (this is written to the log).

### Troubleshooting

1. Delete `ENBFix.asi` and check whether the game starts without it.
2. Check `ENBFix.log` for `ENB loaded` and routing decisions with caller and reason. The previous run is in `ENBFix.previous.log`.
3. Open an [issue](../../issues) and attach `ENBFix.log`, plus `ScriptHookV.log` and `ReShade.log` if you have them.

### Building from source

The experimental window filter is enabled by default. To reproduce the earlier loader-only behavior, set `RouteSocialClubWindow=0` under `[Compatibility]`. For comparison with the old routing, set `LegacyExportHooks=1` under `[Compatibility]` in `ENBFix.ini` beside GTA5.exe. In default mode, optional `[Routes]` entries such as `Example.asi=enb` or `Example.dll=system` override intercepted explicit system D3D11 loads by caller filename. Restart after editing.

`CONFLICT` records a known incompatible exporter pair observed loaded. `CONFLICT RISK` records possible overlapping hooks. Checks at observed ASI loads and the optional ScriptHookV notification cannot identify every hook or determine which effects reached an exported video.

You need MinGW-w64 (x86_64). [MinHook](https://github.com/TsudaKageyu/minhook) is included in `third_party/minhook`.

```sh
git clone https://github.com/w0rldgeek/ENBFix.git
cd ENBFix
make            # Linux: x86_64-w64-mingw32-gcc
# make CC=gcc   # Windows, MSYS2 MinGW64 shell
```

### Author and license

Author: **w0rldgeek**. Licensed under [CC BY-NC-SA 4.0](LICENSE): free to share and modify with credit to the author; selling it or passing it off as your own is not allowed.
Uses [MinHook](https://github.com/TsudaKageyu/minhook) (BSD 2-Clause).
ENBSeries belongs to Boris Vorontsov ([enbdev.com](http://enbdev.com)); its license forbids redistributing ENB as part of other packages, so it is not included in this repository.

---

## Русский

> ENBFix не содержит ENB. Сам ENBSeries скачивайте с официального сайта: <http://enbdev.com/download_mod_gta5.htm>.

### Почему ENB перестал работать

ENBSeries для GTA V устроен как подменный `d3d11.dll`, который кладётся в папку игры. Раньше игра загружала `d3d11.dll` просто по имени, Windows сначала искала его рядом с `GTA5.exe` и находила ENB.

После одного из обновлений GTA V Legacy игра стала загружать DirectX **по полному пути**: `C:\Windows\System32\d3d11.dll`. Поиск в папке игры больше не выполняется, поэтому `d3d11.dll` от ENB просто никогда не загружается. Никаких ошибок нет: игра запускается как обычно, но без ENB (не появляется надпись ENB в углу, не работает `Shift+Enter`).

### Что делает ENBFix

1. Загружается через ASI Loader при старте игры.
2. Сразу загружает ENB (`d3d11.dll` из папки игры), как это раньше делала сама игра.
3. Перехватывает `LoadLibraryExW`: когда игра просит системный `C:\Windows\System32\d3d11.dll`, она получает уже загруженный ENB.
4. Сам ENB, когда обращается к настоящему DirectX, получает системный `d3d11.dll` без подмены.
5. В 1.2 сторонние модули, явно запросившие системный DirectX, по умолчанию получают его. В 1.2 при создании цепочки показа только временное D3D11-окно Social Club направляется в системный DirectX. Игровая цепочка остаётся на пути ENB.
6. Пишет подробный журнал `ENBFix.log` рядом с `GTA5.exe`.
7. Если установлен ScriptHookV, через 3 секунды после загрузки показывает в игре уведомление «Patched by bezsonnica», чтобы было видно, что плагин работает.

Файлы игры ENBFix не изменяет. Чтобы его отключить, достаточно удалить `ENBFix.asi`.

### Требования

- **GTA V Legacy** (DirectX 11). Проверено на версии 1.0.3889.0.
  Версия **Enhanced** не подходит: она работает на DirectX 12, а ENB для GTA V рассчитан на DirectX 11.
- **ASI Loader**: `dinput8.dll` из [ScriptHookV](http://www.dev-c.com/gtav/scripthookv/) или [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader). Без него `ENBFix.asi` не загрузится.
- **ENBSeries для GTA V** с <http://enbdev.com/download_mod_gta5.htm> (файлы `d3d11.dll`, `d3dcompiler_46e.dll`, `enblocal.ini`, `enbseries.ini` и т.д.) или любой пресет на его основе.

### Установка

1. Установите ENBSeries (или пресет) в папку игры как обычно, чтобы `d3d11.dll` от ENB лежал рядом с `GTA5.exe`.
2. Убедитесь, что установлен ASI Loader (`dinput8.dll`).
3. Скачайте `ENBFix.asi` со страницы [Releases](../../releases) и положите его в папку игры рядом с `GTA5.exe`.
4. Запустите игру. Если всё работает, в левом верхнем углу появится надпись ENB, а `Shift+Enter` откроет меню ENB.

### Ограничения

- Только одиночная игра (Story Mode). **Не используйте в GTA Online**, а также в FiveM / RAGE:MP: модификации в онлайне могут привести к бану.
- Только GTA V Legacy (DX11), не Enhanced.
- Новое обновление игры может снова поменять способ загрузки DirectX. В этом случае плагин может перестать работать.
- ENBFix ничего не делает, если в папке игры нет `d3d11.dll` (это будет записано в журнале).

### Если что-то не работает

1. Удалите `ENBFix.asi` и проверьте, запускается ли игра без него.
2. В `ENBFix.log` ищите `ENB loaded`, вызывающий модуль и причину выбора DLL. Предыдущий запуск сохраняется в `ENBFix.previous.log`.
3. Создайте [issue](../../issues) и приложите `ENBFix.log`, а также `ScriptHookV.log` и `ReShade.log`, если они есть.

### Сборка из исходников

В 1.2 INI не нужен. Чтобы повторить режим предыдущей тестовой сборки без фильтра окон, задайте `RouteSocialClubWindow=0` в секции `[Compatibility]`. Для сравнения со старой маршрутизацией добавьте `LegacyExportHooks=1` в секцию `[Compatibility]` файла `ENBFix.ini` рядом с GTA5.exe. В новом режиме секция `[Routes]` принимает точные имена модулей, например `Example.asi=enb` или `Example.dll=system`. Правило действует только на перехваченные явные запросы системного D3D11. Изменения вступают в силу после перезапуска.

`CONFLICT` означает, что одновременно обнаружены экспортёры с известной несовместимостью. `CONFLICT RISK` отмечает возможное пересечение перехватов. Проверки после замеченной загрузки ASI и при уведомлении ScriptHookV не определяют, попали ли эффекты в видео. Для разбора экспорта приложите также лог экспортёра.

Нужен MinGW-w64 (x86_64). [MinHook](https://github.com/TsudaKageyu/minhook) лежит в папке `third_party/minhook`.

```sh
git clone https://github.com/w0rldgeek/ENBFix.git
cd ENBFix
make            # Linux: x86_64-w64-mingw32-gcc
# make CC=gcc   # Windows, оболочка MSYS2 MinGW64
```

### Автор и лицензия

Автор: **w0rldgeek**. Лицензия [CC BY-NC-SA 4.0](LICENSE): можно бесплатно распространять и изменять с указанием автора, продавать и выдавать за своё запрещено.
Используется [MinHook](https://github.com/TsudaKageyu/minhook) (BSD 2-Clause).
ENBSeries принадлежит Boris Vorontsov ([enbdev.com](http://enbdev.com)), его лицензия запрещает распространять ENB в составе других сборок, поэтому он в этот репозиторий не входит.
