# Longwinter

A survival mod for Skyrim Special Edition. Original work, not a fork.

> **This section is deliberately short and the author fills it before the repository goes
> public.** One or two sentences: what the mod does, and for whom. Everything below
> describes the code; this line says what the code is for.

**Status: early development.** Nothing here is released yet, and the layout below is in
place before the first line of the mod exists.

## License

**GPL-3.0.** See [LICENSE](LICENSE).

The license covers **the code in this repository**. It does not cover the mod's art
assets - meshes, textures, sounds - which are not distributed here and carry their own
terms, stated on the mod's release page.

## What is in this repository, and what is not

This repository holds **source**. It is not a copy of the installed mod.

```
Scripts/Source/     Papyrus source (.psc)
plugin-skse/        the SKSE plugin (C++), if and when the mod grows one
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

## Building

See [DEVELOPMENT.md](DEVELOPMENT.md).

## Contributing

Issues and patches are welcome. Because the development history lives elsewhere, a pull
request is judged on the code alone - explain the why in the description rather than
assuming shared context.
