# SAOMMO — ADR-019: Player key rebindings (where the keys live)

**Date:** 2026-12-17
**Status:** Active
**Builds on:** ADR-014 (content triage / input fallback), ADR-017 (VR scope), ADR-018 (review discipline), Band 6 §10/§19 (decision log)
**Bands:** B2 §15 (input), B3 §11 (UI focus), B6 §15/§19 (decision log / verify)

## Context

The input audit (`Content/Python/input_audit.py`, `Saved/InputAudit.txt`) confirmed that all seven actions have at least one key — but every key was hardcoded:

1. `AMainPlayerController::BuildFallbackMapping()` mapped `SpaceBar`, `LeftMouseButton`, `V`, `E`, `I` (plus the WASD/Mouse2D axes) as literals, and this fallback is the **live** path: the native `DefaultMappingContexts` CDO is empty and the content IMCs are unreachable (stale `CoreRedirects` in `Config/DefaultEngine.ini:116–131` point at NewName packages that do not exist on disk — untouched here, see §G).
2. Sprint was hardcoded twice: `APlayerCharacter::EnsureSprintMapping()` and `AVRCharacter::EnsureSprintMapping()` both called `MapKey(..., EKeys::LeftShift)`.
3. `Escape` (pause) and `C` (character creator) are consumed directly in `AMainPlayerController::InputKey`.
4. **`IA_Interact` carries two purposes**: `E` interacts with the world, `I` toggles the inventory, and `APlayerCharacter::OnInteract` tells them apart with `WasInputKeyJustPressed(EKeys::I)` — a hardcoded key inside the routing logic, not just inside a mapping.
5. The settings screen (`UMainMenuWidget`, the "EINSTELLUNGEN" card) had video options only, and the project already has a persistence pattern to copy: `SAOMMORayTracing` (GConfig → user layer of `GEngineIni`, `Flush(false)`).

User request (2026-12-17): *all keys bound, and the controls changeable in the settings.*

## Decisions

### A — One registry, persisted with GConfig in the `GEngineIni` user layer

`Core/KeybindSettings.h/.cpp`, namespace `SAOMMOKeybinds`: a registry of `{Id, Label, Default}` rows plus `GetKey` / `SetKey` / `FindConflicts` / `ResetToDefaults` / `LoadFromConfig` / `SaveToConfig`, written to section `SAOMMO.Keybinds` — the exact mechanism `RayTracingSettings` uses, so the repo keeps one persistence idiom and the roundtrip is testable the same way.

*Rejected:* **`UEnhancedInputUserSettings` / player-mappable key profiles** — the native answer, but it requires every mapping context to carry `PlayerMappableKeySettings` and a key profile to be registered; this project's live contexts are built in C++ at runtime and would need that machinery added end-to-end for one settings screen (documented in §G instead of half-adopted). *Rejected:* `USaveGame` (a second persistence mechanism for one kind of data) and `GameUserSettings` (video-only by design).

### B — Six rebindable rows; movement, look and the two controller shortcuts stay fixed

Rows: **Sprint, Springen (Jump), Angriff, Interagieren, Inventar, Kamera wechseln**. Not rebindable: `IA_Move` (four keys + axis swizzle/negate modifiers), `IA_Look` (`Mouse2D` axis), `Escape` and `C` (both consumed by `InputKey` before any action could see them — binding them would silently do nothing, which `SetKey` refuses with `ESetKeyResult::InvalidKey`). The settings card states this in one line so the omission reads as a decision, not a bug.

No modifier combinations: a modifier key is an ordinary key here (LeftShift *is* the sprint default), so Shift/Ctrl/Alt can be bound alone but never as a chord. A `FKey` alone cannot represent a chord anyway.

### C — The inventory row stays on `IA_Interact`, but its key is no longer hardcoded

The inventory keeps its second `IA_Interact` mapping (occurrence 0 = interact key, occurrence 1 = inventory key) and `OnInteract` keeps routing by key state — only the compared key now comes from `SAOMMOKeybinds::GetKey("Inventory")`. One press therefore still flows through the tested `HandleInteractKey` path, and no new `InputAction` asset is needed.

*Rejected (from the external review):* a dedicated `IA_Inventory` action asset. It would remove the key-state check, but it needs a content asset (or a runtime-created action the pawn must bind), while the configured-key check delivers the same independence for the same code paths. Trade-off recorded rather than argued away.

**Hard rule:** the inventory key must be unique (`ESetKeyResult::InventoryConflict`), because it is detected by key state on a shared action — a duplicate would fire two actions from one press. Duplicates on the other rows are **allowed with a visible warning** in the menu (`FindConflicts`): the player may knowingly bind one key to two actions; nothing is silently unbound.

