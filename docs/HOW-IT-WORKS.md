# How Hide Field Icons works

## What draws the icons

The always-visible field action icons are not part of the game's interface widgets. They are particle effects placed
in the world: ten Niagara systems in the game's resident effect pack, `/Game/Effect/Resident/Particle/Menu/`.

| System | Icon |
| --- | --- |
| `FX_R_Menu_FieldActionMarker_01` | Octagon with an upward chevron (ladders, crawl spaces, climbing walls) |
| `FX_R_Menu_FieldActionMarker_02` | The same octagon, crossed out |
| `FX_R_Menu_FieldActionMarker_04` | Door |
| `FX_R_Menu_FieldActionMarkerChocobo_01` | Chocobo, a flat mesh on the wall at a chocobo climbing point |
| `FX_R_Menu_FieldActionMarkerChocobo_02` | Chocobo, a sprite that faces the camera (the top of a climbing wall) |
| `FX_R_Menu_FieldActionMarkerChocobo_03` | The same, pointing up (bounce mushrooms) |
| `FX_R_Menu_FieldActionMarkerChocobo_04` | Chocobo, crossed out |
| `FX_R_Menu_FieldActionMarkerParkour_01` | Arc |
| `FX_R_Menu_FieldActionMarkerRoll_01`, `_02` | Turning arrows |

Their textures are single-channel (BC4) masks; the colour comes from the effect. Their materials are shared with
other effects, so they cannot be changed for the icons alone.

The game's own code spawns these effects by name: the systems' paths are strings in the game's executable, and no
Blueprint refers to them. `FX_Menu_FieldActionMarker_03` is named there too but has no asset, and we found no
reference to the Parkour system; the mod covers it anyway.

### How we found them

We listed every asset path in the game's pak files (about 840,000) and searched for field action names, then
exported the candidates and their textures to see which icon each one draws. The executable's strings showed which
systems the game spawns from code. The interface widgets were checked the same way, to tell the icons apart from the
prompts.

## What is left alone

- The prompts that appear when Cloud stands next to something: the widgets `FieldTarget_01_C`,
  `FieldTarget_ActionIcon_C` and `FieldAction_Command_C` (Talk, Open, Climb and the rest). The request was to keep them.
- The yellow paint on climbable walls, which is part of the walls' materials (a separate request, issue 765).
- Other guidance effects in the same folder: the glowing columns at boat landing points
  (`FX_R_Menu_Ship_LandingPoint_01`, `_02`), the sparkle trails (`FX_R_Menu_WorldGuide_01`, `_02`), the chocobo's
  scent lines and dig points (`FX_R_Menu_ChocoboCraft_*`, shown only while the chocobo searches) and the Divine Intel
  guides. They show where to go rather than where an action is, and most appear only when asked for.

## Hiding them

The mod is a UE4SS C++ mod (`native/src`).

1. **Finding each icon as it is made.** UE4SS calls the mod for every object the game constructs, on whichever thread
   constructs it. The mod keeps only Niagara effect components: one comparison of the class's name, then a short
   locked append (`markers.hpp`, `OnConstructed`). Since 1.0.1 it also goes through the game's objects once, when it
   starts, for icons made before that (14.6 ms for 110,000 objects, before the title screen).
2. **Matching it on the game thread.** At the next safe point the mod reads each new component's `Asset` and compares
   the asset's name with the ten. A component that has no effect yet is looked at again each frame for two seconds,
   then a few at a time while it lives. A component still being loaded is left until it is done.
3. **Hiding it.** A matched component is tracked, and `SetHiddenInGame(true)` hides it. The game's visibility and
   activation are untouched, so it still spawns, moves and removes its icons as before.
4. **Keeping it that way.** Once a frame the mod goes over its own list. While the icons are hidden, one the game
   showed again is hidden again (the log counts how often). A component the game reuses for another effect gets
   back what the mod took and leaves the list.

### Why hidden-in-game

