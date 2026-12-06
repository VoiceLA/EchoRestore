#include "echorestore/numerical/pipeline.hpp"

#if ECHORESTORE_ENABLE_HANKEL_SVD
#include "echorestore/numerical/hankel.hpp"
#endif

#include <algorithm>
#include <array>
#include <charconv>
#include <iostream>
#include <map>
#include <stdexcept>
#include <string>
#include <string_view>

namespace {

constexpr std::string_view help =
    "Usage: echorestore_recover --input damaged.wav --report report.json\n"
    "  --output restored.wav --output-report recovery.json\n"
    "  [--method svd|linear] [--context-samples 640] [--max-window-samples "
    "2048]\n"
    "  SVD options: [--rank 8] [--hankel-rows 0] [--max-iterations 100]\n"
    "               [--epsilon 1e-6] [--delta 1e-12]\n"
    "Default method: svd. SVD requires ECHORESTORE_ENABLE_HANKEL_SVD=ON.\n"
    "Outputs are overwritten. Inspect recovery.json for unrecovered windows.\n";

class Arguments {
public:
  Arguments(int argc, char **argv) {
    constexpr std::array<std::string_view, 12> allowed{
        "--input", "--report", "--output", "--output-report", "--method",
        "--context-samples", "--max-window-samples", "--rank", "--hankel-rows",
        "--max-iterations", "--epsilon", "--delta"};
    for (int i = 1; i < argc; ++i) {
      const std::string key = argv[i];
      if (std::find(allowed.begin(), allowed.end(), key) == allowed.end() ||
          values_.contains(key))
        throw std::invalid_argument("Unknown or repeated option: " + key);
      if (++i == argc || std::string_view{argv[i]}.starts_with("--"))
        throw std::invalid_argument("Missing value for " + key);
      values_[key] = argv[i];
    }
  }

  std::string get(const std::string &key,
                  const std::string &fallback = "") const {
    const auto it = values_.find(key);
    return it == values_.end() ? fallback : it->second;
  }

  std::string require(const std::string &key) const {
    const auto value = get(key);
    if (value.empty())
      throw std::invalid_argument("Required: " + key);
    return value;
  }

  template <class Number>
  Number number(const std::string &key, Number fallback) const {
    if (!values_.contains(key))
      return fallback;
    const auto text = get(key);
    Number value{};
    const auto [end, error] =
        std::from_chars(text.data(), text.data() + text.size(), value);
    if (error != std::errc{} || end != text.data() + text.size() ||
        text.empty())
      throw std::invalid_argument("Invalid number for " + key);
    return value;
  }

  void check_linear_options() const {
    for (const auto *key : {"--rank", "--hankel-rows", "--max-iterations",
                            "--epsilon", "--delta"})
      if (values_.contains(key))
        throw std::invalid_argument(std::string(key) +
                                    " applies only to --method svd");
  }

private:
  std::map<std::string, std::string> values_;
};

} // namespace

int main(int argc, char **argv) {
  if (argc == 2 && std::string_view{argv[1]} == "--help") {
    std::cout << help;
    return 0;
  }
  try {
    const Arguments args(argc, argv);
    echorestore::numerical::RecoveryFileOptions options;
    options.input = args.require("--input");
    options.report = args.require("--report");
    options.output = args.require("--output");
    options.output_report = args.require("--output-report");
    const auto method = args.get("--method", "svd");
    if (method == "linear") {
      options.method = echorestore::numerical::RecoveryMethod::linear;
      args.check_linear_options();
    } else if (method != "svd") {
      throw std::invalid_argument("Method must be svd or linear");
    }
    options.context_samples =
        args.number("--context-samples", options.context_samples);
    options.max_window_samples =
        args.number("--max-window-samples", options.max_window_samples);
    options.recovery.rank = args.number("--rank", options.recovery.rank);
    options.recovery.hankel_rows =
        args.number("--hankel-rows", options.recovery.hankel_rows);
    options.recovery.max_iterations =
        args.number("--max-iterations", options.recovery.max_iterations);
    options.recovery.epsilon =
        args.number("--epsilon", options.recovery.epsilon);
    options.recovery.delta = args.number("--delta", options.recovery.delta);
    echorestore::numerical::HankelRankStep step;
#if ECHORESTORE_ENABLE_HANKEL_SVD
    step = echorestore::numerical::hankel_rank_step;
#endif
    const auto result = echorestore::numerical::recover_file(options, step);
    std::cout << "Method: " << method << "; filled " << result.recovered_samples
              << '/' << result.missing_samples << " missing samples; clipped "
              << result.clipped_samples << '\n';
    return 0;
  } catch (const std::exception &error) {
    std::cerr << error.what() << '\n' << help;
    return 1;
  }
}
