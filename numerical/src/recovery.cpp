#include "echorestore/numerical/recovery.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace echorestore::numerical {
namespace {

bool finite(std::span<const double> samples) {
  return std::all_of(samples.begin(), samples.end(),
                     [](double value) { return std::isfinite(value); });
}

// Scale before subtraction and norm accumulation. This also works when
// long double has the same exponent range as double.
double relative_change(std::span<const double> previous,
                       std::span<const double> next, double delta) {
  double scale = delta;
  for (std::size_t i = 0; i < previous.size(); ++i)
    scale = std::max({scale, std::abs(previous[i]), std::abs(next[i])});

  long double difference_norm = 0;
  long double previous_norm = 0;
  for (std::size_t i = 0; i < previous.size(); ++i) {
    const auto old_value = static_cast<long double>(previous[i]) / scale;
    const auto new_value = static_cast<long double>(next[i]) / scale;
    difference_norm = std::hypot(difference_norm, new_value - old_value);
    previous_norm = std::hypot(previous_norm, old_value);
  }
  return static_cast<double>(
      difference_norm /
      std::max(previous_norm, static_cast<long double>(delta) / scale));
}

void initialize_gaps(std::vector<double> &samples,
                     std::span<const std::uint8_t> known) {
  // Called only after checking that both endpoints are known.
  for (std::size_t i = 0; i < samples.size();) {
    if (known[i] == 1) {
      ++i;
      continue;
    }
    const auto start = i;
    while (known[i] == 0)
      ++i;
    const auto left = start - 1;
    const auto right = i;
    for (auto index = start; index < right; ++index) {
      const auto fraction =
          static_cast<double>(index - left) / static_cast<double>(right - left);
      samples[index] = std::lerp(samples[left], samples[right], fraction);
    }
  }
}

} // namespace

RecoveryResult recover_window(RecoveryWindow input,
                              const RecoveryOptions &options,
                              const HankelRankStep &rank_step) {
  if (input.samples.size() != input.known.size())
    throw std::invalid_argument(
        "Samples and known mask must have equal lengths");
  if (options.rank == 0 || options.max_iterations == 0 ||
      !std::isfinite(options.epsilon) || options.epsilon <= 0 ||
      !std::isfinite(options.delta) || options.delta <= 0)
    throw std::invalid_argument(
        "Rank, iteration limit, epsilon and delta must be positive and finite");

  bool has_missing = false;
  for (std::size_t i = 0; i < input.samples.size(); ++i) {
    if (input.known[i] > 1)
      throw std::invalid_argument("Known mask must contain only 0 or 1");
    if (input.known[i] == 1 && !std::isfinite(input.samples[i]))
      throw std::invalid_argument("Known samples must be finite");
    has_missing = has_missing || input.known[i] == 0;
  }

  RecoveryResult result{{input.samples.begin(), input.samples.end()},
                        RecoveryStatus::no_missing,
                        0,
                        std::nullopt,
                        {}};
  if (!has_missing)
    return result;

  if (input.known.front() == 0 || input.known.back() == 0) {
    result.status = RecoveryStatus::insufficient_context;
    result.diagnostic = "Every gap needs known samples on both sides; edge "
                        "gaps are unsupported";
    return result;
  }

  const auto size = input.samples.size();
  const auto rows =
      options.hankel_rows == 0 ? size / 2 + size % 2 : options.hankel_rows;
  if (rows == 0 || rows > size)
    throw std::invalid_argument(
        "Hankel row count must be between 1 and window length");
  const auto columns = size - rows + 1;
  if (options.rank >= std::min(rows, columns))
    throw std::invalid_argument(
        "Rank must be less than both Hankel dimensions");
  if (!rank_step)
    throw std::invalid_argument(
        "A Hankel rank step implementation is required");

  initialize_gaps(result.samples, input.known);
  if (!finite(result.samples)) {
    result.samples.assign(input.samples.begin(), input.samples.end());
    result.status = RecoveryStatus::numerical_failure;
    result.diagnostic = "Linear initialization produced nonfinite values";
    return result;
  }

  result.status = RecoveryStatus::iteration_limit;
  for (std::size_t iteration = 0; iteration < options.max_iterations;
       ++iteration) {
    std::vector<double> candidate;
    try {
      candidate = rank_step(result.samples, rows, options.rank);
    } catch (const std::runtime_error &error) {
      result.status = RecoveryStatus::numerical_failure;
      result.diagnostic = error.what();
      return result;
    }

    if (candidate.size() != size)
      throw std::invalid_argument(
          "Hankel rank step must return exactly N samples");
    if (!finite(candidate)) {
      result.status = RecoveryStatus::numerical_failure;
      result.diagnostic = "Hankel rank step produced nonfinite values";
      return result;
    }

    for (std::size_t i = 0; i < size; ++i)
      if (input.known[i] == 1)
        candidate[i] = input.samples[i];

    const auto change =
        relative_change(result.samples, candidate, options.delta);
    if (!std::isfinite(change)) {
      result.status = RecoveryStatus::numerical_failure;
      result.diagnostic = "Relative change is nonfinite";
      return result;
    }

    result.samples = std::move(candidate);
    ++result.iterations;
    result.relative_change = change;
    if (change < options.epsilon) {
      result.status = RecoveryStatus::converged;
      return result;
    }
  }
  return result;
}

} // namespace echorestore::numerical
