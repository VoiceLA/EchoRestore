#ifndef NUMERICAL_INCLUDE_ECHORESTORE_NUMERICAL_TYPES_HPP
#define NUMERICAL_INCLUDE_ECHORESTORE_NUMERICAL_TYPES_HPP

#include "echorestore/audio/wav.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace echorestore::numerical {

// Half-open interval [start, start + length), in samples, not bytes or packets.
struct MissingRange {
  std::size_t start;
  std::size_t length;
};

struct RecoveryInput {
  // Retained for exact copying of known PCM samples when writing the result.
  audio::Pcm16Audio damaged_pcm;

  // PCM / 32768.0, in [-1, 1). Missing positions are placeholders only.
  std::vector<double> samples;

  // 1 = received/known, 0 = missing. Never infer this from sample values.
  std::vector<std::uint8_t> known;
  std::vector<MissingRange> missing_ranges;
  std::uint32_t session_id = 0;
};

// Non-owning local window; indices start at zero within the window.
// The owner must outlive the view and must not reallocate its vectors.
struct RecoveryWindow {
  std::span<const double> samples;
  std::span<const std::uint8_t> known;
};

} // namespace echorestore::numerical

#endif // NUMERICAL_INCLUDE_ECHORESTORE_NUMERICAL_TYPES_HPP
