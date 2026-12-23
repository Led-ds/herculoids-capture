#include "herculoids/infrastructure/system_clock.hpp"

#include <cerrno>
#include <chrono>
#include <cstdint>
#include <ctime>
#include <iomanip>
#include <random>
#include <sstream>

#include "herculoids/domain/capture_error.hpp"

namespace herculoids::infrastructure {

std::string DefaultSessionIdGenerator::generate() {
  const auto now = std::chrono::system_clock::now();
  const std::time_t now_t = std::chrono::system_clock::to_time_t(now);
  std::tm utc_tm{};
  gmtime_r(&now_t, &utc_tm);

  std::random_device rd;
  std::mt19937 gen(rd());
  std::uniform_int_distribution<std::uint32_t> dist;

  std::ostringstream oss;
  oss << "hc-" << std::put_time(&utc_tm, "%Y%m%dT%H%M%SZ") << "-" << std::hex << std::setfill('0')
      << std::setw(8) << dist(gen);
  return oss.str();
}

std::uint64_t FilesystemDiskSpaceProvider::available_bytes(
    const std::filesystem::path& target_dir) const {
  std::filesystem::path probe = target_dir;
  std::error_code ec;
  while (!probe.empty() && !std::filesystem::exists(probe, ec)) {
    const auto parent = probe.parent_path();
    if (parent == probe) {
      break;
    }
    probe = parent;
  }
  if (probe.empty()) {
    probe = std::filesystem::current_path(ec);
  }

  const auto space_info = std::filesystem::space(probe, ec);
  if (ec) {
    if (ec.value() == EACCES || ec.value() == EPERM) {
      throw domain::CaptureException(domain::ErrorCode::PermissionDenied,
                                     "Sem permissão para consultar espaço em disco em '" +
                                         probe.string() + "': " + ec.message());
    }
    throw domain::CaptureException(domain::ErrorCode::OutputError,
                                   "Falha ao consultar espaço em disco em '" + probe.string() +
                                       "': " + ec.message());
  }
  return static_cast<std::uint64_t>(space_info.available);
}

std::string utc_now_iso8601() {
  const auto now = std::chrono::system_clock::now();
  const auto ms =
      std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()) % 1000;
  const std::time_t now_t = std::chrono::system_clock::to_time_t(now);
  std::tm utc_tm{};
  gmtime_r(&now_t, &utc_tm);

  std::ostringstream oss;
  oss << std::put_time(&utc_tm, "%Y-%m-%dT%H:%M:%S") << '.' << std::setfill('0') << std::setw(3)
      << ms.count() << 'Z';
  return oss.str();
}

}  // namespace herculoids::infrastructure
