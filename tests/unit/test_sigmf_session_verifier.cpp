#include <gtest/gtest.h>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "herculoids/application/replay_session_service.hpp"
#include "herculoids/application/verify_session_service.hpp"
#include "herculoids/infrastructure/file_iq_sample_source.hpp"
#include "herculoids/infrastructure/sigmf_session_repository.hpp"
#include "herculoids/infrastructure/sigmf_session_verifier.hpp"
#include "herculoids/infrastructure/system_clock.hpp"

namespace {

class TempDirGuard {
 public:
  explicit TempDirGuard(const std::string& name)
      : path_(std::filesystem::temp_directory_path() / ("herculoids_verify_" + name)) {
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

std::filesystem::path create_valid_session(const std::filesystem::path& out_root,
                                           const std::string& session_id,
                                           std::optional<std::uint64_t> segment_samples = std::nullopt) {
  const auto fixture =
      std::filesystem::path(HERCULOIDS_FIXTURES_DIR) / "tone_pos2000hz_8ksps_cu8.iq";
  herculoids::infrastructure::FileIqSampleSource src(fixture);
  herculoids::infrastructure::SigMfSessionRepository repo;
  herculoids::infrastructure::DefaultSessionIdGenerator id_gen;
  herculoids::application::ReplaySessionService service(src, repo, id_gen);

  herculoids::domain::ReplayRequest req;
  req.output_root = out_root;
  req.session_id = session_id;
  req.sample_rate_hz = 8000.0;
  req.chunk_samples = 3;
  req.segment_samples = segment_samples;
  return service.execute(req).session_dir;
}

TEST(SigMfSessionVerifierTest, ValidatesIntactSingleAndMultiSegmentSessions) {
  TempDirGuard tmp("valid_both");
  const auto single_dir = create_valid_session(tmp.path(), "single-ok", std::nullopt);
  const auto multi_dir = create_valid_session(tmp.path(), "multi-ok", 3U);

  herculoids::infrastructure::SigMfSessionVerifier verifier;
  herculoids::application::VerifySessionService service(verifier);

  const auto r1 = service.execute(single_dir);
  EXPECT_TRUE(r1.valid);
  EXPECT_EQ(r1.contract_version, "capture/1");
  EXPECT_EQ(r1.segment_count, 1U);
  EXPECT_EQ(r1.total_samples, 8U);
  EXPECT_EQ(r1.total_bytes, 16U);

  const auto r2 = service.execute(multi_dir);
  EXPECT_TRUE(r2.valid);
  EXPECT_EQ(r2.contract_version, "capture/1");
  EXPECT_EQ(r2.segment_count, 3U);
  EXPECT_EQ(r2.total_samples, 8U);
  EXPECT_EQ(r2.total_bytes, 16U);
}

TEST(SigMfSessionVerifierTest, DetectsSingleBitCorruptionInDataFile) {
  TempDirGuard tmp("corrupt_data");
  const auto session_dir = create_valid_session(tmp.path(), "corrupt-data");

  // Flip 1 bit in recording.sigmf-data
  const auto data_path = session_dir / "recording.sigmf-data";
  std::fstream f(data_path, std::ios::binary | std::ios::in | std::ios::out);
  ASSERT_TRUE(f.is_open());
  char first = 0;
  f.read(&first, 1);
  first ^= 0x01;
  f.seekp(0);
  f.write(&first, 1);
  f.close();

  herculoids::infrastructure::SigMfSessionVerifier verifier;
  const auto report = verifier.verify(session_dir);
  EXPECT_FALSE(report.valid);
  EXPECT_FALSE(report.errors.empty());
}

TEST(SigMfSessionVerifierTest, DetectsSigMfAndCapture1ReconciliationMismatch) {
  TempDirGuard tmp("meta_mismatch");
  const auto session_dir = create_valid_session(tmp.path(), "meta-mismatch");

  // Tamper core:sample_rate in recording.sigmf-meta so it disagrees with manifest.json
  const auto meta_path = session_dir / "recording.sigmf-meta";
  nlohmann::json meta;
  {
    std::ifstream in(meta_path);
    meta = nlohmann::json::parse(in);
  }
  meta["global"]["core:sample_rate"] = 16000.0;
  {
    std::ofstream out(meta_path, std::ios::trunc);
    out << meta.dump(2);
  }

  herculoids::infrastructure::SigMfSessionVerifier verifier;
  const auto report = verifier.verify(session_dir);
  EXPECT_FALSE(report.valid);
  EXPECT_FALSE(report.errors.empty());
}

TEST(SigMfSessionVerifierTest, RejectsUnsafePathTraversalInManifest) {
  TempDirGuard tmp("manifest_traversal");
  const auto session_dir = create_valid_session(tmp.path(), "traversal-test");

  const auto manifest_path = session_dir / "manifest.json";
  nlohmann::json manifest;
  {
    std::ifstream in(manifest_path);
    manifest = nlohmann::json::parse(in);
  }
  manifest["segments"][0]["data"] = "../outside.sigmf-data";
  {
    std::ofstream out(manifest_path, std::ios::trunc);
    out << manifest.dump(2);
  }

  herculoids::infrastructure::SigMfSessionVerifier verifier;
  const auto report = verifier.verify(session_dir);
  EXPECT_FALSE(report.valid);
  EXPECT_FALSE(report.errors.empty());
}

TEST(SigMfSessionVerifierTest, RejectsSymlinkReplacementInSessionDir) {
  TempDirGuard tmp("symlink_attack");
  const auto session_dir = create_valid_session(tmp.path(), "symlink-test");
  const auto external_copy = tmp.path() / "external.sigmf-data";
  const auto data_path = session_dir / "recording.sigmf-data";

  std::filesystem::rename(data_path, external_copy);
  std::filesystem::create_symlink(external_copy, data_path);

  herculoids::infrastructure::SigMfSessionVerifier verifier;
  const auto report = verifier.verify(session_dir);
  EXPECT_FALSE(report.valid);
  EXPECT_FALSE(report.errors.empty());
}

TEST(SigMfSessionVerifierTest, DetectsTamperedCollectionHash) {
  TempDirGuard tmp("collection_tamper");
  const auto session_dir = create_valid_session(tmp.path(), "coll-tamper", 4U);

  const auto coll_path = session_dir / "recording.sigmf-collection";
  nlohmann::json coll;
  {
    std::ifstream in(coll_path);
    coll = nlohmann::json::parse(in);
  }
  coll["collection"]["core:streams"][0]["hash"] = std::string(128, '0');
  {
    std::ofstream out(coll_path, std::ios::trunc);
    out << coll.dump(2);
  }

  herculoids::infrastructure::SigMfSessionVerifier verifier;
  const auto report = verifier.verify(session_dir);
  EXPECT_FALSE(report.valid);
  EXPECT_FALSE(report.errors.empty());
}

}  // namespace
