# SAOMMO — ADR-020: VR interaction path (how the HMD pawn touches the world)

## Context

Band 3 §6 wants one interaction architecture for pick up / activate / open for
every pawn. The desktop pawn (`APlayerCharacter`) got that path in S04-P06
(shared `IA_Interact`, E/I split through `HandleInteractKey`), but
`AVRCharacter` had none — documented as a deliberate gap in PROJECT-STATE
("nur Desktop-E — `AVRCharacter` hat gar keinen Interaktionspfad"). Band 6
§19: ADR-017c had already rejected rebasing both pawns onto a shared base
class, so the VR pawn cannot inherit the desktop routing.

An external session started the row on 2026-12-18 (header declarations,
component creation, `IA_Interact` finder) and stopped mid-task; the resulting
half-state broke the build (`LNK2001: AVRCharacter::GetActorEyesViewPoint` —
a declared virtual override with no definition) until it was finished here on
2026-12-19.

## Decisions

### A — Same component, same defaults, no VR tuning

The VR pawn creates a `UInteractionComponent` in its constructor with the
class defaults (range 350 cm, `ECC_Visibility`) — byte-for-byte the desktop
contract. Pickups, the anvil and every future target resolve through the same
code path; VR-specific reach is a balance decision for later, not a fork.

### B — The eyes are the HMD

`GetActorEyesViewPoint` is overridden to return the `VRCamera` transform, so
`InteractionComponent`'s focus trace follows where the player actually looks
instead of the capsule plus control rotation. `CalcCamera` is unaffected
(`AActor::CalcCamera` uses the active camera component and returns before
reaching this call). CDO / bare test worlds without a camera fall back to
`Super`.

### C — The same key-state routing, kept in step by hand

`OnInteract` mirrors `APlayerCharacter::OnInteract`: both keys share
`IA_Interact`, the inventory press is detected via
`WasInputKeyJustPressed(SAOMMOKeybinds::GetKey("Inventory"))` (ADR-019 row —
the VR pawn therefore honours rebinds automatically), and `HandleInteractKey`
splits: inventory key → `AMainPlayerController::ToggleInventory()`, everything
else → `Interaction->Interact()`. `HandleInteractKey` is public so the
automation test can drive it without live input (same pattern as the desktop
test).

### D — Wired through the existing desktop-fallback path

`IA_Interact` (same asset as both other call sites) binds `Started` in
`SetupPlayerInputComponent`, making it the sixth action of the backlog-#16
fallback contract; the smoke line now logs `interact=%d` next to
move/look/jump/attack/sprint.

### E — What is NOT claimed

* No VR-controller interact gesture (trigger/grip) — the desktop-fallback key
  drives it; a hand-posed gesture is a headset-pass item.
* No live-HMD verification (no headset in this environment); `IsXRSessionActive`
  and the spawn path are untouched.
* No trace end-to-end test at a pickup: the bare automation world provides no
  line-trace query (same engine limitation that removed the desktop
  end-to-end test, SAOMMOInteractTests note).
* `OnInteract`'s key-state routing is proven by live logs
  (`SAOMMO input: VR OnInteract fired`), not by a bare-world test.

## Verification

* `Build.bat SAOMMOnewEditor Win64 Development → Result: Succeeded`
* Tests: **30/30 grün** (Run `20261219-035232`, alle 5 Stufen GRUEN,
  Log-Scan 0 Verstöße) — neu `SAOMMOnew.VR.InteractRouting` (component
  exists, E/I safe no-ops on a possessed bare pawn, eyes == HMD camera and
  differ from the capsule origin), erweitert `SAOMMOnew.Input.VRDesktopFallback`
  (IA_Interact loaded, bound once, `Started` — six actions now).
* Desktop regression: `SAOMMOnew.Desktop.InteractRouting` still `Result={Success}`.

## Open (deliberately)

Controller-trigger/grip gesture, a live headset pass (focus hint against a real
pickup), and a VR reach value distinct from 350 cm if playtesting demands it.

## Revert

Remove `Interaction` (member + constructor block), `OnInteract`,
`HandleInteractKey`, the `GetActorEyesViewPoint` override, the `InteractAction`
binding and smoke-field, plus `Tests/SAOMMOVRInputTests.cpp`'s
`SAOMMOnew.VR.InteractRouting` test and the `IA_Interact` assertions in
`SAOMMOnew.Input.VRDesktopFallback`. No balance, lore or visual direction
changes.
