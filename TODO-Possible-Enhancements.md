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
- Keep the planner primarily cargo-focused: route optimization must preserve which pickup cargo belongs to which contract and which dropoff receives it, so users can identify and separate loads without guessing.
- Contract entry should provide a helper to specify the actual contract(s) being planned and their pickup and dropoff locations. Contract endpoints may be planetary locations. With exactly one configured dropoff, treat it as the shared destination for all pickups. With multiple dropoffs, require explicit pickup-to-dropoff contract assignments and route each load accordingly.
- Cross-system route planning must include jumpgate transitions as route legs. Hide jump point names on the starmap; keep gateway stations visible and retain jump connections in route planning.
- Ship prefabs must not have a user-customizable ship name. Retain the custom largest box size a ship can carry and the ship's available capacity; use largest-box counts for contract load estimates and account for leftover capacity as an extra margin.
- Upstream mission and ship data are game-file extracts. Validate their structure and expose source/update provenance so data changes do not silently alter saved planning inputs.
- This TODO covers the main “Possible enhancements” section only. Commodity-profit suggestions and UEX API integration from “very maybe maybe — not now” are deliberately excluded.

## Phase A — Inspect and model upstream data

- [x] Record the exact upstream repository branch/commit used for the implementation snapshot in the source review.
- [x] Inspect representative starmap, positions-file, ship, and contract records and identify the upstream files to consume.
- [x] Document schemas and stable identifiers for ship records, contract mission types, cargo orders, and location pools, including fields that remain unavailable or ambiguous.
- [x] Document starmap hierarchy and positions schemas, including the UUID join and explicit jump connection fields.
- [x] Confirm that the upstream `starmap.json` contains Pyro, Stanton, and Nyx system/body entries with UUID, name, parent, and type/classification fields.
- [x] Confirm the requested contract scope: import only dedicated cargo-hauling missions; exclude salvage and other mission families even when they contain hauling-related fields.
- [x] Define conservative preliminary field-based classification boundaries from representative records; do not treat order/objective presence or text alone as proof of cargo-only status.
- [x] Implement conservative preliminary screening across mission/name text, descriptions, structured cargo amounts, generator family, and combat metadata.
- [x] Add visible UI labels for likely cargo-only candidates that still need verification, ambiguous candidates, and candidates excluded for possible combat/mixed content.
- [x] Document which fields represent a system, planet/moon, orbital station, landing zone, and contract-local dropoff point.
- [x] Add source-data models separate from the current planning models, with optional/unavailable values where source fields are absent.
- [x] Define how existing Pyro IDs, aliases, and saved route references map to authoritative upstream records; prefer repository names and values while retaining stable migration links.
- [x] Define a schema version and provenance record containing repository URL, branch, commit/revision, retrieval time, and parser version.
- [x] Confirm the upstream data coverage for Stanton and Nyx and document the source-UUID identity and position-join coverage for systems, planets/moons, orbital locations, jumpgate endpoints, and stations, including unmatched-record diagnostics.
- [x] Map available position entities and explicit jumpgate endpoints to starmap locations by source UUID.
- [x] Treat source positional values as correct display geometry, apply the user's requested Pyro 180° 3D rotation around the Ruin-to-Endgame axis, and keep source coordinates out of route-distance calculations.

**Phase complete when:** the immutable source snapshot, record schemas, stable identifiers, world/location hierarchy, legacy Pyro alias mappings, and conservative classification boundaries are documented. Positive/negative validation against the full contract corpus is tracked in Phase C because the app does not fetch or parse the contract catalog yet. Phase A is complete; no uncertain contract may be treated as confirmed cargo-only before that validation.

## Phase B — GitHub data updates and multi-system route foundation