### D — Apply = mutate the code-built contexts in place, then one rebuild

`SAOMMOKeybinds::ApplyKeyToAction(Context, Action, Id, Occurrence)` rewrites `GetMapping(i).Key` (mutable reference, stable indices — the `BuildFallbackMapping` warning about dangling mapping references still applies), and `AMainPlayerController::RefreshKeybinds()` applies all rows plus the possessed pawn's sprint mapping and then calls `RequestRebuildControlMappings()` **once**. Enhanced Input re-reads the contexts live when it processes that request, so no context is re-registered.

`SetKey` persists *before* the apply runs, so a crash between the two leaves the config and not the RAM copy as the truth.

*Rejected:* mutating asset IMCs from `DefaultMappingContexts` — editing a content package in place risks a dirty/modified asset being saved, and those contexts are not the live path anyway (§G).

### E — Capture state machine, shared with the controller

The menu arms a row (`BeginCapture` → label becomes `TASTE DRÜCKEN ...`), and `NativeOnKeyDown` / `NativeOnMouseButtonDown` consume the next input:

| State | Behaviour |
| --- | --- |
| Idle | normal menu use |
| Capturing | next key or mouse button is committed; `Escape` cancels; focus loss, widget destruct and "SPIELEN" all clear the state |
| Committed | `SetKey` → `RefreshKeybinds` → status line (value, conflict warning, or rejection reason) |

A process-wide `SAOMMOKeybinds::SetCapturing(true)` flag makes `AMainPlayerController::InputKey` suspend its `Escape`/`C`/inventory shortcuts during the window, so a captured key can never also pause the game. The flag is cleared in `NativeConstruct` as a defensive reset — a stuck flag would otherwise swallow shortcuts.

Mouse buttons are bindable (Attack defaults to LMB); the mouse wheel is deliberately not (`OnMouseWheel` is a different event and nothing in the game binds it). Gamepad and VR-hand capture are out of scope (§G).

### F — Validation is centralized in `SetKey`

`UnknownBinding` (bad id), `InvalidKey` (invalid key, or the reserved `Escape`/`C`), `InventoryConflict` (routing-breaking duplicate). Config values that fail the same check on load fall back to the default instead of being applied, so a hand-edited ini cannot brick the controls. The UI only translates results into German status lines.

### G — What is NOT claimed

