# Changelog

## 1.0.0 release candidate

Baseline: dev.5 source plus dev.5.1 five-file linker fix.

- Added alternative, narrowly scoped native entity-open and bonus internal placement integration points; primary hook remains preferred. Exact matching deferred container, level and table; no unrestricted markerless generation. Availability and actual call flow pending runtime verification.
- Retained all default loot probabilities, starter whitelist, custom registry, existing config keys, and optional Lootr/ModMenuBE behavior.
- Fixed regular gun construction failure fallback so the paired ammo is attempted even at 0% ammo-only probability.
- Protect Lootr's first occupied slot from compaction as well as insertion; keep its hopper-return reserve.
- Remove second full inventory copy in normal capacity path. Fixed-size vacancy and transaction masks for 27/54 slot inventories; candidate capacity reserved; cache gun-to-ammo indices.
- Skip disabled reward classes early; ordinary logs gated by diagnostic toggle. Existing bounded warning budget remains.
- Add fractional probability regression and 50% gun/0% ammo regression; planner-only timing harness; keep prior tests.
- Synchronize generated manifest target and log version at 1.0.0; CI checks artifact version and labels output RC.
- Configuration clamps now warn on invalid range; keep existing config and manifest template.
- No unrelated Lootr change: barrel interaction not isolated, and title fix is separate.

Native client/server compile, standalone runtime, multiplayer, chest minecart, bonus placement and barrel tests are release blockers. See audit and limitations.