- [x] Extend the core world model to hold multiple systems with stable app IDs and upstream UUIDs.
- [x] Model landing zones and surface locations as distinct hierarchical destinations, not as system-space stations.
- [x] Add route legs that distinguish within-system travel, planetary endpoints, and jumpgate transitions.
- [x] Represent unknown distances explicitly, and propagate unavailable legs into route summaries and user-facing warnings.
- [x] Import explicit jump-point links from the source `connections` array by endpoint UUID; retain reciprocal destination-system Gateway naming only as a fallback when a source link is absent.
- [x] Configure jumpgate travel as 15 Gm per transition, per the user's explicit planning rule, regardless of repository or published values; add two minutes of entry time per gate to Event return-time estimates. The 15 Gm value is a user-defined planning constant, not a sourced physical distance. [Official CIG Comm-Link, rehosted by Star Citizen Wiki](https://starcitizen.tools/Comm-Link:UEE_Queries_-_Jump-Points) describes variable traversal time across thousands of light years and is not used to override the user's rule.
- [x] Count and display jumpgate transitions in route plans and include the user-defined 15 Gm planning cost for each transition.
- [x] Fetch the repository's current default branch and immutable commit SHA from GitHub in the app.
- [x] Fetch and cache `starmap.json` and `starmap_positions.json` by commit, validating both before activating a snapshot.
- [x] Keep the previous valid cache active if an update fails; keep raw cached data available offline.
- [x] Add an on-demand “Update Game Data” action and a non-blocking startup refresh check after three months.
- [x] Record source URL, branch, commit, retrieval time, and parser schema version with each cached snapshot.
- [x] Parse the active snapshot's position entities, UUID joins, and explicit jump connections into the world model; preserve XYZ as raw source geometry.
- [x] Preserve starmap records that have no matching position entity as locations with missing display geometry where route identity and system ancestry are usable; retain unmatched position UUIDs as diagnostics instead of joining by name.
- [x] Feed imported world locations and jumpgate relationships into the casual and event route optimizers.
- [x] Extend casual and event optimization to construct routes across supported star systems, including explicit gateway transitions and unavailable-distance reporting.
- [x] Add an optional contract helper with an identity, pickup, and dropoff per contract; route assignments carry those IDs through pickup and matching delivery stops. Keep station-count entry as the quick aggregate workflow, with one shared dropoff applying to all aggregate pickups.
- [x] Add source-backed map selection for Stanton and Nyx alongside Pyro and feed those imported locations into Casual and Event planning.
- [x] Preserve current single-system Pyro planning and saved fleet/event fields through backward-compatible defaults; the new routing metadata is optional.

**Phase B status: complete.** The app fetches, validates, caches, and parses the active upstream starmap snapshot. It joins positioned locations by UUID, preserves usable unpositioned locations, diagnoses unmatched position UUIDs, and imports explicit jump connections. Coordinates remain display geometry and never feed distance math. Casual and event optimizers receive source-backed locations and the world graph, with user-provided Pyro distances retained, jumpgate transitions costed at the user-defined 15 Gm each, and other unavailable travel legs reported as incomplete. Event return-time estimates add two minutes per gate entry. The optional contract helper records a named pickup/dropoff pair and keeps the contract identity on pickup and delivery route stops. The source `fuel_cost` is not used as a Gm distance.

**Phase complete when:** the active cached snapshot feeds source-backed systems and endpoints to the route planner, current Pyro values remain the fallback where no repository travel distance exists, casual/event routes can cross systems through gateway stations while reporting unresolved jumps without misleading totals, and identified contracts retain their pickup/dropoff ownership through routing.

## Phase C — Source import and haul-contract catalog (ON HOLD)

- [x] Implement a source reader for `starmap.json`, `starmap_positions.json`, `ships.json`, and individual `contracts/*.json` records; enumerate the contract tree from the immutable GitHub commit and cache the complete catalog by commit.
- [x] Make parsing resilient to missing, additional, and malformed contract/ship fields; retain diagnostics for invalid or skipped records.
- [ ] Fetch and parse `ships/<ClassName>.json` detail records where they expose supported ship facts.
- [ ] Import supported ship cargo-capacity fields into a catalog while preserving user capacity overrides.
- [x] Remove custom ship-name editing from prefab definitions; choose the upstream model and use its source name/class identity for the prefab, while fleet instances keep their editable names.
- [ ] Retain a per-prefab maximum box size setting and define it as the largest box size that ship can carry.
- [ ] Estimate contract load using counts of that largest box size first, then account for leftover capacity as a safety margin/extra capacity rather than treating it as another full largest box.
- [ ] Specify the leftover-capacity margin rule before implementing its exact calculation; preserve the current user-adjustable contract box assumptions unless explicitly replaced.
- [x] Use `MissionType.Name` values `Hauling`, `Hauling - Stellar`, and `Hauling - Interstellar` as the dedicated hauling allowlist. No UUID verifier is required.
- [ ] Import only contracts that pass the documented haul-only classification; map pickup, delivery, quantity, and location data when present.
- [ ] Inspect hauling-family records in the complete fetched catalog for mixed/combat content and label uncertain records for user review.
- [ ] Keep any unsupported or ambiguous candidate in the review state; do not promote the likely cargo-only UI label to a confirmed import state until the corpus check is complete.
- [ ] Verify and tune the screening predicate against confirmed positive hauling and negative mixed/non-haul records from the complete upstream catalog; never silently treat an uncertain candidate as confirmed cargo-only.
- [ ] Keep source facts separate from user-entered contract counts, local modifications, and the existing adjustable box assumptions.
- [ ] Add a review/report summary for imported, updated, removed, unmatched, and skipped data so source changes are visible.

