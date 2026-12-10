# CLAUDE.md — SAOMMO

@AGENTS.md

SAOMMO: open-source VR MMORPG, Unreal Engine 5.8, C++. Live code is in `SAOMMOnew/`.

## Reading policy (saves tokens)

Read a band only when the task needs it. Do not read all of them up front.

| Task | Read |
|---|---|
| Any code change | Band 6 §10 (before changing), §19/§20 (verification) |
| Vision, scope questions | Band 1 (`projekt-ki-promts-1-of-6`, **repo root only**, no copy elsewhere) |
| Architecture, VR, input, networking | Band 2 |
| Gameplay, combat, death/respawn | Band 3 |
| World, levels, test arena | Band 4 in `SAOMMOnew/ki integration/` (the root copy is stale) + `Docs/World/` |
| Art, materials, textures | Band 5 |
| Lore, names | Band 7 + `Docs/World/terminology.md` (never guess `open-questions.md`) |

Bands 2, 3, 5-9 live in `SAOMMOnew/ki integration/` (byte-identical copy in the root).
Do not read `ULTRA-PROMPT.md`, `OVERNIGHT-*.md` or `ASSET-LICENSES.csv` unless the task is about them.

## Code map (`SAOMMOnew/Source/SAOMMOnew/`)

`Core/ Character/ Combat/ Input/ VR/ Enemies/ Interaction/ Inventory/ Progression/ UI/ World/ Tests/`
`Variant_*/` = template variants, do not extend.
Open only the folder the task touches. Do not open `.uasset` / `.umap`.

## Build

- Standard: `SAOMMOnew/Scripts/RunAutomation.ps1` (calls the engine `Build.bat`, editor closed).
- Live Coding only for function-body changes. It cannot handle `.Build.cs`, new `UCLASS`/reflection or header changes that add reflected members.
- Changes to `.Build.cs`, `Target.cs`, `.uproject` or engine plugins: stop and ask before building.
- No installations without asking.
- Check `git status` first. Never touch uncommitted files that are not part of your task (other tools may be working in the same tree).

## Logs

For runtime proof read `SAOMMOnew/Saved/Logs/` with grep or tail, never the whole file.

## Working style

- Reply in German. Code, comments and commit messages in English.
- Plan in five bullets for anything bigger than one file, then implement.
- Report only changed files plus one line each. No summary files (Band 6 §17).
- Quote only the relevant lines of build logs.
- One logical change per commit.
