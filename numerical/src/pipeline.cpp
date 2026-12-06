#include "echorestore/numerical/pipeline.hpp"
#include "echorestore/numerical/input.hpp"

#include <boost/json.hpp>

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <ostream>
#include <stdexcept>
#include <streambuf>
#include <system_error>
#include <string>
#include <utility>
#include <vector>

#include <unistd.h>

namespace echorestore::numerical {
namespace {

namespace json = boost::json;

struct Window {
  std::size_t start;
  std::size_t end;
};

const char *status_name(RecoveryStatus status) {
  switch (status) {
  case RecoveryStatus::no_missing:
    return "no_missing";
  case RecoveryStatus::converged:
    return "converged";
  case RecoveryStatus::iteration_limit:
    return "iteration_limit";
  case RecoveryStatus::insufficient_context:
    return "insufficient_context";
  case RecoveryStatus::numerical_failure:
    return "numerical_failure";
  }
  throw std::invalid_argument("Unknown recovery status");
}

void check_options(const RecoveryFileOptions &options) {
  if (options.context_samples == 0 || options.max_window_samples == 0)
    throw std::invalid_argument(
        "Context and maximum window size must be positive");
  if (options.method != RecoveryMethod::linear &&
      options.method != RecoveryMethod::svd)
    throw std::invalid_argument("Unknown recovery method");
  const auto &r = options.recovery;
  if (r.rank == 0 || r.max_iterations == 0 || !std::isfinite(r.epsilon) ||
      r.epsilon <= 0 || !std::isfinite(r.delta) || r.delta <= 0)
    throw std::invalid_argument(
        "Recovery parameters must be positive and finite");

  const std::vector<std::filesystem::path> paths{
      options.input, options.report, options.output, options.output_report};
  std::vector<std::filesystem::path> resolved;
  for (const auto &path : paths) {
    if (path.empty())
      throw std::invalid_argument("All input and output paths are required");
    const auto canonical =
        std::filesystem::weakly_canonical(std::filesystem::absolute(path));
    for (std::size_t i = 0; i < resolved.size(); ++i) {
      if (canonical == resolved[i] ||
          (std::filesystem::exists(path) && std::filesystem::exists(paths[i]) &&
           std::filesystem::equivalent(path, paths[i])))
        throw std::invalid_argument(
            "Inputs and outputs must be distinct");
    }
    resolved.push_back(canonical);
  }
}

std::vector<Window> select_windows(const RecoveryInput &input,
                                   std::size_t context) {
  const auto total = input.samples.size();
  std::vector<Window> windows;
  for (const auto &gap : input.missing_ranges) {
    const auto end = gap.start + gap.length;
    const Window window{gap.start - std::min(gap.start, context),
                        end + std::min(total - end, context)};
    if (!windows.empty() && window.start <= windows.back().end)
      windows.back().end = std::max(windows.back().end, window.end);
    else
      windows.push_back(window);
  }
  return windows;
}

json::array remaining_ranges(std::span<const std::uint8_t> available) {
  json::array ranges;
  for (std::size_t i = 0; i < available.size();) {
    if (available[i]) {
      ++i;
      continue;
    }
    const auto start = i;
    while (i < available.size() && !available[i])
      ++i;
    ranges.push_back(json::object{{"start", start}, {"length", i - start}});
  }
  return ranges;
}

// Keep the exclusively created descriptor open throughout writing. Reopening
// its pathname would introduce a symlink/replacement race.
class TemporaryOutput : public std::streambuf {
public:
  explicit TemporaryOutput(const std::filesystem::path &destination) {
    if (destination.has_parent_path())
      std::filesystem::create_directories(destination.parent_path());
    auto pattern = destination.string() + ".tmp.XXXXXX";
    descriptor_ = ::mkstemp(pattern.data());
    if (descriptor_ == -1)
      throw std::system_error(errno, std::generic_category(),
                              "Cannot create temporary output");
    try {
      path_ = pattern;
    } catch (...) {
      ::close(descriptor_);
      ::unlink(pattern.c_str());
      throw;
    }
  }

  TemporaryOutput(const TemporaryOutput &) = delete;
  TemporaryOutput &operator=(const TemporaryOutput &) = delete;

  ~TemporaryOutput() override {
    if (descriptor_ != -1)
      ::close(descriptor_);
    if (!path_.empty()) {
      std::error_code ignored;
      std::filesystem::remove(path_, ignored);
    }
  }

  void finish() {
    const auto descriptor = std::exchange(descriptor_, -1);
    if (::close(descriptor) == -1)
      throw std::system_error(errno, std::generic_category(),
                              "Cannot close temporary output");
  }

  void commit(const std::filesystem::path &destination) {
    std::filesystem::rename(path_, destination);
    path_.clear();
  }

protected:
  std::streamsize xsputn(const char *data, std::streamsize count) override {
    std::streamsize written = 0;
    while (written < count) {
      const auto result = ::write(descriptor_, data + written,
                                  static_cast<std::size_t>(count - written));
      if (result < 0 && errno == EINTR)
        continue;
      if (result <= 0)
        break;
      written += result;
    }
    return written;
  }

