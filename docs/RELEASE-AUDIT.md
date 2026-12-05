# v1.0.0 candidate audit

## Baseline and evidence
Reconstructed from supplied dev.5 source + dev.5.1 patch. Latest runtime log lines 279–284 show manifest dev.4, DLL dev.5.1, registry 3/133/62/0 and block=true/entity=false/bonus=false. Lines 560–561, 1063, 1138, 1349 show marker-backed bonus and regular injections. Lootr was active (372–374), so this is not proof of standalone operation. Inspected the supplied upstream TACZ source (PackItems, GunItem, ShootRules, GunPackLoader, GunPackParser, StackLimitProbe) and Lootr v2.0.0 script. Private remote repo and exact installed game binary are not available for direct verification here; source archives are the baseline.

## Hook review
- LootFillProbe: existing typed static hook, authoritative level, enabled TACZ, explicit chest path, empty prefill, matching scoped evidence or recognized Lootr marker, bounded postfill transaction. Skip unrelated events. No periodic processing. Scope-local claim is not a durable per-container receipt.
- BlockUnpackProbe: existing exact SDK typed member hook, snapshots nonempty deferred table for duration of unpack. No pointer retention after call.
- EntityUnpackProbe: existing optional exact runtime symbol; previously unresolved. EntityOpenProbe: new fallback using documented MCAPI `bool ContainerComponent::openContainer(Actor&, Player&)`. Claims only the exact current nonempty deferred table, native container and host level. No independent write; requires nested fill. Actual call path not verified.
- BonusPlaceProbe: existing exact runtime symbol; previously unresolved. BonusInternalProbe: new alternate `bool BonusChestFeature::_place(BlockSource&, BlockPos const&, Random&) const`, MCNAPI. Decorated name derived from matching signature with Clang MSVC target. Silent resolution and static signature check; no direct link, no guessed addresses. Exact bonus table only. If host level unavailable during worldgen, skip rather than modify unverified context.
- Installed only once per enable; reverse teardown. Engine thread/lifecycle serialization assumptions remain unverified in Windows runtime. No new workers/ticks/render/network hooks.

Pinned header references:
https://raw.githubusercontent.com/LiteLDev/LeviLamina/v26.60.12/src/mc/entity/components_json_legacy/ContainerComponent.h
https://raw.githubusercontent.com/LiteLDev/LeviLamina/v26.60.12/src/mc/world/level/levelgen/feature/BonusChestFeature.h

## Local test results
- g++ C++20 with -O2 -Wall -Wextra -Werror: core PASS, 25,000 starters, 100,000 regular rolls (1,011 gun pairs, 100,000 ammo), 1,000 forced pairs, 100,000 large-pool rolls (987 gun pairs), additional 100,000 fractional-probability and 10,000 mixed-probability checks.
- Eligibility executable PASS: deferred/actorless provenance model, wrong context rejection, matching marker, scope-local claims, capacity decisions. Does not exercise native container callbacks.
- Python reference extractor: 3 unit tests PASS; supplied default/Doom/Halo metadata audit 133 guns and 62 ammo candidates. This is not the compiled C++ scanner or proof of runtime registration.
- C++ scanner and four scanner integration tests: NOT RUN locally, nlohmann/json.hpp absent; CI installs dependency and builds scanner. Windows native client/server build NOT RUN; no Windows SDK/link libraries or game binary in this environment. CI retains matrix and gates.

## Planner-only timing (one local run, Linux g++ -O2)
Synthetic 133/10,000 gun registries, 100,000 events per setting. Nanoseconds measured with steady_clock, including timer overhead; peak memory and native hook time not measured. Outliers and scheduling noise substantial. Same checksums before/after.

| Guns / chance | Baseline mean / p50 / p95 / p99 / max ns | Candidate mean / p50 / p95 / p99 / max ns |
|---|---|---|
|133 / 1%|68.1 / 60 / 71 / 161 / 49164|80.6 / 60 / 71 / 120 / 807103|
|133 / 100%|138.4 / 130 / 151 / 170 / 277788|89.9 / 80 / 91 / 111 / 110587|
|10000 / 1%|92.7 / 80 / 101 / 310 / 74753|88.6 / 80 / 100 / 220 / 63675|
|10000 / 100%|216.0 / 200 / 311 / 421 / 61693|124.2 / 110 / 200 / 260 / 108634|

Prepared registry construction only (not archive scanning): 56.1 to 56.6 microseconds (133), 3815.5 to 3757.4 microseconds (10000). The forced gun path is faster in this run; the default small-registry mean is noisier and worse. Do not extrapolate to FPS. Extra gun-to-ammo index vector costs one size_t per eligible gun plus capacity. Removing the second native snapshot avoids up to 27/54 ItemStack copies in the common path, not measured on game binary. Fixed masks and vacancy arrays avoid three types of small allocation; transactional original snapshot and readback retained. No persistent registry cache or background work added. No native startup memory, peak memory, repeated-world memory or OBS measurements available.

## Lootr barrel
The supplied v2.0.0 script cancels block interaction, selects/spawns owner-tagged inventory, emits the owner message and enables collision. This can happen without successful native inventory opening. No companion write was established for reported failing barrel. Test Lootr alone first, then companion; check script content logs for preparation/generation/restore failures. No speculative alteration to Lootr. Unknown-title fix is separate.

## Release gates
Follow README and TEST-PLAN. Especially: fresh world WITHOUT both Lootr packs, bonus then ruined portal then village/barrel/minecart, empty player storage, reopen/save/reload; repeat with Lootr and debug enabled. Verify 100% gun test on fresh containers, restore 1%; verify host/guest independence and dedicated server. Keep dev.5.1 backup. Do not publish RC as validated stable until these pass.