* **Only the code-built contexts are rebindable.** If `DefaultMappingContexts` ever gets a populated asset IMC, `RefreshKeybinds()` logs a warning and changes nothing (mutating content packages was rejected in §D). Today's live path is the fallback, so this is the path that matters.
* **VR follows only the sprint row** (both `EnsureSprintMapping` implementations read `GetKey("Sprint")` at build time). Motion-controller bindings are a separate device mapping, not extra keyboard keys — out of scope, as the external review also recommended.
* **Two HUD strings still name keys literally:** `EQUIPMENT  (E / I to close)` (`PlayerHudWidget.cpp:67`, `hud.equipment_title`) and the control-hints line (`PlayerHudWidget.cpp:212`, `hud.control_hints`) go stale the moment the interact/inventory rows are rebound. Both are pre-existing strings; reading the keys at runtime belongs to the string-inventory migration (#32), not to this change. **Closed 2026-12-18:** `UPlayerHudWidget::RefreshControlHints()` now builds both strings (and the `[E]` focus prefix) from `SAOMMOKeybinds`, called on tree build, construct and inventory open; test `SAOMMOnew.UI.HudControlHintsFollowKeybinds`. The remaining #32 work is only the DE/EN translation of those strings, not their key names.
* **No automation test presses a rebound key.** The four `SAOMMOnew.Input.*` tests cover the registry/defaults, the GConfig roundtrip + reserved keys, conflict policy, and the mapping mutation (including occurrence addressing). Proving that the rebuilt mapping *fires* the action needs a live input simulation the bare test world cannot drive (same gap class as the documented `SAOMMOInteractTests` trace gap).
  **Closed live 2026-12-19 (manual window test, not automation):** booted `L_StartingReach` in a window with `Inventory=F` planted, pressed `F` → `SAOMMO input: OnInteract fired, inventory-just-pressed=1` + `SAOMMO input: ToggleInventory ran, open=1`; pressing `I` afterwards produced no line (row now bound to `F`). The four automation tests above still exist; what remains open is only *automating* that press (same live-input gap). Caveat for reproduction: in an `UnrealEditor-Cmd -game` session the binding had to be planted in `Config/DefaultEngine.ini` — the user layer `Saved/Config/Windows{,Editor}/GEngineIni` did not take effect for the code-built mappings in that launch mode (observed, root cause not investigated; the in-game settings menu writes the user layer, so the shipped editor/game path needs a re-check when a settings-menu save has been made).
* **Stale `CoreRedirects` are untouched.** They keep `IMC_SAOMMO.uasset` / `BP_SAOMMO*` unladable but do not affect the code fallback; the cleanup (delete the redirects or recreate the packages) is its own row, not a prerequisite for rebinding.
* Capture state is a single global flag: correct for a single-player, game-thread game; a multiplayer or split-screen build would need it per local player.

### H — External review (ChatGPT, 2026-12-17) — checked, not copied

1. *"IA_Interact conflates two actions; a rebinding would not survive `WasInputKeyJustPressed(EKeys::I)`."* — **Accepted in adapted form:** the compared key now comes from the registry and the inventory row gets its own persisted binding (§C). The proposed `IA_Inventory` asset was **rejected** with the reasoning in §C.
2. *"Key capture is incomplete: mouse buttons, Escape, wheel, gamepad, VR."* — **Accepted:** `NativeOnMouseButtonDown` added, Escape cancels instead of binding, wheel excluded on purpose, gamepad/VR documented out of scope (§E/§G).
3. *"A captured key must not also trigger the game."* — **Accepted:** the widget consumes the event and the controller suspends its shortcuts behind the capture flag (§E).
4. *"Modifier keys and duplicate bindings need explicit rules."* — **Accepted:** no chords, modifiers bindable as ordinary keys, duplicates warned (not auto-unbound) with the inventory uniqueness exception (§B/§C).
5. *"GConfig in `GEngineIni` is not a player-profile layer; consider Enhanced Input User Settings."* — **Accepted as a documented trade-off** (§A); the native API needs mappable-key settings on the contexts this project builds in code.
6. *"CoreRedirects: leave them alone until the assets are audited."* — **Agreed independently** (§G).

## Verification

* `Build.bat SAOMMOnewEditor Win64 Development → Result: Succeeded`
* Tests: `SAOMMOnew.Input.KeybindDefaults`, `.KeybindPersistence`, `.KeybindConflicts`, `.KeybindContextMutation` plus the rendering-contract test `SAOMMOnew.UI.RebuildWidgetBuildsTreeBeforeFirstTakeWidget` — **28/28 grün** (Run `20261218-145919`, 5 Stufen GRUEN, Log-Scan 0 Verstöße)
* Input audit: `Content/Python/input_audit.py` → `Saved/InputAudit.txt` `success=True`, 7/7 actions with ≥1 key (defaults are unchanged by this row — the audit still matches the registry)
* Visual (PrintWindow, 1280×720 window / 1920×1080 viewport): menu complete and centered, HUD HP/Lv visible, inventory text 100% inside its panel, crosshair centroid (648,392) vs. target (648,391), pause + character creator render (screenshots in `Saved/Screenshots/`, not committed)
* Rendering root cause fixed across all six code-built widgets (`RebuildWidget` override — see PROJECT-STATE 2026-12-18): the tree must exist before the first `TakeWidget`, otherwise `RebuildWidget` falls back to an empty `SSpacer`.

## Open (deliberately)

Gamepad capture, VR-hand bindings, and the stale `CoreRedirects` cleanup. (The stale `E / I` HUD string was closed on 2026-12-18, see §G; the live "rebound key fires the action" check was closed 2026-12-19, see §G — it is a manual window test, automation of the key press is still open.)

CoreRedirects audit (2026-12-19): all 11 `PackageRedirects` OldName assets exist on disk, none of the NewName targets ever did (the content rename was reverted - ADR-014, Widerspruchstagebuch 13). The only references to the OldName packages live in legacy/template assets (`BP_SAOMMOGameMode.uasset`, `L_StartingReach_Ruine.umap`, `Lvl_ThirdPerson.umap`), where the redirects route loads to missing packages and thereby produce the documented silent fallback to the native `MainGameMode` (ADR-014 - intended). Class/Struct/Enum redirects are valid (targets exist as native types: `MainGameMode` et al., `FInventoryItem`, `FInputFrame`, `EItemType`, `EInputDevice`, `ECameraMode`, `EEnemyState`). Nothing was changed: cleanup would alter runtime behavior of legacy assets and stays owner-gated (backlog #26 / ADR-014a quarantine); an explanatory comment was added at the `[CoreRedirects]` block instead.

## Revert

Delete `Core/KeybindSettings.*` and `Tests/SAOMMOKeybindTests.cpp`, revert the four call sites (`BuildFallbackMapping`, both `EnsureSprintMapping`s, `OnInteract`), drop the `RefreshKeybinds`/`RefreshSprintKeybind` pair, and remove the STEUERUNG block plus the capture overrides from `MainMenuWidget`. No balance, lore or visual direction changes.
