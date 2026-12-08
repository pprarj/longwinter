# Longwinter

A survival mod for Skyrim Special Edition. Original work, not a fork.

Longwinter adds a temperature and exposure system to Skyrim: insulation and wind as
separate properties, wet clothing that loses warmth, recovery that takes as long as the
exposure, and camps to stop and recover in. It carries on the legacy of Frostfall and
Campfire with a new approach.

Download: https://www.nexusmods.com/skyrimspecialedition/mods/194929

**Status: 1.0 released on [Nexus Mods](https://www.nexusmods.com/skyrimspecialedition/mods/194929).**

## License

**GPL-3.0.** See [LICENSE](LICENSE).

The license covers **the code in this repository**. It does not cover the mod's art
assets - meshes, textures, sounds - which are not distributed here and carry their own
terms, stated on the mod's release page.

## What is in this repository, and what is not

This repository holds **source**. It is not a copy of the installed mod.

```
Scripts/Source/     Papyrus source (.psc)
plugin-skse/        the SKSE plugin (C++)
SKSE/Plugins/       configuration templates the build deploys
```

**What is not here, on purpose:**

- **Compiled output** - `.pex`, `.dll`, `.esp`. Those are built from what is here; a
  release archive carries them, this repository does not.
- **Development records** - design notes, phase logs, decision history. They live in a
  separate private repository. Their absence is not an accident and it is not a gap: they
  are working material, and the code stands on its own.

If you are reading the code to learn from it or to build on it, everything you need is
here. If something is missing that you actually need to build, that is a defect - say so.

## For other mods: the marker effects

Longwinter puts up to three invisible abilities on the player, so that animation mods
(Open Animation Replacer conditions), scripts and dialogue can react to how the player
feels without reading Longwinter's internals. They have no icon, no text and no magnitude,
and they never show in the active effects menu. Test for the **magic effect** with
`HasMagicEffect`; the ability that carries it is listed for scripts that prefer `HasSpell`.

| Marker | Magic effect (EditorID, local id) | Ability (EditorID, local id) | On | Off |
|---|---|---|---|---|
| feels cold | `LW_EffectMarkerFeelsCold`, `8BB` | `LW_AbilityMarkerFeelsCold`, `8BC` | the thermometer reads -10 or lower **and** the body is below zero (the Cool stage or colder) | the thermometer reads above -7, or the body reaches 2 |
| feels hot | `LW_EffectMarkerFeelsHot`, `8BD` | `LW_AbilityMarkerFeelsHot`, `8BE` | the body is at the Warm stage or hotter, or the thermometer reads 25 or higher | neither holds (the reading drops below 22) |
| soaked | `LW_EffectMarkerSoaked`, `8BF` | `LW_AbilityMarkerSoaked`, `8C0` | the clothing's water reaches 0.73 | it drops below 0.68 |

All of them live in `Longwinter_Core.esp` (a light plugin; the local ids above are what an
OAR condition writes in `formID`). The thermometer is the number the on-screen widget
shows: the place as the body feels it, on Longwinter's scale. The gap between "on" and
"off" is there so a marker does not flicker at the edge.

**Feels cold and feels hot are never on together.** If both would hold in the same
update, the body decides: below zero it is cold, otherwise hot. The place alone does not
make the player feel cold: a warm body walking out into the snow is not cold yet.

The thresholds and the gaps are settings (`[Marcadores]` in `SKSE/Plugins/Longwinter.user.ini`),
and `bMarcadores = 0` turns the three off. **The EditorIDs and local ids are fixed**: a
release that changes one breaks every mod that reads it, so they will not change.

## Building

See [DEVELOPMENT.md](DEVELOPMENT.md).

## Contributing

Issues and patches are welcome. Because the development history lives elsewhere, a pull
request is judged on the code alone - explain the why in the description rather than
assuming shared context.
