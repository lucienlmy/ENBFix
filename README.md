<p align = "center"><img width="300" height="300" alt="image" src="https://github.com/user-attachments/assets/53ddebf6-9f36-4567-8095-61a43e5fe884" /> </p>

# ENBFix

Makes **ENBSeries** work again in **GTA V Legacy** after the update that broke it.

*Возвращает работу **ENBSeries** в **GTA V Legacy** после обновления, из-за которого ENB перестал загружаться.*

[![Download](https://img.shields.io/badge/Download_/_Скачать-ENBFix.asi-2ea44f?style=for-the-badge)](https://github.com/w0rldgeek/ENBFix/releases/latest/download/ENBFix.asi)

**GTA V Legacy (DX11), Story Mode only / только сюжетный режим.** Tested on / Проверено на версии 1.0.3889.0. Not for / Не для Enhanced, GTA Online, FiveM or RAGE:MP.

**1.2.1:** Fixes startup on Epic Games Launcher. Tested on Epic and Steam. / Исправляет запуск на Epic Games Launcher. Проверено на Epic и Steam. [Release notes / Что нового](https://github.com/w0rldgeek/ENBFix/releases/tag/1.2.1)

[Steam installation guide / Пошаговая установка в Steam](https://steamcommunity.com/sharedfiles/filedetails/?id=3852244590)

**English** · [Русский](#русский)

---

## English

> ENBFix does not include ENB. Download ENBSeries itself from the official site: <http://enbdev.com/download_mod_gta5.htm>.

### Why ENB stopped working

ENBSeries for GTA V is a proxy `d3d11.dll` that you put in the game folder. The game used to load `d3d11.dll` by name only, so Windows looked next to `GTA5.exe` first and found ENB.

After one of the GTA V Legacy updates the game loads DirectX by its **full path**: `C:\Windows\System32\d3d11.dll`. The game folder is no longer searched, so ENB's `d3d11.dll` is simply never loaded. There is no error: the game starts as usual, just without ENB (no ENB text in the corner, `Shift+Enter` does nothing).

### What ENBFix does

ENBFix waits until GTA V Legacy creates its main window, then loads ENB from the game folder. The launcher's temporary windows continue to use Windows' DirectX. ENBFix does not modify any game files.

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

**Updating to 1.2.1:** Replace only `ENBFix.asi`. An `ENBFix.ini` file is not required. Keep your ENB configuration files.

### Limitations

- Story Mode only. **Do not use it in GTA Online**, FiveM or RAGE:MP: mods in online play can get you banned.
- GTA V Legacy (DX11) only, not Enhanced.
- A future game update may change how DirectX is loaded again, and the plugin may stop working.
- ENBFix does nothing if there is no `d3d11.dll` in the game folder (this is written to the log).

### Troubleshooting

1. Delete `ENBFix.asi` and check whether the game starts without it.
2. Check `ENBFix.log` for `ENB loaded` and `GAME WINDOW route=ENB`. The previous run is in `ENBFix.previous.log`. The 1.2.1 release may identify itself as `1.2-direct-export-test` in the log.
3. Open an [issue](../../issues) and attach `ENBFix.log`, plus `ScriptHookV.log` and `ReShade.log` if you have them.

### Building from source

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

ENBFix загружает ENB из папки игры в момент создания главного окна GTA V Legacy. Временные окна лаунчера продолжают использовать системный DirectX. ENBFix не меняет файлы игры.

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

**Обновление до 1.2.1:** замените только `ENBFix.asi`. Файл `ENBFix.ini` не нужен. Файлы настроек самого ENB оставьте как есть.

### Ограничения

- Только одиночная игра (Story Mode). **Не используйте в GTA Online**, а также в FiveM / RAGE:MP: модификации в онлайне могут привести к бану.
- Только GTA V Legacy (DX11), не Enhanced.
- Новое обновление игры может снова поменять способ загрузки DirectX. В этом случае плагин может перестать работать.
- ENBFix ничего не делает, если в папке игры нет `d3d11.dll` (это будет записано в журнале).

### Если что-то не работает

1. Удалите `ENBFix.asi` и проверьте, запускается ли игра без него.
2. В `ENBFix.log` ищите `ENB loaded` и `GAME WINDOW route=ENB`. Лог предыдущего запуска сохраняется в `ENBFix.previous.log`. В логе сборка 1.2.1 может называться `1.2-direct-export-test`.
3. Создайте [issue](../../issues) и приложите `ENBFix.log`, а также `ScriptHookV.log` и `ReShade.log`, если они есть.

### Сборка из исходников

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
