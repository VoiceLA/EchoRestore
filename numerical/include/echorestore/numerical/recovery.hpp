#ifndef NUMERICAL_INCLUDE_ECHORESTORE_NUMERICAL_RECOVERY_HPP
#define NUMERICAL_INCLUDE_ECHORESTORE_NUMERICAL_RECOVERY_HPP

#include "echorestore/numerical/types.hpp"

#include <functional>
#include <optional>
#include <string>

namespace echorestore::numerical {

struct RecoveryOptions {
  std::size_t rank = 8;
  // 0 selects L = ceil(N / 2); Q = N - L + 1.
  std::size_t hankel_rows = 0;
  std::size_t max_iterations = 100;
  double epsilon = 1e-6;
  double delta = 1e-12;
};

enum class RecoveryStatus {
  no_missing,
  converged,
  iteration_limit,
  insufficient_context,
  numerical_failure
};

struct RecoveryResult {
  std::vector<double> samples;
  RecoveryStatus status;
  // Number of fully completed, finite iterations.
  std::size_t iterations = 0;
  std::optional<double> relative_change;
  // Explanation for insufficient_context or numerical_failure.
  std::string diagnostic;
};

// Hankel low-rank approximation operation:
//   x -> H(x) -> rank-r SVD projection -> antidiagonal averaging.
// Arguments: current samples, Hankel row count L, target rank r.
// Return exactly N finite values. Do not enforce the known-sample constraints:
// recover_window applies those after each call. The input span is only valid
// during the call. Throw std::runtime_error on SVD/numerical failure;
// allocation and programming errors propagate. No default SVD implementation is
// provided.
using HankelRankStep = std::function<std::vector<double>(
    std::span<const double>, std::size_t, std::size_t)>;

// Pure offline kernel for one local window, possibly with several internal
// gaps. Missing placeholders are ignored; known observations must be finite.
// Edge gaps return insufficient_context (no extrapolation in this version).
// Invalid options, mask, dimensions, missing callback or wrong callback output
// length throw std::invalid_argument. Numerical failures return a status and
// the last finite approximation (or the original input if initialization
// fails). Inputs are never changed; no PCM clipping.
[[nodiscard]] RecoveryResult recover_window(RecoveryWindow input,
                                            const RecoveryOptions &options,
                                            const HankelRankStep &rank_step);

} // namespace echorestore::numerical

#endif // NUMERICAL_INCLUDE_ECHORESTORE_NUMERICAL_RECOVERY_HPP
