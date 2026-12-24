#include "content_catalog.hpp"
#include "creation_club.hpp"
#include "fixed_runtime.hpp"
#include "storage_operations.hpp"
#include "storage_restore.hpp"

#include "internal/runtime_transaction_support.hpp"

#include <runtime_swapper/downgrade.hpp>
#include <runtime_swapper/prepared_storage.hpp>
#include <runtime_swapper/progress.hpp>
#include <runtime_swapper/recovery_vault.hpp>

#include <iostream>
#include <memory>
#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>

// Runs the production launch preparation and real lifecycle transition policy
// against an installation whose target runtime was not installed by SRS.
namespace {
using namespace runtime_swapper;
using State = RecoveryLifecycleState;

struct Store {
  // No stored state models a fresh, empty recovery vault, which the production
  // inspection reports as clean_source without looking at the live files.
  std::optional<State> lifecycle;
  bool source{};
  bool target{true};
  int runtime_swaps{};
  std::vector<State> transitions;
} store;

void require(bool ok, const char* detail) {
  if (!ok) throw std::runtime_error(detail);
}
BackendProbeResult automatic_backend() {
  BackendProbeResult probe;
  probe.code = ExitCode::success;
  probe.mode = SafetyMode::automatic;
  probe.allowed_operations = allowed_storage_operations(SafetyMode::automatic);
  return probe;
}
app::InstallationOperationResult launch() {
  return app::prepare_launch("fixture", true, false);
}
}  // namespace

