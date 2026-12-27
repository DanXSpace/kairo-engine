# Empire

Empire is the first planned Kairo game. A resident starts with limited funds and can gain skills, work, acquire property, start businesses and build generational wealth. The city should evolve while the player focuses on one household.

Keep household identity, accounts, jobs, schedules and needs persistent and independent of render slots. Spawn visual representations for nearby residents and release them when unloaded. Keep the economy and game-specific UI under games/empire when implementation starts.

The Milestone 7 prototype now lives under `games/empire/` (`kairo.empire` namespace, built as `kairo-empire` via `make empire`), keeping all household state, needs, skills, career progression, Roastery Cafe business upgrades, studio buyout, background city households, JSON saves (`KAIRO_EMPIRE_SAVE`), and game HUD separate from `engine/`. Visual resident geometry spawns in the 3D apartment when the resident is home and unloads cleanly while away on a work shift. Layouts edited in `kairo-editor` can be loaded into Empire with `KAIRO_LAYOUT`.