**Phase C status:** the app now downloads and caches `ships.json` plus the complete `contracts/*.json` tree by immutable commit, using bounded parallel downloads and retaining the last active catalog if the new catalog fails. A source reader parses ship identities, optional explicitly named capacity fields, contract hauling orders, location pools, combat data, and classification reviews. The classifier uses the user-approved `MissionType.Name` allowlist (`Hauling`, `Hauling - Stellar`, `Hauling - Interstellar`) and keeps mixed/combat or incomplete records visible for review. Fleet prefab creation chooses an upstream model and stores its source identity; capacity remains a user-defined estimate where the source exposes no explicit SCU field. Remaining work includes importing classified contracts into planning, implementing the largest-box estimate with the leftover margin, checking ship detail records for supported facts, and reporting catalog changes across updates.

**Phase complete when:** a local import produces validated catalogs and only haul contracts are exposed to planning.

## Phase D — Expanded space map and planetary rendering

- [x] Expand the in-app space map to render Stanton and Nyx alongside Pyro using a source-backed system selector.
- [x] Render stars, planets/moons, orbital bodies, stations, and jumpgate endpoints using repository positions and hierarchy; draw planetary orbit rings and only draw station rings when separated from existing body orbits. Hide surface/landing locations on the system map for a future planetary view, and avoid overlapping labels.
- [x] Hide jump point markers and names from the starmap display while keeping gateway stations visible; preserve jump connections for cross-system route calculation.
- [x] Add a reusable sphere view for planetary bodies with documented coordinate conversion from upstream planetary map/position data.
- [x] Render source-provided planetary locations on the correct body sphere and support rotation, zoom, marker selection, and readable labels.
- [ ] Show a planetary destination as a destination marker/label in a space plan, but never render a planetside path in the space map or exported cargo-route image.
- [x] Keep the planetary surface map as a reference for the user to navigate locally; do not infer surface flight distances or draw local routing unless specified in a later requirement.
- [x] Clearly separate display coordinates from operational distance values; do not derive route distances from globe geometry.
- [x] Provide graceful fallback rendering when a location has incomplete coordinates or is not mappable.

**Phase D status:** the source-backed system map continues to cover Pyro, Stanton, and Nyx. Jump point markers are hidden. Double-clicking a planet or moon opens a reference sphere with source-provided planetary locations; it supports rotation and zoom, and locations without usable positions are reported at the bottom of the view. Planetary markers are visual references only. Routes and distance calculations are not drawn or derived on the sphere. The remaining Phase D item is showing planetary destinations as labeled markers in the space plan; contract endpoint assignment is tracked in Phase E.

**Phase complete when:** the in-app map covers Pyro, Stanton, and Nyx, planetary bodies and repository-backed locations render in the right hierarchy, and exported space routes stay at the space-route level. Planetary destination markers in the space plan remain open for Phase E endpoint integration.

## Phase E — Contract helper and endpoint selection

