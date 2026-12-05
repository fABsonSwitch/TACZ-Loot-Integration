# Dev.5 diagnosis, SDK evidence and acceptance

## Confirmed dev.4 failure

`latest(9).log`: line 190 TACZ reported 133 guns and 62 ammo; lines 280–281 companion registry matches these counts, skipped=0, ammo%=100; lines 454–455 recorded M9A4 and 60 rounds in the Lootr bonus source. Line 1056 recorded `skipped ambiguous/existing items table=loot_tables/chests/ruined_portal.json actor=false marker=`. The existing `writeLoot` guard explicitly rejected `(!actor&&!lootr)`, even after the hook had established a fresh empty pre-fill inventory. This is not a rarity or space issue. The log does not establish which native caller invoked the ruined portal fill. Dev.5 obtains deferred generation context instead of accepting all empty inventories indiscriminately.

## Native API references

The exact v26.60.12 generated headers were inspected:

- https://raw.githubusercontent.com/LiteLDev/LeviLamina/v26.60.12/src/mc/world/level/block/actor/RandomizableBlockActorContainerBase.h
- https://raw.githubusercontent.com/LiteLDev/LeviLamina/v26.60.12/src/mc/entity/components_json_legacy/ContainerComponent.h
- https://raw.githubusercontent.com/LiteLDev/LeviLamina/v26.60.12/src/mc/world/level/levelgen/feature/BonusChestFeature.h
- https://raw.githubusercontent.com/LiteLDev/LeviLamina/v26.60.12/src/mc/world/Container.h
- https://raw.githubusercontent.com/LiteLDev/LeviLamina/v26.60.12/src/ll/api/memory/Hook.h

Three new scoped context hooks retain the existing fill writer and native item construction. A thread-local claim lives only during one native unpack/placement call; it is not a persistent receipt. If unpack uses a different string or container reference than fill, it will fail safely with `no-deferred-provenance`; the pending table is logged. A missing hook is logged and does not turn ordinary unmarked fills into permitted arbitrary writes. Full native symbol availability and actual call chain require CI/runtime verification. The bonus placement scope permits only the exact spawn bonus chest table, still subject to host, preempty and one-time checks. It does not guarantee host service availability during worldgen. Marker-backed generation retains prior behavior independent of these scopes. All code remains tied to the tested TACZ beta and pinned SDK.

## Lootr barrel investigation

Inspected the supplied `Lootr_Bedrock_v1.9.6_Linked_26.60(1).mcaddon`, in particular `Lootr_BP/scripts/main.js` and `Lootr_BP/entities/inventory.json` plus its marker loot tables. The source does not require this companion to convert the barrel or display the owner message. `handleLootBlock` cancels vanilla interaction, creates or selects an owner-tagged `lootr:inventory`, shows the `lootr.loot_changed` action bar and toggles collision. A second interaction with the entity is expected to open its native inventory. The barrel path shares this logic; the `entitySpawn` event applies the barrel variant. A user can therefore see the owner message while never targeting/opening the actual inventory entity. The script temporarily places a hopper under the block, returns an item and copies non-marker items into the entity before restoring the source. Dev.5 keeps the conservative marker/hopper reservation for this path. The supplied Lootr marker tables do not include ruined_portal.json, and the log shows no matching marker there.

There is no corresponding recorded companion write for the reported barrel; the report alone does not demonstrate an injection-induced failure or a unique Lootr code defect. No speculative Lootr changes are shipped. Test it in a fresh world without the companion, then with it; if both fail, isolate Lootr from other addons/native mods. Capture Minecraft content logs (script warnings can be separate from latest.log), particularly `[Lootr] Loot preparation failed`, `[Lootr] Loot generation failed` and `[Lootr] Restore failed`. If only the companion-enabled case fails, collect debug logs including exact table, marker and context. Unmarked source templates in Lootr may not reroll independently; the native writer cannot establish per-player delivery or persistent copy identity from this hook alone. A separate verified Lootr patch may be needed after isolation.

## Ordered gameplay acceptance

1. Compile via GitHub Actions. Check core, eligibility, registry tests and both native matrix jobs. Install client artifact into `mods/tacz_loot_integration/`. Keep all gun packs; do not replace TACZ. Retain your config; turn debug logging ON and restart. Check `provenance hooks block=true entity=true bonus=true`, `[registry]` and writer version/probabilities.
2. Disposable world **without Lootr**: enable bonus chest, verify approved pistol + 60; open fresh ruined portal, village chest, natural loot barrel, shipwreck, dungeon and custom addon chest. Each eligible inventory should receive full ammo. Test empty and populated player-placed chests and barrels (no new loot), reopen/save/reload, and double chest halves. For every natural successful fill, log should report `context=deferred-native`. If not, send latest.log before testing more.
3. Disposable world **with Lootr**, companion off: reproduce village barrel issue. Then enable companion, use another new world and test bonus, chest and barrel. Check owner-specific delivery and save/reload. If barrel fails both times, isolate Lootr. Do not reuse already-generated chests for probability testing.
4. Temporarily set gun chance 100, restart; test regular generated chests for random default, Doom and Halo items and matching full ammo including stack size 1; check in-game functionality. Restore 1%. At gun=0/ammo=100, each eligible chest with room should contain ammo only. At gun=100/ammo=0, matched ammo remains required. Config changes apply to new fills only.
5. Test custom tables using deferred generation; prefilled/scripted containers bypassing it remain unsupported. Add nonconventional chest table paths via existing allowlist only if verified to be legitimate generated chest tables.
6. Two players, first without Lootr (shared), then with Lootr (personal), verify same physical source, independent new personal rewards, no duplication after reopening/reconnect/restart, metadata transfer and no template contamination. Test host versus guest and dedicated server separately.
7. Record frame-time comparison with/without companion in identical world. Save & Quit, rejoin, long session. The source adds no recurring tick or scanning work, but overhead has not been measured.

## Remaining exceptions

Native hook coverage, capacity compaction and rollback in-game, 54-slot paired chest semantics, all custom weapon construction, ModMenuBE in-game, standalone and hosted/dedicated runtime, per-player Lootr persistence, and the barrel interaction are still unverified. Full or incompatible inventories, preexisting contents, native candidates that cannot be constructed, unsupported native call paths and custom scripted/prefilled inventories can be skipped. Existing native loot is never intentionally deleted to make room. The candidate cap check verifies the requested amount fits; metadata max-stack parity with TACZ remains to be tested for every custom ammo type. Do not treat this as a stable production release.

## Dev.5.1 linker hotfix

The dev.5 Windows link failed on direct imports for ContainerComponent::unpackLootTable and BonusChestFeature::$place. The v26.60.12 headers declare both MCNAPI. Dev.5.1 uses documented SymbolView runtime resolution and Windows x64 explicit-this detours for the actual member implementation names. Exact names were derived by compiling the header signatures with Clang's MSVC target. The original block unpack and fill hooks, scope checks and loot logic are unchanged. Optional entity/bonus hooks are registered only if silent symbol resolution succeeds, and report availability at startup. An absent bonus symbol may leave direct unmarked bonus fills unsupported; do not relax provenance checks to hide that issue. The pinned runtime must still confirm symbol availability and hook coverage; compilation has not been performed locally.
