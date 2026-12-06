#ifndef NUMERICAL_INCLUDE_ECHORESTORE_NUMERICAL_INPUT_HPP
#define NUMERICAL_INCLUDE_ECHORESTORE_NUMERICAL_INPUT_HPP

#include "echorestore/numerical/types.hpp"

#include <filesystem>

namespace echorestore::numerical {

// Reads a PCM16 WAV and the receiver's version-1 JSON report.
// Validates metadata, counters and sorted, frame-aligned missing ranges.
// Does not modify files or perform interpolation.
// Throws std::runtime_error for invalid data or I/O errors, with path context.
// Allocation failures propagate normally.
[[nodiscard]] RecoveryInput
load_recovery_input(const std::filesystem::path &wav_path,
                    const std::filesystem::path &report_path);

} // namespace echorestore::numerical

#endif // NUMERICAL_INCLUDE_ECHORESTORE_NUMERICAL_INPUT_HPP
