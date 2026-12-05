# dev.5 test status and acceptance plan

## Dev.5 verified locally

- `g++ -std=c++20 -Wall -Wextra -Werror -Isrc tests/eligibility.cpp` passed. Tests cover actorless markerless ruined portal and village fills with supplied deferred provenance, storage/manual unmarked fills without provenance, actor presence, exact Lootr markers, unsupported sizes, prior occupancy, existing TACZ items, one-time scope claim, and one-/two-slot capacity with hopper reserve. These are pure policy tests, not Minecraft native tests.
- Re-ran planner and offline metadata tests; results below. Added explicit one-round-stack pair and ammo-only tests.
- Re-ran the offline metadata inspector on actual supplied default, Doom and Halo archives: 133 gun and 62 ammo candidates. Registry code and build dependencies unchanged from the compiled dev.4; actual C++ scanner tests rerun by CI.
- The pinned SDK headers confirm the signatures of `RandomizableBlockActorContainerBase::unPackLootTable`, `ContainerComponent::unpackLootTable`, `BonusChestFeature::$place`, and existing `fillContainer`. Static assertions enforce these signatures at compilation. The new native hooks have not been compiled, installed or exercised locally.

## Retained planner and metadata tests

- C++ planner compiled with `g++ -std=c++20 -Wall -Wextra -Werror -Isrc tests/core.cpp`.
- 25,000 starter simulations; five-pistol whitelist; 60 matching rounds.
- 100,000 ordinary rolls; 1,011 guns; all 100,000 include full matching/random ammo.
- 1,000 forced pairs; ammo-only endpoints 0/50/100; capacity and path guards.
- Expanded pool with 500 additional gun/ammo IDs; 100,000 rolls preserve 1% total gun chance.
- Three offline Python metadata-inspector tests passed. Separate offline scan of supplied default, Doom and Halo archives found 133 gun and 62 ammo metadata candidates. Limits 1,4,6,16,24,25,30,36,42,48,50,60,64. These results are not tests of the new native scanner or game registrations.

## Pending GitHub Actions

`registry_driver.cpp` is compiled against the same independent scanner used by the DLL; tests in `test_native_registry.py` exercise ZIP/folder discovery, comments, nested IDs, cross-pack references, built-in attachment defaults, duplicate precedence, malformed shadow entries, 140 packs and malformed archives, plus config clamping/reset. These were not executed locally in this environment (nlohmann JSON headers not installed). The user compiled dev.4 successfully; the workflow reruns these unchanged scanner tests before dev.5 packaging. CI installs dependencies and must run these tests before the Windows client/server builds. Native hook, ZIP dependency and runtime adapter compilation still need CI verification. CI does not include private pack archives.

## Optional actual-pack scanner test after dependencies are installed

Run `python tools/audit_fixture_packs.py /path/to/registry-driver /path/to/TACZ-client.zip /path/to/Doom.zip /path/to/Halo.zip`. This copies only default-pack metadata into a temporary folder and links/copies the two private ZIPs for the scanner. The tool displays the scanner's real candidate list and checks all ammo IDs/limits against the offline inspector. It does not prove runtime acceptance. The source repo contains no assets from these packs.

## Manual tests

Use the detailed README checklist. Native item creation for every valid pack definition, effective runtime stack caps, built-in attachment fidelity, standard/custom loot detection, player storage exclusion, Lootr per-player generation and persistence, dedicated/hosted multiplayer, normal Save & Quit, ModMenuBE sliders and reset, and measured performance are still unverified. No current build should be called a release. In-game tests must specifically check whether `context=deferred-native` is reached for a fresh ruined portal without Lootr, a fresh village chest, barrels and starter chest. See DEV5-NOTES.md for the exact ordered test matrix and known limits.
