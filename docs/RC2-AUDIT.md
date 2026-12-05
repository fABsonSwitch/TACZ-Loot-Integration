# RC2 standalone generation audit — 2026-12-05

## Evidence and root-cause status

Reviewed RC1 source archive, dev.5.1 lineage, latest(20261205-182847).log, Lootr_Bedrock_v2.0.0(1).mcaddon and the three supplied gun pack metadata fixtures. The log's initial world includes only TACZ BP/RP at lines 303–304. Lines 286–289 show 133 guns / 62 ammo, block hook true, entity unpack false, entity-open fallback true, both bonus placement paths false, utility writer true. No per-event companion trace appears. Screenshots show ordinary loot without TACZ rewards. The exact missed or rejected runtime call cannot be confirmed from this log.

Confirmed source gap: RC1 exclusively writes after `Util::LootTableUtils::fillContainer`; all other hooks merely supply an enclosing provenance scope. If the engine calls `LootTable::fill` directly, or generates inside the unpack operation without calling the utility hook, RC1 does not write. RC1 also restricted nonconventional custom paths to an explicit allowlist. Its level service equality gate can reject early world generation or alternative server-level contexts. These are plausible contributors, not proof of the particular runtime call stack.

## Revised pathways

- Keep utility wrapper and exact Lootr marker handling. Add the pinned SDK's imported `LootTable::fill(Container&, Random&, LootTableContext&)` path, using the actual level context, same scoped container/table, and one-time claim. Nested lower-level fill is bypassed when utility transaction owns it. If the engine supplies a directory rather than full table identifier, use the scoped deferred identifier; reject a conflicting complete identifier.
- Preserve the base block-unpack hook; add imported `ChestBlockActor::$startOpen(Actor&)` scope for potential inlined block unpack. After a deferred native call, only attempt fallback when the same pending table was consumed, no earlier path claimed the generation, inventory initially empty, and generated output nonempty. No ordinary chest-open reward. Known filling containers use their SDK-declared slot vector to inspect initial occupancy without virtual item reads. Paired/size mismatch is conservative; no raw offset arithmetic.
- Entity open/unpack scopes use native owner level. A positively identified chest minecart with a matching marker can receive shared native loot; do not assume Lootr personal minecart support. Keep optional unresolved native entity/bonus symbol probes guarded. The direct bonus placement symbols were unavailable in RC1. If bonus creation bypasses all scoped pathways, RC2 deliberately skips an unproven fill rather than injecting into arbitrary player storage. Verify with debug logging first.
- Authority derives from the actual server-side Level, not a potentially unavailable global level service; client-side and tearing-down levels rejected. Only eligible container categories (ordinary container, chest minecart, chest boat, data-driven container) and bounded 1–54 slots are considered. Non-container rewards and manual unmarked fills remain excluded. Native lifecycle and exact class mapping still require gameplay verification.
- Generic validated relative JSON paths and namespace prefixes with proven deferred generation; no fixed list of structures. Vanilla standard toggle controls conventional vanilla paths, custom toggle permits all other valid paths with provenance. Marker-only paths still need conventional or explicitly approved paths. No arbitrary file reads from loot identifiers. Vanilla aliases only canonicalize `minecraft:`.
- Diagnostics explicitly report effective `debug`, starter, standard/custom settings and hook statuses at startup. Bounded `[trace]` messages record utility/lower fill, scope match, source block presence, preexisting slots, deferred completion, claims, and actual writer results. Logging stays off by default. Separate trace and writer budgets bound logs; restart before testing.
- Registry and reward algorithms unchanged. No permanent tick loops, periodic scans, rendering, new worker threads, or network traffic. Extra bounded slot inspection occurs only in a candidate deferred generation call. No claim of measured runtime FPS improvement.

## SDK references checked

- https://raw.githubusercontent.com/LiteLDev/LeviLamina/v26.60.12/src/mc/world/level/storage/loot/LootTable.h
- https://raw.githubusercontent.com/LiteLDev/LeviLamina/v26.60.12/src/mc/world/level/storage/loot/LootTableContext.h
- https://raw.githubusercontent.com/LiteLDev/LeviLamina/v26.60.12/src/mc/world/level/block/actor/RandomizableBlockActorContainerBase.h
- https://raw.githubusercontent.com/LiteLDev/LeviLamina/v26.60.12/src/mc/world/level/block/actor/ChestBlockActor.h
- https://raw.githubusercontent.com/LiteLDev/LeviLamina/v26.60.12/src/mc/world/inventory/FillingContainer.h
- https://raw.githubusercontent.com/LiteLDev/LeviLamina/v26.60.12/src/mc/world/level/ILevel.h
- https://raw.githubusercontent.com/LiteLDev/LeviLamina/v26.60.12/src/mc/world/actor/Actor.h
- https://raw.githubusercontent.com/LiteLDev/LeviLamina/v26.60.12/src/mc/deps/shared_types/legacy/ContainerType.h

