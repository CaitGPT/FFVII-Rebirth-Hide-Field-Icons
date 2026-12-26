# Changelog

## 1.0.1 (2026-12-26)

- Fixes a start-up fault that could leave the icons on screen and the button dead for a whole session: the mod read the
  effect component's layout from the first one the game made, which the game may have replaced with another object.
- Icons made before the mod starts are now found as well.
- `HideFieldIcons.log` is written as soon as the mod is loaded, and says after 60 s and 5 minutes if it has not started, and why.
- The install steps name the UE4SS version and both folders, and say what to check if nothing happens.

## 1.0.0 (2026-12-22)

- Hides the ten field action icons when the game starts; O or Right on the D-pad shows and hides them.
- Settings, in the game's Options menu with reLink or in an INI: the key, and the controller button (a press or a hold).
