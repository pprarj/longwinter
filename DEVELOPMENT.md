# Building Longwinter

This repository holds source only. Building it produces the files a release archive
carries; it does not produce an installed mod on its own.

## Papyrus

`Scripts/Source/*.psc` compiles with the Papyrus compiler that ships with the Creation
Kit. The compiler needs three things: this repository's source folder, and the game's own
script sources, which are not redistributable and therefore not here.

```
PapyrusCompiler.exe <script or folder> ^
  -f="TESV_Papyrus_Flags.flg" ^
  -i="<this repo>\Scripts\Source;<Skyrim>\Data\Scripts\Source;<Skyrim>\Data\Source\Scripts" ^
  -o="<where you want the .pex>"
```

**The two game paths differ between installs and between game versions**, which is why
they are written as placeholders rather than committed as a script. On a Steam install
they are usually under
`steamapps\common\Skyrim Special Edition\Data\`, and the Creation Kit puts the vanilla
sources in one of the two depending on how it was installed - check which one exists.

If the mod grows a dependency on another framework's scripts, that framework's
`Scripts\Source` joins the `-i=` list. The list is order-independent and the separator is
`;`.

## The SKSE plugin

`plugin-skse/` builds `Longwinter.dll` with CMake and Visual Studio 2022 against
CommonLibSSE-NG, which is a git submodule:

```
git submodule update --init --recursive
```

The other libraries come from vcpkg in manifest mode (`plugin-skse/vcpkg.json`): DirectXTK
(the temperature bar is drawn with it), rapidcsv and spdlog. Point `VCPKG_ROOT` at your vcpkg
checkout. If you configure from a Visual Studio developer prompt, set `VCPKG_ROOT` **after**
opening it: the prompt sets its own bundled vcpkg and overwrites a value set before.

```
cmake -S plugin-skse -B plugin-skse/build --preset vs2022-windows -DLONGWINTER_OUTPUT_FOLDER=
cmake --build plugin-skse/build --config Release
plugin-skse\build\Release\LongwinterTests.exe
```

**Where the `.dll` goes.** After the build, a copy step writes `Longwinter.dll` to
`LONGWINTER_OUTPUT_FOLDER` (a CMake variable, or an environment variable of the same name).
Left unset, it is `../../SKSE/Plugins` relative to `plugin-skse/` - the mod folder this
repository sits in during development. **Set it empty, as above, to build without copying
anywhere**: the `.dll` stays in `build/Release/`. Set it to a folder of your own to have
each build land there.

**Tests.** `LongwinterTests` builds the pure simulation core (thermal model, clothing,
shelter, settings catalog, ini reader and writer) **without** CommonLibSSE-NG and runs in
well under a second. A test that fails to compile for want of a game header is the
intended behavior: what it tried to include does not belong in the core.

**SKSE Menu Framework provides the in-game menus.** `plugin-skse/extern/SKSEMenuFramework/` holds its
consumer header (see the `README.txt` there for origin and license). It resolves every
call at run time, so building needs no library from it, and at run time the settings
pages appear in its Mod Control Panel only when the framework is installed. The DLL can
still load without it, and settings in `Longwinter.user.ini` still apply. SkyUI enables
the warmth tooltip in its Inventory. The packaged
`Longwinter.example.ini` documents the keys. The runtime reads the personal
file, or a preserved `Longwinter.ini` from a 1.0 installation until migrated.

## Papyrus dependencies

`LongwinterCastTime.psc` calls Lodestone. Add Lodestone's `Scripts\Source` to the
`-i=` list. `Longwinter.psc` is the public API. `LW_Settings.psc` retains native
bindings for compatibility with existing saves. Both can compile without Lodestone
and require the Longwinter DLL at runtime.

## What the original development tree does differently, and why you do not need it

Development happens inside a Mod Organizer 2 instance, where this repository sits inside
the mod folder and the compiler writes `.pex` up into it, so the game loads a build
immediately. That arrangement is convenient and entirely optional: it is one way of
pointing `-o=` and nothing in the source depends on it.

You do not need Mod Organizer, that layout, or any of those paths to build this.