The first version used the Niagara component's own rendering switch, `SetRenderingEnabled(false)`. In the game (Steam
1.005, a ladder below a Junon tower, 2026-12-21) that hid nothing: the flag read off, but the whole icon was still drawn.
Its chevron blinks, so single screenshots first made us think the switch had hidden that part; the recording shows it
blinking on. Hiding the same components with `SetHiddenInGame(true)`, or with `SetVisibility(false)`, removed the icon. The
mod uses hidden-in-game because visibility may be what the game itself uses for its effects.

While the icons are shown, the mod is hands-off: the toggle gives back only what it turned off, and then the mod only
notes what the game sets. That matches the unmodded game as long as the game never uses this switch itself: if it did,
it could also hide an icon while the icons are hidden, which the mod cannot tell from its own setting, and the toggle
would then give that icon back. The log counts every change the game makes to a tracked icon's switch, in both states,
per kind of icon, so a test shows whether this happens. In our tests so far it never did.

### The safe point

UE4SS hooks the game's `ProcessEvent`. The mod acts when that runs a Blueprint `ReceiveTick` or the camera's
`BlueprintModifyCamera` on the game thread, which it confirms by reading the async loader's per-thread slot
(`game_thread.hpp`, found by a byte pattern that must match exactly once; `tools/check_patterns.py` checks it on the
Steam and Epic 1.005 executables). New components are matched at every safe point, so an icon made during a frame is
hidden in that frame. The rest of the work runs once a frame, at the camera update.

## The toggle

- **Keyboard: O.** Read with `GetAsyncKeyState`, only while the game's window is in front, so it does not depend on
  another mod's key handling. Shift may be held (it is the dash); Ctrl or Alt held means it is not our key. The first
  choice was I, until the game test showed that I moves the camera up (with J, K and L for the other directions). The
  game's Mouse & Keyboard Settings screen leaves M, N, O, P and U unbound by default.
- **Pad: Right on the D-pad.** Read through XInput and through the game's own key state
  (`PlayerController.IsInputKeyDown(Gamepad_DPad_Right)`), so a pad the game reads itself counts too.

Why these: the game's Controller Settings screen gives every other pad button a job, and the D-pad as a whole
navigates menus and switches characters in battle. For field actions, the game's text (22,710 strings) names D-pad Up,
Down and Left (Up sniffs with the chocobo, lifts Cait Sith's moogle, raises a cactuar statue and takes quest photos;
Down digs and calls the buggy; Left shows quest notes), and never Right. So Right is free while exploring, and a
single press is enough; no hold is needed. Where the game does use Right (menus, the map, shops, battles, Queen's
Blood and other minigames), the mod is made to ignore the press (the next section; "Tested" says which of these the
game has shown so far). The keyboard defaults are not in any configuration file; the game keeps its own key table, so
we read them off its settings screen.

### When a press counts

Only while the player walks around. When a key goes down, the mod asks the game whether it is paused
(`GameplayStatics.IsGamePaused`), whether a battle is on (`EndFieldAPI.IsDuringBattle`) and whether the field
controls are on (`EndFieldAPI.IsEnableFieldControler`). A press at any other time is ignored and logged.

The icons are off every time the game starts; the mod does not remember the toggle.

## Settings

