#include "echorestore/numerical/input.hpp"

#include <boost/json.hpp>

#include <algorithm>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>

namespace echorestore::numerical {
namespace {

namespace json = boost::json;

const json::value &field(const json::object &object, const char *name) {
  const auto *value = object.if_contains(name);
  if (!value)
    throw std::runtime_error("Missing field: " + std::string(name));
  return *value;
}

std::uint64_t unsigned_field(const json::object &object, const char *name) {
  const auto &value = field(object, name);
  if (value.is_uint64())
    return value.as_uint64();
  if (value.is_int64() && value.as_int64() >= 0)
    return static_cast<std::uint64_t>(value.as_int64());
  throw std::runtime_error("Expected unsigned integer: " + std::string(name));
}

std::string_view string_field(const json::object &object, const char *name) {
  const auto &value = field(object, name);
  if (!value.is_string())
    throw std::runtime_error("Expected string: " + std::string(name));
  const auto &text = value.as_string();
  return {text.data(), text.size()};
}

json::value read_report(const std::filesystem::path &path) {
  std::ifstream in(path, std::ios::binary);
  if (!in)
    throw std::runtime_error("Cannot open report");

  // Stream parsing avoids keeping an additional copy of the JSON text.
  json::stream_parser parser;
  char buffer[4096];
  while (in.read(buffer, sizeof(buffer)) || in.gcount() != 0) {
    boost::system::error_code error;
    parser.write(buffer, static_cast<std::size_t>(in.gcount()), error);
    if (error)
      throw std::runtime_error("Invalid JSON: " + error.message());
  }
  if (in.bad() || (!in.eof() && in.fail()))
    throw std::runtime_error("Cannot read report");

  boost::system::error_code error;
  parser.finish(error);
  if (error)
    throw std::runtime_error("Invalid JSON: " + error.message());
  return parser.release();
}

void apply_report(RecoveryInput &input, const json::value &value) {
  if (!value.is_object())
    throw std::runtime_error("Report must be a JSON object");
  const auto &report = value.as_object();

  if (unsigned_field(report, "version") != 1)
    throw std::runtime_error("Unsupported report version");
  const auto session_id = unsigned_field(report, "session_id");
  if (session_id > std::numeric_limits<std::uint32_t>::max())
    throw std::runtime_error("Session ID exceeds uint32 range");
  input.session_id = static_cast<std::uint32_t>(session_id);

  if (unsigned_field(report, "sample_rate") != input.damaged_pcm.sample_rate ||
      unsigned_field(report, "channels") != input.damaged_pcm.channels ||
      string_field(report, "format") != "PCM_S16LE")
    throw std::runtime_error(
        "Report audio format does not match supported WAV");

  const auto total = unsigned_field(report, "total_samples");
  if (total != input.damaged_pcm.samples.size())
    throw std::runtime_error("Report total_samples does not match WAV length");
  if (unsigned_field(report, "frame_samples") != 320)
    throw std::runtime_error("Unsupported frame_samples (expected 320)");

  const auto expected = unsigned_field(report, "expected_packet_count");
  const auto received = unsigned_field(report, "received_packet_count");
  const auto missing = unsigned_field(report, "missing_packet_count");
  if (expected != (total + 319) / 320 || received > expected ||
      missing != expected - received)
    throw std::runtime_error("Inconsistent packet counts");

  const auto duplicates = unsigned_field(report, "duplicate_count");
  if (unsigned_field(report, "conflicting_duplicate_count") > duplicates ||
      unsigned_field(report, "out_of_order_count") > received)
    throw std::runtime_error("Inconsistent duplicate/order counts");
  (void)unsigned_field(report, "malformed_count");
  const auto reason = string_field(report, "termination_reason");
  if ((reason != "all_received" && reason != "timeout") ||
      (reason == "all_received") != (missing == 0))
    throw std::runtime_error("Inconsistent termination_reason");

  const auto &ranges = field(report, "missing_ranges");
  if (!ranges.is_array())
    throw std::runtime_error("missing_ranges must be an array");

  std::uint64_t previous_end = 0;
  std::uint64_t missing_frames = 0;
  for (const auto &entry : ranges.as_array()) {
    if (!entry.is_object())
      throw std::runtime_error("Missing range must be an object");
    const auto start = unsigned_field(entry.as_object(), "start");
    const auto length = unsigned_field(entry.as_object(), "length");
    if (start > total || length == 0 || length > total - start)
      throw std::runtime_error("Missing range is outside WAV boundaries");
    if (start < previous_end)
      throw std::runtime_error("Missing ranges must be sorted and disjoint");
    const auto end = start + length; // Validated before addition.
    if (start % 320 != 0 || (end != total && end % 320 != 0))
      throw std::runtime_error(
          "Missing range is not aligned to receiver frames");
    missing_frames += (length + 319) / 320;
    input.missing_ranges.push_back(
        {static_cast<std::size_t>(start), static_cast<std::size_t>(length)});
    previous_end = end;
  }
  if (missing_frames != missing)
    throw std::runtime_error(
        "Missing ranges disagree with missing_packet_count");
}

} // namespace

RecoveryInput load_recovery_input(const std::filesystem::path &wav_path,
                                  const std::filesystem::path &report_path) {
  RecoveryInput input;
  try {
    input.damaged_pcm = audio::read_wav(wav_path);
  } catch (const std::runtime_error &error) {
    throw std::runtime_error("WAV '" + wav_path.string() +
                             "': " + error.what());
  }

  try {
    const auto report = read_report(report_path);
    apply_report(input, report);
  } catch (const std::runtime_error &error) {
    throw std::runtime_error("Report '" + report_path.string() +
                             "': " + error.what());
  }

  input.known.assign(input.damaged_pcm.samples.size(), 1);
  for (const auto &range : input.missing_ranges)
    std::fill_n(input.known.begin() + range.start, range.length,
                std::uint8_t{0});

  input.samples.reserve(input.damaged_pcm.samples.size());
  for (const auto sample : input.damaged_pcm.samples)
    input.samples.push_back(static_cast<double>(sample) / 32768.0);

  return input;
}

} // namespace echorestore::numerical