- [ ] Add a guided, cargo-focused contract helper to make it quick to specify each active contract, its pickup location(s), its dropoff location, and its cargo grouping.
- [x] Let users choose pickup and dropoff endpoints by searching/selecting from the location list, including planetary locations from the imported repository data.
- [x] Let users choose pickup and dropoff endpoints from the map: station popup actions assign the selected helper row, and selected planetary-sphere markers can be assigned as pickup/dropoff.
- [x] Extend the station popup to identify the selected station and assign it to the selected contract as pickup or dropoff, while preserving pickup/dropoff count controls.
- [x] Represent space stations and planetary locations as valid helper endpoints. Space-map routes connect to the owning planet marker and label the local destination without drawing a planetside path.
- [x] Treat one configured dropoff as a shared destination for all pickup contracts without requiring per-contract destination assignment.
- [x] When more than one dropoff is configured, keep explicit pickup-to-dropoff mappings so the planner knows which cargo goes where.
- [ ] Preserve contract identity and cargo grouping through assignment, loading, route ordering, and delivery; show enough contract/stop labeling in the UI and exports to keep different loads mentally separable.
- [ ] Optimize routes using each contract's actual pickup and dropoff relationship, including multi-system and planetary endpoints; never send a contract's cargo to another contract's destination.
- [ ] Keep manually entered contract details separate from the fetched contract catalog so users can plan contracts not represented in source data.
- [ ] Ensure changing or removing a contract updates the shared route map and route exports consistently.

**Phase complete when:** users can quickly define cargo contracts and endpoints from search or map selection; a single dropoff acts as the shared destination, while multiple dropoffs have explicit contract mappings; route displays preserve which cargo goes where across supported systems.

**Phase E status:** the contract helper has searchable pickup/dropoff selectors for upstream orbital stations and planetary locations with system/body context. The station map popup assigns its location to the currently selected helper row, and the planetary reference sphere can assign a selected local marker as pickup or dropoff. Casual route overlays draw legs on whichever source-backed system is selected; planetary endpoints terminate at the owning planet marker and identify the local destination instead of drawing a surface leg. Exported images and readable display names for source-backed locations remain open.

## Phase F — Verification, migration, and release readiness

- [ ] Add fixture-based parser tests using representative upstream data, including non-haul contracts, missing fields, and malformed records.
- [ ] Add tests for multi-system routes with known, unknown, and unavailable jumpgate distances.
- [ ] Add tests for data refresh validation, failed-download preservation, atomic replacement, and user-data retention.
- [ ] Add globe-coordinate and location-selection tests for valid and incomplete position data.
- [ ] Add tests for three-month refresh timing, offline cache fallback, and source revision/provenance display.
- [ ] Add tests confirming that exported space routes identify planetary destinations without drawing planetside paths.
- [ ] Add tests for creating/editing multiple contracts and selecting space or planetary endpoints by list search and map selection.
- [ ] Verify a single configured dropoff receives all pickup cargo, and multiple configured dropoffs require and respect explicit contract-to-dropoff mappings.
- [ ] Verify contract identity remains visible in route plans and exports when several contracts share pickup or dropoff stops.
- [ ] Verify jump point names are hidden from the system map while gateway stations and route connections remain available.
- [ ] Add ship-prefab tests for largest-box constraints, leftover-capacity margin handling, and absence of custom prefab ship names.
- [ ] Verify older saved fleets, prefabs, and events still load after model/schema changes.
- [ ] Verify clean Linux build and update flow; schedule Windows build/update verification for the later Windows test pass.
- [ ] Update user documentation with data source, update behavior, haul-only filtering, unknown-distance behavior, and globe controls.

**Phase complete when:** the new source-backed workflows pass automated checks, saved user data remains compatible, and platform-specific verification status is clearly recorded.

## Phase G — Final optional free-route destination tool

This is deliberately the last feature to implement, after Phases A–F are complete. It is a small navigation convenience and must not displace or weaken cargo-contract planning.

- [ ] Allow the user to right-click an empty/deadspace point on the system map and choose **Route Here** only when no contracts are configured.
- [ ] Resolve the clicked location to a valid quantum-travel marker, such as a station, planet, asteroid base, or other supported space POI; never create a route endpoint at an arbitrary point in deadspace.
- [ ] Make the selected valid marker the destination for a free route across supported systems, using gateway transitions where needed and the same sourced-distance/unknown-distance rules as cargo routes.
- [ ] Keep the context-menu option unavailable whenever one or more contracts are configured, and clear the free-route destination when contract planning begins.
- [ ] Verify the context action resolves to a valid marker, remains unavailable with contracts, and does not invent a distance for any unresolved route leg.

**Phase complete when:** after all cargo, data, map, and migration work is complete, users can right-click deadspace and request a route to a valid quantum marker only while no contracts are configured.
