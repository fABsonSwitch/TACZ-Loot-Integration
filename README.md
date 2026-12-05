# TACZ Loot Integration — 1.0.0-dev.4

**EXPERIMENTAL writer; not a tested production release. Use disposable worlds.**

A standalone LeviLamina companion, not a replacement for TACZ. Target SDK: LeviLamina 26.60.12, TACZ 1.2.0-beta.1, Windows x64 client and server. Do not update `tacz.dll` for this mod. Dev.2 was observed injecting a CZ 75 and 60 matching rounds into a Lootr-marked bonus chest. Dev.3 compiled but was not tested in-game. Dev.4 changes discovery and settings; native compatibility is not yet established.

## What changed

- Startup-only metadata discovery from the loaded TACZ mod directory, using folder packs and ZIP central-directory access. No fixed pack count or Doom/Halo special cases. `nlohmann_json` and statically linked `minizip` are build dependencies.
- Later filesystem-enumerated packs override earlier definitions by resource path, including nested IDs and cross-pack references. A malformed selected definition does not fall back to an older shadowed one. Namespace comes from data paths, not pack metadata. The parser supports strict and commented JSON. TACZ's additional Gson-lenient syntax and full semantic parser are **not** reproduced; unusual valid packs can be skipped. Archive names use the platform's narrow path API, so Windows paths unrepresentable in the active codepage can be skipped. Encrypted or non-stored/non-deflate metadata entries and oversized entries are not supported. No asset extraction, texture/sound/model loading or Lua execution by this companion.
- The supplied DLL has no exported registry getter (only loader/memory exports). The discovered registry is an independently parsed **candidate** registry, not proof of runtime registration. Native construction and capacity checks are retained; per-gun built-in default attachment tags are constructed via the SDK ItemStack save API, not by copying upstream binaries. Custom item types outside modern_kinetic are skipped. Runtime validation, including exact effective stack size and complete upstream parser parity, remains a test target. A failed candidate leaves the chest unchanged (or delivers the paired ammo only if a regular gun fails and the ammo-only roll passes); a readback/rollback failure disables the writer.
- Default regular loot: 1% gun chance; 100% ammo-only chance; one full stack of selected ammunition. A gun always comes with matching ammo. The gun chance is per eligible chest, not per gun or per pack. The five original starter pistols and fixed 60 matching rounds remain separate. A missing/overridden starter definition disables only the starter reward, not the regular pool.
- No new recurring gameplay work, registry polling or rendering. Only startup discovery and bounded work inside eligible loot generation. The old test flag is ignored.

## Build / install

Upload the update files to their exact repository paths (not flattened). Open Actions → **Experimental loot writer (not release)**. The Ubuntu job tests the planner, compiles the actual metadata scanner and runs synthetic ZIP/folder/config tests before the Windows matrix. Native DLLs target the same SDK and compiler as dev.3. The artifact name is `TACZ-Loot-Integration-dev4-EXPERIMENTAL-client-windows-x64` or `...-server-windows-x64`.

Stop Minecraft before installing. Back up the previous companion folder. Extract the **client** artifact into `mods/tacz_loot_integration/`; the DLL, generated manifest, README and new `modmenu.json` must sit directly inside this folder. Keep original TACZ and all gun packs installed. The server artifact is for a dedicated compatible server only. No native DLL is included in source ZIPs. Keep your existing config/custom allowlist when updating; remove the old test flag if present (it is ignored by dev.4).

## ModMenuBE / config

The documented ModMenuBE `modmenu.json` adapter is optional and does not link to a client GUI library. Open its settings page (F8 is ModMenuBE's default toggle), choose `tacz_loot_integration`, edit settings, save and **restart Minecraft**. No runtime setting polling. The menu is an external JSON editor; native C API callbacks and live application are not implemented in this build. Without ModMenuBE, edit `mods/tacz_loot_integration/config/config.json` directly while Minecraft is closed. Defaults are created at first enable with compatible TACZ. Invalid config is retained and safe defaults used; chance values are clamped. Changes apply to new fills only.

| Key | Default | Meaning |
|---|---:|---|
| `gun_spawn_chance` | 1.0 | 0–100 percent per eligible regular chest |
| `ammo_spawn_chance` | 100.0 | Ammo-only chance when no gun rolls; gun pairs ignore this chance |
| `guaranteed_starter_pistol` | true | Starter pistol plus 60 matching rounds only |
| `include_additional_gunpacks` | true | When false, only effective definitions from the original default folder are eligible (overridden entries are not resurrected) |
| `vanilla_chest_loot` | true | Standard `loot_tables/chests/` paths (includes addons using this path) |
| `custom_addon_chest_loot` | true | Other conventional chest paths / operator allowlist paths |
| `debug_logging` | false | Optional bounded no-reward diagnostic logging |
| `restore_defaults_on_restart` | false | Set true, save and restart; resets this config once |

Path-based toggles cannot distinguish an add-on from vanilla if both use the same path. Keep both enabled for maximum coverage. The `CUSTOM-CHEST-TABLES.txt` exact allowlist remains supported. Do not list non-chest loot sources. No arbitrary detection of a chest based on being empty. Custom scripted/prefilled containers, 54-slot double chests, and unmarked automated fills remain unsupported. The native hook cannot establish perfect container provenance; do not use explicit `/loot` fills as a normal gameplay test.

## Runtime testing / limitations

1. Start with all gun packs installed, including Doom/Halo. Verify `[registry] packs=... guns=... ammo=... skipped=... starter-ready=true` and `EXPERIMENTAL writer hook=true` in the log. Counts are eligible metadata candidates, not runtime verification.
2. Disposable world without Lootr, bonus chest on; verify one approved pistol and 60 rounds. Test firing/reloading, item transfer and save/reload. Open generated chests (village/custom structure); normal mode gives one ammo stack where sufficient capacity exists. Set gun chance to 100 via menu/config and restart to test matched gun pairs. Test small stacks and non-default pack IDs, and restore 1 afterward.
3. Repeat in fresh world with Lootr. Then repeat with two players and independently open the same starter/regular chests. Check persistent owner-specific inventories, original loot, no regeneration, save/reload and no template contamination. The native writer only changes the source container; Lootr's script copy lifecycle remains unchanged. There is no durable per-player receipt implementation yet. Host-only hook checks remain from dev.3, but multiplayer and dedicated server behaviour are not confirmed.
4. Player-placed normal storage must remain unaffected. Test capacity: original vanilla loot is preserved; identical plain vanilla stacks may be combined. If a gun cannot fit, ammo is prioritised; a full noncompactable chest or unsafe context is an exception to the guarantee. Existing TACZ loot is not modified. Inspect `[loot-write] ADDED` logs. Save & Quit normally; earlier one-off freeze remains unconfirmed.
5. Compare frame times and startup time with/without companion in identical worlds. No actual performance measurement has been made for dev.4.

ModMenuBE adapter docs: https://github.com/AFAlimru/ModMenuBE (Supporting ModMenuBE in your mod); schema https://raw.githubusercontent.com/AFAlimru/ModMenuBE/main/schema/modmenu.schema.json. MiniZip recipe: https://github.com/xmake-io/xmake-repo/blob/dev/packages/m/minizip/xmake.lua. TACZ source consulted: GunPackLoader.cpp, GunPackParser.cpp, ResourceId.h, PackItems.cpp, PackItem.cpp, StackLimitProbe.cpp, GunItem.cpp. No original pack data/assets or game binaries are redistributed.