  int_type overflow(int_type value) override {
    if (traits_type::eq_int_type(value, traits_type::eof()))
      return traits_type::not_eof(value);
    const auto byte = traits_type::to_char_type(value);
    return xsputn(&byte, 1) == 1 ? value : traits_type::eof();
  }

private:
  int descriptor_ = -1;
  std::filesystem::path path_;
};

void write_outputs(const RecoveryFileOptions &options,
                   const audio::Pcm16Audio &audio, const json::object &report) {
  TemporaryOutput wav_temp(options.output);
  TemporaryOutput report_temp(options.output_report);
  std::ostream wav_out(&wav_temp);
  audio::write_wav(wav_out, audio);
  std::ostream report_out(&report_temp);
  report_out << json::serialize(report) << '\n';
  if (!report_out)
    throw std::runtime_error("Cannot write recovery report");
  wav_temp.finish();
  report_temp.finish();
  wav_temp.commit(options.output);
  report_temp.commit(options.output_report);
}

} // namespace

RecoverySummary recover_file(const RecoveryFileOptions &options,
                             const HankelRankStep &rank_step) {
  check_options(options);
  auto input = load_recovery_input(options.input, options.report);
  if (options.method == RecoveryMethod::svd && !rank_step &&
      !input.missing_ranges.empty())
    throw std::invalid_argument(
        "SVD implementation is not enabled; build with "
        "ECHORESTORE_ENABLE_HANKEL_SVD=ON or use --method linear");

  auto available = input.known;
  RecoverySummary summary;
  for (std::size_t i = 0; i < available.size(); ++i)
    if (!available[i]) {
      ++summary.missing_samples;
      input.damaged_pcm.samples[i] = 0;
    }

  json::array windows_report;
  for (const auto &window : select_windows(input, options.context_samples)) {
    const auto length = window.end - window.start;
    const auto values =
        std::span<const double>{input.samples}.subspan(window.start, length);
    const auto known = std::span<const std::uint8_t>{input.known}.subspan(
        window.start, length);
    const auto missing =
        static_cast<std::size_t>(std::count(known.begin(), known.end(), 0));
    json::object record{{"start", window.start},
                        {"length", length},
                        {"missing_samples", missing},
                        {"applied", false},
                        {"iterations", 0},
                        {"relative_change", nullptr},
                        {"clipped_samples", 0},
                        {"diagnostic", ""}};
    if (length > options.max_window_samples) {
      record["status"] = "window_too_large";
      record["diagnostic"] = "Merged window exceeds max_window_samples";
      windows_report.push_back(std::move(record));
      continue;
    }

    auto recovery = options.recovery;
    HankelRankStep operation = rank_step;
    if (options.method == RecoveryMethod::linear) {
      // The kernel creates the linear initial approximation; identity accepts
      // it unchanged. No SVD calculation is implied by this baseline method.
      recovery.rank = 1;
      recovery.hankel_rows = 0;
      recovery.max_iterations = 1;
      operation = [](std::span<const double> x, std::size_t, std::size_t) {
        return std::vector<double>{x.begin(), x.end()};
      };
    }

    const auto result = recover_window({values, known}, recovery, operation);
    const bool applied = result.status == RecoveryStatus::converged ||
                         result.status == RecoveryStatus::iteration_limit;
    record["status"] = status_name(result.status);
    record["applied"] = applied;
    record["iterations"] = result.iterations;
    record["diagnostic"] = result.diagnostic;
    if (result.relative_change)
      record["relative_change"] = *result.relative_change;
    std::size_t clipped = 0;
    if (applied) {
      for (std::size_t i = 0; i < length; ++i) {
        if (known[i])
          continue;
        const auto value = result.samples[i];
        // Bound before scaling/rounding, including huge finite approximations.
        const auto bounded = std::clamp(value, -1.0, 32767.0 / 32768.0);
        if (bounded != value)
          ++clipped;
        input.damaged_pcm.samples[window.start + i] =
            static_cast<std::int16_t>(std::round(bounded * 32768.0));
        available[window.start + i] = 1;
        ++summary.recovered_samples;
      }
    }
    summary.clipped_samples += clipped;
    record["clipped_samples"] = clipped;
    windows_report.push_back(std::move(record));
  }

  json::object parameters{{"context_samples", options.context_samples},
                          {"max_window_samples", options.max_window_samples}};
  if (options.method == RecoveryMethod::svd) {
    parameters["rank"] = options.recovery.rank;
    parameters["hankel_rows"] = options.recovery.hankel_rows;
    parameters["max_iterations"] = options.recovery.max_iterations;
    parameters["epsilon"] = options.recovery.epsilon;
    parameters["delta"] = options.recovery.delta;
  }
  json::object report{
      {"version", 1},
      {"session_id", input.session_id},
      {"sample_rate", input.damaged_pcm.sample_rate},
      {"channels", input.damaged_pcm.channels},
      {"format", "PCM_S16LE"},
      {"total_samples", input.samples.size()},
      {"method", options.method == RecoveryMethod::linear ? "linear" : "svd"},
      {"parameters", std::move(parameters)},
      {"missing_samples", summary.missing_samples},
      {"recovered_samples", summary.recovered_samples},
      {"unrecovered_samples",
       summary.missing_samples - summary.recovered_samples},
      {"clipped_samples", summary.clipped_samples},
      {"remaining_missing_ranges", remaining_ranges(available)},
      {"windows", std::move(windows_report)}};
  write_outputs(options, input.damaged_pcm, report);
  return summary;
}

} // namespace echorestore::numerical
