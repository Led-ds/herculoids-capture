#include <gtest/gtest.h>

#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include "herculoids/application/replay_session_service.hpp"
#include "herculoids/domain/capture_error.hpp"
#include "herculoids/domain/ports.hpp"

namespace {

class FakeSampleSource final : public herculoids::domain::ISampleSource {
 public:
  explicit FakeSampleSource(std::vector<std::uint8_t> data, bool throw_midway = false)
      : data_(std::move(data)), throw_midway_(throw_midway) {}

  herculoids::domain::SampleFormat format() const noexcept override {
    return herculoids::domain::SampleFormat::Cu8;
  }

  std::string source_kind() const override { return "file_iq"; }

  herculoids::domain::SampleChunk read_chunk(std::span<std::uint8_t> buffer,
                                             std::size_t max_samples) override {
    if (throw_midway_ && offset_ > 0U) {
      throw herculoids::domain::CaptureException(herculoids::domain::ErrorCode::TruncatedSample,
                                                 "Simulated truncated sample midway");
    }
    const std::size_t max_bytes = max_samples * 2U;
    const std::size_t remaining = data_.size() - offset_;
    const std::size_t to_copy = std::min(max_bytes, remaining);
    for (std::size_t i = 0; i < to_copy; ++i) {
      buffer[i] = data_[offset_ + i];
    }
    offset_ += to_copy;
    const bool eof = (offset_ >= data_.size());
    return {to_copy / 2U, to_copy, eof};
  }

 private:
  std::vector<std::uint8_t> data_;
  std::size_t offset_ = 0;
  bool throw_midway_ = false;
};

struct FakeRepoState {
  std::vector<std::uint8_t> written;
  bool committed = false;
  bool aborted = false;
  std::string session_id;
};

class FakeSessionWriter final : public herculoids::domain::ISessionWriter {
 public:
  explicit FakeSessionWriter(FakeRepoState& state) : state_(state) {}

  void append_bytes(std::span<const std::uint8_t> bytes) override {
    state_.written.insert(state_.written.end(), bytes.begin(), bytes.end());
  }

  herculoids::domain::SessionSummary commit(const herculoids::domain::SessionMetadata& metadata,
                                            std::uint64_t chunks_processed,
                                            const herculoids::domain::CancellationToken*) override {
    state_.committed = true;
    herculoids::domain::SessionSummary summary;
    summary.metadata = metadata;
    summary.total_bytes = state_.written.size();
    summary.total_samples = state_.written.size() / 2U;
    summary.chunks_processed = chunks_processed;
    summary.status = "completed";
    summary.session_dir = "/fake/" + metadata.session_id;
    return summary;
  }

  void abort() noexcept override { state_.aborted = true; }

 private:
  FakeRepoState& state_;
};

class FakeSessionRepository final : public herculoids::domain::ISessionRepository {
 public:
  explicit FakeSessionRepository(FakeRepoState& state) : state_(state) {}

  std::unique_ptr<herculoids::domain::ISessionWriter> begin_session(
      const std::filesystem::path&,
      const std::string& session_id,
      std::optional<std::uint64_t>,
      herculoids::domain::SampleFormat) override {
    state_.session_id = session_id;
    return std::make_unique<FakeSessionWriter>(state_);
  }

 private:
  FakeRepoState& state_;
};

class FixedIdGenerator final : public herculoids::domain::ISessionIdGenerator {
 public:
  std::string generate() override { return "fixed-session-001"; }
};

TEST(ReplaySessionServiceTest, StreamsChunksAndCommits) {
  FakeSampleSource src({255, 128, 128, 255, 0, 128, 128, 0});
  FakeRepoState state;
  FakeSessionRepository repo(state);
  FixedIdGenerator id_gen;

  herculoids::application::ReplaySessionService service(src, repo, id_gen);
  herculoids::domain::ReplayRequest req;
  req.output_root = "/tmp/out";
  req.sample_rate_hz = 8000.0;
  req.chunk_samples = 2;

  const auto summary = service.execute(req);

  EXPECT_TRUE(state.committed);
  EXPECT_FALSE(state.aborted);
  EXPECT_EQ(summary.metadata.session_id, "fixed-session-001");
  EXPECT_EQ(summary.total_samples, 4U);
  EXPECT_EQ(summary.total_bytes, 8U);
  EXPECT_EQ(summary.chunks_processed, 2U);
  EXPECT_EQ(state.written, (std::vector<std::uint8_t>{255, 128, 128, 255, 0, 128, 128, 0}));
}

TEST(ReplaySessionServiceTest, AbortsWriterWhenSourceFailsMidway) {
  FakeSampleSource src({255, 128, 128, 255, 0, 128, 128, 0}, true);
  FakeRepoState state;
  FakeSessionRepository repo(state);
  FixedIdGenerator id_gen;

  herculoids::application::ReplaySessionService service(src, repo, id_gen);
  herculoids::domain::ReplayRequest req;
  req.output_root = "/tmp/out";
  req.sample_rate_hz = 8000.0;
  req.chunk_samples = 1;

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

  EXPECT_FALSE(state.committed);
  EXPECT_TRUE(state.aborted);
}

TEST(ReplaySessionServiceTest, AbortsOnEmptyInput) {
  FakeSampleSource src({});
  FakeRepoState state;
  FakeSessionRepository repo(state);
  FixedIdGenerator id_gen;

  herculoids::application::ReplaySessionService service(src, repo, id_gen);
  herculoids::domain::ReplayRequest req;
  req.output_root = "/tmp/out";
  req.sample_rate_hz = 8000.0;

  EXPECT_THROW(
      {
        try {
          (void)service.execute(req);
        } catch (const herculoids::domain::CaptureException& ex) {
          EXPECT_EQ(ex.code(), herculoids::domain::ErrorCode::EmptyInput);
          throw;
        }
      },
      herculoids::domain::CaptureException);

  EXPECT_FALSE(state.committed);
  EXPECT_TRUE(state.aborted);
}

TEST(ReplaySessionServiceTest, RejectsInvalidSessionIdPathTraversal) {
  FakeSampleSource src({255, 128});
  FakeRepoState state;
  FakeSessionRepository repo(state);
  FixedIdGenerator id_gen;

  herculoids::application::ReplaySessionService service(src, repo, id_gen);
  herculoids::domain::ReplayRequest req;
  req.output_root = "/tmp/out";
  req.sample_rate_hz = 8000.0;
  req.session_id = "../escape";

  EXPECT_THROW(
      {
        try {
          (void)service.execute(req);
        } catch (const herculoids::domain::CaptureException& ex) {
          EXPECT_EQ(ex.code(), herculoids::domain::ErrorCode::UnsafePath);
          throw;
        }
      },
      herculoids::domain::CaptureException);
}

}  // namespace
