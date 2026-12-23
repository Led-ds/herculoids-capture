#include <gtest/gtest.h>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "herculoids/application/replay_session_service.hpp"
#include "herculoids/domain/capture_error.hpp"
#include "herculoids/infrastructure/file_iq_sample_source.hpp"
#include "herculoids/infrastructure/sigmf_session_repository.hpp"
#include "herculoids/infrastructure/sigmf_session_verifier.hpp"
#include "herculoids/infrastructure/system_clock.hpp"

namespace {

class TempDirGuard {
 public:
  explicit TempDirGuard(const std::string& name)
      : path_(std::filesystem::temp_directory_path() / ("herculoids_hc002_" + name)) {
    std::filesystem::remove_all(path_);
    std::filesystem::create_directories(path_);
  }
  ~TempDirGuard() {
    std::error_code ec;
    std::filesystem::remove_all(path_, ec);
  }
  const std::filesystem::path& path() const { return path_; }

 private:
  std::filesystem::path path_;
};

std::vector<std::uint8_t> read_all_bytes(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  EXPECT_TRUE(in.is_open());
  return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(in),
                                   std::istreambuf_iterator<char>());
}

TEST(AcceptanceHC002Test, MultiSegmentPersistenceReconcilesSigMfAndCapture1) {
  const auto fixture =
      std::filesystem::path(HERCULOIDS_FIXTURES_DIR) / "tone_pos2000hz_8ksps_cu8.iq";
  const std::vector<std::uint8_t> expected_bytes = {
      255, 128, 128, 255, 0, 128, 128, 0, 255, 128, 128, 255, 0, 128, 128, 0};

  TempDirGuard out_dir("multi_seg");

  herculoids::infrastructure::FileIqSampleSource src(fixture);
  herculoids::infrastructure::SigMfSessionRepository repo;
  herculoids::infrastructure::DefaultSessionIdGenerator id_gen;
  herculoids::application::ReplaySessionService service(src, repo, id_gen);

  herculoids::domain::ReplayRequest req;
  req.output_root = out_dir.path();
  req.session_id = "hc002-segmented";
  req.sample_rate_hz = 8000.0;
  req.chunk_samples = 5;     // Larger than segment size -> tests cross-boundary splitting
  req.segment_samples = 3U;  // 8 samples -> 3 + 3 + 2 samples

  const auto summary = service.execute(req);

  EXPECT_EQ(summary.metadata.contract_version, "capture/1");
  EXPECT_EQ(summary.total_samples, 8U);
  EXPECT_EQ(summary.total_bytes, 16U);
  ASSERT_EQ(summary.segments.size(), 3U);
  EXPECT_EQ(summary.segments[0].sample_count, 3U);
  EXPECT_EQ(summary.segments[0].session_sample_offset, 0U);
  EXPECT_EQ(summary.segments[1].sample_count, 3U);
  EXPECT_EQ(summary.segments[1].session_sample_offset, 3U);
  EXPECT_EQ(summary.segments[2].sample_count, 2U);
  EXPECT_EQ(summary.segments[2].session_sample_offset, 6U);

  // Concatenated segment bytes must equal the exact 16-byte fixture
  std::vector<std::uint8_t> reconstructed;
  for (const auto& seg : summary.segments) {
    const auto part = read_all_bytes(summary.session_dir / seg.data_file);
    reconstructed.insert(reconstructed.end(), part.begin(), part.end());
  }
  EXPECT_EQ(reconstructed, expected_bytes);

  // Whole-session hashes must match the exact 16-byte fixture hashes from HC-001
  EXPECT_EQ(summary.integrity.recording_data_sha256,
            "068560175e4c6cb71201c0c57a424c7350910b15fb01202474e17e60b4dc4a79");
  EXPECT_EQ(summary.integrity.recording_data_sha512,
            "64af77e5a6f071ecd6d48886046572f0156d36151bf167515a594c1729a2689e"
            "119baf763c7167502a0456e9f26955ae762ce20b8472bc3499f1eda0ab7c3c2a");

  // SigMF collection must exist and verifier must pass
  ASSERT_TRUE(std::filesystem::exists(summary.session_dir / "recording.sigmf-collection"));
  herculoids::infrastructure::SigMfSessionVerifier verifier;
  const auto report = verifier.verify(summary.session_dir);
  EXPECT_TRUE(report.valid);
  EXPECT_EQ(report.segment_count, 3U);
}

TEST(AcceptanceHC002Test, RefusesOverwriteAndPreservesExistingValidSession) {
  const auto fixture =
      std::filesystem::path(HERCULOIDS_FIXTURES_DIR) / "tone_pos2000hz_8ksps_cu8.iq";
  TempDirGuard out_dir("overwrite_guard");

  herculoids::infrastructure::SigMfSessionRepository repo;
  herculoids::infrastructure::DefaultSessionIdGenerator id_gen;

  {
    herculoids::infrastructure::FileIqSampleSource src(fixture);
    herculoids::application::ReplaySessionService service(src, repo, id_gen);
    herculoids::domain::ReplayRequest req;
    req.output_root = out_dir.path();
    req.session_id = "immutable-session";
    req.sample_rate_hz = 8000.0;
    (void)service.execute(req);
  }

  {
    herculoids::infrastructure::FileIqSampleSource src(fixture);
    herculoids::application::ReplaySessionService service(src, repo, id_gen);
    herculoids::domain::ReplayRequest req;
    req.output_root = out_dir.path();
    req.session_id = "immutable-session";
    req.sample_rate_hz = 16000.0;

    EXPECT_THROW(
        {
          try {
            (void)service.execute(req);
          } catch (const herculoids::domain::CaptureException& ex) {
            EXPECT_EQ(ex.code(), herculoids::domain::ErrorCode::SessionAlreadyExists);
            throw;
          }
        },
        herculoids::domain::CaptureException);
  }

  // Original session must still be completely intact and valid
  herculoids::infrastructure::SigMfSessionVerifier verifier;
  const auto report = verifier.verify(out_dir.path() / "immutable-session");
  EXPECT_TRUE(report.valid);
  EXPECT_EQ(report.total_samples, 8U);
}

}  // namespace
