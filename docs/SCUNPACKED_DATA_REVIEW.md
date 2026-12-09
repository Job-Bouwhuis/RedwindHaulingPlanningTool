# scunpacked-data review — Phase A

## Authority and fallback rules

- `StarCitizenWiki/scunpacked-data` leads for every field it provides: world hierarchy, system/body/location names, logical positions, ship facts, and contract facts.
- If upstream provides a value that conflicts with a local value, the upstream value wins. Local IDs and saved plans need an explicit migration/alias mapping to the upstream stable UUIDs.
- The user confirmed that the supplied Pyro Gm grid remains the fallback for route legs for which upstream contains no authoritative travel-distance value.
- Never derive a travel distance from display coordinates. A jumpgate is a counted route transition; its Gm cost must be explicitly sourced before it contributes to distance totals or optimization.

## Repository structure observed

The requested repository is [StarCitizenWiki/scunpacked-data](https://github.com/StarCitizenWiki/scunpacked-data/), described in its repository page as extracted Star Citizen game data produced with [ScDataDumper](https://github.com/octfx/ScDataDumper). Its root includes `starmap.json`, `starmap_positions.json`, and `ships.json`; ship and contract details are also split into `ships/` and `contracts/` directories. The `contracts/` directory contains thousands of per-record JSON files, so the app should fetch/import the relevant data instead of treating a small checked-in hand-maintained sample as the source of truth.

## Fields seen in representative records

### Starmap

An inspected starmap record is a JSON object with fields including `UUID`, `Name`, `Description`, `ParentUUID`, `Type` (including a type name/classification), `Size`, `QuantumTravel`, visibility flags, and `Amenities`. This supports a hierarchical world model keyed by source UUID rather than display name. Parent relationships and type/classification should be preserved; do not flatten planets, orbital stations, and surface locations into indistinguishable station records.

### Starmap positions

The source `starmap_positions.json` is an object containing `entities` and `connections` arrays. Each entity includes `uuid`, `name`, `type`, `system`, `parent_uuid`, display flags, and `x`, `y`, `z`. The `uuid` directly joins to a `UUID` in `starmap.json`; the entity name/type/parent are enriched from that record. The exporter accumulates nested object-container positions into world XYZ values. The app preserves the values and their relative placement as the user-approved map geometry, projecting X/Y directly for display; Z remains preserved but is not part of this 2D map. None of these coordinates feed operational distance calculations.

Each explicit connection contains `entry_uuid`, `exit_uuid`, `entry_system`, `exit_system`, and `fuel_cost`. The UUIDs identify the linked jump-point endpoints. `fuel_cost` comes from the game's required jump-point fuel parameter; it is not an operational Gm distance, so the app does not use it as one. See the [upstream exporter](https://github.com/octfx/ScDataDumper/blob/master/src/Commands/LoadStarmap.php) for the emitted structure and pairing logic.

### Ships

The repository has a `ships.json` index and per-ship records. An inspected per-ship record includes `UUID`, `ClassName`, `Name`, `Manufacturer`, `Size`, dimensions, crew, and other vehicle data. The sampled record did not expose a directly named `CargoCapacity` or `SCU` field in the searchable content, so capacity extraction must be verified against ships that have known cargo grids rather than guessed from ship descriptions.

### Contracts and haul-only filtering

Contract records include identifiers and display data such as `UUID`, `DebugName`, `MissionType`, `Title`, `DisplayTitle`, plus `LocationPools`, `RequiredLocations`, `HaulingOrders`, `GeneratorClass`, `ObjectiveTokens`, and `entry_type` in the samples inspected. Resolved location choices can include both a display name and `StarmapUUID`, which can link contract endpoints to source starmap locations.

The requested scope is now clarified: **only dedicated cargo-hauling missions** qualify; salvage and other mission families are excluded even if they contain hauling-related fields. At least one sampled ship-salvage mission has `HaulingOrders` and an `ObjectiveHandler_Hauling` objective. Therefore neither the presence of `HaulingOrders` nor a hauling objective alone safely identifies the target mission family.

A conservative preliminary classifier now scans the mission/debug/display names, description, generator family, structured cargo order amounts, and combat metadata. It returns likely cargo-only, possible mixed/combat, needs-review, or not-hauling outcomes. Every likely cargo-only candidate is labeled **VERIFY** in the contract panel because the heuristic has not yet been checked against the entire source corpus; uncertain candidates are shown with their reasons, and combat/mixed candidates are marked excluded. The exact upstream predicate still needs positive dedicated-haul and negative mixed-contract fixtures before cargo-only candidates can be treated as confirmed.

## Phase A decisions still required

- Record the exact GitHub commit/revision used for the implementation snapshot. The browsed repository pages exposed the `master` branch and current file layout, but not a stable commit hash.
- Confirm the source XYZ coordinate units/reference frame and app display projection.
- Inspect ship cargo-grid/capacity source fields and map them to SCU where possible.
- Verify the preliminary haul-only classifier against positive dedicated-haul examples and negative mixed/combat examples.
- Map existing Pyro station IDs and saved references to source UUIDs while letting upstream names and available facts lead.
- Preserve the user-provided Pyro distance grid only where upstream has no authoritative travel-distance data.

## User clarifications

- The GitHub repository leads whenever it provides a value. The user-provided Pyro Gm grid remains the fallback only when no authoritative upstream travel-distance value exists for a leg.
- Import only dedicated cargo-hauling missions. Do not include salvage missions merely because they contain hauling-order or hauling-objective fields.
- The repository's explicit connection UUIDs lead when present. If an endpoint lacks a source connection, reciprocal destination-system Gateway names (for example Nyx Gateway in Stanton and Stanton Gateway in Nyx) may be used as a fallback only when the pairing is unambiguous. Neither source fuel cost nor the naming rule establishes a Gm distance.

## In-app snapshot fetching

Phase B now includes the application fetch/cache layer and initial world parser. It discovers the repository's current default branch and commit through GitHub, downloads `starmap.json` and `starmap_positions.json` by immutable commit, validates the files, and activates the snapshot only after both are saved. It accepts both array and UUID-keyed object layouts for starmap records. The app preserves the prior cache on failure, checks for refresh every three months, and exposes a manual update button. The parser joins position entities and explicit connection endpoints by UUID. Raw XYZ and fuel cost remain separate from operational route distances.

## In-app map rendering

The map UI now loads all parsed systems from the active snapshot, defaults to Pyro when available, and provides a system selector for Stanton, Nyx, and other source systems. It uses repository X/Y positions directly for the map display while preserving Pyro route lines through name-to-source-UUID location matching. Planet and moon orbit rings are drawn around their source parent body (or the system star when no usable parent exists). Station orbital rings are only added if their radius differs from every existing body orbit around the same parent by more than 3.5% of the system's displayed extent. The older decorative ellipse rings are hidden on source-backed maps. This renderer does not supply or derive route distances.

### Projection and Pyro route alignment follow-up

The upstream exporter recursively adds each child position to its parent's accumulated XYZ offset, including nested external object containers. The exporter documents accumulation but does not state the intended 2D screen plane, screen-axis direction, or reference projection. The app keeps source coordinates out of distance calculations. For Pyro, the user's visual orientation is now applied as a 180-degree 3D rotation around the line from Ruin Station to Endgame; those two anchors and nearby Terminus remain fixed, while Stanton Gateway and Dudley move to the requested sides. Other systems retain their source X/Y orientation pending a system-specific reference.

A separate, confirmed route-overlay alignment bug was found: six legacy Pyro station labels are shortened relative to the upstream names (Rat/Rat's Nest, Megumi/Megumi Refueling, Starlight/Starlight Service Station, Rod's/Rod's Fuel 'N Supplies, Dudley/Dudley & Daughters, and Ruin/Ruin Station). Before the alias fix, source marker locations were correct but route line endpoints for these stations fell back to the old hand-placed map positions. Explicit aliases now keep those route endpoints on their source markers. System maps omit landing-zone and surface-location markers; those destinations are retained in the imported data for a future planetary view.
