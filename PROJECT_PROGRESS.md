# Hashwa Store — Project Progress

Last updated: 2026-12-18

## Project requirements
- Native PS4 application; target firmware: 13.50.
- GoldHEN environment.
- Arabic and English UI.
- Keep working from the existing repository; do not restart from scratch.
- Prioritize both the visual design and working downloads.
- Work in small batches, report each completed batch, and resume from this file.

## Previously completed
- Stage 1: initial project structure.
- Stage 2: initial data/settings structure.

## Current checkpoint
- Batch 1 (repository/build audit): inspection completed; no application source files changed in this batch.
- Confirmed repository access and write permission through the connected GitHub account.
- Default branch: main.
- Existing files include the PS4 build workflow, SDL2 C++ UI, settings/language headers, and JSON game/version data.

## Findings to address
1. The current GitHub Actions workflow has not yet been proven to produce a valid PKG; run and inspect a build before claiming it works.
2. The UI currently draws placeholder game cards and does not render actual game names/covers from server/games.json.
3. The game-details modal is not connected to real selection/download actions.
4. DownloadPkgFile currently treats a completed read loop as success without validating HTTP status, byte count, or the resulting PKG.
5. InstallPkgOnPS4 is only a placeholder and does not install anything.
6. server/version.json still contains a placeholder YOUR_USERNAME release URL.
7. Settings Save() writes under /data/HashwaStore but does not create the directory first.
8. Confirm the PS4 13.50-compatible SDK/toolchain and all required Orbis APIs during build validation.

## Batch 2 progress — in progress
- Inspected the failed GitHub Actions run: OpenOrbis setup and both C++ compile/link steps completed successfully.
- Identified the exact failure: PkgTool.Core requires Microsoft.NETCore.App 3.0.0, but the runner has only .NET 8 and newer runtimes.
- Updated .github/workflows/build_pkg.yml to publish LibOrbisPkg as a self-contained linux-x64 app and invoke its bundled executable instead of requiring the obsolete .NET Core 3.0 runtime.
- Fix commit: ee2029d08163a6a7cc1044b2402e24e569925f35.
- Follow-up fix committed: `6fbe1748141c6d4a7ddea10655e4cc770696955b`. Replaced the invalid `pkg_makegp4` call (which extracts an existing PKG) with OpenOrbis `create-gp4`, then build the generated GP4 with `pkg_build`.
- This packaging fix has not yet been validated by a completed Actions run; no PKG artifact has been verified.

## Next step — Batch 2 continuation
- Confirm a new Build PS4 PKG Actions run starts for the fix commit.
- Inspect the result and logs; fix any further PKG packaging issues.
- Verify the uploaded artifact exists and is a real PKG before marking Batch 2 complete.

