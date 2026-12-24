# Changelog

All notable changes to Skyrim Runtime Swapper are documented in this file.

## 1.4.3 - 2026-12-24

- Fixes launches being blocked with "The verified existing target state could
  not be committed" when Skyrim was already downgraded before SRS was first
  used, for example by a separate downgrade patcher. SRS again adopts a runtime
  whose managed files all match the package's target, as documented. This was
  broken since 1.3.2.

## 1.4.2 - 2026-11-28

- Fixes launches being blocked with "persistent metadata cleanup is still
  pending" after switching packages while persistent mode was active, for
  example when a collection moved from BoAW-Clean to BoAW. A package now
  retires the persistent-mode marker of any SRS package for the same source and
  target runtime once Skyrim 1.7.104 is restored. It still never adopts that
  marker as its own, and unknown markers stay in place.
- Reports which persistent cleanup step is still pending instead of only a
  generic message.

## 1.4.1 - 2026-11-26

- Fixes launches being blocked with "prior recovery state could not be retired"
  after SRS was interrupted while saving its state, for example by shutting
  down the PC right after quitting the game. The leftover staging file of the
  interrupted write is now archived with the other old recovery data instead
  of being treated as pending recovery.

- Fixes the native Linux helper failing to start under Proton 11. Proton runs
  the helper but reports the launch as failed; SRS now confirms the start by
  the helper's claim on its request instead of trusting the reported result.
- Prevents a helper that was started during a reported failure from acting
  after SRS gives up, by closing the request's claim slot before reporting an
  error.
- Restores the helper's executable permission by running chmod directly instead
  of through start.exe, which showed a "no Windows program configured" dialog.

- Recognizes recovery files that exFAT and FAT still list while their deletion
  is pending, instead of refusing them as unsafe redirected entries. Reparse
  points remain rejected using the attributes recorded in the directory listing.
- Waits for legacy deletions to leave the directory before cleanup continues,
  and reports a still-open name as delete-pending instead of a generic failure.
- Records the native attribute-query error, delete-pending state and listed
  attributes whenever a transaction entry is refused during cleanup.

- Adds a handle-bound legacy directory-deletion fallback when a filesystem rejects
  extended deletion flags, allowing obsolete recovery trees to be removed on exFAT.
- Preserves the failing cleanup operation, path and native error before handles
  are closed. Adds regression coverage for fallback cleanup and locked entries.

- Distinguishes recovery-storage access failures from genuine insufficient space.
  Failed queries retain the affected path, native error and typed repair paths;
  insufficient-space messages include available and required bytes.
- Offers the existing Windows SRS folder repair when the free-space query is
  denied, instead of incorrectly blocking with an insufficient-space message.
- Scopes backup/ownership privileges to explicit Windows storage repair so
  elevated validation can inspect old-user storage before changing permissions.
  Recovery payloads and Steam/game directory permissions remain untouched.

## 1.4.0 - 2026-10-05

- Allows a fully verified Skyrim 1.7.104 installation to retire stale recovery
  metadata after switching packages, including normal BoAW to BoAW Cleaned.
  Verifies the union of current and previous managed files against embedded
  source hashes, required presence, sizes and safe link mappings.
- Recovers Creation Club and ContentCatalog before retiring runtime state.
  Keeps non-source recovery contents in a verified, content-addressed archive;
  installation locking, volume identities and persistent-mode consent remain required.
- Separates supplemental vault access from runtime-profile selection, so an old
  optional-file selection cannot prevent recovery of unrelated content.

- Diagnoses Windows sharing violations before rollback: records requested access,
  matching SRS handles and their sharing modes, plus resource-user process IDs,
  names and executable paths reported by Windows Restart Manager.
- Distinguishes a confirmed incompatible tracked SRS handle from other resource
  users and incomplete diagnostics. No process is stopped, no foreign handle is
  closed, and file-access permissions and recovery behavior remain unchanged.
- Collects process diagnostics only on failed file-lock operations, with no extra
  content hashing or process scan during successful starts.

- Enables automatic sessions on Windows external/removable NTFS with stable
  identity and a separate verified internal recovery vault. External volumes
  remain ineligible as recovery vaults; exFAT remains persistent-only.
- Fixes Windows exFAT failures when preparing storage, hashing files and
  validating transaction entries. Handle-bound attribute checks now use an
  exFAT-compatible query without relaxing reparse-point or file-type checks.
- Unifies Windows and Linux locator/vault probing, recovery-volume eligibility,
  overflow-safe capacity reserve and probe results. Platform-specific permission
  checks and storage selection remain intact, including existing lock locations.
- Preserves storage identities, recovery formats, error priority, link handling
  and prepared-handle/hash reuse while removing duplicate production logic.
  ContentCatalog behavior is unchanged.
