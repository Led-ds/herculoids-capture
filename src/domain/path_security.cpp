#include "herculoids/domain/path_security.hpp"

#include <cctype>
#include <string>

#include "herculoids/domain/capture_error.hpp"

namespace herculoids::domain {

namespace {

bool is_allowed_id_char(unsigned char c) noexcept {
  return std::isalnum(c) != 0 || c == '-' || c == '_' || c == '.';
}

}  // namespace

bool is_safe_session_id(std::string_view session_id) noexcept {
  if (session_id.empty() || session_id.size() > 128U) {
    return false;
  }
  // Reject leading '.' (prevents ".", "..", and hidden staging dir collisions like ".tmp-...")
  if (session_id.front() == '.') {
    return false;
  }
  for (std::size_t i = 0; i < session_id.size(); ++i) {
    const auto c = static_cast<unsigned char>(session_id[i]);
    if (!is_allowed_id_char(c)) {
      return false;
    }
    if (c == '.' && i + 1U < session_id.size() && session_id[i + 1U] == '.') {
      return false;
    }
  }
  return true;
}

bool is_safe_relative_filename(std::string_view filename) noexcept {
  if (filename.empty() || filename.size() > 255U) {
    return false;
  }
  if (filename.front() == '.') {
    return false;
  }
  for (std::size_t i = 0; i < filename.size(); ++i) {
    const auto c = static_cast<unsigned char>(filename[i]);
    if (!is_allowed_id_char(c)) {
      return false;
    }
    if (c == '.' && i + 1U < filename.size() && filename[i + 1U] == '.') {
      return false;
    }
  }
  const std::filesystem::path p(filename);
  return !p.is_absolute() && !p.has_parent_path() && p.filename() == p;
}

std::filesystem::path resolve_safe_child_path(const std::filesystem::path& base_dir,
                                              std::string_view relative_filename) {
  if (!is_safe_relative_filename(relative_filename)) {
    throw CaptureException(ErrorCode::UnsafePath,
                           "Unsafe relative filename rejected: '" +
                               std::string(relative_filename) + "'");
  }
  return base_dir / std::filesystem::path(relative_filename);
}

}  // namespace herculoids::domain
