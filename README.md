# TACZ Loot Integration — v1.0.0 RC2

**Not a validated production release. Test in disposable worlds.**

RC2 adds SDK-declared `LootTable::fill` and `ChestBlockActor::$startOpen` paths plus a consumed-table post-unpack fallback. These are proposed standalone fixes, not verified game outcomes. The direct bonus-placement symbols are still unresolved in the latest log. See `docs/RC2-AUDIT.md` for the evidence, test plan and add-on limits. Enable `debug_logging` in the existing config and restart for the first runtime test; confirm `debug=true` in the log. This source targets version 1.0.0-rc.2, retaining the successful dev.5.1 writer. The pinned environment is LeviLamina 26.60.12, Minecraft Bedrock 1.26.60.05, TACZ 1.2.0-beta.1, Windows x64 client and dedicated server. Neither Lootr nor ModMenuBE is required in the manifest. No TACZ binary or assets are modified or redistributed.

## Candidate changes

- Preserve the original fill hook and block deferred provenance. Try the SDK's imported `ContainerComponent::openContainer` as an alternative when entity unpack is unavailable, and runtime-resolve `BonusChestFeature::_place` when the primary placement implementation is missing. Both alternatives remain unverified in the actual Minecraft runtime. The writer still requires exact generation evidence; a missing hook never grants permission to fill arbitrary player storage.
- No second full inventory snapshot unless compaction is needed. Use bounded stack-allocated vacancy and change masks, reserve candidate vector capacity, precompute matched ammo indices. Preserve source and final readback checks and rollback. Never merge into Lootr's protected first occupied slot.
- Normal successful/skip logging now requires diagnostics. Zero-probability regular fills and disabled starter fills bypass companion work. No continuous gameplay tasks or scans added.
- If a rare regular gun cannot be constructed, try its matching ammo even if ammo-only chance is zero; no unmatched gun. Preserve empty initial magazine as in dev.5.1 (the intended separate ammunition reward). Upstream creative-tab initialization is loaded, so this is an intentional survival difference.
- Version target 1.0.0-rc.2 in xmake, DLL log and generated manifest verification. CI artifacts explicitly say RC until runtime gates pass. Manifest source is a template; install the generated manifest from the same artifact as the DLL, not the root source template.

See `CHANGELOG.md`, `docs/RELEASE-AUDIT.md`, and `docs/KNOWN-LIMITATIONS.md` for evidence and gates. Historical dev.5 notes remain for diagnosis.

## Retained dev.4 functionality

- Startup-only metadata discovery from the loaded TACZ mod directory, using folder packs and ZIP central-directory access. No fixed pack count or Doom/Halo special cases. `nlohmann_json` and statically linked `minizip` are build dependencies.
- Later filesystem-enumerated packs override earlier definitions by resource path, including nested IDs and cross-pack references. A malformed selected definition does not fall back to an older shadowed one. Namespace comes from data paths, not pack metadata. The parser supports strict and commented JSON. TACZ's additional Gson-lenient syntax and full semantic parser are **not** reproduced; unusual valid packs can be skipped. Archive names use the platform's narrow path API, so Windows paths unrepresentable in the active codepage can be skipped. Encrypted or non-stored/non-deflate metadata entries and oversized entries are not supported. No asset extraction, texture/sound/model loading or Lua execution by this companion.
- The supplied DLL has no exported registry getter (only loader/memory exports). The discovered registry is an independently parsed **candidate** registry, not proof of runtime registration. Native construction and capacity checks are retained; per-gun built-in default attachment tags are constructed via the SDK ItemStack save API, not by copying upstream binaries. Custom item types outside modern_kinetic are skipped. Runtime validation, including exact effective stack size and complete upstream parser parity, remains a test target. A failed candidate leaves the chest unchanged (or attempts the paired ammo only if a regular gun fails); a readback/rollback failure disables the writer.
- Default regular loot: 1% gun chance; 100% ammo-only chance; one full stack of selected ammunition. A gun always comes with matching ammo. The gun chance is per eligible chest, not per gun or per pack. The five original starter pistols and fixed 60 matching rounds remain separate. A missing/overridden starter definition disables only the starter reward, not the regular pool.
- No new recurring gameplay work, registry polling or rendering. Only startup discovery and bounded work inside eligible loot generation. The old test flag is ignored.

## Build / install

Upload the update files to their exact repository paths (not flattened). Open Actions → **TACZ Loot Integration 1.0.0 RC2**. The Ubuntu job tests the planner, compiles the actual metadata scanner and runs synthetic ZIP/folder/config tests before the Windows matrix. Native DLLs target the same SDK and compiler as dev.3. The artifact name is `TACZ-Loot-Integration-v1.0.0-RC2-client-windows-x64` or `...-server-windows-x64`.

