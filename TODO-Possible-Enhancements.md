# Possible Enhancements — Implementation TODO

This is a second, forward-looking TODO derived from [`Possible enhancements`](Possible%20enhancements) and clarified by the user. It complements `TODO.md`; it does not replace the completed Pyro work. The product remains named **Redwind Contract Planner** for now even as supported systems expand beyond Redwind/Pyro.

## Source review and constraints

The requested upstream source is [StarCitizenWiki/scunpacked-data](https://github.com/StarCitizenWiki/scunpacked-data/), described by its maintainers as Star Citizen game-file data produced with [ScDataDumper](https://github.com/octfx/ScDataDumper). Its current root includes `starmap.json`, `starmap_positions.json`, and `ships.json`; it also has a `ships/` directory of per-ship records and a `contracts/` directory containing thousands of individual JSON records. A reviewed contract record includes fields such as `MissionType`, `Title`, `DisplayTitle`, and location pools. These facts mean source parsing and explicit haul-only filtering need their own phase before importing everything into the app.

Useful upstream references:

- [Repository and root data files](https://github.com/StarCitizenWiki/scunpacked-data/)
- [Starmap records](https://github.com/StarCitizenWiki/scunpacked-data/blob/master/starmap.json)
- [Starmap positions](https://github.com/StarCitizenWiki/scunpacked-data/blob/master/starmap_positions.json)
- [Ships index](https://github.com/StarCitizenWiki/scunpacked-data/blob/master/ships.json)
- [Per-ship records](https://github.com/StarCitizenWiki/scunpacked-data/tree/master/ships)
- [Per-contract records](https://github.com/StarCitizenWiki/scunpacked-data/tree/master/contracts)
- [Example contract record](https://github.com/StarCitizenWiki/scunpacked-data/blob/master/contracts/0044b7aa-70c2-4a53-a617-ea9d88ceb48e.json)

### Project rules to preserve

- Existing Pyro stations, their map layout, and the user-provided Gm matrix remain authoritative for those Pyro routes. Keep the 13 configured Pyro station names exact; add Stanton and Nyx from upstream data without replacing the Pyro set.
- Never compute operational travel distance from visual coordinates. Imported starmap positions may drive display geometry only. Jumpgate transitions must be represented in routes and counted; their Gm cost must be researched and explicitly sourced before it is used. Do not estimate it from visual coordinates. Until then, show the leg as unknown and do not claim a complete distance total.
- Source data is fetched by the application from the GitHub repository and cached locally. Existing cached data must remain usable without network access.
- Keep the main map and route exports as space-route visualizers. Planetary locations may be listed/identified as destinations, but exported space routes must not draw into or imply a planetside route; users navigate on a planet by reading that planet's map.
- Ship prefabs must not have a user-customizable ship name. Retain the custom largest box size a ship can carry and the ship's available capacity; use largest-box counts for contract load estimates and account for leftover capacity as an extra margin.
- Upstream mission and ship data are game-file extracts. Validate their structure and expose source/update provenance so data changes do not silently alter saved planning inputs.
- This TODO covers the main “Possible enhancements” section only. Commodity-profit suggestions and UEX API integration from “very maybe maybe — not now” are deliberately excluded.

## Phase A — Inspect and model upstream data

- [ ] Record the upstream repository branch/commit and inspect representative system, planetary location, ship, and contract records.
- [ ] Document schemas and stable identifiers for starmap hierarchy, positions, ship cargo capacity, and mission type/location fields.
- [ ] Identify and document the exact positive criteria for haul-only contracts; reject other mission families even when their names/descriptions mention cargo.
- [ ] Confirm which fields represent a system, planet/moon, orbital station, landing zone, and local dropoff point.
- [ ] Add source-data models separate from the current Pyro operational models, with optional/unavailable values where source fields are absent.
- [ ] Define how the fixed Pyro station list maps to upstream records; preserve user names and existing route IDs where aliases are needed.
- [ ] Define a schema version and provenance record containing repository URL, branch, commit/revision, retrieval time, and parser version.
- [ ] Confirm the upstream data coverage for Stanton and Nyx and map all systems, planets/moons, orbital locations, jumpgate endpoints, and stations to stable IDs.

**Phase complete when:** representative records have documented mappings, haul-only classification is explicit, and the design identifies which fields can and cannot be used for routing.

## Phase B — Multi-system world and route model

- [ ] Extend the world model from one system to a collection of systems with stable system/location identifiers.
- [ ] Model planetary surfaces and local dropoff locations as distinct hierarchical destinations, not as system-space stations.
- [ ] Add route legs that distinguish within-system travel, planet/local destination selection, and jumpgate transitions.
- [ ] Represent unknown distances explicitly and propagate unavailable legs into route validation and UI warnings.
- [ ] Research and cite a defensible jumpgate travel cost in Gm; make the value configurable/data-backed, and keep it unset until the research step is complete.
- [ ] Count and display each jumpgate transition in route plans even while its distance is unknown; once sourced, include its Gm cost in flight totals and optimization.
- [ ] Update casual and event route planning to partition jobs by system and account for system transitions without inventing costs.
- [ ] Expand system selection and route coverage to include the upstream Stanton and Nyx maps alongside existing Pyro.
- [ ] Preserve current single-system Pyro plans and saved fleet/event data through versioned migration or backward-compatible defaults.

**Phase complete when:** existing Pyro planning still behaves as before and multi-system routes correctly report unresolved jumpgate distances instead of generating misleading totals.

## Phase C — Cached GitHub data and scheduled refresh

- [ ] Implement an application data service that fetches the configured `StarCitizenWiki/scunpacked-data` source directly from GitHub.
- [ ] Cache the needed repository data locally so the app launches and supports planning offline using the latest successful cached snapshot.
- [ ] Add a manual “Update game data” action that fetches and applies the latest source revision.
- [ ] Automatically check for and apply source updates every three months, using stored last-successful-update metadata; do not block the UI while checking.
- [ ] If offline or an update fails, retain and use the last valid cache, report that it is stale/unavailable, and retry on a later eligible check.
- [ ] Fetch into staging, validate required files and schemas, then atomically replace the managed cache only after full validation.
- [ ] Record repository revision/commit, retrieval time, parser/schema version, and update summary with the cached snapshot.
- [ ] Keep the existing working data and report errors when network access, parsing, or validation fails.
- [ ] Never overwrite user-authored Pyro layout, saved fleets/prefabs, event team templates, or active contract inputs.
- [ ] Ensure update and cache paths work with the Linux and Windows packaging layouts; Windows runtime testing remains deferred to the later Windows test pass.

**Phase complete when:** the app can use a cached GitHub snapshot offline, update on demand, and perform a non-blocking automatic refresh after three months while preserving the previous valid cache on failure.

## Phase D — Source import and haul-contract catalog

- [ ] Implement a source reader for `starmap.json`, `starmap_positions.json`, `ships.json`/per-ship records, and `contracts/*.json`.
- [ ] Make parsing resilient to missing, additional, and malformed fields; retain diagnostics for skipped records.
- [ ] Import supported ship cargo-capacity fields into a catalog while preserving user capacity overrides.
- [ ] Remove custom ship-name editing from prefab definitions; use the upstream/model name as the prefab identity and assign numbered/custom ship names only to fleet instances.
- [ ] Retain a per-prefab maximum box size setting and define it as the largest box size that ship can carry.
- [ ] Estimate contract load using counts of that largest box size first, then account for leftover capacity as a safety margin/extra capacity rather than treating it as another full largest box.
- [ ] Specify the leftover-capacity margin rule before implementing its exact calculation; preserve the current user-adjustable contract box assumptions unless explicitly replaced.
- [ ] Import only contracts that pass the documented haul-only classification; map pickup, delivery, quantity, and location data when present.
- [ ] Keep source facts separate from user-entered contract counts, local modifications, and the existing adjustable box assumptions.
- [ ] Add a review/report summary for imported, updated, removed, unmatched, and skipped data so source changes are visible.

**Phase complete when:** a local import produces validated catalogs and only haul contracts are exposed to planning.

## Phase E — Expanded space map and planetary rendering

- [ ] Expand the in-app space map to render Stanton and Nyx alongside Pyro.
- [ ] Render star systems, planets/moons, orbital bodies, stations, and jumpgate endpoints using the repository's logical positions and hierarchy.
- [ ] Add a reusable sphere view for planetary bodies with documented coordinate conversion from upstream planetary map/position data.
- [ ] Render source-provided planetary locations on the correct body sphere and support pan/rotate/zoom plus selection and readable labels.
- [ ] Show a planetary destination as a destination marker/label in a space plan, but never render a planetside path in the space map or exported cargo-route image.
- [ ] Keep the planetary surface map as a reference for the user to navigate locally; do not infer surface flight distances or draw local routing unless specified in a later requirement.
- [ ] Clearly separate display coordinates from operational distance values; do not derive route distances from globe geometry.
- [ ] Provide graceful fallback rendering when a location has incomplete coordinates or is not mappable.

**Phase complete when:** the in-app map covers Pyro, Stanton, and Nyx, planetary bodies and repository-backed locations render in the right hierarchy, and exported space routes stay at the space-route level.

## Phase F — Verification, migration, and release readiness

- [ ] Add fixture-based parser tests using representative upstream data, including non-haul contracts, missing fields, and malformed records.
- [ ] Add tests for multi-system routes with known, unknown, and unavailable jumpgate distances.
- [ ] Add tests for data refresh validation, failed-download preservation, atomic replacement, and user-data retention.
- [ ] Add globe-coordinate and location-selection tests for valid and incomplete position data.
- [ ] Add tests for three-month refresh timing, offline cache fallback, and source revision/provenance display.
- [ ] Add tests confirming that exported space routes identify planetary destinations without drawing planetside paths.
- [ ] Add ship-prefab tests for largest-box constraints, leftover-capacity margin handling, and absence of custom prefab ship names.
- [ ] Verify older saved fleets, prefabs, and events still load after model/schema changes.
- [ ] Verify clean Linux build and update flow; schedule Windows build/update verification for the later Windows test pass.
- [ ] Update user documentation with data source, update behavior, haul-only filtering, unknown-distance behavior, and globe controls.

**Phase complete when:** the new source-backed workflows pass automated checks, saved user data remains compatible, and platform-specific verification status is clearly recorded.