- Improves recovery diagnostics with rejected journal profiles, exact profile
  bytes, transaction and patch-plan context, and observed file states.
- Preserves failing Windows operations, paths and native error codes, including
  locked files, occupied rollback destinations and identity changes. Failure-only
  snapshots report attributes and hardlink identity without extra content hashing.
- Distinguishes skipped verification from failed hashes, keeps diagnostics from
  before rollback, and reports fallback restore failures alongside the original error.
- Adds cross-platform policy, probe-order, locator migration, capacity, Unicode,
  permission and storage-selection regression coverage, plus NTFS/exFAT primitive
  and interrupted external-NTFS recovery tests.
- Builds Windows packages and verifies archives in parallel across all seven
  profiles. Complete verified RC package sets and SHA-256 checksums are published
  as GitHub prereleases, never to Nexus. RC builds skip the full test suite;
  stable release checks, binary hardening and archive verification remain enabled.
- Consolidates the unreleased 1.3.3 and 1.4.0 RC series into this release.
  Outstanding validation limits are documented in
  `docs/storage-unification-validation-2026-10-04.txt`.

## 1.3.2 - 2026-09-23

- Sets explicit current-user ownership and private permissions when creating
  new Windows recovery and lock directories, including elevated processes.
  Existing directories are not silently taken over; rejected vaults report
  the actual owner and DACL for diagnosis.

- Avoids unnecessary SKSE loader checks for unrelated version queries while
  retaining verification of renamed launchers.
- Prevents bootstrap allocation and path exceptions from terminating the loader.
- Uses scoped process handles and preserves helper failure diagnostics across
  repeated version queries.
- Adds proxy bootstrap regression coverage for normal and renamed loaders,
  unrelated processes, missing helpers, helper failures and one-time activation.
- These changes do not guarantee removal of antivirus false-positive detections.

## 1.3.1 - 2026-09-22

- Fixes ContentCatalog storage permission errors not offering the Windows
  SRS folder repair action. Diagnostics and repair now use the affected
  ContentCatalog storage paths instead of the game installation's vault.
- Rechecks both game and ContentCatalog storage after permission repair,
  including verification by the original unelevated process.

## 1.3.0 - 2026-09-21

- Adds verified Best of Both Worlds and Best of All Worlds packages for
  downgrading Skyrim 1.7.104 to 1.6.640. BoBW switches SkyrimSE.exe,
  SkyrimSELauncher.exe and Skyrim - Shaders.bsa; BoAW additionally switches
  Skyrim - Interface.bsa and the five official master files.
- Expands the release catalog to seven packages across Skyrim 1.5.97,
  1.6.640 and 1.6.1170, while retaining the separate 1.6.1170 BoAW-Clean
  package.
- Extends first-run legacy storage cleanup to recognize and safely retire
  1.6.640 version data, without touching active or unverifiable state.
- Improves Windows storage classification for fixed NTFS volumes whose volume
  handle does not expose storage properties. SRS now resolves the physical
  volume extents and checks their hotplug state, so internal secondary SSDs
  can use Automatic mode while external or removable media remain protected.
- Updates package metadata, profile definitions, documentation and migration
  checks for the new target runtime and verifies all archives after packaging.
- Improves Windows recovery-vault permission repair and diagnostics for
  installations whose existing SRS directories block session preparation.
- Keeps verified recovery storage available when recovery and activation run
  in the same launch, preventing session preparation from using a vault that
  was already cleaned up.

## 1.2.5 - 2026-09-09

- Adds guided Windows repair for SRS storage ownership and private permissions,
  including existing recovery vaults and transaction-lock directories. Repair
  preserves recovery data and never changes redirected or unrelated directories.
- Adds guided Linux SRS-folder ownership repair through desktop authentication,
  with a terminal command when the authentication service is unavailable.
- Keeps resolved storage paths available when permissions block startup,
  verifies repair before reporting success, and logs the failing path,
  operation and Windows error when repair cannot complete.
- Preserves the current Steam ContentCatalog during recovery when Steam has
  changed it, instead of replacing it with an older SRS copy.
- Repeated persistent restores now recheck the current state under the installation
  lock instead of leaving a new restore request after another GUI already finished.
- Recovers valid restore requests stranded by older versions when the source
  runtime is already active, while still recovering supplemental content and
  verifying the complete source before clearing markers and recovery data.
- Adds Windows access-repair tests, cross-platform restore regression tests,
  and interruption/retry coverage, including recovery of stranded restore requests.

## 1.2.4 - 2026-09-04

- Manual runtime control now verifies the actual `SkyrimSE.exe` hash before
  offering an action. A file that only reports a familiar embedded version but
  is modified or unsupported is identified clearly and cannot be switched.
