#include <gtest/gtest.h>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <vector>

#include "herculoids/domain/capture_error.hpp"
#include "herculoids/infrastructure/file_iq_sample_source.hpp"

namespace {

class TempDirGuard {
 public:
  explicit TempDirGuard(const std::string& name)
      : path_(std::filesystem::temp_directory_path() / ("herculoids_test_" + name)) {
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

void write_bytes(const std::filesystem::path& path, const std::vector<std::uint8_t>& data) {
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  ASSERT_TRUE(out.is_open());
  out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
  out.close();
}

TEST(FileIqSampleSourceTest, ThrowsOnMissingFile) {
  EXPECT_THROW(
      {
        try {
          herculoids::infrastructure::FileIqSampleSource src("/nonexistent/path/missing.iq");
        } catch (const herculoids::domain::CaptureException& ex) {
          EXPECT_EQ(ex.code(), herculoids::domain::ErrorCode::InputNotFound);
          throw;
        }
      },
      herculoids::domain::CaptureException);
}

TEST(FileIqSampleSourceTest, ReadsInBoundedChunksPreservingAllBytes) {
  TempDirGuard tmp("file_src_chunks");
  const auto file_path = tmp.path() / "all_bytes.iq";

  std::vector<std::uint8_t> expected;
  expected.reserve(256);
  for (int i = 0; i < 256; ++i) {
    expected.push_back(static_cast<std::uint8_t>(i));
  }
  write_bytes(file_path, expected);

  herculoids::infrastructure::FileIqSampleSource src(file_path);
  EXPECT_EQ(src.format(), herculoids::domain::SampleFormat::Cu8);
  EXPECT_EQ(src.source_kind(), "file_iq");

  constexpr std::size_t kChunkSamples = 5;  // 10 bytes per chunk (does not divide 256 evenly)
  std::vector<std::uint8_t> buf(kChunkSamples * 2U);
  std::vector<std::uint8_t> collected;
  std::size_t non_empty_chunks = 0;

  while (true) {
    const auto chunk = src.read_chunk(buf, kChunkSamples);
    EXPECT_LE(chunk.sample_count, kChunkSamples);
    EXPECT_EQ(chunk.byte_count, chunk.sample_count * 2U);
    if (chunk.byte_count > 0U) {
      collected.insert(collected.end(), buf.begin(),
                       buf.begin() + static_cast<std::ptrdiff_t>(chunk.byte_count));
      ++non_empty_chunks;
    }
    if (chunk.eof) {
      break;
    }
  }

  EXPECT_EQ(collected, expected);
  EXPECT_EQ(non_empty_chunks, 26U);  // 25 chunks of 10 bytes + 1 chunk of 6 bytes
}

TEST(FileIqSampleSourceTest, DetectsTruncatedOddByteInput) {
  TempDirGuard tmp("file_src_truncated");
  const auto file_path = tmp.path() / "odd.iq";
  write_bytes(file_path, {255, 128, 128, 255, 0});  // 5 bytes (2.5 samples)

  herculoids::infrastructure::FileIqSampleSource src(file_path);
  std::vector<std::uint8_t> buf(4);  // 2 samples = 4 bytes

  // First chunk of 2 samples (4 bytes) succeeds
  const auto first = src.read_chunk(buf, 2);
  EXPECT_EQ(first.sample_count, 2U);
  EXPECT_EQ(first.byte_count, 4U);
  EXPECT_FALSE(first.eof);

  // Next read encounters the trailing single byte -> TruncatedSample
  EXPECT_THROW(
      {
        try {
          (void)src.read_chunk(buf, 2);
        } catch (const herculoids::domain::CaptureException& ex) {
          EXPECT_EQ(ex.code(), herculoids::domain::ErrorCode::TruncatedSample);
          throw;
        }
      },
      herculoids::domain::CaptureException);
}

TEST(FileIqSampleSourceTest, RejectsTooSmallBuffer) {
  TempDirGuard tmp("file_src_small_buf");
  const auto file_path = tmp.path() / "valid.iq";
  write_bytes(file_path, {1, 2, 3, 4});

  herculoids::infrastructure::FileIqSampleSource src(file_path);
  std::vector<std::uint8_t> tiny_buf(2);  // only 1 sample
  EXPECT_THROW(
      {
        try {
          (void)src.read_chunk(tiny_buf, 2);  // asks for 2 samples (4 bytes)
        } catch (const herculoids::domain::CaptureException& ex) {
          EXPECT_EQ(ex.code(), herculoids::domain::ErrorCode::InvalidArgument);
          throw;
        }
      },
      herculoids::domain::CaptureException);
}

}  // namespace
