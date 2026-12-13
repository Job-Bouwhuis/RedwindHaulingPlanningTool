# Project TODO

## Phase 1 — Project foundation

- [x] Create CMake project.
- [x] Configure C++20.
- [x] Integrate Qt 6 Widgets.
- [x] Configure Windows and Linux builds through CMake's native toolchain support.
- [x] Add a PowerShell Windows setup script that bootstraps build tools, builds a Release app, and bundles its runtime files.
- [x] Create the main application window.
- [x] Establish the initial source and test directory structure.
- [x] Configure CTest and Qt Test.
- [x] Verify a clean Linux build and application startup.
- [ ] Verify a clean Windows build and application startup (deferred by user).

Windows testing and any required fixes are still pending. Run `setup-windows.ps1` on Windows to install prerequisites, build the app, and create its Start Menu shortcut, then report any Windows-specific failures for follow-up fixes.

## Phase 2 — Core domain models

- [x] Implement Station, Ship, Fleet, Contract, ContractSet, Team, Route, and RoutePlan models.
- [x] Implement basic model validation.
- [x] Add unit tests for the core models.
- [x] Build and run the model tests.

## Phase 3 — Pyro world data

- [x] Use the exact 13 station names provided by the user, with no extras.
- [x] Define unique station IDs and hardcode positions from the user's layout JSON.
- [x] Implement a central, symmetric distance matrix in Gm.
- [x] Populate the symmetric 0.1 Gm distance grid supplied by the user.
- [x] Support unavailable station pairs and distance lookup.
- [x] Implement route distance calculation that reports unavailable legs.
- [x] Implement Gm distance formatting.
- [x] Add and run distance tests.

The 13 station names are the project's exact initial set. Positions are hardcoded from `pyro-station-layout.json`. Inter-station distances are hardcoded from the user's Gm grid at 0.1 Gm precision. The user clarified the discrepant Rod's–Ruin entries as 106.6 Gm in both directions. Map coordinates must never be used to calculate distances.

The temporary station position editor is retained in the map widget but hidden by default. To expose its drag and JSON export controls, set `EnableStationMapEditor` to `true` in `src/DeveloperOptions.h` and rebuild. Leave it `false` for standard app builds.

## Phase 4 — Fleet profile persistence

- [x] Implement fleet profile JSON serialization and deserialization.
- [x] Implement profile versioning and validation.
- [x] Use the platform application config directory for default profile storage.
- [x] Implement save, load, delete, and profile listing.
- [x] Preserve freeform Unicode profile and ship names.
- [x] Add persistence tests.
- [x] Build and run the persistence tests.

## Phase 5 — Fleet management UI

- [x] Implement fleet profile selector and fleet editor.
- [x] Add ship creation, removal, renaming, and reordering.
- [x] Add positive container capacity editing and derived SCU display.
- [x] Add profile create, duplicate, save, load, and delete actions.
- [x] Add a prefab manager to rename, edit capacity/speed, and delete existing ship prefabs.
- [x] Display total fleet capacity.
- [x] Build and launch the updated UI on Linux.

## Phase 6 — Pyro map

- [x] Implement PyroMapWidget and render a custom map background.
- [x] Render all 13 station markers and names.
- [x] Implement wheel zoom, drag panning, station selection, and hover information.
- [x] Implement fit-to-map.
- [x] Render externally supplied route plans with directional arrows and distinct route colors.
- [x] Use larger outlined arrowheads placed along route legs so direction remains clear against the route line.
- [x] Show route distance labels only when data is available; clearly label unavailable legs.
- [x] Retain the drag-to-place editor and JSON layout export behind a disabled-by-default code flag.
- [x] Build and launch the map UI on Linux.

## Phase 7 — Contract management UI

- [x] Display all 13 stations with per-station contract counts.
- [x] Support direct count entry and spinbox increment/decrement controls.
- [x] Reset every station count to zero.
- [x] Display the total available contract count.
- [x] Synchronize station selection between the map and contract panel.
- [x] Build and launch the updated UI on Linux.

## Phase 8 — Initial routing engine

- [x] Implement deterministic single-ship route construction.
- [x] Select the nearest reachable contract station.
- [x] Calculate route distance from stored distance-matrix values only.
- [x] Validate requests and generated routes.
- [x] Improve route order with 2-opt.
- [x] Use station ID as a deterministic distance tie-breaker.
- [x] Add routing tests, including unavailable production distance data.
- [x] Build and run all routing tests.

## Phase 9 — Casual multi-ship optimization

