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
#include "herculoids/infrastructure/system_clock.hpp"

namespace {

class TempDirGuard {
 public:
  explicit TempDirGuard(const std::string& name)
      : path_(std::filesystem::temp_directory_path() / ("herculoids_hc001_" + name)) {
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

TEST(AcceptanceHC001Test, ReplaysToneFixturePreservingExact16BytesAndContract) {
  const std::filesystem::path fixture_path =
      std::filesystem::path(HERCULOIDS_FIXTURES_DIR) / "tone_pos2000hz_8ksps_cu8.iq";
  ASSERT_TRUE(std::filesystem::exists(fixture_path));

  const std::vector<std::uint8_t> expected_bytes = {
      255, 128, 128, 255, 0, 128, 128, 0, 255, 128, 128, 255, 0, 128, 128, 0};

  TempDirGuard out_dir("acceptance_fixture");

  herculoids::infrastructure::FileIqSampleSource source(fixture_path);
  herculoids::infrastructure::SigMfSessionRepository repository;
  herculoids::infrastructure::DefaultSessionIdGenerator id_gen;
  herculoids::application::ReplaySessionService service(source, repository, id_gen);

  herculoids::domain::ReplayRequest req;
  req.output_root = out_dir.path();
  req.session_id = "hc001-acceptance";
  req.sample_rate_hz = 8000.0;
  req.chunk_samples = 3;  // Forces multiple blocks: 3 + 3 + 2 = 8 complex samples

  const auto summary = service.execute(req);

  EXPECT_EQ(summary.metadata.session_id, "hc001-acceptance");
  EXPECT_EQ(summary.total_samples, 8U);
  EXPECT_EQ(summary.total_bytes, 16U);
  EXPECT_EQ(summary.chunks_processed, 3U);
  EXPECT_EQ(summary.status, "completed");

  const auto session_dir = out_dir.path() / "hc001-acceptance";
  const auto data_file = session_dir / "recording.sigmf-data";
  const auto meta_file = session_dir / "recording.sigmf-meta";
  const auto manifest_file = session_dir / "manifest.json";

  ASSERT_TRUE(std::filesystem::exists(data_file));
  ASSERT_TRUE(std::filesystem::exists(meta_file));
  ASSERT_TRUE(std::filesystem::exists(manifest_file));

  // Verify exact 16-byte preservation
  const auto actual_bytes = read_all_bytes(data_file);
  EXPECT_EQ(actual_bytes, expected_bytes);

  // Verify SigMF metadata
  std::ifstream meta_in(meta_file);
  const auto sigmf_meta = nlohmann::json::parse(meta_in);
  EXPECT_EQ(sigmf_meta["global"]["core:datatype"], "cu8");
  EXPECT_DOUBLE_EQ(sigmf_meta["global"]["core:sample_rate"].get<double>(), 8000.0);
  EXPECT_EQ(sigmf_meta["global"]["core:version"], "1.2.0");
  EXPECT_EQ(sigmf_meta["global"]["core:sha512"].get<std::string>().size(), 128U);
  ASSERT_TRUE(sigmf_meta["captures"].is_array());
  ASSERT_EQ(sigmf_meta["captures"].size(), 1U);
  EXPECT_EQ(sigmf_meta["captures"][0]["core:sample_start"], 0);
  // Unknown hardware/observation metadata must not be invented
  EXPECT_FALSE(sigmf_meta["captures"][0].contains("core:datetime"));
  EXPECT_FALSE(sigmf_meta["captures"][0].contains("core:frequency"));
  EXPECT_TRUE(sigmf_meta["annotations"].is_array());

  // Verify capture/1 contract manifest (HC-001 regression + HC-002 contract)
  std::ifstream manifest_in(manifest_file);
  const auto manifest = nlohmann::json::parse(manifest_in);
  EXPECT_EQ(manifest["contract_version"], "capture/1");
  EXPECT_EQ(manifest["session_id"], "hc001-acceptance");
  EXPECT_EQ(manifest["source_kind"], "file_iq");
  EXPECT_TRUE(manifest["utc_start"].is_null());
  EXPECT_TRUE(manifest["center_frequency_hz"].is_null());
  EXPECT_TRUE(manifest["gain_db"].is_null());
  EXPECT_DOUBLE_EQ(manifest["sample_rate_hz"].get<double>(), 8000.0);
  EXPECT_TRUE(manifest["pointing"].is_null());
  EXPECT_EQ(manifest["datatype"], "cu8");
  EXPECT_DOUBLE_EQ(manifest["iq_encoding"]["offset"].get<double>(), 127.5);
  EXPECT_DOUBLE_EQ(manifest["iq_encoding"]["scale"].get<double>(), 127.5);
  EXPECT_EQ(manifest["total_samples"], 8U);
  EXPECT_EQ(manifest["total_bytes"], 16U);
  EXPECT_EQ(manifest["integrity"]["algorithm"], "sha256");
  EXPECT_EQ(manifest["integrity"]["recording_data_sha256"].get<std::string>().size(), 64U);
  EXPECT_EQ(manifest["integrity"]["recording_data_sha512"], sigmf_meta["global"]["core:sha512"]);
  EXPECT_EQ(manifest["status"], "completed");
}

TEST(AcceptanceHC001Test, TruncatedFilePublishesNothingAndLeavesNoStagingResidue) {
  TempDirGuard tmp("truncated_e2e");
  const auto bad_input = tmp.path() / "truncated.iq";
  {
    std::ofstream out(bad_input, std::ios::binary);
    const std::vector<std::uint8_t> odd_bytes = {255, 128, 128, 255, 0};
    out.write(reinterpret_cast<const char*>(odd_bytes.data()),
              static_cast<std::streamsize>(odd_bytes.size()));
  }

  const auto out_root = tmp.path() / "sessions";
  herculoids::infrastructure::FileIqSampleSource source(bad_input);
  herculoids::infrastructure::SigMfSessionRepository repository;
  herculoids::infrastructure::DefaultSessionIdGenerator id_gen;
  herculoids::application::ReplaySessionService service(source, repository, id_gen);

  herculoids::domain::ReplayRequest req;
  req.output_root = out_root;
  req.session_id = "should-not-exist";
  req.sample_rate_hz = 8000.0;
  req.chunk_samples = 2;

  EXPECT_THROW(
      {
        try {
          (void)service.execute(req);
        } catch (const herculoids::domain::CaptureException& ex) {
          EXPECT_EQ(ex.code(), herculoids::domain::ErrorCode::TruncatedSample);
          throw;
        }
      },
      herculoids::domain::CaptureException);

  EXPECT_FALSE(std::filesystem::exists(out_root / "should-not-exist"));
  std::size_t entries = 0;
  for (const auto& entry : std::filesystem::directory_iterator(out_root)) {
    (void)entry;
    ++entries;
  }
  EXPECT_EQ(entries, 0U);
}

}  // namespace
