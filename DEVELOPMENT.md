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

`plugin-skse/` is empty until the mod needs native code. When it exists, it builds with
CMake against CommonLibSSE-NG, and the build writes the `.dll` where you point it rather
than into this repository - compiled output is not versioned here.

## What the original development tree does differently, and why you do not need it

Development happens inside a Mod Organizer 2 instance, where this repository sits inside
the mod folder and the compiler writes `.pex` up into it, so the game loads a build
immediately. That arrangement is convenient and entirely optional: it is one way of
pointing `-o=` and nothing in the source depends on it.

You do not need Mod Organizer, that layout, or any of those paths to build this.