- Latest validation: Actions run `50291301742` (run #39) completed with failure at `Make PKG`; C++ compilation/linking succeeded. The exact error was `OpenOrbis create-gp4 tool not found` because `create-gp4` is distributed separately from the main toolchain archive.
- Corrected `.github/workflows/build_pkg.yml` again: download and extract the official `OpenOrbis/create-gp4` Linux binaries release separately, then locate and execute it from `/opt/oo`.
- Latest workflow fix commit: `f74589653545b2b14f905785801fa64646d9f1f3`. Awaiting its Actions run; no PKG artifact is verified yet.

- Actions run `50291615888` (run #41) failed at `Make PKG` with `Exec format error`: the search selected `/opt/oo/bin/macos/create-gp4` on the Ubuntu runner. The Linux build binary is available separately under `bin/linux`.
- Fixed the workflow to select only a path matching `*/bin/linux/create-gp4`. Commit: `a67749a24a4fc0adde5268d22a380ea875082e2b`.
- Awaiting validation of the new run; no PKG artifact has been verified yet.

## Resume instruction
Resume from “Next batch — Batch 2”. Preserve the requirements above and update this file after each completed batch.


## Batch 2 continuation — EBOOT packaging correction
- User tested artifact from Actions run #45 (commit ab6b1ea16c4841d830189f4a1aaa1d958a6cf4ca; artifact Hashwa-Store-PKG, approximately 6.62 MB). Installation completed, but the PS4 displayed a corrupted/broken application icon and launching returned CE-34544-0.
- Audited the workflow against official OpenOrbis create-fself documentation and the OpenOrbis homebrew build sample.
- Found a concrete command-line error: the workflow linked the executable as build/eboot.oelf, then passed that as create-fself input while also assigning the same build/eboot.bin path to both --out and --eboot. The documented flow is to link a normal ELF, pass it as -in, write the intermediate OELF separately with --out, and write the final fake SELF to --eboot.
- Corrected the workflow: linker output is now build/eboot.elf; create-fself receives -in=build/eboot.elf --out=build/eboot.oelf --eboot=build/eboot.bin --paid 0x3800000000000011.
- Added standard SFO entries APP_TYPE=1, ATTRIBUTE=0, DOWNLOAD_DATA_SIZE=0, SYSTEM_VER=0.
- Fix commit: a9abf132bc2e7ee3d27022626129fbfd87dc7781. Actions run #46 (ID 50300054949) is in progress; do not install the prior artifact again.


## Batch 2 continuation — runtime modules in PKG
- Audited the official OpenOrbis SDL2 sample Makefile and README. The sample explicitly packages dependency modules under `sce_module`, naming `libc.prx` and `libSceFios2.prx`; the project GP4 previously included only EBOOT and two sce_sys files.
- Confirmed the successful prior run's PKG log reported only 2 files in the inner PFS, matching the incomplete GP4 file list. This did not prove the modules are the sole launch issue, but it confirmed they were absent.
- Updated `.github/workflows/build_pkg.yml` to download those two PRX files from the official OpenOrbis repository at pinned revision `0a1aaf9dd4a92695538bdeb09fb056d06dd11725`, verify they are non-empty, and include both in the GP4 package.
- Change commit: `820319148a920d4455b1c93e0ca5eccad2ca85a2`. Awaiting Actions validation. Do not install this build unless its workflow succeeds and artifact contents are checked.


## Batch 3 — expand the homebrew catalogue (2026-12-18)
- Expanded `server/games.json` from 3 to 10 free PS4 homebrew apps; JSON was re-read and parsed successfully.
- Added Playtube, Playfin, Switchfin, FPKGi+, BTAudio4, PS4 Web Audio, and Remote PKG Installer NextGen. Each record includes version, package size, direct PKG URL, and an upstream icon URL.
- Catalogue commit: `9494058f297cb370536ee33269b28ef109083edb`.
- Compatibility notes: Playfin developer reports testing on 13.52; BTAudio4 reports testing on 13.52 and 13.50-series adjacent firmware. FPKGi+ requires GoldHEN 2.3+ for USB support. GameBato was deliberately not added because its current PS4 firmware compatibility was not verified for this 13.50 console.
- Opened an SDL GameController device at startup, enabled controller events, handled hot-plug/removal, and wired Cross to open the selected app details modal. Commit: `36ac5717ad4b31baa9d072a6773c0f86429195a3`. This controller change is not yet build-validated.
- Previous builds #53, #54, and #55 failed during setup because the workflow's Apollo cover URL returned HTTP 404. Replaced it with the verified Brewology Apollo icon URL. Fix commit: `04ba80d774037987918f798ad2803973185ce486`.
- Current validation run: Build #56, ID `50322145945`, is in progress. Do not install artifacts from runs #53–#55.
- Important remaining work: the C++ UI still draws four placeholder cards and only loads the Apollo BMP; it does not yet parse `games.json`, display all ten covers/names, or connect modal actions to downloads. `InstallPkgOnPS4` remains a placeholder. BTAudio4's icon source is SVG while the current image path only loads BMP, so convert/replace it before packaging.
- Controller support is now opened in code but must be confirmed by a successful build and actual PS4 controller test. Do not claim tested until then.


## Batch 2 continuation — installation identity alignment (2026-12-18)
- The latest Actions run #92 (ID 50337835794) completed successfully and uploaded the Hashwa-Store-PKG artifact.
- Audit found a package identity mismatch: param.sfo used TITLE_ID HSHW00002 and CONTENT_ID HSHW00002, while create-gp4 and the output filename still used HSHW00001.
- Corrected both GP4 content-id and expected output filename to HSHW00002 so the package identity is consistent throughout the build.
- Commit created for this correction; a fresh Actions build must complete successfully and its artifact must be checked before asking the user to install it.


## Batch 4 — fixes from first PS4 device test (2026-12-18)
- User confirmed the new PKG installs, but it appears beside the previous app because the new package identity is HSHW00002 while the old app is HSHW00001. This is expected for distinct TITLE_ID values; an update-compatible build must deliberately restore the old ID and matching CONTENT_ID after verifying the old package identity.
- User reported three runtime/UI issues: controller input is not working, the visual design is not the requested design, and only four catalogue entries are visible.
- Confirmed the four-item limit was hard-coded in src/ui.cpp (visible_cards = 4). Reworked the catalogue grid to show up to ten entries per page in two rows of five, with page selection based on selected_game_idx.
- Changed SDL startup to initialize VIDEO, JOYSTICK, and GAMECONTROLLER together, enable joystick/controller events, and log the number of detected joystick devices. This is an initialization correction, not proof of controller operation; PS4 hardware input still requires on-console testing and may need native ScePad handling or a controller mapping.
- Aligned APP_TITLE_ID in src/config.h with the currently packaged HSHW00002 identity.
- Commits: ba75d9b (10-item grid), 76d1d65 (SDL input initialization), 1f7644a (title ID consistency).
- Next: build and inspect a fresh artifact; then continue the controller investigation and visual redesign. Do not claim the controller is fixed until the user tests it on PS4. The current UI remains a basic SDL-rendered interface and is not yet the final requested professional design.

- Follow-up controller investigation found that this PS4 SDL port should not rely on SDL GameController discovery alone. Added native ScePad initialization using the initial PS4 user, opened the standard controller, polled its real button bitmask each frame, and translated Cross/Circle/Square/Triangle, shoulders, D-pad, and Options into the UI's existing SDL button events. Added pad/user-service cleanup and D-pad up/down navigation for the two-row grid.
- Native input implementation commit: 09e3957; vertical grid navigation commit: 0391b65. These compile/runtime changes are pending Actions validation and physical DualShock 4 testing.

## Batch 5 — AAA catalogue, Arabic-first UI, and installation flow (2026-12-18)

- Catalogue is now exactly 200 games + 10 apps = 210 unique entries. All entries have Arabic/English names, descriptions, version, size, rating, player count, age rating, and category. A CI validator (tools/validate_catalog.py) rejects missing fields, duplicate IDs, incorrect counts, or app entries without a cover and direct PKG URL.
- Curated the ten app entries to match the agreed count: Apollo Save Tool, SimpleFTP, OrbisFTP, Playtube, Playfin, Switchfin, FPKGi+, BTAudio4, PS4 Web Audio, and Remote PKG Installer NextGen. Four extra app entries were removed.
- Added a separate Apps tab alongside Games, Downloads, and Settings. Games and apps render from their own filtered catalogues. The 10-item, five-column/two-row grid remains navigable by D-pad.
- Replaced stretched poster rendering with portrait-fit covers, dynamic centering, and a per-entry 320x180 blurred cinematic background generated at build time. 100 game entries with no source cover URL receive unique designed poster fallbacks; the remaining 110 entries use their provided cover sources. These 100 are designed fallbacks, not official game artwork.
- Added pre-shaped Arabic bitmaps generated during CI with Noto Arabic fonts, arabic-reshaper, and python-bidi. The native SDL UI now uses those assets for Arabic tab labels, game/app titles, details, metadata, downloads, settings, footer controls, and status messages. Arabic is the default language; English remains available in Settings.
- Added interactive UI tones for controller actions. Audio initialization is optional so an unavailable audio backend cannot prevent the app from launching.
- Added a BGFT-based PS4 package installation flow. A completed download is passed to the system installer and the PS4 notification handles installation progress. The app validates the PKG title ID and deliberately refuses to uninstall an existing title or replace itself while running.
- Moved downloads/install into a background worker so the interface does not freeze during a package transfer. The Downloads tab displays the current operation status and up to four downloaded PKG filenames/sizes.
- Version bumped to app 1.1.0 / SFO 01.02. server/version.json no longer contains the fake YOUR_USERNAME URL; it points to the repository's Actions page.
- Build validation evidence:
  - Run #132 (50345032307) succeeded after BGFT/AppInstUtil integration and produced a PKG artifact of 242,842,683 bytes.
  - Run #140 (50345673337) succeeded with the background download worker.
  - Run #145 (50345810519) succeeded with the Arabic downloads empty-state and downloads-list UI; artifact size 243,104,925 bytes.
  - Run #139 (50345563931) succeeded with the strict 200-game/10-app catalogue validator.
  - Latest changes after run #145 (optional audio initialization, metadata cleanup, and dynamic grid centering) are still being validated in Actions run #148 (50346155925).
- Important limits: no new PKG has been installed or exercised on the actual PS4 after these changes. Build success proves compilation and package creation only. ScePad, the audio backend, BGFT install path, downloads, and visual layout still require a physical PS4/GoldHEN test. The old package identity was verified from the original pre-side-by-side workflow commit: TITLE_ID HSHW00001 and CONTENT_ID IV0000-HSHW00001_00-HASHWASTORE00001. The current build identity has now been restored to those exact values, with APP_VER 01.02, so it is intended to update the existing tile rather than create a second one.
- Game download URLs remain intentionally blank because the user said they will add those links. The ten app package URLs are populated. GameBato is still excluded because its firmware 13.50 compatibility was not verified.

## Batch 6 — restore the verified original package identity

- Inspected the original identity-change commit and its parent in Git history. The parent build used TITLE_ID HSHW00001, CONTENT_ID IV0000-HSHW00001_00-HASHWASTORE00001, and the matching GP4 content ID.
- Restored src/config.h APP_TITLE_ID, SFO TITLE_ID, SFO CONTENT_ID, GP4 --content-id, and output PKG filename to that exact original identity. No identity was guessed.
- Kept the new app version at 1.1.0 / SFO 01.02 so the package is intended as an in-place update of the old app. Do not delete the old app before installing the verified-identity package.
- Identity restoration commits: c98c23b (config), 8032539 (workflow ID), 4232695 (verified CONTENT_ID suffix). A fresh Actions build is required before delivering this PKG.
## Batch 7 — final package validation (2026-12-18)

- Corrected the per-item asset-count check: two static Arabic labels ending in _title.bmp were being counted as catalogue titles. The check now excludes AR_ui_* while still requiring exactly 210 per-entry titles, card titles, info panels, descriptions, and cinematic BG images. Fix commit: 3bc2d1457ca4cc2dd732e00d3ecfd0e52dd9f0f4.
- Added tools/validate_package_identity.py and wired it into the build. It checks that APP_TITLE_ID, SFO TITLE_ID, SFO CONTENT_ID, GP4 content ID, and output PKG filename all agree.
- Final validated build #157, run ID 50346945648, completed successfully. Catalogue validation passed (200 games, 10 apps, 210 unique IDs); package identity validation passed (HSHW00001 / IV0000-HSHW00001_00-HASHWASTORE00001); Arabic/cinematic assets were generated for all 210 entries; inner PFS contains 1,294 files; SFO reports APP_VER/VERSION 01.02.
- Final artifact: Hashwa-Store-PKG, artifact ID 17248184093, size 243,104,921 bytes, SHA-256 5e79b359e10ecdb46bda675e2ad15b8e168ee0016e208c74870180f612986480. Artifact is attached to Actions run #157 and expires 2027-03-18.
- Build and package validation are successful. Physical PS4 testing is still pending; do not claim controller, audio, BGFT installation, or display behavior verified on hardware until the user tests the package.


## Batch 6 — English-first horizontal catalogue and settings navigation (2026-12-19)
- Reworked native SDL catalogue cards into wide landscape information cards arranged in two full-width horizontal shelves (five items per page row).
- Replaced the minimal settings help text with two explicit selectable settings rows: cover size and accent theme. D-pad up/down changes focus; left/right changes the selected value; every change is saved immediately.
- Set the current release to English-first at startup and disabled the controller language toggle for this build. Existing Arabic shaping/assets remain in the repository for a later, separate validation pass.
- Kept the existing TITLE_ID / CONTENT_ID unchanged to preserve the update identity.
- Source changes were committed to main:
  - UI redesign: bffc7364f651eda20fd0bb7950e71e9354ec9373
  - Settings focus state: 5cead6ed6db1e22ba4cf4ee8a59e00aba988dfef
  - English default: 7c537afd5b3cec8c3a6b730e70ab9b0823c438ae
  - Controller settings navigation: 9be2b7b3b0950f7eabf24ef8c327ebc2650cfecc
- Static source checks passed for the new shelf renderer, settings focus field, D-pad settings navigation, and English startup override.
- Build workflow run #228 (ID 50436048419) was queued for the latest commit at checkpoint time. A successful build, artifact validation, and physical PS4 controller/settings test are still required before delivery.
- Follow-up visual adjustment: constrain long game titles to the available landscape-card text width.



## Catalogue cleanup — keep games with an image or a link (2026-12-19)
- Removed only game records with no non-empty cover_url, bg_url, base_pkg_url, or update_pkg_url.
- Preserved all remaining game objects and every field/value on them without edits.
- Before: 201 games. Kept: 101. Removed: 100.
- The catalog validator no longer hardcodes the old 201-game count; it now rejects any game lacking both image URLs and package/update links.
- Removed IDs: HSG003, HSG011, HSG012, HSG013, HSG017, HSG026, HSG030, HSG036, HSG037, HSG038, HSG039, HSG041, HSG043, HSG047, HSG048, HSG049, HSG050, HSG053, HSG054, HSG057, HSG058, HSG061, HSG062, HSG065, HSG066, HSG068, HSG069, HSG072, HSG075, HSG091, HSG092, HSG093, HSG095, HSG099, HSG102, HSG103, HSG104, HSG105, HSG110, HSG112, HSG113, HSG116, HSG118, HSG119, HSG120, HSG124, HSG125, HSG126, HSG129, HSG130, HSG131, HSG133, HSG134, HSG135, HSG137, HSG138, HSG141, HSG146, HSG147, HSG148, HSG150, HSG151, HSG153, HSG154, HSG155, HSG156, HSG157, HSG158, HSG159, HSG160, HSG161, HSG162, HSG163, HSG164, HSG165, HSG167, HSG168, HSG169, HSG172, HSG173, HSG175, HSG177, HSG178, HSG180, HSG181, HSG182, HSG183, HSG184, HSG186, HSG187, HSG191, HSG192, HSG193, HSG194, HSG195, HSG196, HSG197, HSG198, HSG199, HSG200.
- Static selection integrity checks passed: kept objects match the original objects exactly, and kept + removed equals the original count.
- The latest GitHub Actions build must still pass before a new PKG is considered ready.

## Batch 6 follow-up — settings behavior and package validation (2026-12-19)
- Connected the cover-size setting to actual rendered artwork dimensions (small, medium, large); previously the value changed in settings but did not affect card art.
- Added a clear empty-state on the Apps tab. Current server catalog contains 201 games and 0 apps verified for target firmware 13.50; unverified apps remain hidden rather than being presented as compatible.
- Added a pre-install package sanity check: downloaded file must exist, be at least one PKG header block, and begin with the PS4 PKG magic bytes before the system package service is called. The existing system title-ID parser remains the second validation step.
- Updated the Downloads page wording to describe the system installer hand-off accurately.
- Follow-up commits:
  - Cover size + empty Apps state: d30937c3081ca53e039001e95f1be83c59f74141
  - PKG header validation: 4ea3404829b3eceec561546ee5707dad4e84667f
  - Downloads wording: ae6554f234503b08deb742903ee73de0a7384713
- Catalog integrity spot-check: 201 unique game IDs, no duplicate IDs, target firmware 13.50, no verified apps currently listed.
- Build workflow runs for the changed commits have been queued/in progress; no final PKG artifact is approved yet. Do not install an older artifact as a substitute.
- Remaining validation: successful latest Actions build, artifact/PKG identity inspection, then actual PS4 tests for settings focus, D-pad navigation, network download, BGFT install, and visual performance.


## Batch 8 — controller-first UI polish (2026-12-19)
- Created the isolated branch `feature/controller-ui-polish` from the latest catalogue-cleanup commit.
- Added the requested `ABDALMJEED ABUKLIFAH` identity to the home header.
- Reworked the two existing settings into a horizontal two-card layout. The cover-size setting remains connected to actual cover dimensions; the accent theme now also colors the active navigation and catalogue focus.
- Controller mapping: Triangle opens search, Square toggles the package-URL-only catalogue filter, Options opens Downloads, Cross opens a selected cover/details and activates the selected package action, Circle backs out, and L1/R1 switch tabs.
- Corrected catalogue D-pad movement to stay within the five-column grid and prevented vertical movement beyond available rows.
- Kept app visibility restricted to entries with explicit target-firmware verification. The current catalog has no apps verified for firmware 13.50; game artwork alone is not treated as a download or compatibility guarantee.
- Static source review completed. GitHub Actions run #239 (ID 50438243558, source commit 46b43b4e018a7b018ede6fffdd9fe4213c647a36) completed successfully: EBOOT compile, PKG creation, and artifact upload all passed.
- Artifact: `Hashwa-Store-PKG`, ID `17289167363`, 189,870,207 bytes, SHA-256 `4fb0783f43aa123fef9428ca47c2d9371936f6d3c20a88afb1b17ffc14c85ec0`.
- Hardware validation is still pending: actual DualShock 4 button behavior, visual fit on the PS4 display, search usability, and package download/install must be tested on the console. A successful CI build does not prove these runtime behaviors.


## Batch 9 — download feedback, categories, and catalogue presentation (2026-12-19)

- Started from the current tested-by-user lineage on `main` and created isolated branch `fix/download-ui-performance`; no existing package identity or catalogue records were changed.
- Removed the startup code that forcibly reset the interface language to English. Added settings format v3 migration so v2 settings (written by the old forced-English build) reopen in Arabic while preserving the saved theme and cover-size values.
- Download activation now immediately switches to Downloads, closes the details modal, and exposes the live transfer status. The worker reports its initial transfer state before making the HTTP request. Missing package links are reported explicitly as catalogue-only entries.
- Reworked catalogue cards into poster-first shelves: larger centered covers, title below each cover, and two horizontal rows per page. Added a visible category selector with broad genre filters, advanced using the controller Share button.
- Added a redesigned Downloads manager with live status/progress and a list of completed PKG files; it now uses the previously unused downloaded-packages list.
- Added a server-online/offline-cache indicator based on a successful live catalogue HTTP fetch. Added Cross as a second way to change the focused settings value, in addition to D-pad left/right.
- Data audit: current catalogue has 101 game entries, but only 1 has a non-empty base/update PKG URL; the other 100 are catalogue-only. This explains why selecting most games cannot initiate a real download. Artwork URLs are not download URLs. No game package URLs were fabricated or inserted.
- Static source assertions passed for render signature/call consistency, language override removal, settings migration, download-tab handoff, category filter, larger cover dimensions, download-list rendering, network indicator, and Share-button mapping.
- Build validation is pending from this branch. The workflow was updated to run on `fix/download-ui-performance`; do not install until the Actions build succeeds and artifact identity is checked.
- Hardware-only checks still required: controller response latency, category navigation, settings theme selection, download-start notification, real internet transfer, and BGFT installation on PS4 firmware 13.50 / GoldHEN.


- Follow-up performance pass: replaced the old per-pixel 5x7 text renderer with a cached, anti-aliased Noto Sans glyph atlas. This reduces many individual fill-rectangle draw calls to one texture copy per character; the old renderer remains as a fallback if the atlas is absent.
- Added `tools/generate_font_atlas.py` and a CI step to package `font_atlas.bmp`; adjusted the cover-count validator so the extra font asset is not counted as a game cover.
- Localized the settings/download panels and the no-PKG-link state with the existing pre-shaped Arabic bitmap assets. Dynamic settings values remain in Latin text because the glyph atlas is ASCII-only; Arabic game titles use the shaped Arabic title bitmaps.
- Corrected DLC availability labels to require an actual DLC URL, not merely a DLC metadata entry.
- Build run #243 exposed an unsupported OpenOrbis constant for the Share button. Replaced it with the verified `ORBIS_PAD_BUTTON_R3` mapping from the OpenOrbis pad header; later build runs are in progress. The current latest source commit is `d42b82d126795f50c471b5ee2dcb71fc444017c3`; wait for its Actions result before considering a PKG deliverable.


## Batch 9 — final CI package validation

- Latest source commit: `616a142afdf8557322914c441e33bc050ed03cde` on `fix/download-ui-performance`.
- GitHub Actions build #257 (run ID `50441462977`) completed successfully. Catalogue validation passed: 101 games, 0 firmware-verified apps, 101 unique IDs. The EBOOT compile, PKG creation, and artifact upload steps all passed.
- Build output preserves the original update identity: TITLE_ID `HSHW00001`, CONTENT_ID `IV0000-HSHW00001_00-HASHWASTORE00001`, APP_VER `01.04`.
- Artifact: `Hashwa-Store-PKG`, ID `17290667907`, 190,132,454 bytes compressed artifact, expires 2027-03-19. Artifact SHA-256: `491ba346f428f5eed3484399801b173b0dfa56943c66bf2f0c948ee20ecc6a49`.
- Downloaded and extracted the artifact in the working container. The resulting `Hashwa-Store.pkg` is 190,709,760 bytes and has the expected PS4 PKG magic `7f434e54`. PKG SHA-256: `d722bcbcbc7b3ad5a0781a81079af2e8c262ef8aa85fbd3229edf0740b0b1e04`.
- This verifies CI build/package creation and PKG header only. It does not prove PS4 installation, controller response, display performance, network transfer, or BGFT installation on physical hardware; the user must test the new package on the PS4.
