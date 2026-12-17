# SAOMMO — ADR-018: Gear upgrade at the anvil (where the state lives)

**Date:** 2026-12-17
**Status:** Active
**Builds on:** ADR-015 (ADOPT order #1 "Gear upgrade"), ADR-012 (naming), ADR-017b (per-commit compile state)
**Bands:** B3 §12 (progression), B3 §13/§14 (inventory/items), B3 §6 (interaction), B2 §15 (save), B6 §15 (Decision Log)

## Context

ADR-015 made gear upgrade the first adopted backlog item: *"spend materials + herbs at a Klingenhof anvil to raise sword DMG +1 — gives Material items their first sink"*. Four existing facts had to be respected instead of worked around:

1. `EItemType::Material` is declared but nothing in gameplay consumes it (the reason the item was adopted in the first place).
2. Damage is read at hit time from `ASword::Damage` (`CombatComponent.cpp:178/181/186`); there is no weapon *item instance*, and the sword is re-spawned with defaults on every death.
3. The only interaction abstraction is `UInteractionComponent`'s eye trace, which hard-casts `AItemPickup` — there is no interface, no registry, and **`AVRCharacter` has no interaction path at all**.
4. `UPlayerSaveGame` has no version field and no migration logic; missing properties deserialize to their C++ defaults.

## Decisions

### A — The upgrade level is progression state, not weapon state

`UProgressionComponent::SwordUpgradeLevel` (int32, default 0) is the single source of truth, saved as `UPlayerSaveGame::SwordUpgradeLevel` next to `Level`/`Experience`. The anvil, the sword and the controller all read/write that one field.

*Rejected:* storing the level on the anvil (two anvils could disagree, and the state would not survive `LoadProgress`), storing a modified `Damage` value (it would be lost when the sword re-spawns on death), and a new component (Band 6 §11: no parallel data path).

### B — The sword derives its damage; it does not own the upgrade

`ASword::ApplyUpgrade(int32)` captures the designer value as `BaseDamage` on the first call and then sets `Damage = BaseDamage + level` (clamped to the existing 0..1000 range). Re-applying the same level is a no-op, a *lower* level re-derives instead of accumulating, and a level of 0 restores the base. `CombatComponent` is untouched — it keeps reading `Sword->Damage`.

`APlayerCharacter::ApplySwordUpgrade()` is the glue: called after the sword spawns in `BeginPlay` and again in `LoadProgress`. With no sword yet (bare test world) it is a documented no-op.

### C — The anvil resolves through the existing interaction pattern

`InteractionComponent::Interact()` gained one `else if (AAnvil*)` branch exactly like the `AItemPickup` branch above it. *Rejected:* introducing an `IInteractable` interface now — that would mean rewriting the working pickup path (Band 6 §11) to serve one new actor. `OnInteraction` stays unused as before.

### D — Price and atomicity

Defaults on the `AAnvil` CDO (all `EditAnywhere`, tunable at F5): **3 × `IronScrap` + 1 × `HealthHerb` → +1 damage**, repeatable, no cap yet. Every ingredient is checked *before* anything is removed, so a refused upgrade spends nothing; the removal counts are re-checked and rolled back before a level is granted.

### E — The material source is three placed pickups, not a loot table

`EItemType::Material` had no source in the level, which would have made the feature unplayable (Band 1). `Content/Python/upgrade_station_pass.py` places 3 × `IronScrap ×1` (2 in the Grauwaldrand combat band, 1 at the Ruine approach so the price spans Low → Medium threat tier). A drop table was **not** invented: PROJECT-STATE P04 "Beutetabelle" is blocked on a D13 design approval.

`AItemPickup::Configure` grew two defaulted parameters (`Type`, `DisplayName`) so a script can place a Material pickup; existing 2-argument callers behave exactly as before.

### F — Old saves keep working without a version field

The new field defaults to 0, and UE's SaveGame serialization leaves absent properties at their C++ defaults — a save written before this ADR loads as "no upgrade". No `SaveVersion` was introduced (that belongs with the first real migration, not with an additive field).

### G — What is NOT claimed

* **Desktop E only.** `AVRCharacter` has no `UInteractionComponent`, no interact action and no HUD focus prompt — that gap predates this work and applies to pickups as well. VR support for the anvil is blocked on the VR interaction path, not on this feature.
* **Singleplayer, no replication.** Like every other component in the project (PROJECT-STATE: all live components `SetIsReplicatedByDefault(false)`, no server RPCs), the anvil and the upgrade run on the local game thread. When multiplayer becomes a real target, `TryUpgrade` must move behind an authority check — noted here so nobody mistakes the current code for a network-ready transaction.
* The **E-press itself** is not covered by an automation test: the eye trace has no line-trace query in the bare test world (documented in `SAOMMOInteractTests`). The four new tests cover the price, the derivation and the save roundtrip.
* The anvil is an engine cube dressed with `MI_PracticeBlade` — a blockout proxy, same treatment the rack/barrel/bench got before #24.
* **BaseDamage is captured lazily on the first `ApplyUpgrade`.** A future system that writes `Damage` directly at runtime (temporary buff, enchantment) would have that write overwritten by the next upgrade apply. No such writer exists today (verified: only the CDO/tests set `Damage`), and the right fix when one arrives is an explicit buff pipeline, not a second capture.

### H — External review (ChatGPT, 2026-12-17) — checked, not copied

An outside review flagged three risks. All three were checked against the code instead of being taken at face value:

1. *"Material spend is not transactional (check-then-remove + rollback can fail)."* — **Rejected for this codebase.** There are no capacity or stack limits to fail a rollback against (S10 audit: capacity FEHLT, stacking unbounded), `OnInventoryChanged` has no C++ listener that could re-enter and mutate the inventory, and the game is single-threaded: the pre-check, both removals, the post-check and the level grant run in one uninterrupted call. The rollback branch is defensive code for an unreachable path, kept because it is cheap.
2. *"No multiplayer/authority protection."* — **Accepted as documentation, not code** (see §G). Implementing authority now would be premature; the project is an explicitly singleplayer vertical slice.
3. *"BaseDamage capture is sensitive to runtime changes."* — **Accepted as a documented limitation** (see §G). No action until a system actually mutates `Damage` after spawn.

## Verification

* `Build.bat SAOMMOnewEditor Win64 Development → Result: Succeeded`
* Tests: `SAOMMOnew.Upgrade.AnvilBuysLevelAndSpendsIngredients`, `.AnvilRefusesShortIngredients`, `.SwordDamageDerivesFromUpgradeLevel`, `.SwordUpgradeSaveRoundtrip` (plus the untouched 18)
* Headless placement readback `Saved/UpgradeStationResult.txt` `success=True` (anvil `BlockAll`/`QUERY_AND_PHYSICS`, 3 pickups `ItemType.MATERIAL`)
* Visual: `Saved/Screenshots/zone4_klingenhof_anvil.png`

## Open (deliberately)

Canon name for `IronScrap` (`Docs/World/open-questions.md`), a real anvil mesh, a cap on repeatable upgrades, and the VR interaction path.

## Revert

Delete `Anvil.h/.cpp`, the `InteractionComponent` branch, `ApplyUpgrade`/`ApplySwordUpgrade` and the script; the `SwordUpgradeLevel` fields can stay (harmless at 0) or be dropped with the save field in one commit. No balance, lore or visual direction changes beyond the blockout proxy.