Stop Minecraft before installing. Back up the previous companion folder. Extract the **client** artifact into `mods/tacz_loot_integration/`; the DLL, generated manifest, README and new `modmenu.json` must sit directly inside this folder. Keep original TACZ and all gun packs installed. The server artifact is for a dedicated compatible server only. No native DLL is included in source ZIPs. Keep your existing config/custom allowlist when updating; remove the old test flag if present (it is ignored since dev.4).

## ModMenuBE / config

The documented ModMenuBE `modmenu.json` adapter is optional and does not link to a client GUI library. Open its settings page (F8 is ModMenuBE's default toggle), choose `tacz_loot_integration`, edit settings, save and **restart Minecraft**. No runtime setting polling. The menu is an external JSON editor; native C API callbacks and live application are not implemented in this build. Without ModMenuBE, edit `mods/tacz_loot_integration/config/config.json` directly while Minecraft is closed. Defaults are created at first enable with compatible TACZ. Invalid config is retained and safe defaults used; chance values are clamped. Changes apply to new fills only.

| Key | Default | Meaning |
|---|---:|---|
| `gun_spawn_chance` | 1.0 | 0–100 percent per eligible regular chest |
| `ammo_spawn_chance` | 100.0 | Ammo-only chance when no gun rolls; gun pairs ignore this chance |
| `guaranteed_starter_pistol` | true | Starter pistol plus 60 matching rounds only |
| `include_additional_gunpacks` | true | When false, only effective definitions from the original default folder are eligible (overridden entries are not resurrected) |
| `vanilla_chest_loot` | true | Standard `loot_tables/chests/` paths (includes addons using this path) |
| `custom_addon_chest_loot` | true | Arbitrary validated custom paths with deferred provenance; conventional or explicit allowlist for marker-only fills |
| `debug_logging` | false | Optional bounded generation and capacity diagnostic logging |
| `restore_defaults_on_restart` | false | Set true, save and restart; resets this config once |

Path-based toggles cannot distinguish an add-on from vanilla if both use the same path. Keep both enabled for maximum coverage. The `CUSTOM-CHEST-TABLES.txt` exact allowlist remains supported. Do not list non-chest loot sources. No arbitrary detection of a chest based on being empty. Custom scripted/prefilled containers that bypass the native deferred generation entry points remain unsupported. Ordinary unmarked manual `/loot` fills are rejected by the new scope check; an explicitly generated Lootr-marked table is not distinguishable from Lootr solely by its marker, so do not use `/loot` to simulate normal gameplay. Native hook coverage and double-chest handling remain to be verified.

## Runtime testing / limitations

1. Start with all gun packs installed, including Doom/Halo. Verify `[registry] packs=... guns=... ammo=... skipped=... starter-ready=true` and `1.0.0-rc.2: writer hook=true` in the log. Counts are eligible metadata candidates, not runtime verification. Check the block, entity, bonus and fallback hook statuses; send the startup log if either primary and its fallback are false. Even a true status proves installation only, not call-path coverage.
2. Disposable world without Lootr, bonus chest on; verify one approved pistol and 60 rounds. Test firing/reloading, item transfer and save/reload. Open a new ruined portal chest first, then village and custom structure chests; normal mode gives one ammo stack where sufficient capacity exists. Set gun chance to 100 via menu/config and restart to test matched gun pairs. Test small stacks and non-default pack IDs, and restore 1 afterward.
3. Repeat in fresh world with Lootr. Before changing Lootr, isolate the village barrel issue in a separate world with the companion disabled; if the same symptom occurs it is not dependent on the companion. Then repeat with two players and independently open the same starter/regular chests. Check persistent owner-specific inventories, original loot, no regeneration, save/reload and no template contamination. The native writer only changes the source container; Lootr's script copy lifecycle remains unchanged. There is no durable per-player receipt implementation yet. Host-only hook checks remain from dev.3, but multiplayer and dedicated server behaviour are not confirmed.
4. Player-placed normal storage must remain unaffected. Test capacity: original vanilla loot is preserved; identical plain vanilla stacks may be combined. If a gun cannot fit, ammo is prioritised; a full noncompactable chest or unsafe context is an exception to the guarantee. Existing TACZ loot is not modified. Enable diagnostic logging and restart before testing; inspect `[loot-write] ADDED` logs. Save & Quit normally; earlier one-off freeze remains unconfirmed.
5. Compare frame times and startup time with/without companion in identical worlds. A pure C++ planner benchmark is included; it does not measure actual Minecraft frame times.

ModMenuBE adapter docs: https://github.com/AFAlimru/ModMenuBE (Supporting ModMenuBE in your mod); schema https://raw.githubusercontent.com/AFAlimru/ModMenuBE/main/schema/modmenu.schema.json. MiniZip recipe: https://github.com/xmake-io/xmake-repo/blob/dev/packages/m/minizip/xmake.lua. TACZ source consulted: GunPackLoader.cpp, GunPackParser.cpp, ResourceId.h, PackItems.cpp, PackItem.cpp, StackLimitProbe.cpp, GunItem.cpp. No original pack data/assets or game binaries are redistributed.
