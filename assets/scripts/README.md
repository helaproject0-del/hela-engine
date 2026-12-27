# HELA Lua scripting

Attach a script to an entity in the editor: select it -> Details -> **+ Add Lua Script** -> set the path
(e.g. `assets/scripts/spin.lua`). Scripts are re-read from disk every time you press Play.
Scenes save the script path (`HAS_SCRIPT / SCRIPT_PATH` in the `.hela` file).

## Callbacks (all optional)
    function OnStart(self)                    -- once when Play starts
    function OnUpdate(self, dt)               -- every frame while playing
    function OnInteract(self)                 -- when player looks at entity and presses [E]
    function OnDamage(self, amount, health)   -- when entity takes gun/spell/script damage
    function OnTriggerEnter(self)             -- when player enters this entity's Trigger Collider
    function OnTriggerExit(self)              -- when player leaves this entity's Trigger Collider
    function OnStop(self)                     -- when Play stops

Each script runs in its own environment, so top-level `local` variables are per-entity state.
A script that errors is disabled and the error is printed to the console as `[LUA] ERROR ...`.

## `self` / entity methods
get_position() set_position(x,y,z)  get_rotation() set_rotation(x,y,z)  get_scale() set_scale(x,y,z)
translate(x,y,z) rotate(x,y,z)  get_name() set_name(s)  is_valid()  is_active() set_active(bool)
set_emissive(v)  set_light(r,g,b,intensity[,radius])  destroy()
get_health() set_health(hp)  get_max_health() set_max_health(maxHp)  damage(amount)
set_prompt(promptText) get_prompt()  is_lit() set_lit(bool)
set_parent(parentEntityOrNil) get_parent()  get_world_position()
set_texture(path) get_texture()  set_model(path) get_model()
set_collider(sx, sy, sz [, isTrigger])
set_script(path) get_script()
look_at(x, y, z)  distance_to(x, y, z)
set_material("cobble"|"gold"|"marble"|"wood") get_material()
set_velocity(vx, vy, vz) get_velocity()

## `hela` API
hela.log(...)  hela.time()  hela.key_down("W"|"Space"|"Shift"|"F"|"Up"...)  hela.mouse_down(0|1|2)
hela.find("Entity Name")  hela.notify(msg[,seconds])  hela.set_objective(msg)
hela.spawn(name, "cube"|"sphere"|"cylinder"|modelPath, x, y, z)
hela.clone(entity [, x, y, z])
hela.set_weapons_enabled(bool)  hela.weapons_enabled()
hela.raycast(ox, oy, oz, dx, dy, dz [, maxDist]) -- returns hitEntity|nil, hitX, hitY, hitZ, dist
hela.load_scene("assets/scenes/third_person_starter.hela")  hela.current_scene()
hela.camera_forward()  hela.camera_position()  hela.camera_shake(intensity)

## Sky, Time-of-Day, Fog & Atmosphere API
hela.set_time_of_day(hour0to24)  hela.get_time_of_day()
hela.set_fog(density)            hela.get_fog()
hela.set_sun_intensity(val)      hela.get_sun_intensity()

## Particle VFX & Bullet Tracer API
hela.spawn_sparks(x, y, z [, count, r, g, b])
hela.spawn_shockwave(x, y, z [, r, g, b])
hela.spawn_explosion(x, y, z)
hela.spawn_tracer(x1, y1, z1, x2, y2, z2 [, r, g, b])

## Audio & Music API (.wav / .mp3 / .ogg)
hela.play_sound(path [, volume [, x, y, z]])      -- plays 2D or 3D spatial sound effect
hela.play_music(path [, volume, loop])            -- streams background music track
hela.stop_music()                                 -- stops active background music

## Persistent Save / Load Data (`savegame.dat`)
hela.save_data(key, value)                        -- saves key=value to savegame.dat (disk I/O - not for per-frame use)
hela.load_data(key [, default])                   -- loads value (returns number if default is number)
hela.clear_save_data()                            -- clears savegame.dat

## Shared Blackboard (in-memory, reset every Play) - safe to use every frame
hela.set_global(key, number|boolean)              -- publish a value visible to every script
hela.get_global(key [, default])                  -- read it back (number)

## Player & Physics Controller API
hela.player_position()                 -- returns x, y, z
hela.set_player_position(x, y, z)      -- teleports player (syncs with Jolt CharacterVirtual)
hela.push_player(vx, vy, vz)           -- applies knockback / jump-pad velocity impulse
hela.player_velocity()                 -- returns vx, vy, vz
hela.player_grounded()                 -- returns true if player is standing on ground

## In-Game UI / HUD API (normalized [0..1] or pixel coordinates)
hela.ui_text(x, y, text [, r, g, b, a])
hela.ui_bar(x, y, w, h, fraction [, label [, r, g, b]])
hela.ui_panel(x, y, w, h [, title [, r, g, b, a]])
hela.ui_banner(title [, subtitle [, r, g, b]])
hela.ui_button(x, y, w, h, label [, r, g, b])     -- returns true on the frame clicked
hela.set_cursor_visible(bool)  hela.is_cursor_visible()

Sandbox: only base/table/string/math/utf8 are available (no io, os, require, load).
Note: an entity with a script no longer runs the built-in C++ relic/brazier animation - the script replaces it.
