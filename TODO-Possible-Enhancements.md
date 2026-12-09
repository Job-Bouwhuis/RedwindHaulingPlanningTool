# Possible Enhancements — Implementation TODO

This is a second, forward-looking TODO derived from [`Possible enhancements`](Possible%20enhancements) and clarified by the user. It complements `TODO.md`; it does not replace the completed Pyro work. The product remains named **Redwind Contract Planner** for now even as supported systems expand beyond Redwind/Pyro.

## Source review and constraints

Phase A findings are tracked in [docs/SCUNPACKED_DATA_REVIEW.md](docs/SCUNPACKED_DATA_REVIEW.md).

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

- The GitHub repository is the leading authority for any world, location, station, position, ship, and contract data it provides. Repository values replace conflicting local values. Keep the supplied Pyro Gm grid as the fallback only for route legs for which the repository has no authoritative travel-distance value; never infer distances from positions.
- Never compute operational travel distance from visual coordinates. Imported starmap positions may drive display geometry only. Jumpgate transitions must be represented in routes and counted; their Gm cost must be researched and explicitly sourced before it is used. Do not estimate it from visual coordinates. Until then, show the leg as unknown and do not claim a complete distance total.
- Source data is fetched by the application from the GitHub repository and cached locally. Existing cached data must remain usable without network access.
- Keep the main map and route exports as space-route visualizers. Planetary locations may be listed/identified as destinations, but exported space routes must not draw into or imply a planetside route; users navigate on a planet by reading that planet's map.
- Contract entry should provide a helper to specify the actual contract(s) being planned and their pickup and dropoff locations. Contract endpoints may be planetary locations.
- Ship prefabs must not have a user-customizable ship name. Retain the custom largest box size a ship can carry and the ship's available capacity; use largest-box counts for contract load estimates and account for leftover capacity as an extra margin.
- Upstream mission and ship data are game-file extracts. Validate their structure and expose source/update provenance so data changes do not silently alter saved planning inputs.
- This TODO covers the main “Possible enhancements” section only. Commodity-profit suggestions and UEX API integration from “very maybe maybe — not now” are deliberately excluded.

## Phase A — Inspect and model upstream data

- [ ] Record the exact upstream repository branch/commit used for the implementation snapshot.
- [x] Inspect representative starmap, positions-file, ship, and contract records and identify the upstream files to consume.
- [ ] Document schemas and stable identifiers for ship cargo capacity and mission type/location fields.
- [x] Document starmap hierarchy and positions schemas, including the UUID join and explicit jump connection fields.
- [x] Confirm that the upstream `starmap.json` contains Pyro, Stanton, and Nyx system/body entries with UUID, name, parent, and type/classification fields.
- [x] Confirm the requested contract scope: import only dedicated cargo-hauling missions; exclude salvage and other mission families even when they contain hauling-related fields.
- [ ] Inspect positive hauling and contrasting non-haul records to establish the exact, field-based import predicate.
- [x] Implement conservative preliminary screening across mission/name text, descriptions, structured cargo amounts, generator family, and combat metadata.
- [x] Add visible UI labels for likely cargo-only candidates that still need verification, ambiguous candidates, and candidates excluded for possible combat/mixed content.
- [ ] Verify and tune the screening predicate against representative positive and negative records from the complete upstream catalog; never silently treat an uncertain candidate as confirmed cargo-only.
- [ ] Confirm which fields represent a system, planet/moon, orbital station, landing zone, and local dropoff point.
- [x] Add source-data models separate from the current planning models, with optional/unavailable values where source fields are absent.
- [ ] Define how existing Pyro IDs, aliases, and saved route references map to authoritative upstream records; prefer repository names and values while retaining stable migration links.
- [x] Define a schema version and provenance record containing repository URL, branch, commit/revision, retrieval time, and parser version.
- [ ] Confirm the upstream data coverage for Stanton and Nyx and map all systems, planets/moons, orbital locations, jumpgate endpoints, and stations to stable IDs.
- [x] Map available position entities and explicit jumpgate endpoints to starmap locations by source UUID.
- [x] Treat source positional values as correct display geometry, apply the user's requested Pyro 180° 3D rotation around the Ruin-to-Endgame axis, and keep source coordinates out of route-distance calculations.

**Phase complete when:** representative records have documented mappings, the dedicated-haul import predicate is verified against positive and negative examples, and the design identifies which fields can and cannot be used for routing. Phase A is in progress; the data-model foundation and initial source review are started, while exact schemas, source revision, haul-field predicate, and legacy-ID mapping remain open.

## Phase B — GitHub data updates and multi-system route foundation

