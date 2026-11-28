#include "fixed_runtime.hpp"

#include <runtime_swapper/runtime_version.hpp>
#include <runtime_swapper/transaction_backend.hpp>

#include <windows.h>

#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>

namespace {

class TemporaryDirectory {
 public:
  TemporaryDirectory()
      : path_(std::filesystem::temp_directory_path() /
              (L"skyrim-runtime-swapper-fixed-runtime-" +
               std::to_wstring(GetCurrentProcessId()))) {
    std::error_code error;
    std::filesystem::remove_all(path_, error);
    std::filesystem::create_directories(path_);
  }

  ~TemporaryDirectory() {
    std::error_code error;
    const auto probe = runtime_swapper::transaction_backend().probe(path_);
    if (!probe.transaction_work.value.empty()) {
      std::filesystem::remove_all(probe.transaction_work.value, error);
      error.clear();
    }
    std::filesystem::remove_all(path_, error);
  }

  [[nodiscard]] const std::filesystem::path& path() const noexcept { return path_; }

 private:
  std::filesystem::path path_;
};

}  // namespace

int main() {
  const TemporaryDirectory temporary;
  const auto root = temporary.path();
  using runtime_swapper::app::FixedRuntimeState;

  if (runtime_swapper::app::inspect_fixed_runtime(root) !=
      FixedRuntimeState::inactive) {
    return 1;
  }
  const auto enabled = runtime_swapper::app::enable_fixed_runtime(root);
  if (!enabled.success ||
      runtime_swapper::app::inspect_fixed_runtime(root) != FixedRuntimeState::active) {
    return 2;
  }
  if (std::filesystem::exists(root / L".skyrim-runtime-swapper")) return 8;
  const auto probe = runtime_swapper::transaction_backend().probe(root);
  const auto marker = probe.transaction_work.value / L"fixed-runtime";
  const auto marker_link = root / L"fixed-runtime-link";
  if (!CreateHardLinkW(marker_link.c_str(), marker.c_str(), nullptr) ||
      runtime_swapper::app::inspect_fixed_runtime(root) !=
          FixedRuntimeState::invalid ||
      runtime_swapper::app::disable_fixed_runtime(root).success) {
    return 6;
  }
  std::filesystem::remove(marker_link);
  if (runtime_swapper::app::inspect_fixed_runtime(root) !=
      FixedRuntimeState::active) {
    return 7;
  }
  const auto disabled = runtime_swapper::app::disable_fixed_runtime(root);
  if (!disabled.success ||
      runtime_swapper::app::inspect_fixed_runtime(root) !=
          FixedRuntimeState::inactive) {
    return 3;
  }
  std::ofstream(marker, std::ios::binary | std::ios::trunc) << "corrupt";
  if (runtime_swapper::app::inspect_fixed_runtime(root) !=
      FixedRuntimeState::invalid) {
    return 4;
  }
  const auto removed_invalid =
      runtime_swapper::app::disable_fixed_runtime(root);
  if (removed_invalid.success ||
      runtime_swapper::app::inspect_fixed_runtime(root) !=
          FixedRuntimeState::invalid) {
    return 5;
  }

  // A collection may switch packages (for example BoAW-Clean to BoAW) while
  // persistent mode is active. The new package must not adopt the old marker,
  // but it must be able to retire it after restoring the source runtime.
  const auto marker_for = [](std::string_view profile) {
    return "SRS-FIXED-RUNTIME-1\nsource=" +
           std::string(runtime_swapper::source_version_label_utf8) +
           "\ntarget=" +
           std::string(runtime_swapper::target_version_label_utf8) +
           "\nprofile=" + std::string(profile) + "\n";
  };
  const std::string_view sibling =
      runtime_swapper::build_profile_label == "boaw-clean" ? "boaw"
                                                           : "boaw-clean";
  std::ofstream(marker, std::ios::binary | std::ios::trunc) << marker_for(sibling);
  if (runtime_swapper::app::inspect_fixed_runtime(root) !=
      FixedRuntimeState::invalid) {
    return 9;
  }
  const auto removed_sibling =
      runtime_swapper::app::disable_fixed_runtime(root);
  if (!removed_sibling.success ||
      runtime_swapper::app::inspect_fixed_runtime(root) !=
          FixedRuntimeState::inactive ||
      std::filesystem::exists(marker)) {
    return 10;
  }

  // Markers that do not match a known profile for this runtime pair stay.
  for (const std::string unknown :
       {marker_for("other"),
        "SRS-FIXED-RUNTIME-1\nsource=0.0.0\ntarget=" +
            std::string(runtime_swapper::target_version_label_utf8) +
            "\nprofile=" + std::string(sibling) + "\n"}) {
    std::ofstream(marker, std::ios::binary | std::ios::trunc) << unknown;
    if (runtime_swapper::app::disable_fixed_runtime(root).success ||
        !std::filesystem::exists(marker)) {
      return 11;
    }
  }
  return 0;
}
