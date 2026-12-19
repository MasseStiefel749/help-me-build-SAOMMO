# Player-String-Inventory — DE/EN (localization preparation)

**Status:** Inventory — the DE column contains **proposals**, not approved canon
**Authority:** Band 7 §11 (bilingual, canonical meaning is the source of truth), Band 6 §19 (no invented facts), Band 7 §12 (no invented lore)
**Date:** 2026-09-25 (Dauerbetrieb R25, backlog #32) · **Re-audit:** 2026-12-19 (line drift corrected, sections G/H verified or added, scope gaps recorded)
**Purpose:** single source for the future `NSLOCTEXT`/`FText` migration of every player-facing string in the SAOMMO game code.

---

## 0. Rules applied (Band 7 §11)

* German = primary author language; English = working language for shared documentation; both versions must convey **identical meaning**; when in doubt the **canonical meaning** is the source of truth.
* `EN (code)` below = what the game shows today (verified by grep, 2026-09-25).
* `DE (proposal)` = proposed German rendering — **UI strings only, no lore content**, still requires author approval before it lands in code.
* Scope: SAOMMO game code HUD (ADR-010 kill-reward HUD, ADR-016 creator, Band 3 §11 death screen).
* Out of scope: `Variant_*` / `Legacy_*` template UIs (template code, deletion candidates #28), editor-only `UMETA(DisplayName)` (never player-visible), `UE_LOG` strings (developer log = English by convention), save-slot names (`CharacterSave`/`PlayerSave` = technical identifiers).

---

## 1. Code-HUD strings (all player-visible literals in `Source/SAOMMOnew`)

Count (re-audited 2026-12-19): **60 table rows** — A 2, B 11, C 14, D 7, E 2, G 17, H 7 (section F = language-neutral, no rows). The original "33 rows / zero German strings" claim predates sections G and H: German-in-code strings do exist (G and H), and the non-keybind `MainMenuWidget` strings are a recorded known gap (see H). Line numbers below were re-verified against the code on 2026-12-19.

### A. Death screen — `UI/DeathScreenWidget.cpp` (Band 3 §11)

| Key | Location | EN (code) | DE (proposal) | Status |
| --- | --- | --- | --- | --- |
| `death.title` | L56 | `YOU DIED` | `DU BIST GESTORBEN` | code-EN only |
| `death.respawn` | L61, L91 (set twice) | `PRESS ANY KEY TO RESPAWN` | `BELIEBIGE TASTE DRÜCKEN ZUM WIEDERAUFSTARTEN` | code-EN only |

### B. Character creator — `UI/SAOCharacterCreatorWidget.cpp` (ADR-016)

| Key | Location | EN (code) | DE (proposal) | Status |
| --- | --- | --- | --- | --- |
| `creator.title` | L505 | `CHARACTER CREATOR` | `CHARAKTER-ERSTELLER` | code-EN only |
| `creator.name_hint` | L527 (hint) | `Hero` | `Held` | code-EN only; same default as `SAOCharacterData.h:87` |
| `creator.name` | L528 | `Name` | `Name` | identical in both languages |
| `creator.body` | L531 | `Body` | `Körper` | code-EN only |
| `creator.skin` | L533 | `Skin color` | `Hautfarbe` | code-EN only |
| `creator.hair` | L537 | `Hair color` | `Haarfarbe` | code-EN only |
| `creator.eye` | L541 | `Eye color` | `Augenfarbe` | code-EN only |
| `creator.confirm` | L548 | `CONFIRM` | `BESTÄTIGEN` | code-EN only |
| `creator.cancel` | L549 | `CANCEL` | `ABBRECHEN` | code-EN only |
| `creator.body.manny` | L60 | `Manny (Male)` | `Manny (männlich)` | proper name kept; parenthetical translated |
| `creator.body.quinn` | L61 | `Quinn (Female)` | `Quinn (weiblich)` | proper name kept; parenthetical translated |

### C. Player HUD — `UI/PlayerHudWidget.cpp` (ADR-010)

| Key | Location | EN (code) | DE (proposal) | Status |
| --- | --- | --- | --- | --- |
| `hud.crosshair` | L75 | `+` | — | language-neutral, no key needed |
| `hud.equipment_title` | L158 (format) | `EQUIPMENT  (%s / %s to close)` | `AUSRÜSTUNG  (%s / %s schließt)` | keys dynamic since 2026-12-18 (registry) |
| `hud.no_character` | L246 | `(no character)` | `(kein Charakter)` | code-EN only |
| `hud.body_levels` | L260 (format) | `Lv %d   XP %.0f / %.0f` | unchanged (abbreviation, neutral) | numeric format |
| `hud.body_hp` | L261 (format) | `HP %.0f / %.0f` | unchanged (`HP` neutral) | numeric format |
| `hud.weapon_sword` | L265 (format) | `Weapon: Sword  (DMG %.0f)` | `Waffe: Schwert  (SCHADEN %.0f)` | code-EN only |
| `hud.weapon_none` | L269 | `Weapon: -` | `Waffe: -` | code-EN only |
| `hud.inventory_title` | L272 | `--- Inventory ---` | `--- Inventar ---` | code-EN only |
| `hud.item_row` | L284 (format) | `%s  x%d` | unchanged — name comes from `Item.DisplayName` (FText) | numeric format |
| `hud.inventory_empty` | L289 | `(empty — kill enemies, grab pickups)` | `(leer — besiege Gegner, sammle Beute)` | code-EN only |
| `hud.control_hints` | L164 (format) | `WASD move · Mouse look · %s attack · %s interact · %s camera · %s sprint · %s inventory` | `WASD Bewegen · Maus Umsehen · %s Angreifen · %s Interagieren · %s Kamera · %s Sprinten · %s Inventar` | keys dynamic since 2026-12-18 (registry) |
| `hud.hp_label` | L306 (format) | `HP %.0f / %.0f` | unchanged (`HP` neutral) | numeric format |
| `hud.level_label` | L310 (format) | `Lv %d  XP %.0f` | unchanged (abbreviation, neutral) | numeric format |
| `hud.focus` | L318 (format) | `[%s] %s` | unchanged — focus name comes from the actor, key from registry since 2026-12-18 | key hint dynamic |

### D. On-screen messages (`GEngine->AddOnScreenDebugMessage`, player-visible)

| Key | Location | EN (code) | DE (proposal) | Status |
| --- | --- | --- | --- | --- |
| `msg.hit` | `Combat/CombatComponent.cpp:209` | `Hit %s (%.0f)` | `Treffer %s (%.0f)` | code-EN only; candidate to fold into `FloatingCombatText` (ADR-010) during migration |
| `msg.interact_focus` | `Interaction/InteractionComponent.cpp:106` | `Interact: %s` | `Interagieren: %s` | code-EN only |
| `msg.interact_none` | `Interaction/InteractionComponent.cpp:112` | `Interact: nothing in reach` | `Nichts in Reichweite` | code-EN only |
| `msg.picked_up` | `World/ItemPickup.cpp:109` (format) | `Picked up: %s x%d` | `Aufgesammelt: %s x%d` | code-EN only |
| `msg.checkpoint` | `World/Checkpoint.cpp:68` | `Checkpoint reached` | `Checkpunkt erreicht` | code-EN only; **glossary gap**: `terminology.md` has no entry for checkpoint — add after approval |
| `msg.anvil_refused` | `Interaction/Anvil.cpp:62` (format) | `Anvil: need %d x %s (have %d) and %d x %s (have %d)` | `Amboss: brauche %d x %s (habe %d) und %d x %s (habe %d)` | code-EN only; also carries `Anvil: no caller` (`:42`), `Anvil: caller has no inventory/progression` (`:50`), `Anvil: could not spend ingredients - no upgrade` (`:97`) |
| `msg.anvil_upgrade` | `Interaction/Anvil.cpp:126` (format) | `Anvil: upgrade %d bought (-%d x %s, -%d x %s)  DMG %.0f -> %.0f` | `Amboss: Upgrade %d gekauft (-%d x %s, -%d x %s)  SCHADEN %.0f -> %.0f` | code-EN only; the no-sword variant (`:133`) drops the DMG tail |

### E. Item names

| Key | Location | EN (code) | DE (proposal) | Status |
| --- | --- | --- | --- | --- |
| `item.health_herb` | `World/ItemPickup.cpp:29` | `Health Herb` | `Heilkraut` | already `FText`, but set via `FText::FromString` (no localization namespace) → switch to `NSLOCTEXT` at migration |
| `item.iron_scrap` | `Content/Python/upgrade_station_pass.py` (`Configure`, anvil price) | `Iron Scrap` | `Eisenschrott` | **provisional name** — logged in `../World/open-questions.md`; same `FText::FromString` migration as the herb |

### F. Language-neutral (documented, no key)

* `World/FloatingCombatText.cpp:22` — `%.0f` damage numbers (digits only).
* Crosshair `+` (see table C).
* Save slots, object names, log strings — technical identifiers (rule 0).

### G. Settings menu key bindings — `UI/MainMenuWidget.cpp`, `Core/KeybindSettings.h` (ADR-019, 2026-12-17)

Added with the rebinding feature. These are **German in code** (same style as the pre-existing `MainMenuWidget` strings, which predate this inventory and are not enumerated here); the EN column is the proposal for the migration pass. The count line at the top of section 1 predates both. Key *names* shown on the buttons come from `FKey::GetDisplayName()` (engine strings, out of scope).

| Key | Location | DE (code) | EN (proposal) | Status |
| --- | --- | --- | --- | --- |
| `menu.controls_header` | `MainMenuWidget.cpp` (section header) | `STEUERUNG` | `CONTROLS` | DE in code |
| `menu.controls_fixed_note` | `MainMenuWidget.cpp` (note under the rows) | `Bewegen (WASD), Mausblick, Esc-Pause und C sind fest belegt.` | `Movement (WASD), mouse look, Esc pause and C are fixed.` | DE in code |
| `menu.keybind_reset` | `MainMenuWidget.cpp` (reset button) | `STANDARD-TASTEN ZURÜCKSETZEN` | `RESET TO DEFAULT KEYS` | DE in code |
| `menu.keybind_capture_label` | `MainMenuWidget.cpp` (`RefreshKeybindLabels`) | `TASTE DRÜCKEN ...` | `PRESS ANY KEY ...` | DE in code |
| `menu.keybind_capture_status` | `MainMenuWidget.cpp` (`BeginCapture`) | `Neue Taste oder Maustaste drücken ... (Esc bricht ab).` | `Press a key or mouse button ... (Esc cancels).` | DE in code |
| `menu.keybind_saved` | `MainMenuWidget.cpp` (`CommitCapture`, format) | `%s = %s gespeichert.` | `%s = %s saved.` | DE in code |
| `menu.keybind_conflict` | `MainMenuWidget.cpp` (`CommitCapture`, format) | ` Achtung: %s wird auch für "%s" verwendet.` | ` Warning: %s is also used for "%s".` | DE in code |
| `menu.keybind_inventory_conflict` | `MainMenuWidget.cpp` | `Die Inventartaste muss eindeutig sein - bitte eine andere Taste wählen.` | `The inventory key must be unique - please choose another key.` | DE in code |
| `menu.keybind_reserved` | `MainMenuWidget.cpp` | `Diese Taste kann nicht belegt werden (Esc und C sind reserviert).` | `This key cannot be bound (Esc and C are reserved).` | DE in code |
| `menu.keybind_cancelled` | `MainMenuWidget.cpp` (Esc / focus loss) | `Aufnahme abgebrochen.` | `Capture cancelled.` | DE in code |
| `menu.keybind_reset_done` | `MainMenuWidget.cpp` (`OnResetKeybindsClicked`) | `Tasten auf Standard zurückgesetzt.` | `Keys reset to defaults.` | DE in code |
| `bind.sprint` | `KeybindSettings.h` (registry label) | `Sprinten` | `Sprint` | DE in code |
| `bind.jump` | `KeybindSettings.h` | `Springen` | `Jump` | DE in code |
| `bind.attack` | `KeybindSettings.h` | `Angriff` | `Attack` | DE in code |
| `bind.interact` | `KeybindSettings.h` | `Interagieren` | `Interact` | DE in code |
| `bind.inventory` | `KeybindSettings.h` | `Inventar` | `Inventory` | DE in code |
| `bind.camera` | `KeybindSettings.h` | `Kamera wechseln` | `Change camera` | DE in code |

**Update 2026-12-18:** `hud.equipment_title` and `hud.control_hints` no longer hardcode their keys — `UPlayerHudWidget::RefreshControlHints()` reads the current binding from `SAOMMOKeybinds` for the title (`EQUIPMENT  (%s / %s to close)`), the hints line and the `[E]` focus prefix (test `SAOMMOnew.UI.HudControlHintsFollowKeybinds`). What is left for the #32 migration on both strings is the DE/EN translation of the surrounding words, not the key names.

### H. Pause menu — `UI/PauseWidget.cpp` (added by the 2026-12-19 re-audit; German in code, same style as `MainMenuWidget`)

| Key | Location | DE (code) | EN (proposal) | Status |
| --- | --- | --- | --- | --- |
| `pause.title` | L84 | `PAUSE` | `PAUSE` | identical in both languages |
| `pause.hint` | L85 | `Esc – Fortsetzen` | `Esc – Resume` | DE in code |
| `pause.resume` | L95 (button) | `FORTSETZEN` | `RESUME` | DE in code |
| `pause.raytrace_note_1` | L107 | `Wechsel wirkt sofort, wenn Raytracing beim Start aktiv war.` | `The change applies immediately if ray tracing was active at startup.` | DE in code |
| `pause.raytrace_note_2` | L108 | `Sonst wirkt er erst beim nächsten Spielstart.` | `Otherwise it applies on the next game start.` | DE in code |
| `pause.quit` | L110 (button) | `BEENDEN` | `QUIT` | DE in code |
| `pause.raytrace_state` | L155 (ternary) | `RAYTRACING: EIN` / `RAYTRACING: AUS` | `RAY TRACING: ON` / `RAY TRACING: OFF` | DE in code |

**Known gaps recorded by the 2026-12-19 re-audit (not enumerated here):**

* `UI/MainMenuWidget.cpp` non-keybind strings (~25 German literals: `SPIELEN`, `BEENDEN`, `EINSTELLUNGEN ANWENDEN`, `DAS ABENTEUER BEGINNT`, `Deine Welt wartet.`, `GRAFIK & AUFLÖSUNG`, the four setting-row labels, the window-mode/quality/render-scale combo options, the status lines, `WELT WIRD GELADEN ...`, `Starting Reach wird geladen ...`). Out of the original §1 scope (HUD/creator/death) — §G covered only its keybind rows. Enumeration deferred to the #32 migration row; needs its own pass.
* `Enemies/EnemyHealthWidget.cpp` — checked 2026-12-19: no player-visible strings (widget object names only). ✓

---

## 2. Existing DE/EN document pairs — meaning check (Band 7 §11)

### `Docs/World/lore/lore-anchor.{de,en}.md`

Compared paragraph by paragraph on 2026-09-25: **all three sections convey identical meaning** (civilization/fall paragraph, reconstruction/artifacts paragraph, the closing address, plus the three usage bullets). Two observations, documented, **nothing changed** (Band 7 §10: never silently change existing lore):

1. DE `geübten Schwerkämpfern` ↔ EN `skilled swordsmen` — EN narrows the term to swordsmen. Consistent with the blade-culture canon, so no action; recorded because §11 demands identical meaning.
2. DE addresses the player as `Du`/`Deinen` (capitalized, epistolary style) ↔ EN `you` (neutral). Author style in the canonical DE text — kept as is.

Authority note: both files call themselves "canonical (in their language)". Per Band 7 §11 the **meaning** is canonical and German is the primary author language — neither file sits above the other alone. Recorded here so future agents do not "resolve" this by picking a side.

### `Docs/World/terminology.md`

Already bilingual where it matters: Core Terms (6/6 EN+DE) and Faction Short Names (4/4 EN+DE) ✓. **Gap:** Place Types (5 rows) and Threat Tiers (5 rows) are EN-only. These are AI/documentation terms (working language EN is §11-legal); DE candidates for a future approval pass:

| Term (EN) | DE candidate (proposal) |
| --------- | ----------------------- |
| Safe zone | Sichere Zone |
| Training grounds | Trainingsgelände |
| Wilderness border | Wildnisgrenze |
| Ruin / dungeon | Ruine / Dungeon |
| Safe / Low / Medium / High (threat) | Sicher / Gering / Mittel / Hoch |

### EN-only documents (no action needed, §11-conform)

`open-questions.md`, `test-arena-spec.md`, `regions/01-starting-reach.md`, `factions/initial-factions.md`, `Docs/AI/*`, `Content/World/StartingReach/README.md` — shared documentation = English working language by definition. The lore anchor pair is the only narrative text that must exist bilingually.

---

## 3. Migration path (preparation only — no code changed in this row)

1. Replace every literal in section 1 with `NSLOCTEXT("SAOMMO", "<key>", "...")` (or `LOCTEXT` per module); `FText::FromString(TEXT(...))` is **not** localizable — including `Item.DisplayName`.
2. Ship cultures: decision for the author (which cultures beyond `en`/`de` are supported) — before any `.po`/translation work.
3. German strings are up to ~40 % longer (`death.respawn`, `hud.control_hints`) → visual F5 check needed after migration (Simon).
4. Acceptance proposal for the migration row: grep over `Source/` shows zero player-visible `TEXT()` literals outside this inventory's neutral list; every key resolves in both cultures.
5. This row (#32) delivers the inventory only; the C++ migration is its own future row with Build.bat proof (ADR-017b).

---

## 4. Re-run recipe

```text
grep over Source/SAOMMOnew for: FText::FromString(TEXT(" · AddOnScreenDebugMessage · SetText( · MakeLabel( · MakeButton(
compare against this table — new player-visible strings must get a row here first (Band 7 §11).
```
