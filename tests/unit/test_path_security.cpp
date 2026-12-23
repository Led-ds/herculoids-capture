#include <gtest/gtest.h>

#include "herculoids/domain/capture_error.hpp"
#include "herculoids/domain/path_security.hpp"

namespace {

TEST(PathSecurityTest, AcceptsValidSessionIds) {
  EXPECT_TRUE(herculoids::domain::is_safe_session_id("hc-20261222T220000Z-deadbeef"));
  EXPECT_TRUE(herculoids::domain::is_safe_session_id("session_01.v2"));
  EXPECT_TRUE(herculoids::domain::is_safe_session_id("A"));
}

TEST(PathSecurityTest, RejectsUnsafeSessionIds) {
  EXPECT_FALSE(herculoids::domain::is_safe_session_id(""));
  EXPECT_FALSE(herculoids::domain::is_safe_session_id("."));
  EXPECT_FALSE(herculoids::domain::is_safe_session_id(".."));
  EXPECT_FALSE(herculoids::domain::is_safe_session_id(".hidden"));
  EXPECT_FALSE(herculoids::domain::is_safe_session_id(".tmp-session"));
  EXPECT_FALSE(herculoids::domain::is_safe_session_id("../escape"));
  EXPECT_FALSE(herculoids::domain::is_safe_session_id("a/b"));
  EXPECT_FALSE(herculoids::domain::is_safe_session_id("a\\b"));
  EXPECT_FALSE(herculoids::domain::is_safe_session_id("a..b"));
  EXPECT_FALSE(herculoids::domain::is_safe_session_id("space name"));
  EXPECT_FALSE(herculoids::domain::is_safe_session_id("cmd;rm"));
}

TEST(PathSecurityTest, RejectsUnsafeRelativeFilenames) {
  EXPECT_TRUE(herculoids::domain::is_safe_relative_filename("recording.sigmf-data"));
  EXPECT_TRUE(herculoids::domain::is_safe_relative_filename("segment_0000.sigmf-meta"));

  EXPECT_FALSE(herculoids::domain::is_safe_relative_filename(""));
  EXPECT_FALSE(herculoids::domain::is_safe_relative_filename(".secret"));
  EXPECT_FALSE(herculoids::domain::is_safe_relative_filename("../etc/passwd"));
  EXPECT_FALSE(herculoids::domain::is_safe_relative_filename("/etc/passwd"));
  EXPECT_FALSE(herculoids::domain::is_safe_relative_filename("sub/file.iq"));

  EXPECT_THROW(
      {
        try {
          (void)herculoids::domain::resolve_safe_child_path("/tmp/base", "../escape");
        } catch (const herculoids::domain::CaptureException& ex) {
          EXPECT_EQ(ex.code(), herculoids::domain::ErrorCode::UnsafePath);
          throw;
        }
      },
      herculoids::domain::CaptureException);
}

}  // namespace