`HideFieldIcons.ini` in `End\Mods\HideFieldIcons\` names the key, the controller button (pressed, or held for half a
second). [reLink](https://github.com/SkylerWallace/reLink) (Skyler Wallace) adds a
Mods page to the game's Options menu, drawn with the game's own widgets: a mod describes its settings in a
`reFramework.json` beside its INI, and reLink edits the INI. reLink has no control that listens for a key, so the key
and the button are lists. The mod does not depend on reLink. A background thread looks at the file every two seconds;
the game's own thread never reads it. `tests/manifest_test.py` checks the page against the INI, the settings the mod
reads and reLink's limits; `tests/settings_test.cpp` tests the reader.

When the game sends no camera updates (a conversation, a change of scene), the mod counts frames by the Blueprint ticks
instead. A key tapped and let go within one long frame still counts, unless the mod had not looked for half a second.

## Cost

Per object constructed, one comparison; per frame, a pass over the mod's own short lists and a read of the keyboard
and pad. The mod never searches all of the game's objects, except in the debug audit below.

## Debugging

`HideFieldIcons.log` sits beside the mod. Without `debug.txt` it has the start-up checks, the first presses and icons,
and a status line every five minutes when the counts change: icons found per kind, how many were caught before the
frame they were made in was drawn, how often the game itself hid or showed a tracked icon, and which pad reader
(XInput or the game's key state) saw D-pad Right go down.

With a file named `debug.txt` in the mod's folder, the log also records every icon found (up to 2,000), how late it
was caught, the checks behind each press, and a status line every 30 seconds. Ctrl+Shift+O writes an audit (a search
of all objects: a short hitch, debug only): every Niagara component in the game, subclasses included, with how many are
icons, tracked and shown; every effect asset that is drawing, with its nearest distance to Cloud; the effects within
30 m of Cloud; and any other component within 1.5 m of an icon. That is how we told the plate apart from the level
around it. A tracked icon whose memory and
object slot the game reuses for a newer object is dropped by name and outer, so the newer one is never switched as
if it were the old one.

## Tested

On game version 1.005, 2026-12-21 and 22, on a Steam copy with only our harness's own mods beside it, and briefly on the
Epic copy. The pad was the harness's virtual Xbox pad.

- **Icons seen, each hidden before the first frame it could be drawn in:** ladders and a slide pole (`_01`), a chocobo
  climbing wall in Junon (`Chocobo_01` at the foot, `Chocobo_02` at the top), a bounce mushroom in Gongaga
  (`Chocobo_03`), and two crossed-out ones during a battle (`_02`, `Chocobo_04`).
- **The toggle:** O and Right on the D-pad, on foot and on a chocobo. Right did nothing else there: the game's own
  prompts on a chocobo list Up and Down only.
- **With the icon hidden,** the chocobo still climbs the wall, and photo mode shows a clean wall.
- **Presses that are ignored:** in the main menu, on the map, in photo mode, in a battle (where Right switches characters
  as usual) and in a conversation.
- **Settings:** reLink's page (2.0.3, on Steam), changed by keyboard and by pad. Another key took over from O, a tap no
  longer counted with Hold, and a hold did.
- **Epic:** the start, the hiding, and the toggle by key and pad, at one ladder.
- The game never hid or showed a tracked icon itself.
- **Cost:** a minute at a Junon tower with the mod and a minute without it both ran at 30 fps with no game-thread stalls
  over 50 ms (an earlier build); 45 seconds with the finished build did too.
- **1.0.1** (2026-12-26, Steam): the start, the hiding, and the toggle by key and pad, at one ladder, beside Final Foliage
  1.1 and our UE4SS fix 1.2.0, with the mod in `mods.txt` as well as `enabled.txt`. 1.0.0 passed the same test. Not run
  on Epic. The start-up fault 1.0.1 fixes was found by reading the code; we have not seen it happen.

Not tested: doors, arcs and turning arrows (`_04`, `Parkour_01`, `Roll_01` and `_02`), which we did not come across;
Queen's Blood and the other minigames; a PlayStation pad without Steam Input; reLink on the Epic copy.

## Ruled out

- **Blank textures or effects in a pak.** A pak mod could hide the icons for good, with no UE4SS, but could not show
  them again at a press, which is the point of the mod.
- **Changing the materials.** They are shared with other effects.
- **Icons at 50% opacity.** The effects have no opacity setting. We drew dimmed copies of their mask textures into render
  targets and named those in the effects' own material bindings; every call succeeded, but in the game the icons then
  drew nothing, at half or full strength, so the option was dropped (2026-12-22).
- **Asking the game's effect manager for its effects.** `EndEffectManagerSubsystem` keeps only a map of effect sounds,
  not a list of live effects.
- **Searching for the icons each frame.** A search of all objects costs 100-400 ms on this game.
- **UE4SS's key binds.** They stopped working beside other mods (seen with Weather's settings key).
