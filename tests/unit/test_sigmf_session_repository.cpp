#include <gtest/gtest.h>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "herculoids/domain/capture_error.hpp"
#include "herculoids/infrastructure/sigmf_session_repository.hpp"

namespace {

class TempDirGuard {
 public:
  explicit TempDirGuard(const std::string& name)
      : path_(std::filesystem::temp_directory_path() / ("herculoids_repo_test_" + name)) {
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

TEST(SigMfSessionRepositoryTest, DoesNotPublishIncompleteSessionOnAbort) {
  TempDirGuard tmp("abort_cleanup");
  herculoids::infrastructure::SigMfSessionRepository repo;

  {
    auto writer = repo.begin_session(tmp.path(), "aborted-session");
    const std::vector<std::uint8_t> bytes = {255, 128, 128, 255};
    writer->append_bytes(bytes);
    writer->abort();
  }

  // Final session directory must not exist
  EXPECT_FALSE(std::filesystem::exists(tmp.path() / "aborted-session"));

  // No staging directory should remain
  std::size_t entry_count = 0;
  for (const auto& entry : std::filesystem::directory_iterator(tmp.path())) {
    (void)entry;
    ++entry_count;
  }
  EXPECT_EQ(entry_count, 0U);
}

TEST(SigMfSessionRepositoryTest, FailsWhenOutputRootIsAFile) {
  TempDirGuard tmp("output_is_file");
  const auto blocking_file = tmp.path() / "not_a_dir";
  {
    std::ofstream out(blocking_file);
    out << "blocking";
  }

  herculoids::infrastructure::SigMfSessionRepository repo;
  EXPECT_THROW(
      {
        try {
          (void)repo.begin_session(blocking_file, "sess-1");
        } catch (const herculoids::domain::CaptureException& ex) {
          EXPECT_EQ(ex.code(), herculoids::domain::ErrorCode::OutputError);
          throw;
        }
      },
      herculoids::domain::CaptureException);
}

TEST(SigMfSessionRepositoryTest, FailsWhenSessionAlreadyExists) {
  TempDirGuard tmp("collision");
  std::filesystem::create_directory(tmp.path() / "existing-session");

  herculoids::infrastructure::SigMfSessionRepository repo;
  EXPECT_THROW(
      {
        try {
          (void)repo.begin_session(tmp.path(), "existing-session");
        } catch (const herculoids::domain::CaptureException& ex) {
          EXPECT_EQ(ex.code(), herculoids::domain::ErrorCode::SessionAlreadyExists);
          throw;
        }
      },
      herculoids::domain::CaptureException);
}

TEST(SigMfSessionRepositoryTest, PublishesOptionalMetadataOnlyWhenProvided) {
  TempDirGuard tmp("optional_meta");
  herculoids::infrastructure::SigMfSessionRepository repo;

  auto writer = repo.begin_session(tmp.path(), "with-optional");
  const std::vector<std::uint8_t> bytes = {255, 128, 128, 255};
  writer->append_bytes(bytes);

  herculoids::domain::SessionMetadata meta;
  meta.session_id = "with-optional";
  meta.sample_rate_hz = 2400000.0;
  meta.utc_start = "2026-12-22T21:00:00Z";
  meta.center_frequency_hz = 1420405751.0;
  meta.gain_db = 40.2;
  meta.description = "Synthetic HI line test";

  const auto summary = writer->commit(meta, 1);
  EXPECT_EQ(summary.status, "completed");

  std::ifstream meta_in(summary.session_dir / "recording.sigmf-meta");
  const auto sigmf_meta = nlohmann::json::parse(meta_in);
  EXPECT_EQ(sigmf_meta["global"]["core:datatype"], "cu8");
  EXPECT_DOUBLE_EQ(sigmf_meta["global"]["core:sample_rate"].get<double>(), 2400000.0);
  EXPECT_EQ(sigmf_meta["global"]["core:description"], "Synthetic HI line test");
  EXPECT_EQ(sigmf_meta["captures"][0]["core:datetime"], "2026-12-22T21:00:00Z");
  EXPECT_DOUBLE_EQ(sigmf_meta["captures"][0]["core:frequency"].get<double>(), 1420405751.0);

  std::ifstream manifest_in(summary.session_dir / "manifest.json");
  const auto manifest = nlohmann::json::parse(manifest_in);
  EXPECT_EQ(manifest["utc_start"], "2026-12-22T21:00:00Z");
  EXPECT_DOUBLE_EQ(manifest["center_frequency_hz"].get<double>(), 1420405751.0);
  EXPECT_DOUBLE_EQ(manifest["gain_db"].get<double>(), 40.2);
  EXPECT_TRUE(manifest["pointing"].is_null());
}

}  // namespace