namespace runtime_swapper {
struct PreparedStorageContext::Impl {};
PreparedStorageContext::PreparedStorageContext(std::unique_ptr<Impl> implementation)
    : implementation_(std::move(implementation)) {}
PreparedStorageContext::PreparedStorageContext(PreparedStorageContext&&) noexcept = default;
PreparedStorageContext::~PreparedStorageContext() = default;
PreparedStorageScope::PreparedStorageScope(PreparedStorageContext&) noexcept {}
PreparedStorageScope::~PreparedStorageScope() { previous_ = nullptr; }
std::optional<PreparedStorageContext> prepare_storage_context_from_probe(
    const std::filesystem::path&, BackendProbeResult backend, std::uint64_t, std::wstring*) {
  PreparedStorageContext context(std::make_unique<PreparedStorageContext::Impl>());
  context.backend = std::move(backend);
  return std::optional<PreparedStorageContext>(std::move(context));
}
BackendProbeResult probe_prepared_storage(const std::filesystem::path&, std::uint64_t, bool) {
  return automatic_backend();
}
std::wstring safety_mode_label(SafetyMode) { return {}; }
void emit_progress(ProgressEvent) noexcept {}
namespace core {
std::wstring mutation_failure_detail(const MutationResult& result) { return result.detail; }
}

std::optional<State> inspect_recovery_lifecycle(const std::filesystem::path&) {
  return store.lifecycle.value_or(State::clean_source);
}
MutationResult transition_recovery_lifecycle_result(const std::filesystem::path& path, State next) {
  if (!recovery_transition_allowed(*inspect_recovery_lifecycle(path), next)) {
    return MutationResult::failure(MutationStep::validate, MutationState::untouched, {},
                                   L"transition is not allowed");
  }
  store.lifecycle = next;
  store.transitions.push_back(next);
  return MutationResult::success();
}
RecoveryMetadataReadResult read_recovery_metadata(const std::filesystem::path&, std::string_view) {
  return {RecoveryMetadataStatus::missing, {}};
}
RecoveryLocatorMigrationResult retire_orphaned_recovery_locator(const std::filesystem::path&, bool) {
  return {ExitCode::success, false, RecoveryLifecyclePhase::inspect, {}};
}
RecoveryLifecycleResult finalize_recovery_storage(const std::filesystem::path&,
                                                  const BackendProbeResult&) {
  return {ExitCode::success, State::clean_source, RecoveryLifecyclePhase::complete, {}};
}

bool source_runtime_is_active(const std::filesystem::path&) noexcept { return store.source; }
bool target_runtime_is_active(const std::filesystem::path&) noexcept { return store.target; }
DowngradeResult recover_runtime(const std::filesystem::path&) { return {ExitCode::success, false, {}}; }
DowngradeResult restore_runtime(const std::filesystem::path&) { return {ExitCode::success, false, {}}; }
DowngradeResult downgrade_runtime_after_recovery(const std::filesystem::path&,
                                                 const std::filesystem::path&) {
  const bool changed = !store.target;
  if (changed) ++store.runtime_swaps;
  store.source = false;
  store.target = true;
  return {ExitCode::success, changed, {}};
}
DowngradeResult downgrade_runtime_persistent_after_recovery(const std::filesystem::path&,
                                                            const std::filesystem::path&, bool) {
  return {};
}
DowngradeResult finalize_fixed_target_runtime(const std::filesystem::path&) { return {}; }
DowngradeResult commit_persistent_runtime(const std::filesystem::path&, bool, bool) { return {}; }
PersistentRuntimeState inspect_persistent_runtime(const std::filesystem::path&, bool*, bool*, bool) {
  return PersistentRuntimeState::inactive;
}

namespace app {
std::optional<InstallationOperationResult> reconcile_source_storage(const std::filesystem::path&,
                                                                    const BackendProbeResult&) {
  return std::nullopt;
}
InstallationOperationResult finish_restore(const std::filesystem::path&, BackendProbeResult) {
  return {};
}
BackendProbeResult probe_content_catalog_storage(const std::filesystem::path&) {
  return automatic_backend();
}
ContentCatalogResult inspect_content_catalog_recovery_state(const std::filesystem::path&) {
  return {true, false, {}};
}
ContentCatalogResult recover_content_catalog(const std::filesystem::path&) { return {true, false, {}}; }
ContentCatalogResult remove_incompatible_content_catalog(const std::filesystem::path&, bool) {
  return {true, false, {}};
}
ContentCatalogResult verify_persistent_content_catalog(const std::filesystem::path&) { return {}; }
CreationClubResult recover_creation_club_content(const std::filesystem::path&) {
  return {true, false, {}};
}
CreationClubResult quarantine_creation_club_content(const std::filesystem::path&, bool) {
  return {true, false, {}};
}
CreationClubResult verify_persistent_creation_club_content(const std::filesystem::path&) { return {}; }
FixedRuntimeResult enable_fixed_runtime(const std::filesystem::path&) { return {}; }
FixedRuntimeResult disable_fixed_runtime(const std::filesystem::path&) { return {true, {}}; }
}  // namespace app
}  // namespace runtime_swapper

int main() {
  try {
    // An empty vault and a leftover clean_source record both precede the target
    // having been installed by another tool.
    for (const auto recorded : {std::optional<State>{}, std::optional{State::clean_source}}) {
      store = {};
      store.lifecycle = recorded;
      const auto first = launch();
      require(first.success(), "externally downgraded runtime was not adopted");
      require(!first.changed && !first.runtime_changed && store.runtime_swaps == 0,
              "pass-through modified the runtime");
      require(first.lifecycle_state == State::target_active &&
                  store.lifecycle == State::target_active,
              "adopted target was not recorded");
      require(!store.transitions.empty() && store.transitions.front() == State::target_active,
              "target was not adopted before activation");
      require(launch().success() && store.runtime_swaps == 0, "second launch failed");
    }

    // A runtime that matches neither state is still refused and not recorded.
    store = {};
    store.target = false;
    const auto unknown = launch();
    require(!unknown.success() && store.transitions.empty(), "unverified runtime was adopted");

    // The ordinary source launch still goes through preparing.
    store = {};
    store.source = true;
    store.target = false;
    const auto swapped = launch();
    require(swapped.success() && swapped.runtime_changed && store.runtime_swaps == 1,
            "source launch failed");
    require(store.transitions == std::vector{State::preparing, State::target_active},
            "source launch skipped preparing");
    std::cout << "Target pass-through regression cases passed.\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
