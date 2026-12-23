#include "herculoids/infrastructure/sigmf_session_verifier.hpp"

#include <cmath>
#include <cstdint>
#include <fstream>
#include <string>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "herculoids/domain/path_security.hpp"
#include "herculoids/domain/sample_format.hpp"
#include "herculoids/domain/session_metadata.hpp"
#include "herculoids/infrastructure/sha_hasher.hpp"

namespace herculoids::infrastructure {

namespace {

bool is_regular_non_symlink(const std::filesystem::path& path, std::string& reason) {
  std::error_code ec;
  const auto st = std::filesystem::symlink_status(path, ec);
  if (ec || !std::filesystem::exists(st)) {
    reason = "File does not exist: " + path.filename().string();
    return false;
  }
  if (std::filesystem::is_symlink(st)) {
    reason = "Symlink rejected for security: " + path.filename().string();
    return false;
  }
  if (!std::filesystem::is_regular_file(st)) {
    reason = "Path is not a regular file: " + path.filename().string();
    return false;
  }
  return true;
}

bool read_file_bytes_and_sha512(const std::filesystem::path& path,
                                std::string& content_out,
                                std::string& sha512_out,
                                std::string& error_out) {
  std::ifstream in(path, std::ios::binary);
  if (!in.is_open()) {
    error_out = "Failed to open file: " + path.filename().string();
    return false;
  }
  content_out.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
  if (in.bad()) {
    error_out = "I/O error while reading file: " + path.filename().string();
    return false;
  }
  Sha512Hasher hasher;
  hasher.update(std::span<const std::uint8_t>(
      reinterpret_cast<const std::uint8_t*>(content_out.data()), content_out.size()));
  sha512_out = hasher.finalize_hex();
  return true;
}

bool nearly_equal(double a, double b) noexcept {
  return std::fabs(a - b) <= 1e-9 * std::max(1.0, std::max(std::fabs(a), std::fabs(b)));
}

}  // namespace

domain::VerificationReport SigMfSessionVerifier::verify(
    const std::filesystem::path& session_dir) {
  domain::VerificationReport report;

  std::error_code ec;
  const auto dir_status = std::filesystem::symlink_status(session_dir, ec);
  if (ec || !std::filesystem::exists(dir_status)) {
    report.errors.push_back("Session directory does not exist: " + session_dir.string());
    return report;
  }
  if (std::filesystem::is_symlink(dir_status)) {
    report.errors.push_back("Session directory must not be a symlink: " + session_dir.string());
    return report;
  }
  if (!std::filesystem::is_directory(dir_status)) {
    report.errors.push_back("Session path is not a directory: " + session_dir.string());
    return report;
  }

  const auto manifest_path = session_dir / "manifest.json";
  std::string file_err;
  if (!is_regular_non_symlink(manifest_path, file_err)) {
    report.errors.push_back(file_err);
    return report;
  }

  std::string manifest_raw;
  std::string manifest_sha512;
  if (!read_file_bytes_and_sha512(manifest_path, manifest_raw, manifest_sha512, file_err)) {
    report.errors.push_back(file_err);
    return report;
  }

  nlohmann::json manifest;
  try {
    manifest = nlohmann::json::parse(manifest_raw);
  } catch (const std::exception& ex) {
    report.errors.push_back(std::string("Invalid JSON in manifest.json: ") + ex.what());
    return report;
  }

  if (!manifest.is_object()) {
    report.errors.push_back("manifest.json root must be a JSON object.");
    return report;
  }

  // Validate core capture/1 contract fields
  if (!manifest.contains("contract_version") || !manifest["contract_version"].is_string()) {
    report.errors.push_back("manifest.json missing string field 'contract_version'.");
  } else {
    report.contract_version = manifest["contract_version"].get<std::string>();
    if (report.contract_version != domain::kContractVersion) {
      report.errors.push_back("Unsupported contract_version: '" + report.contract_version +
                              "' (expected '" + domain::kContractVersion + "').");
    }
  }

  if (!manifest.contains("session_id") || !manifest["session_id"].is_string()) {
    report.errors.push_back("manifest.json missing string field 'session_id'.");
  } else {
    report.session_id = manifest["session_id"].get<std::string>();
    if (!domain::is_safe_session_id(report.session_id)) {
      report.errors.push_back("Unsafe session_id in manifest.json: '" + report.session_id + "'.");
    }
  }

  if (!manifest.contains("status") || !manifest["status"].is_string() ||
      manifest["status"].get<std::string>() != "completed") {
    report.errors.push_back("manifest.json status must be 'completed'.");
  }

  std::string datatype_str = "cu8";
  std::size_t sample_size = 2U;
  if (!manifest.contains("datatype") || !manifest["datatype"].is_string()) {
    report.errors.push_back("manifest.json missing string field 'datatype'.");
  } else {
    datatype_str = manifest["datatype"].get<std::string>();
    const auto parsed_fmt = domain::parse_sample_format(datatype_str);
    if (!parsed_fmt.has_value() || datatype_str != domain::sigmf_datatype(*parsed_fmt)) {
      report.errors.push_back("manifest.json unsupported datatype: '" + datatype_str +
                              "' (expected 'cu8' or 'cf32_le').");
    } else {
      sample_size = domain::bytes_per_sample(*parsed_fmt);
    }
  }

  double sample_rate_hz = 0.0;
  if (!manifest.contains("sample_rate_hz") || !manifest["sample_rate_hz"].is_number()) {
    report.errors.push_back("manifest.json missing numeric field 'sample_rate_hz'.");
  } else {
    sample_rate_hz = manifest["sample_rate_hz"].get<double>();
    if (!std::isfinite(sample_rate_hz) || sample_rate_hz <= 0.0) {
      report.errors.push_back("manifest.json sample_rate_hz must be finite and > 0.");
    }
  }

  if (!manifest.contains("iq_encoding") || !manifest["iq_encoding"].is_object()) {
    report.errors.push_back("manifest.json missing object field 'iq_encoding'.");
  } else {
    const auto& enc = manifest["iq_encoding"];
    if (datatype_str == "cu8") {
      if (!enc.contains("format") || enc["format"] != "cu8" ||
          !enc.contains("bytes_per_sample") || enc["bytes_per_sample"] != 2 ||
          !enc.contains("order") || enc["order"] != "interleaved_iq" ||
          !enc.contains("offset") || !enc["offset"].is_number() ||
          !nearly_equal(enc["offset"].get<double>(), 127.5) ||
          !enc.contains("scale") || !enc["scale"].is_number() ||
          !nearly_equal(enc["scale"].get<double>(), 127.5)) {
        report.errors.push_back("manifest.json iq_encoding does not match cu8 contract.");
      }
    } else if (datatype_str == "cf32_le") {
      if (!enc.contains("format") || enc["format"] != "cf32_le" ||
          !enc.contains("bytes_per_sample") || enc["bytes_per_sample"] != 8 ||
          !enc.contains("order") || enc["order"] != "interleaved_iq" ||
          !enc.contains("endianness") || enc["endianness"] != "little" ||
          !enc.contains("float_format") || enc["float_format"] != "ieee754_binary32") {
        report.errors.push_back("manifest.json iq_encoding does not match cf32_le contract.");
      }
    }
  }

  std::optional<std::string> expected_utc_start;
  if (manifest.contains("utc_start") && !manifest["utc_start"].is_null()) {
    if (!manifest["utc_start"].is_string()) {
      report.errors.push_back("manifest.json utc_start must be string or null.");
    } else {
      expected_utc_start = manifest["utc_start"].get<std::string>();
    }
  }

  std::optional<double> expected_center_freq;
  if (manifest.contains("center_frequency_hz") && !manifest["center_frequency_hz"].is_null()) {
    if (!manifest["center_frequency_hz"].is_number()) {
      report.errors.push_back("manifest.json center_frequency_hz must be number or null.");
    } else {
      expected_center_freq = manifest["center_frequency_hz"].get<double>();
    }
  }

  if (!manifest.contains("total_samples") || !manifest["total_samples"].is_number_unsigned() ||
      !manifest.contains("total_bytes") || !manifest["total_bytes"].is_number_unsigned()) {
    report.errors.push_back("manifest.json missing unsigned integer total_samples/total_bytes.");
    return report;
  }
  const auto manifest_total_samples = manifest["total_samples"].get<std::uint64_t>();
  const auto manifest_total_bytes = manifest["total_bytes"].get<std::uint64_t>();
  if (manifest_total_samples == 0U || manifest_total_bytes != manifest_total_samples * sample_size) {
    report.errors.push_back("manifest.json total_bytes/total_samples inconsistent for " +
                            datatype_str + ".");
  }

  if (!manifest.contains("integrity") || !manifest["integrity"].is_object() ||
      !manifest["integrity"].contains("recording_data_sha256") ||
      !manifest["integrity"]["recording_data_sha256"].is_string() ||
      !manifest["integrity"].contains("recording_data_sha512") ||
      !manifest["integrity"]["recording_data_sha512"].is_string()) {
    report.errors.push_back("manifest.json missing integrity SHA-256/SHA-512 digests.");
    return report;
  }
  const std::string expected_session_sha256 =
      manifest["integrity"]["recording_data_sha256"].get<std::string>();
  const std::string expected_session_sha512 =
      manifest["integrity"]["recording_data_sha512"].get<std::string>();

  if (!manifest.contains("segments") || !manifest["segments"].is_array() ||
      manifest["segments"].empty()) {
    report.errors.push_back("manifest.json missing non-empty 'segments' array.");
    return report;
  }

  const auto& segments = manifest["segments"];
  report.segment_count = static_cast<std::uint64_t>(segments.size());

  Sha256Hasher session_sha256;
  Sha512Hasher session_sha512;
  std::uint64_t cumulative_samples = 0;
  std::uint64_t cumulative_bytes = 0;
  std::vector<std::pair<std::string, std::string>> verified_streams;
  verified_streams.reserve(segments.size());

  constexpr std::size_t kBufferBytes = 8192U;
  std::vector<std::uint8_t> read_buf(kBufferBytes);

  for (std::size_t i = 0; i < segments.size(); ++i) {
    const auto& seg = segments[i];
    const std::string prefix = "Segment[" + std::to_string(i) + "]: ";

    if (!seg.is_object() || !seg.contains("index") || !seg["index"].is_number_unsigned() ||
        !seg.contains("name") || !seg["name"].is_string() || !seg.contains("data") ||
        !seg["data"].is_string() || !seg.contains("meta") || !seg["meta"].is_string() ||
        !seg.contains("session_sample_offset") ||
        !seg["session_sample_offset"].is_number_unsigned() || !seg.contains("sample_count") ||
        !seg["sample_count"].is_number_unsigned() || !seg.contains("byte_count") ||
        !seg["byte_count"].is_number_unsigned() || !seg.contains("sha256") ||
        !seg["sha256"].is_string() || !seg.contains("sha512") || !seg["sha512"].is_string()) {
      report.errors.push_back(prefix + "missing or invalid required segment fields.");
      continue;
    }

    const auto seg_index = seg["index"].get<std::uint64_t>();
    const auto seg_name = seg["name"].get<std::string>();
    const auto data_file = seg["data"].get<std::string>();
    const auto meta_file = seg["meta"].get<std::string>();
    const auto seg_offset = seg["session_sample_offset"].get<std::uint64_t>();
    const auto seg_samples = seg["sample_count"].get<std::uint64_t>();
    const auto seg_bytes = seg["byte_count"].get<std::uint64_t>();
    const auto seg_sha256 = seg["sha256"].get<std::string>();
    const auto seg_sha512 = seg["sha512"].get<std::string>();

    if (seg_index != static_cast<std::uint64_t>(i)) {
      report.errors.push_back(prefix + "unexpected index " + std::to_string(seg_index) + ".");
    }
    if (seg_offset != cumulative_samples) {
      report.errors.push_back(prefix + "session_sample_offset mismatch (expected " +
                              std::to_string(cumulative_samples) + ", got " +
                              std::to_string(seg_offset) + ").");
    }
    if (seg_samples == 0U || seg_bytes != seg_samples * sample_size) {
      report.errors.push_back(prefix + "byte_count/sample_count inconsistent for " + datatype_str +
                              ".");
    }

    if (!domain::is_safe_relative_filename(data_file)) {
      report.errors.push_back(prefix + "unsafe data filename rejected: '" + data_file + "'.");
      continue;
    }
    if (!domain::is_safe_relative_filename(meta_file)) {
      report.errors.push_back(prefix + "unsafe meta filename rejected: '" + meta_file + "'.");
      continue;
    }

    const auto data_path = session_dir / data_file;
    const auto meta_path = session_dir / meta_file;

    if (!is_regular_non_symlink(data_path, file_err)) {
      report.errors.push_back(prefix + file_err);
      continue;
    }
    if (!is_regular_non_symlink(meta_path, file_err)) {
      report.errors.push_back(prefix + file_err);
      continue;
    }

    // Stream segment data file in bounded chunks
    std::ifstream data_in(data_path, std::ios::binary);
    if (!data_in.is_open()) {
      report.errors.push_back(prefix + "failed to open data file: " + data_file);
      continue;
    }

    Sha256Hasher seg_hash256;
    Sha512Hasher seg_hash512;
    std::uint64_t actual_bytes = 0;

    while (data_in.good()) {
      data_in.read(reinterpret_cast<char*>(read_buf.data()),
                   static_cast<std::streamsize>(read_buf.size()));
      const std::streamsize n = data_in.gcount();
      if (n > 0) {
        const auto span = std::span<const std::uint8_t>(read_buf.data(),
                                                        static_cast<std::size_t>(n));
        seg_hash256.update(span);
        seg_hash512.update(span);
        session_sha256.update(span);
        session_sha512.update(span);
        actual_bytes += static_cast<std::uint64_t>(n);
      }
    }
    if (data_in.bad()) {
      report.errors.push_back(prefix + "I/O error while reading " + data_file);
      continue;
    }

    const std::string actual_sha256 = seg_hash256.finalize_hex();
    const std::string actual_sha512 = seg_hash512.finalize_hex();

    if (actual_bytes % sample_size != 0U) {
      report.errors.push_back(prefix + "truncated " + datatype_str +
                              " data file (unaligned byte count: " + std::to_string(actual_bytes) +
                              ").");
    }
    if (actual_bytes != seg_bytes) {
      report.errors.push_back(prefix + "byte count mismatch for " + data_file + " (expected " +
                              std::to_string(seg_bytes) + ", actual " +
                              std::to_string(actual_bytes) + ").");
    }
    if (actual_sha256 != seg_sha256) {
      report.errors.push_back(prefix + "SHA-256 mismatch for " + data_file + ".");
    }
    if (actual_sha512 != seg_sha512) {
      report.errors.push_back(prefix + "SHA-512 mismatch for " + data_file + ".");
    }

    cumulative_bytes += actual_bytes;
    cumulative_samples += actual_bytes / sample_size;

    // Parse and reconcile .sigmf-meta with capture/1 manifest
    std::string meta_raw;
    std::string meta_file_sha512;
    if (!read_file_bytes_and_sha512(meta_path, meta_raw, meta_file_sha512, file_err)) {
      report.errors.push_back(prefix + file_err);
      continue;
    }
    verified_streams.emplace_back(seg_name, meta_file_sha512);

    nlohmann::json sigmf_meta;
    try {
      sigmf_meta = nlohmann::json::parse(meta_raw);
    } catch (const std::exception& ex) {
      report.errors.push_back(prefix + "invalid JSON in " + meta_file + ": " + ex.what());
      continue;
    }

    if (!sigmf_meta.is_object() || !sigmf_meta.contains("global") ||
        !sigmf_meta["global"].is_object() || !sigmf_meta.contains("captures") ||
        !sigmf_meta["captures"].is_array() || sigmf_meta["captures"].empty() ||
        !sigmf_meta.contains("annotations") || !sigmf_meta["annotations"].is_array()) {
      report.errors.push_back(prefix + meta_file + " missing required SigMF top-level sections.");
      continue;
    }

    const auto& global = sigmf_meta["global"];
    if (!global.contains("core:datatype") || global["core:datatype"] != datatype_str) {
      report.errors.push_back(prefix + meta_file + " core:datatype does not match '" +
                              datatype_str + "'.");
    }
    if (!global.contains("core:version") || global["core:version"] != domain::kSigMfVersion) {
      report.errors.push_back(prefix + meta_file + " core:version does not match '1.2.0'.");
    }
    if (!global.contains("core:sample_rate") || !global["core:sample_rate"].is_number() ||
        !nearly_equal(global["core:sample_rate"].get<double>(), sample_rate_hz)) {
      report.errors.push_back(prefix + meta_file +
                              " core:sample_rate does not reconcile with manifest sample_rate_hz.");
    }
    if (!global.contains("core:sha512") || !global["core:sha512"].is_string() ||
        global["core:sha512"].get<std::string>() != actual_sha512) {
      report.errors.push_back(prefix + meta_file +
                              " core:sha512 does not match actual data file SHA-512.");
    }

    const auto& cap0 = sigmf_meta["captures"][0];
    if (!cap0.is_object() || !cap0.contains("core:sample_start") ||
        cap0["core:sample_start"] != 0) {
      report.errors.push_back(prefix + meta_file + " captures[0].core:sample_start must be 0.");
    }

    // Reconcile optional frequency
    if (expected_center_freq.has_value()) {
      if (!cap0.contains("core:frequency") || !cap0["core:frequency"].is_number() ||
          !nearly_equal(cap0["core:frequency"].get<double>(), *expected_center_freq)) {
        report.errors.push_back(
            prefix + meta_file +
            " core:frequency does not reconcile with manifest center_frequency_hz.");
      }
    } else if (cap0.contains("core:frequency")) {
      report.errors.push_back(
          prefix + meta_file +
          " core:frequency is present in SigMF but null in manifest (metadata mismatch).");
    }

    // Reconcile optional utc_start on segment 0
    if (i == 0U) {
      if (expected_utc_start.has_value()) {
        if (!cap0.contains("core:datetime") || !cap0["core:datetime"].is_string() ||
            cap0["core:datetime"].get<std::string>() != *expected_utc_start) {
          report.errors.push_back(prefix + meta_file +
                                  " core:datetime does not reconcile with manifest utc_start.");
        }
      } else if (cap0.contains("core:datetime")) {
        report.errors.push_back(
            prefix + meta_file +
            " core:datetime is present in SigMF but null in manifest (metadata mismatch).");
      }
    }
  }

  report.total_bytes = cumulative_bytes;
  report.total_samples = cumulative_samples;

  if (cumulative_bytes != manifest_total_bytes) {
    report.errors.push_back("Total bytes across segments (" + std::to_string(cumulative_bytes) +
                            ") does not match manifest total_bytes (" +
                            std::to_string(manifest_total_bytes) + ").");
  }
  if (cumulative_samples != manifest_total_samples) {
    report.errors.push_back("Total samples across segments (" +
                            std::to_string(cumulative_samples) +
                            ") does not match manifest total_samples (" +
                            std::to_string(manifest_total_samples) + ").");
  }

  const std::string actual_session_sha256 = session_sha256.finalize_hex();
  const std::string actual_session_sha512 = session_sha512.finalize_hex();
  if (actual_session_sha256 != expected_session_sha256) {
    report.errors.push_back("Session-wide SHA-256 does not match manifest.integrity.");
  }
  if (actual_session_sha512 != expected_session_sha512) {
    report.errors.push_back("Session-wide SHA-512 does not match manifest.integrity.");
  }

  // Reconcile optional SigMF collection file when present in manifest.files
  if (manifest.contains("files") && manifest["files"].is_object() &&
      manifest["files"].contains("collection") && manifest["files"]["collection"].is_string()) {
    const std::string coll_file = manifest["files"]["collection"].get<std::string>();
    if (!domain::is_safe_relative_filename(coll_file)) {
      report.errors.push_back("Unsafe collection filename rejected: '" + coll_file + "'.");
    } else {
      const auto coll_path = session_dir / coll_file;
      if (!is_regular_non_symlink(coll_path, file_err)) {
        report.errors.push_back("Collection file error: " + file_err);
      } else {
        std::string coll_raw;
        std::string coll_sha512;
        if (!read_file_bytes_and_sha512(coll_path, coll_raw, coll_sha512, file_err)) {
          report.errors.push_back(file_err);
        } else {
          try {
            const auto coll_json = nlohmann::json::parse(coll_raw);
            if (!coll_json.is_object() || !coll_json.contains("collection") ||
                !coll_json["collection"].is_object() ||
                !coll_json["collection"].contains("core:streams") ||
                !coll_json["collection"]["core:streams"].is_array()) {
              report.errors.push_back("Invalid SigMF collection structure in " + coll_file);
            } else {
              const auto& streams = coll_json["collection"]["core:streams"];
              if (streams.size() != verified_streams.size()) {
                report.errors.push_back("Collection core:streams count mismatch.");
              } else {
                for (std::size_t idx = 0; idx < streams.size(); ++idx) {
                  if (!streams[idx].is_object() ||
                      streams[idx].value("name", "") != verified_streams[idx].first ||
                      streams[idx].value("hash", "") != verified_streams[idx].second) {
                    report.errors.push_back("Collection stream[" + std::to_string(idx) +
                                            "] name/hash mismatch with .sigmf-meta.");
                  }
                }
              }
            }
          } catch (const std::exception& ex) {
            report.errors.push_back(std::string("Invalid JSON in collection file: ") + ex.what());
          }
        }
      }
    }
  }

  report.valid = report.errors.empty();
  return report;
}

}  // namespace herculoids::infrastructure