- [x] Extend the core world model to hold multiple systems with stable app IDs and upstream UUIDs.
- [x] Model landing zones and surface locations as distinct hierarchical destinations, not as system-space stations.
- [x] Add route legs that distinguish within-system travel, planetary endpoints, and jumpgate transitions.
- [x] Represent unknown distances explicitly, and propagate unavailable legs into route summaries and user-facing warnings.
- [x] Import explicit jump-point links from the source `connections` array by endpoint UUID; retain reciprocal destination-system Gateway naming only as a fallback when a source link is absent.
- [ ] Research and cite a defensible jumpgate travel cost in Gm; make the value configurable/data-backed, and keep it unset until the research step is complete.
- [x] Count and display jumpgate transitions in route plans even while their distance is unknown; include a Gm cost only when configured from a source.
- [x] Fetch the repository's current default branch and immutable commit SHA from GitHub in the app.
- [x] Fetch and cache `starmap.json` and `starmap_positions.json` by commit, validating both before activating a snapshot.
- [x] Keep the previous valid cache active if an update fails; keep raw cached data available offline.
- [x] Add an on-demand “Update Game Data” action and a non-blocking startup refresh check after three months.
- [x] Record source URL, branch, commit, retrieval time, and parser schema version with each cached snapshot.
- [x] Parse the active snapshot's position entities, UUID joins, and explicit jump connections into the world model; preserve XYZ as raw source geometry.
- [ ] Feed imported world locations and jumpgate relationships into the casual and event route optimizers.
- [x] Add source-backed map selection for Stanton and Nyx alongside Pyro; multi-system route optimization remains open.
- [x] Preserve current single-system Pyro planning and saved fleet/event fields through backward-compatible defaults; the new routing metadata is optional.

**Phase status:** the app now fetches, validates, caches, and parses the active upstream starmap snapshot. It joins position entities to starmap locations by UUID and imports explicit jump connections from endpoint UUIDs; X/Y now render as display geometry under the user's direction, while all coordinates remain excluded from distance math. The route core models unknown jump distances and warns instead of presenting incomplete totals. The in-app map now selects source-backed systems; casual/event optimizers and contract inputs still use the Pyro-only matrix. The source `fuel_cost` is not a Gm distance and is not used as one.

**Phase complete when:** the active cached snapshot feeds source-backed systems and endpoints to the route planner, current Pyro values remain the fallback where no repository travel distance exists, and cross-system routes report unresolved jumps without misleading totals.

## Phase C — Source import and haul-contract catalog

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

## Phase D — Expanded space map and planetary rendering

- [x] Expand the in-app space map to render Stanton and Nyx alongside Pyro using a source-backed system selector.
- [x] Render stars, planets/moons, orbital bodies, stations, and jumpgate endpoints using repository positions and hierarchy; draw planetary orbit rings and only draw station rings when separated from existing body orbits. Hide surface/landing locations on the system map for a future planetary view, and avoid overlapping labels.
- [ ] Add a reusable sphere view for planetary bodies with documented coordinate conversion from upstream planetary map/position data.
- [ ] Render source-provided planetary locations on the correct body sphere and support pan/rotate/zoom plus selection and readable labels.
- [ ] Show a planetary destination as a destination marker/label in a space plan, but never render a planetside path in the space map or exported cargo-route image.
- [ ] Keep the planetary surface map as a reference for the user to navigate locally; do not infer surface flight distances or draw local routing unless specified in a later requirement.
- [ ] Clearly separate display coordinates from operational distance values; do not derive route distances from globe geometry.
- [ ] Provide graceful fallback rendering when a location has incomplete coordinates or is not mappable.

**Phase complete when:** the in-app map covers Pyro, Stanton, and Nyx, planetary bodies and repository-backed locations render in the right hierarchy, and exported space routes stay at the space-route level. The source-backed 2D system maps are now in the UI; planetary sphere views and export verification remain open.

## Phase E — Contract helper and endpoint selection

- [ ] Add a guided contract helper to make it quick to specify one or more active contracts and where each contract is picked up and delivered.
- [ ] Let users choose pickup and dropoff endpoints by searching/selecting from the location list, including planetary locations from the imported repository data.
- [ ] Let users choose pickup and dropoff endpoints directly from the rendered map by clicking a location and using the existing in-map popup/control pattern.
- [ ] Extend the in-map popup to identify the selected location and assign it to the relevant contract as a pickup or dropoff, while preserving the existing station pickup/dropoff count controls for the modes that use counts.
- [ ] Represent space stations and planetary locations as valid contract endpoints while keeping the route visualization at the space level; label the planet and local destination without drawing a planetside route.
- [ ] Keep manually entered contract details separate from the fetched contract catalog so users can plan contracts not represented in source data.
- [ ] Ensure changing or removing a contract updates the shared route map and route exports consistently.

**Phase complete when:** users can quickly define active contracts and their endpoints either from a searchable location list or by selecting locations in the map popup, including planetary pickup/dropoff endpoints.

## Phase F — Verification, migration, and release readiness

- [ ] Add fixture-based parser tests using representative upstream data, including non-haul contracts, missing fields, and malformed records.
- [ ] Add tests for multi-system routes with known, unknown, and unavailable jumpgate distances.
- [ ] Add tests for data refresh validation, failed-download preservation, atomic replacement, and user-data retention.
- [ ] Add globe-coordinate and location-selection tests for valid and incomplete position data.
- [ ] Add tests for three-month refresh timing, offline cache fallback, and source revision/provenance display.
- [ ] Add tests confirming that exported space routes identify planetary destinations without drawing planetside paths.
- [ ] Add tests for creating/editing multiple contracts and selecting space or planetary endpoints by list search and map selection.
- [ ] Add ship-prefab tests for largest-box constraints, leftover-capacity margin handling, and absence of custom prefab ship names.
- [ ] Verify older saved fleets, prefabs, and events still load after model/schema changes.
- [ ] Verify clean Linux build and update flow; schedule Windows build/update verification for the later Windows test pass.
- [ ] Update user documentation with data source, update behavior, haul-only filtering, unknown-distance behavior, and globe controls.

**Phase complete when:** the new source-backed workflows pass automated checks, saved user data remains compatible, and platform-specific verification status is clearly recorded.
