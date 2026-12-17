# Open Questions — World & Lore

**Status:** Active — do not fill in by accident
**Authority:** Band 7 §12, Band 4 §14
**Date:** 2026-08-15

The following are intentionally unresolved. AI agents and contributors must document proposals here; they must not treat guesses as canon.

---

## Setting & History

| Question | Notes |
| -------- | ----- |
| Exact geographic extent of the fallen sword civilization | Affects map scale and ruin density |
| Names and histories of specific Artifact wielders | Artifact quests depend on this later |
| Whether any "higher power" exists in the setting | Religious/world rules |
| Whether the player character has a pre-set backstory | Band 7: player is unremarkable at start |

---

## Provisional World Names

The first test region uses **working names** (marked *provisional* in `regions/01-starting-reach.md`). These require author approval before becoming permanent canon.

| Working name | Role | Status |
| ------------ | ---- | ------ |
| Brunnfeld | Starting safe town | Provisional |
| Klingenhof | Training grounds | Provisional |
| Grauwaldrand | Wilderness border | Provisional |
| Ruine des Ersten Griffs | First dungeon / Artifact teaser | Provisional |

---

## Gameplay-Linked Lore (Future)

| Question | Blocked by |
| -------- | ---------- |
| First Artifact identity and power | Vertical slice + combat proof |
| Which faction controls Brunnfeld politically | NPC systems not yet built |
| Day/night enemy behavior in starting region | AI ecology systems |

---

## Provisional Item Names

Item ids are code identifiers, display names are player-visible — both must be approved before they become canon (same rule as the working place names above).

| Working name | Role | Status |
| ------------ | ---- | ------ |
| `IronScrap` / "Iron Scrap" / "Eisenschrott" | The `Material` ingredient bought at the Klingenhof anvil (ADR-015 #1, price 3 per upgrade) | Provisional — placeholder chosen because no material item existed anywhere; id + display name set in `Content/Python/upgrade_station_pass.py` and the `AAnvil` CDO. Rename = update both, no C++ change |

---

## How to Resolve an Open Question

1. Propose answer in a PR or design note.
2. Verify no contradiction with Band 7 lore anchor or Band 4 world rules.
3. Update the relevant region/faction doc and remove the row from this file.
4. Record the decision if it affects architecture (Band 6 §15 ADR).
