# Evidence and acceptance gates

## Supplied files inspected
- TACZ-Bedrock-1.2.0-beta.1(1).zip: xmake.lua, workflow, src/mod/TaczMod.*, src/nbt/GunItem.cpp, AmmoItem.cpp, PackItem.cpp, src/pack/PackItems.cpp, GunPackLoader.cpp, GunPackParser.cpp.
- TACZ-Bedrock-client-windows-x64(2).zip: manifest and default gunpack index/data metadata. Offline extraction produced 70 gun candidates and 25 ammo definitions. These are not proven active runtime registry entries.
- Lootr_Bedrock_v1.9.6_Linked_26.60(2).mcaddon: Lootr_BP/scripts/main.js. `handleLootBlock` saves structure, temporarily uses a hopper, creates `lootr:inventory` with owner tag, discovers `lootr:*` marker, copies non-marker slots, restores structure. Existing inventory path does not create another personal inventory. The bonus chest marker is `lootr:spawn_bonus_chest`.

Verified metadata: glock_17/9mm/SEMI, m1911/45acp/SEMI, cz75/9mm/AUTO, p320/45acp/SEMI, m9a4/9mm/SEMI; both starter ammo limits 60. TACZ base items use typed tags GunId, GunFireMode, GunCurrentAmmoCount, HasBulletInBarrel, AmmoId. Upstream may add built-in attachments; this factory does not replicate all those effects.

## Candidate SDK references (public docs, not a pinned header validation)
- https://docs.levimc.org/LeviLamina/api/db/da6/LootTableUtils_8h_source.html
- https://docs.levimc.org/LeviLamina/api/d5/d35/RandomizableBlockActorContainerBase_8h_source.html
- https://levimc.org/faq/develop/levilamina/api-runtime/

The first CI compile verifies declarations, not runtime invocation. Avoid relying on `Level::isClientSide` alone in the client integrated server.

## Local results
`g++ -std=c++20 -Wall -Wextra -Werror -Isrc tests/core.cpp -o core-tests && ./core-tests`
PASS: 25,000 starter rolls, 100,000 regular rolls; guns=1013, ammo=19908, both=194. Also validates probability endpoints, capacity, duplicate registry, invalid config, and eligibility/previously generated planner flags. Does not test durability or gameplay.
`python -m unittest discover -s tests -p 'test_*.py' -v`
PASS: 3 cases (comments/malformed JSON, ZIP/duplicate, extracted reference whitelist).

## Required runtime validation (not run)
| Case | Pass criteria |
|---|---|
| Client and server build | Correct manifests, actual compiled DLLs, native hook symbol resolved |
| No TACZ / wrong TACZ | Safely inactive; no world change |
| Normal bonus | Actual bonus loot table only, one pistol + 60 matching rounds, original loot preserved |
| Regular generated containers | Independent 1%/20% rolls, 30 ammo, all dimensions, no unrelated container writes |
| Player storage | No mutation even if empty; custom prefilled only with provenance |
| Full containers | No original loot overwritten, durable pending bonus reward |
| Two-player local world | Host-only generation and shared inventory without Lootr |
| Lootr | Independent personal inventories, simultaneous opens, no source contamination, no reroll |
| Restart/reconnect | Durable no-duplicate semantics; NBT and owner preserved |
| TACZ items | Correct gun, reload, transfer, stack limit, save and sync |
| Dedicated server | Same semantics as hosted world |
| Custom packs | Correct active registry precedence and typed data |
| Performance | Compare CPU, frame times, memory, OBS and exploration baseline; no idle processing |

Do not promote this diagnostic to a release based on CI alone.