Headers establish signatures and fields, not binary availability or execution frequency. Native compilation and runtime remain pending.

## Compatibility matrix

| Target | RC2 implementation / status |
|---|---|
| Vanilla Overworld, Nether and End deferred chests/barrels, copper/trapped/shulker, double chests | Generic scoped path; actual gameplay pending |
| Initial bonus chest | Existing starter logic retained; scoped generation attempted; direct bonus placement remains a blocker if symbols/call paths unavailable |
| Chest minecarts | Entity scope + matching marker shared handling; actual gameplay pending |
| Kingdom Reborn / A Kingdom Invaded, The Swords, SoulCraft, Overgrown Cities | No supplied archive available in this session; generic deferred table support targets these; cannot confirm generation mechanisms or gameplay |
| Other add-ons/native mods using native deferred loot generation | Generic path; no recompilation for new valid identifiers under the same native generation interface |
| Prefilled structure templates or arbitrary scripts bypassing native deferred generation | Not safely distinguishable from restored/player storage by current verified interfaces. Explicit per-addon generation callback/integration would require actual source and durable generation semantics; no speculative global writer or scanning added |
| Lootr v2.0.0 | Prior marker-backed chest path retained; regression pending. Supplied script handles ordinary chest, barrel and shulker blocks, explicitly bypasses double chests, and has no chest-minecart personal-inventory interaction handler |
| Lootr barrel interaction | The block handler cancels normal interaction and switches collision on the invisible inventory entity; repeated owner-selection messages can occur when that entity cannot be interacted with. Exact cause not isolated; test with companion disabled. No Lootr edit bundled |
| Friends/LAN/dedicated multiplayer | Authority guard retained/revised; independent personal copy and persistence untested |

The supplied Lootr BP/RP were inspected, not modified. The title fix remains separate. Its personal inventory mechanism saves/restores the block, uses hopper extraction to trigger loot generation, copies to a player-tagged invisible entity, and restores the source. Its block coverage is narrower than the companion's intended standalone coverage. Native source insertion is not proof of final Lootr copying.

## Tests actually run

- Pure C++ `tests/core.cpp`: PASS, 25,000 starter rolls, 100,000 normal rolls (1,011 guns, 100,000 ammo rewards), 1,000 forced matched pairs, 100,000 expanded registry rolls (987 guns).
- Pure C++ `tests/eligibility.cpp`: PASS, exact/alias path matching, arbitrary custom path with provenance, unproven rejection, storage exclusion, marker and proven minecart policy, duplicate claim and consumed-table fallback gates, capacity and smaller bounded sizes.
- Python metadata extraction on actual supplied default/Doom/Halo ZIPs: 133 gun / 62 ammo metadata candidates.
- Python unittest: 3 passed, 4 C++ scanner-dependent tests skipped (nlohmann JSON development header unavailable locally). CI retains scanner tests.
- Windows native compile/link: NOT run here. Minecraft gameplay and runtime performance: NOT run here.

## First validation (do not skip)

1. Build RC2 client artifact in GitHub Actions. Install DLL, generated manifest, modmenu file; retain config. Set `debug_logging` to true, gun=1, ammo=100, starter/standard/custom=true, restart. Confirm log version `1.0.0-rc.2`, `debug=true`.
2. Fresh disposable world with BOTH Lootr packs disabled, bonus chest on. Open bonus and village/ruined portal chest. Send log even if no TACZ items. Look for `[trace] utility-fill`, `table-fill`, `block-unpack`, `chest-open`, `deferred-return`, and `[loot-write] ADDED`. If failed, traces distinguish never invoked, unscoped, mismatch, preexisting, disabled and unsupported.
3. If successful, test mineshaft cart, player-placed storage, reopen and save/reload; then custom add-ons and other dimensions. Reenable Lootr only after standalone test. Repeat representative tests; isolate barrel with Lootr only (companion disabled). For all other release gates see README and TEST-PLAN.

Do not call this candidate a final validated release until standalone and required runtime checks pass.
