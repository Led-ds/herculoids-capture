#include <gtest/gtest.h>

#include <vector>

#include "herculoids/domain/capture_error.hpp"
#include "herculoids/presentation/cli_parser.hpp"

namespace {

TEST(CliParserTest, ParsesRequiredAndOptionalArguments) {
  const std::vector<const char*> args = {
      "herculoids-capture",
      "--input",
      "in.iq",
      "--output",
      "out_dir",
      "--sample-rate",
      "8000",
      "--chunk-samples",
      "4",
      "--session-id",
      "demo-01",
      "--utc-start",
      "2026-12-22T00:00:00Z",
      "--center-freq",
      "1420405751",
      "--gain",
      "29.7",
  };

  const auto opts =
      herculoids::presentation::parse_cli_args(static_cast<int>(args.size()), args.data());

  EXPECT_FALSE(opts.show_help);
  EXPECT_EQ(opts.input_path, "in.iq");
  EXPECT_EQ(opts.output_dir, "out_dir");
  EXPECT_DOUBLE_EQ(opts.sample_rate_hz, 8000.0);
  EXPECT_EQ(opts.chunk_samples, 4U);
  ASSERT_TRUE(opts.session_id.has_value());
  EXPECT_EQ(*opts.session_id, "demo-01");
  ASSERT_TRUE(opts.utc_start.has_value());
  EXPECT_EQ(*opts.utc_start, "2026-12-22T00:00:00Z");
  ASSERT_TRUE(opts.center_frequency_hz.has_value());
  EXPECT_DOUBLE_EQ(*opts.center_frequency_hz, 1420405751.0);
  ASSERT_TRUE(opts.gain_db.has_value());
  EXPECT_DOUBLE_EQ(*opts.gain_db, 29.7);
}

TEST(CliParserTest, RecognizesHelpFlag) {
  const std::vector<const char*> args = {"herculoids-capture", "--help"};
  const auto opts =
      herculoids::presentation::parse_cli_args(static_cast<int>(args.size()), args.data());
  EXPECT_TRUE(opts.show_help);
}

TEST(CliParserTest, RecognizesVersionFlagWithOptionalJson) {
  const std::vector<const char*> args = {"herculoids-capture", "--version", "--json"};
  const auto opts =
      herculoids::presentation::parse_cli_args(static_cast<int>(args.size()), args.data());
  EXPECT_TRUE(opts.show_version);
  EXPECT_TRUE(opts.json_output);
}

TEST(CliParserTest, ThrowsWhenRequiredFlagMissing) {
  const std::vector<const char*> args = {"herculoids-capture", "-i", "in.iq", "-o", "out"};
  EXPECT_THROW(
      {
        try {
          (void)herculoids::presentation::parse_cli_args(static_cast<int>(args.size()),
                                                         args.data());
        } catch (const herculoids::domain::CaptureException& ex) {
          EXPECT_EQ(ex.code(), herculoids::domain::ErrorCode::InvalidArgument);
          throw;
        }
      },
      herculoids::domain::CaptureException);
}

TEST(CliParserTest, ThrowsOnUnknownFlag) {
  const std::vector<const char*> args = {"herculoids-capture", "--unknown"};
  EXPECT_THROW(
      (void)herculoids::presentation::parse_cli_args(static_cast<int>(args.size()), args.data()),
      herculoids::domain::CaptureException);
}

TEST(CliParserTest, ParsesSegmentSamplesAndVerifySubcommand) {
  const std::vector<const char*> replay_args = {
      "herculoids-capture", "replay", "-i", "in.iq", "-o", "out", "-r", "8000",
      "--segment-samples", "4"};
  const auto replay_opts = herculoids::presentation::parse_cli_args(
      static_cast<int>(replay_args.size()), replay_args.data());
  EXPECT_EQ(replay_opts.command, herculoids::presentation::CliCommand::Replay);
  ASSERT_TRUE(replay_opts.segment_samples.has_value());
  EXPECT_EQ(*replay_opts.segment_samples, 4U);

  const std::vector<const char*> verify_args = {
      "herculoids-capture", "verify", "--session", "/tmp/sess-1"};
  const auto verify_opts = herculoids::presentation::parse_cli_args(
      static_cast<int>(verify_args.size()), verify_args.data());
  EXPECT_EQ(verify_opts.command, herculoids::presentation::CliCommand::Verify);
  EXPECT_EQ(verify_opts.verify_session_dir, "/tmp/sess-1");
}

}  // namespace