- Every SRS dialog now shows the current SRS version in its title bar.
- Clarified in the application and documentation that modified, unofficial,
  unlicensed, or pirated game files are unsupported and cannot be made
  compatible with hash-verified runtime packages.

## 1.2.3 - 2026-09-03

- Fixed fresh BoAW-Clean recovery blocking itself when supported original files
  coexist with an already-cleaned Beafarmer plugin. The optional-file selection
  is now saved durably before the recovery journal is created.
- Added regression coverage for the reproduced mixed state, interrupted metadata
  writes and fresh-process retries. Missing, corrupt or foreign selections in
  existing transactions still fail closed; old inconsistent journals are not
  automatically discarded or repaired.

## 1.2.2 - 2026-09-02

- Added an alternative BoAW-Clean package for 1.6.1170, combining the downgrade
  with verified SSEEdit 4.1.5f Quick Auto Clean targets for Update, Dawnguard,
  HearthFires and Dragonborn. SSEEdit is not required on the user's machine.
- BoAW-Clean also handles the supported Beafarmer plugin when present and skips
  it when absent. The original file is restored with the source runtime.
- Fixed Windows permission failures caused by unnecessary owner-reassignment
  and directory-delete permissions, while retaining ownership and file checks.
- Fixed repeated BoAW-Clean activation after recovery-vault cleanup by
  re-establishing private storage permissions instead of reusing stale state.
- Improved Linux/Proton support for fresh installations in group-writable
  Steam libraries by selecting validated private user-state storage.
- Preserved conflict files no longer prevent cleanup indefinitely when they
  can be safely verified and archived outside the active recovery vault.
- Added clearer lock, permission and storage-validation diagnostics.
- All five packages now use `.7z` instead of ZIP. Packaging verifies extracted
  file hashes and preserves Linux helper executable permissions.
- Expanded the documentation for package selection, BoAW-Clean, installation,
  Linux storage and recovery troubleshooting.
- Existing inconsistent recovery journals from test builds still fail closed;
  this release does not automatically discard or repair them. The reported
  RC5 installation completed two verified round trips after a manual state
  reset with its original Steam files restored.

## 1.2.2-rc6 - 2026-09-02

- Invalidate prepared storage after successful recovery-vault deletion. The
  next activation re-establishes private vault permissions and directory
  handles instead of reusing the removed directory's preparation state.
  Fixes BoAW-Clean startup failing with original Beafarmer on Windows.
- On retry, re-protect an inherited vault DACL only through the existing
  owner and exclusive user/SYSTEM checks, allowing the safe RC5 leftover to
  recover without deleting recovery data or relaxing access restrictions.
- Preserve the underlying storage-validation reason when optional-file layout
  detection fails, and stop activation immediately on an invalid layout.

## 1.2.2-rc5 - 2026-09-02

- On Linux/Proton, new installations in group-writable Steam libraries use
  private user-state storage for the coordination lock, recovery vault, cache,
  and transaction workspace. Library permissions are never changed. Existing
  storage pins the selection; ambiguous or unsafe old recovery state blocks
  relocation instead of being silently abandoned.
- Added a separate BoAW-Clean 1.6.1170 package: original 1.7.104 masters are
  patched directly to SSEEdit 4.1.5f Quick Auto Clean outputs. Optional
  Beafarmer is skipped only when initially absent; the selection is persisted
  before mutation and retained during recovery. Both patch directions are
  reconstructed and hash-verified when generating the catalog.

## 1.2.2-rc4 - 2026-09-02

- After source-runtime verification, archive preserved conflict files and
  recovery journal snapshots beside the active vault instead of indefinitely
  blocking cleanup and launch. Copies are hash-verified and flushed before
  active recovery data is retired; retries never overwrite conflicting archive
  contents. Archive paths are included in the recovery result.

## 1.2.2-rc3 - 2026-09-02

- Removed the unnecessary FILE_DELETE_CHILD requirement when opening Windows
  directories for file replacement. Normal Modify permissions now suffice for
  the directory handle; individual file DELETE access and identity checks remain
  enforced.

## 1.2.2-rc2 - 2026-09-02

- Removed the unnecessary Windows owner reassignment when restricting SRS
  directory permissions. Ownership is verified before updating the DACL,
  without requesting WRITE_OWNER access. Existing security checks and lock
  failure diagnostics remain in place; Linux behavior is unchanged.

## 1.2.2-rc1 - 2026-09-02

- RC package builds now skip test compilation and execution by default and build
  only the release binaries. Use `-DSKIP_TESTS=OFF` to opt into tests explicitly.
- Added transaction-lock failure diagnostics with the failing operation, lock
  path, process ID, and available native error code and Windows message.
