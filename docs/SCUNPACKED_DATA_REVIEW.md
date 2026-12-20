# scunpacked-data review — Phase A

## Authority and fallback rules

- `StarCitizenWiki/scunpacked-data` leads for every field it provides: world hierarchy, system/body/location names, logical positions, ship facts, and contract facts.
- If upstream provides a value that conflicts with a local value, the upstream value wins. Local IDs and saved plans need an explicit migration/alias mapping to the upstream stable UUIDs.
- The user confirmed that the supplied Pyro Gm grid remains the fallback for route legs for which upstream contains no authoritative travel-distance value.
- Never derive a travel distance from display coordinates. A jumpgate is a counted route transition; its Gm cost must be explicitly sourced before it contributes to distance totals or optimization.

## Repository structure observed

The requested repository is [StarCitizenWiki/scunpacked-data](https://github.com/StarCitizenWiki/scunpacked-data/), described in its repository page as extracted Star Citizen game data produced with [ScDataDumper](https://github.com/octfx/ScDataDumper). Its root includes `starmap.json`, `starmap_positions.json`, and `ships.json`; ship and contract details are also split into `ships/` and `contracts/` directories. The `contracts/` directory contains thousands of per-record JSON files, so the app should fetch/import the relevant data instead of treating a small checked-in hand-maintained sample as the source of truth.

### Audited immutable snapshot

The app's active cache at the time of this review identifies the source snapshot as:

| Field | Value |
| --- | --- |
| Repository | `https://github.com/StarCitizenWiki/scunpacked-data` |
| Branch | `master` |
| Commit | `997c6a2e221c432ab8dfd43cbbca640b4e2e8494` |
| Retrieved | `2026-12-20T11:00:45.396Z` |
| Parser schema | `2` |
| Cached starmap records | `2,120` |
| Cached position entities | `1,804` |
| Explicit connections | `2` |

The `starmap.json` and `starmap_positions.json` contents in the active and previous cached snapshots have matching SHA-256 digests. The snapshot contains positioned entities for Pyro (293), Stanton (806), and Nyx (705). The count includes non-destination and hidden entities; it is not a count of usable stations. Of 1,804 position entities, 1,774 join to a starmap `UUID`; 30 have no matching starmap record and are skipped by the current parser. Both explicit connection records have position entities at both endpoints. These 30 unmatched position records must remain import diagnostics rather than be silently joined by name.

## Fields seen in representative records

### Starmap

An inspected starmap record is a JSON object with fields including `UUID`, `Name`, `Description`, `ParentUUID`, `Type` (including a type name/classification), `Size`, `QuantumTravel`, visibility flags, and `Amenities`. This supports a hierarchical world model keyed by source UUID rather than display name. Parent relationships and type/classification should be preserved; do not flatten planets, orbital stations, and surface locations into indistinguishable station records.

### Starmap positions

The source `starmap_positions.json` is an object containing `entities` and `connections` arrays. Each entity includes `uuid`, `name`, `type`, `system`, `parent_uuid`, display flags, and `x`, `y`, `z`. The `uuid` directly joins to a `UUID` in `starmap.json`; the entity name/type/parent are enriched from that record. The exporter accumulates nested object-container positions into world XYZ values. The app preserves the values and their relative placement as the user-approved map geometry, projecting X/Y directly for display; Z remains preserved but is not part of this 2D map. None of these coordinates feed operational distance calculations.

Each explicit connection contains `entry_uuid`, `exit_uuid`, `entry_system`, `exit_system`, and `fuel_cost`. The UUIDs identify the linked jump-point endpoints. `fuel_cost` comes from the game's required jump-point fuel parameter; it is not an operational Gm distance, so the app does not use it as one. See the [upstream exporter](https://github.com/octfx/ScDataDumper/blob/master/src/Commands/LoadStarmap.php) for the emitted structure and pairing logic.

### Ships

The repository has a large `ships.json` collection and per-ship records under `ships/`. The inspected per-ship record includes stable `UUID`, `ClassName`, `Name`, `Manufacturer`, `Size`, dimensions, crew, and other vehicle facts. The inspected record did not expose a directly named cargo-grid, `CargoCapacity`, or `SCU` field. `ClassName` is the useful game-entity identity; the source UUID is the stable record identity. Capacity therefore stays optional in `SourceShip` until a cargo-grid source field and an explicit conversion to SCU are verified. Do not infer usable cargo capacity from ship descriptions or its role/name.

### Contract schema and field boundaries

The contract JSON is a per-record object. The source `UUID` is its stable record key. `entry_type` distinguishes the `contracts` records from other entries such as `mission_broker`; `MissionType` is an object containing a UUID and a display name; `GeneratorClass` identifies the generating mission family. `DebugName`, `Title`, `DisplayTitle`, `Description`, and `DisplayDescription` provide identity/text signals but are not enough on their own to prove that a mission is cargo-only.

`HaulingOrders` is an array. A resource order can carry `Kind`, commodity `UUID`/`Name`, `MinScu`, `MaxScu`, `MinAmount`, `MaxAmount`, `MaxContainerSize`, and `DropoffPool`. Item/entity orders can also appear in this array, so a positive `MinAmount` is not automatically positive cargo SCU. `LocationPools` is keyed by pool name and contains `Purpose` plus `ResolvedLocations`; a resolved choice may have a source `UUID`, `LocationTemplateUUID`, `Name`, and `StarmapUUID`. `RequiredLocations` and `AvailabilityLocations` are additional location collections and must not be mistaken for pickup/dropoff pools without interpreting `Purpose` and the pool key.

Combat/mixed-content evidence includes the `Combat` array and `CombatSummary`; `EntitySpawns` and objective handler types also provide mission-purpose context. The app must treat a missing combat field as unknown, not as proof that no combat occurs. Description/name checks are useful for exclusion or review, but cannot independently confirm a haul-only mission.

The safe preliminary decision rule is therefore:

1. Ignore non-contract `entry_type` records.
2. Exclude an explicitly salvage, combat, mercenary, bounty, or otherwise mixed family, and exclude records with explicit combat encounters or combat wording.
3. Consider only supported structured cargo/resource orders with a positive SCU amount as cargo-volume evidence. Entity/item amount alone is not SCU.
4. Require the dedicated mission family and its resolved pickup/dropoff structure to be understood before confirming cargo-only status.
5. If any needed discriminator or field is absent, conflicting, or unsupported, display **Needs review** and do not import it as confirmed cargo-only.

The user confirmed that `MissionType.Name` values `Hauling`, `Hauling - Stellar`, and `Hauling - Interstellar` are the authoritative positive family filter. Other mission-type values are not hauling imports, even when they have hauling orders. The additional name, description, order, and combat checks are used to flag mixed or uncertain records within those hauling families.

Phase C now enumerates `contracts/*.json` from the immutable GitHub tree, downloads the records with bounded concurrency, validates each JSON object, and stages the catalog by commit. The previous active contract catalog is retained when a refresh is incomplete. `SourceCatalogReader` parses the source text, mission family, location pools, hauling orders, and combat fields. `MissionType.Name` is matched case-insensitively after whitespace normalization against the three user-approved hauling family names. Mixed/combat and incomplete records remain visible as review or exclusion items in the UI.

Representative classification checks:

- [`0044b7aa-70c2-4a53-a617-ea9d88ceb48e`](https://github.com/StarCitizenWiki/scunpacked-data/blob/997c6a2e221c432ab8dfd43cbbca640b4e2e8494/contracts/0044b7aa-70c2-4a53-a617-ea9d88ceb48e.json) is a negative example: `MissionType.Name` is `Mercenary`, the debug name is a hijacked-ship mercenary job, and `HaulingOrders` is empty.
- [`16f1f278-25d4-42ae-9720-78de4832963b`](https://github.com/StarCitizenWiki/scunpacked-data/blob/997c6a2e221c432ab8dfd43cbbca640b4e2e8494/contracts/16f1f278-25d4-42ae-9720-78de4832963b.json) is a negative salvage example: `MissionType.Name` and `GeneratorClass` identify salvage, `HaulingOrders` is empty, and `Combat` includes a salvageable ship.
- [`28e535c8-740f-47cc-adcb-6238a0b5b724`](https://github.com/StarCitizenWiki/scunpacked-data/blob/997c6a2e221c432ab8dfd43cbbca640b4e2e8494/contracts/28e535c8-740f-47cc-adcb-6238a0b5b724.json) is a mixed-content counterexample: an Adagio ship-salvage generator has positive resource SCU orders, item orders for weapons/missiles/bombs, a hauling objective handler, and an empty `Combat` array. The salvage family and mixed orders still exclude it. This demonstrates that cargo amounts, a hauling objective, or an empty combat array cannot individually establish cargo-only status.

The user-provided mission-family allowlist is now the positive hauling discriminator; no UUID verifier is required. Full-catalog review remains useful for finding hauling-family records with combat language/metadata, missing cargo amounts, or incomplete combat fields. Such records remain visibly marked for review or excluded rather than silently presented as cargo-only.

### World and endpoint classification

| Meaning | Source fields and interpretation |
| --- | --- |
| Star system | `starmap.json` record `UUID` and `Name`, normally `Type.Name == SolarSystem` / `Type.Classification == Solar System`; some system stars appear as root `Type.Name == Star` records. Match to `starmap_positions.entities[].system`. |
| Planet or moon | `Type.Name` or `Type.Classification` identifies `Planet` or `Moon`; `ParentUUID` establishes hierarchy. |
| Orbital / space station | `RadarContactType.TagName == SpaceStation` or `NavIcon == Station`, together with system and parent fields; keep this distinct from planetside outposts. |
| Landing zone / surface location | `Type.Name == LandingZone`, settlement classification, or supported outpost records under a planet/moon parent. Preserve the parent body and do not flatten it into an orbital station. |
| Contract-local pickup/dropoff | `LocationPools[poolKey].Purpose` and `ResolvedLocations` identify the contract role. `ResolvedLocations[].StarmapUUID` joins to a world location when supplied. If only a pool-local UUID/name exists, retain it as an unresolved contract endpoint until a verified mapping exists. `RequiredLocations` and `AvailabilityLocations` describe mission scope/availability and are not assumed to be delivery endpoints. |

`Type.ValidQuantumTravelDestination`, `QuantumTravel`, `HideInStarmap`, and related flags describe game travel/display behavior. They are distinct from the contract-specific pickup/dropoff role. The exporter does not declare coordinate units or a universal screen projection; preserve XYZ as source geometry and do not infer a distance from it.

### Legacy Pyro IDs and aliases

Existing saved plans use these local IDs and shortened labels. Migration must retain each local ID as an alias to the exact upstream Pyro source UUID; names are display aliases and must not be used as unique keys. The following mappings were matched in the cached snapshot:

| Existing app ID | Existing label | Upstream name | Upstream UUID |
| --- | --- | --- | --- |
| `checkmate` | Checkmate | Checkmate | `07463f54-4ecd-4323-8a28-fb65b8a4ebca` |
| `patch-city` | Patch City | Patch City | `430316d5-f330-4e6c-93b8-823a062689db` |
| `gaslight` | Gaslight | Gaslight | `beaadc7f-9f3c-4a2d-8dd6-f56d57de1c60` |
| `rat` | Rat | Rat's Nest | `5e241629-e58f-4c15-b938-acc2cc287cd4` |
| `endgame` | Endgame | Endgame | `b6771617-3965-4663-bb53-5f595ab1c761` |
| `orbituary` | Orbituary | Orbituary | `28e220ba-ba74-42eb-bae5-382475eba65d` |
| `megumi` | Megumi | Megumi Refueling | `82a8afd8-cd0a-4f5b-b448-35fa1214684e` |
| `starlight` | Starlight | Starlight Service Station | `a8b1ec44-6287-4687-9a56-476663db591a` |
| `rods` | Rod's | Rod's Fuel 'N Supplies | `1711f3cc-59ef-4b08-a762-19d8691ae268` |
| `dudley` | Dudley | Dudley & Daughters | `a88ae72e-15e9-43da-8a20-c14cc851d2da` |
| `stanton-gateway` | Stanton Gateway | Stanton Gateway in Pyro | `a1b8a311-6465-45dc-873d-e8d06d4372df` |
| `nyx-gateway` | Nyx Gateway | Nyx Gateway in Pyro | `2cc61d92-b7bc-4533-9b97-6a32482a28f1` |
| `ruin` | Ruin | Ruin Station | `1c585a2e-73c4-4bc5-8922-e0b434b8c8ea` |

Gateway names repeat across systems, so the system context is part of the alias mapping. Keep old saved station IDs readable and migrate their references to the source UUID mapping; do not rename a legacy ID to a UUID in place without handling existing saves.

### Contracts and haul-only filtering

Contract records include identifiers and display data such as `UUID`, `DebugName`, `MissionType`, `Title`, `DisplayTitle`, plus `LocationPools`, `RequiredLocations`, `HaulingOrders`, `GeneratorClass`, `ObjectiveTokens`, and `entry_type` in the samples inspected. Resolved location choices can include both a display name and `StarmapUUID`, which can link contract endpoints to source starmap locations.

The requested scope is now clarified: **only `MissionType.Name` values `Hauling`, `Hauling - Stellar`, or `Hauling - Interstellar`** qualify for hauling screening; salvage and other mission families are excluded even if they contain hauling-related fields. At least one sampled ship-salvage mission has `HaulingOrders` and an `ObjectiveHandler_Hauling` objective. Therefore neither the presence of `HaulingOrders` nor a hauling objective alone safely identifies the target mission family.

A conservative classifier first applies the user-approved mission-family allowlist, then checks the description, generator family, structured cargo order amounts, and combat metadata. It returns likely cargo-only, possible mixed/combat, needs-review, or not-hauling outcomes. Candidates with combat or incomplete data remain visible with their reasons in the contract panel. The catalog scan can refine this screening, but it does not change the user's mission-family rule.

## Phase A follow-up evidence required in Phase C

- Confirm the source XYZ coordinate units/reference frame and app display projection.
- Find and inspect at least one confirmed dedicated cargo-only record in addition to the documented negative and mixed examples.
- Verify the preliminary haul-only classifier against confirmed positive records and the full contract catalog before any candidate is promoted from “likely” to confirmed.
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

A separate, confirmed route-overlay alignment bug was found: six legacy Pyro station labels are shortened relative to the upstream names (Rat/Rat's Nest, Megumi/Megumi Refueling, Starlight/Starlight Service Station, Rod's/Rod's Fuel 'N Supplies, Dudley/Dudley & Daughters, and Ruin/Ruin Station). Before the alias fix, source marker locations were correct but route line endpoints for these stations fell back to the old hand-placed map positions. Explicit aliases now keep those route endpoints on their source markers. System maps omit landing-zone and surface-location markers; those destinations are retained in the imported data for the planetary reference view.

### Planetary reference sphere

Double-clicking a source-backed planet or moon opens a local reference sphere. For each descendant landing-zone or surface location with a three-component source position, the view computes `relative = location accumulated XYZ - body accumulated XYZ`, then normalizes that vector to a unit-sphere direction. The resulting marker is a display projection from the repository's accumulated XYZ hierarchy, not a latitude/longitude or surface-distance claim. The view supports drag rotation and wheel zoom; locations without a usable vector are listed as unmapped. No planetary route lines or distance totals are drawn there. Space-route geometry and operational distance calculations remain separate.
