#ifndef NUMERICAL_INCLUDE_ECHORESTORE_NUMERICAL_PIPELINE_HPP
#define NUMERICAL_INCLUDE_ECHORESTORE_NUMERICAL_PIPELINE_HPP

#include "echorestore/numerical/recovery.hpp"

#include <filesystem>

namespace echorestore::numerical {

enum class RecoveryMethod { linear, svd };

struct RecoveryFileOptions {
  std::filesystem::path input;
  std::filesystem::path report;
  std::filesystem::path output;
  std::filesystem::path output_report;
  RecoveryMethod method = RecoveryMethod::svd;
  std::size_t context_samples = 640;
  std::size_t max_window_samples = 2048;
  RecoveryOptions recovery;
};

struct RecoverySummary {
  std::size_t missing_samples = 0;
  std::size_t recovered_samples = 0;
  std::size_t clipped_samples = 0;
};

// Offline composition: load, select/merge windows, recover, write WAV and JSON.
// Failed/skipped windows stay unavailable and are serialized as zero PCM.
// iteration_limit approximations are accepted and explicitly reported.
// SVD requires rank_step when the recording contains missing samples.
// Inputs and outputs must be distinct. Unique temporary files are created
// exclusively beside each output and cleaned up on exceptions. Each output is
// renamed atomically, but the WAV/JSON pair is not a transaction. One writer
// per path.
[[nodiscard]] RecoverySummary
recover_file(const RecoveryFileOptions &options,
             const HankelRankStep &rank_step = {});

} // namespace echorestore::numerical

#endif