- [x] Implement deterministic multi-ship assignment and work distribution.
- [x] Minimize added combined route distance using route insertion costs.
- [x] Support automatic starts and required manual starting stations.
- [x] Identify unused ships and unassigned work.
- [x] Calculate individual, combined, and fleet contract statistics.
- [x] Add multi-ship routing tests.
- [x] Build and run the multi-ship tests.

## Phase 10 — Casual Mode UI

- [x] Add Casual Mode navigation.
- [x] Add saved fleet selection and contract configuration.
- [x] Add automatic or manual starting location controls.
- [x] Add route optimization controls and per-ship route overview.
- [x] Display individual/combined distance, unassigned work, and warnings.
- [x] Keep the map visible beside the planning controls and update routes as inputs change.
- [x] Show pickup and dropoff counts beside stations on the map.
- [x] Highlight selected ship routes on the map.
- [x] Build and launch Casual Mode on Linux.

## Phase 11 — Casual Mode image export

- [x] Implement data-driven CasualMapRenderer independent of UI screenshots.
- [x] Render all stations, assigned routes, route colors, arrows, and distance states.
- [x] Use larger outlined arrowheads placed along event route legs.
- [x] Include ship legend, starting locations, plan title, and fleet totals.
- [x] Fit map contents to a high-resolution PNG canvas.
- [x] Add an export preview and PNG file selection.
- [x] Support copying the rendered plan to the clipboard.
- [x] Add image renderer tests.
- [x] Build and run the image export tests.

## Phase 12 — Event data models

- [x] Implement event configuration with flexible event/team names and explicit shared-access/reassignment settings.
- [x] Validate team ship assignments and prevent a ship from belonging to multiple teams.
- [x] Represent station claim limits and exclusive-by-default station ownership.
- [x] Represent per-team round progress, current location, ordered station tasks, and completion state.
- [x] Implement one-operation task completion and undo.
- [x] Validate event rounds against event teams, claims, and claim limits.
- [x] Add event model tests.
- [x] Build and run the event model tests.

## Casual hauling load model

- [x] Open an in-map station editor to edit pickup and dropoff counts next to a selected station.
- [x] Add a maximum box size selector for 1, 2, 4, 8, 16, 24, and 32 SCU.
- [x] Add an adjustable estimated box count per pickup contract, defaulting to 3.
- [x] Keep calculated box estimates out of route details and map exports.
- [x] Add per-station dropoff count entry.
- [x] Treat any station with a positive dropoff count as an eligible shared destination for pickup work.
- [x] Use the configurable box estimate and max size only to calculate approximate ship fill, batch pickups to capacity, then insert a shared dropoff.
- [x] Keep estimated cargo fill hidden and leave actual cargo quantities unknown.
- [x] Save a selected ship as a Quick Add preview and add copies to the fleet.
- [x] Use the hardcoded distance matrix for pickup-to-dropoff route legs.
- [x] Use a saved fleet as the preconfigured event team list, with one ship per team.
- [x] Choose one shared starting station or automatic per-team starts.
- [x] Recalculate assignments automatically as pickup and dropoff counts change.
- [x] Respect the per-team station limit when combined team capacity can cover all pickup stations; relax it when needed to assign all work.
- [x] Balance work across teams, then optimize route order using stored station distances and eligible shared dropoff locations.
- [x] Include the existing hidden box-size and boxes-per-contract estimates in event assignment scoring: balance estimated return time, steer larger estimated pickup loads toward larger ships, and penalize estimated loads beyond ship capacity.
- [x] Let each event team set its box-monkey count and per-stop cargo-handling allowance (default five minutes); subtract one minute per monkey and 30 seconds for the pilot only below three monkeys, then add the separate pilot-skill stop bias.
- [x] Track task completion/undo and show each team's status.
- [x] Render team routes with distinct colors on the shared in-app map and highlight the selected team.
- [x] Show unassigned work and routing warnings.
- [ ] Add Event Mode optimizer tests and verify event flows.
- [x] Export one event image with a separate highlighted map panel for each team to keep overlapping routes readable.
- [x] Support saving the image as PNG and copying it to the clipboard.
- [ ] Add Event Mode export tests.

## Project constraints

- All operational travel distances must come from the hardcoded distance definitions. Initial values may be placeholders pending collection of real data, but the code must use those stored values as-is.
- Never derive or substitute a travel distance from map coordinates or other estimates.
- Casual load planning uses the user's adjustable box-count and maximum-box-size assumptions internally; actual cargo quantities remain unknown and calculated estimates stay hidden.
- Keep the application offline, self-contained, and free of database or external service dependencies.
- When the visual map is implemented in the UI, explicitly report that milestone to the user.