- Distinguished directory creation, ownership, permission, path-safety, exclusive
  open, and lock-file validation failures. Directory preparation now preserves
  native errors instead of reporting a potentially stale Windows error.

## 1.2.1 - 2026-09-02

- Restored verified target-runtime pass-through for installations that were
  already downgraded, including persistent states left by version 1.1.0.
- Kept Creation Club and ContentCatalog handling active during pass-through
  without incorrectly requiring the live runtime to be Skyrim 1.7.104.
- Kept diagnostics in one log file while retaining only the latest 30 primary
  starts and their associated watcher output.
- Added unambiguous run, session, and parent IDs to every diagnostic line and
  removed pre-v2 logs automatically when the new log format starts.

## 1.2.0 - 2026-09-01

- Added portable storage support for Windows, Linux, Wine, and Proton. Trusted
  internal NTFS, ext4, XFS, and Btrfs volumes use automatic sessions, while
  external, removable, exFAT, ntfs-3g, and uncertain local filesystems can use
  a recoverable persistent downgrade with an independent durable vault.
- Introduced a shared crash- and power-loss-safe recovery lifecycle with
  content-addressed backups, durable journals, conflict preservation, stable
  volume identities, idempotent recovery, and automatic cleanup after a fully
  verified restore.
- Separated recovery data, reusable target cache, transaction workspace, and
  coordination locks from the deployed Skyrim directory. Safe same-volume
  Steam-library storage is preferred for faster switching.
- Bound Windows and POSIX mutations to verified filesystem objects, closing
  path-exchange races and preventing writes through unsafe links, junctions,
  mount changes, or replaced volumes.
- Added support for safe symlinks, hard links, reparse points, Windows volume
  mounts, POSIX bind mounts, Bazzite home aliases, Amethyst `Data_Core` and VFS
  layouts, and byte-identical renamed SKSE launcher entries.
- Moved Creation Club and ContentCatalog handling into the shared recovery
  lifecycle, including migration of older layouts and safe reuse of verified
  transaction storage instead of unrelated XDG state paths.
- Added a hash-pinned native Linux sidecar for Wine and Proton, built against
  the Ubuntu 22.04 ABI and reverified before launch. Executable permissions are
  preserved or safely repaired when a mod manager strips them.
- Improved launch performance through verified-file reuse, batched journal and
  directory synchronization, reflink or copy acceleration, a disposable target
  cache, and a safe deterministic retry for FUSE-backed HDiffPatch output.
- Added detailed failure diagnostics for storage decisions, recovery phases,
  file identities, links, hashes, patch I/O, native errors, and timings. Logs
  now live under `Documents\My Games\Skyrim Special Edition\SKSE`.
- Safely retired verified v1.0.0 and v1.1.0 backups, caches, markers, and stale
  locks on first launch while preserving active, unknown, or unverifiable state.
- Added filesystem and fault-injection matrices, adversarial race tests,
  ASan/UBSan coverage, HDiffPatch fuzzing, reproducible builds, dependency-pin
  checks, and explicit ELF and PE hardening verification.
- Release packages contain only the runtime payload, Proton Experimental
  instructions, and Vortex metadata. Every archive is verified and listed in
  `SHA256SUMS.txt`.

## 1.1.0 - 2026-08-29

- Added a native manual control panel for persistent target-runtime switching and explicit 1.7.104 restoration.

## 1.0.0 - 2026-08-28

### Added

- Pre-SKSE bootstrap through a complete Windows `version.dll` proxy.
- Bidirectional HDIFFW26 runtime swapping with automatic transaction rollback.
- Process-handle based session restoration with profile-scoped 1.7.104 fallback backups.
- Target-runtime pass-through without restoring game files that were not swapped.
- Safe `ContentCatalog.txt` handling for older runtimes.
- Best of Both Worlds and Best of All Worlds profiles for Skyrim 1.7.104 to 1.6.1170 and 1.5.97.
- Verified 1.5.97 native runtime patches with a 1.6.1170 AE-compatible data baseline.
- Transactional creation and removal of target-only runtime files such as `binkw64.dll`.
- Embedded Windows metadata for every generated DLL and EXE.
- Asset-driven CMake builds, tests, patch validation, and complete archive generation.
- Statically linked HDiffPatch 5.1.3 runtime with native Zstandard and XXH128 support.
- Durable append-only runtime transactions with recovery to Skyrim 1.7.104 before version checks.
- Same-volume transactional ContentCatalog handling and combined error-log copying.
- Strict native Windows NTFS validation and Wine or Proton best-effort support.
- Atomic, verified first-downgrade backups containing only files managed by the selected profile.
- Journaled same-volume Creation Club quarantine and recovery for the 1.5.97 Best of All Worlds profile.
