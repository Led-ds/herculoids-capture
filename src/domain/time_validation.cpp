#include "herculoids/domain/time_validation.hpp"

#include <cctype>
#include <cstdint>
#include <ctime>
#include <iomanip>
#include <sstream>
#include <string>

#include "herculoids/domain/capture_error.hpp"

namespace herculoids::domain {

namespace {

bool is_digit(char c) noexcept { return c >= '0' && c <= '9'; }

bool parse_uint(std::string_view s, int& out) noexcept {
  if (s.empty()) {
    return false;
  }
  int val = 0;
  for (char c : s) {
    if (!is_digit(c)) {
      return false;
    }
    val = val * 10 + (c - '0');
  }
  out = val;
  return true;
}

bool is_leap_year(int year) noexcept {
  return (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
}

int days_in_month(int year, int month) noexcept {
  static constexpr int kDays[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  if (month < 1 || month > 12) {
    return 0;
  }
  if (month == 2 && is_leap_year(year)) {
    return 29;
  }
  return kDays[month - 1];
}

// Converte data civil (ano, mês, dia) para dias desde 1970-01-01 (algoritmo de Howard Hinnant).
std::int64_t days_from_civil(int y, unsigned m, unsigned d) noexcept {
  y -= (m <= 2U) ? 1 : 0;
  const int era = (y >= 0 ? y : y - 399) / 400;
  const unsigned yoe = static_cast<unsigned>(y - era * 400);
  const unsigned doy = (153U * (m + (m > 2U ? static_cast<unsigned>(-3) : 9U)) + 2U) / 5U + d - 1U;
  const unsigned doe = yoe * 365U + yoe / 4U - yoe / 100U + doy;
  return static_cast<std::int64_t>(era) * 146097LL + static_cast<std::int64_t>(doe) - 719468LL;
}

void civil_from_days(std::int64_t z, int& y_out, unsigned& m_out, unsigned& d_out) noexcept {
  z += 719468LL;
  const std::int64_t era = (z >= 0 ? z : z - 146096LL) / 146097LL;
  const std::uint64_t doe = static_cast<std::uint64_t>(z - era * 146097LL);
  const std::uint64_t yoe = (doe - doe / 1460ULL + doe / 36524ULL - doe / 146096ULL) / 365ULL;
  const std::int64_t y = static_cast<std::int64_t>(yoe) + era * 400LL;
  const std::uint64_t doy = doe - (365ULL * yoe + yoe / 4ULL - yoe / 100ULL);
  const std::uint64_t mp = (5ULL * doy + 2ULL) / 153ULL;
  const unsigned d = static_cast<unsigned>(doy - (153ULL * mp + 2ULL) / 5ULL + 1ULL);
  const unsigned m = static_cast<unsigned>(mp + (mp < 10ULL ? 3ULL : static_cast<std::uint64_t>(-9)));
  y_out = static_cast<int>(y + (m <= 2U ? 1LL : 0LL));
  m_out = m;
  d_out = d;
}

}  // namespace

std::string validate_and_normalize_rfc3339_utc(std::string_view raw) {
  // Mínimo: "YYYY-MM-DDTHH:MM:SSZ" (20 caracteres)
  if (raw.size() < 20U) {
    throw CaptureException(ErrorCode::InvalidArgument,
                           "Timestamp RFC 3339 inválido (muito curto): '" + std::string(raw) + "'");
  }

  if (raw[4] != '-' || raw[7] != '-' || (raw[10] != 'T' && raw[10] != 't') || raw[13] != ':' ||
      raw[16] != ':') {
    throw CaptureException(ErrorCode::InvalidArgument,
                           "Timestamp RFC 3339 inválido (separadores incorretos): '" +
                               std::string(raw) + "'");
  }

  int year = 0, month = 0, day = 0, hour = 0, minute = 0, second = 0;
  if (!parse_uint(raw.substr(0, 4), year) || !parse_uint(raw.substr(5, 2), month) ||
      !parse_uint(raw.substr(8, 2), day) || !parse_uint(raw.substr(11, 2), hour) ||
      !parse_uint(raw.substr(14, 2), minute) || !parse_uint(raw.substr(17, 2), second)) {
    throw CaptureException(ErrorCode::InvalidArgument,
                           "Timestamp RFC 3339 inválido (componentes não numéricos): '" +
                               std::string(raw) + "'");
  }

  if (year < 1970 || year > 9999 || month < 1 || month > 12 ||
      day < 1 || day > days_in_month(year, month) || hour < 0 || hour > 23 || minute < 0 ||
      minute > 59 || second < 0 || second > 59) {
    throw CaptureException(ErrorCode::InvalidArgument,
                           "Timestamp RFC 3339 inválido (data ou hora fora de faixa): '" +
                               std::string(raw) + "'");
  }

  std::size_t pos = 19U;
  std::string frac_part;
  if (pos < raw.size() && raw[pos] == '.') {
    ++pos;
    const std::size_t frac_start = pos;
    while (pos < raw.size() && is_digit(raw[pos])) {
      ++pos;
    }
    const std::size_t frac_len = pos - frac_start;
    if (frac_len == 0U || frac_len > 9U) {
      throw CaptureException(ErrorCode::InvalidArgument,
                             "Timestamp RFC 3339 inválido (fração de segundos deve ter 1..9 dígitos): '" +
                                 std::string(raw) + "'");
    }
    frac_part = "." + std::string(raw.substr(frac_start, frac_len));
  }

  if (pos >= raw.size()) {
    throw CaptureException(ErrorCode::InvalidArgument,
                           "Timestamp RFC 3339 inválido (fuso horário ausente): '" +
                               std::string(raw) + "'");
  }

  std::int64_t offset_seconds = 0;
  if (raw[pos] == 'Z' || raw[pos] == 'z') {
    if (pos + 1U != raw.size()) {
      throw CaptureException(ErrorCode::InvalidArgument,
                             "Timestamp RFC 3339 inválido (caracteres após 'Z'): '" +
                                 std::string(raw) + "'");
    }
  } else if (raw[pos] == '+' || raw[pos] == '-') {
    if (pos + 6U != raw.size() || raw[pos + 3U] != ':') {
      throw CaptureException(ErrorCode::InvalidArgument,
                             "Timestamp RFC 3339 inválido (offset deve ser ±HH:MM): '" +
                                 std::string(raw) + "'");
    }
    const int sign = (raw[pos] == '+') ? 1 : -1;
    int off_h = 0, off_m = 0;
    if (!parse_uint(raw.substr(pos + 1U, 2U), off_h) ||
        !parse_uint(raw.substr(pos + 4U, 2U), off_m) || off_h > 23 || off_m > 59) {
      throw CaptureException(ErrorCode::InvalidArgument,
                             "Timestamp RFC 3339 inválido (offset fora de faixa): '" +
                                 std::string(raw) + "'");
    }
    offset_seconds = static_cast<std::int64_t>(sign) * (off_h * 3600LL + off_m * 60LL);
  } else {
    throw CaptureException(ErrorCode::InvalidArgument,
                           "Timestamp RFC 3339 inválido (indicador de fuso inesperado): '" +
                               std::string(raw) + "'");
  }

  // Converte para segundos desde epoch e subtrai o offset para normalizar em UTC ('Z')
  const std::int64_t days = days_from_civil(year, static_cast<unsigned>(month),
                                            static_cast<unsigned>(day));
  const std::int64_t epoch_sec =
      days * 86400LL + hour * 3600LL + minute * 60LL + second - offset_seconds;

  std::int64_t utc_days = epoch_sec / 86400LL;
  std::int64_t rem = epoch_sec % 86400LL;
  if (rem < 0) {
    rem += 86400LL;
    --utc_days;
  }

  int utc_y = 0;
  unsigned utc_m = 0, utc_d = 0;
  civil_from_days(utc_days, utc_y, utc_m, utc_d);
  const int utc_h = static_cast<int>(rem / 3600LL);
  const int utc_min = static_cast<int>((rem % 3600LL) / 60LL);
  const int utc_s = static_cast<int>(rem % 60LL);

  std::ostringstream oss;
  oss << std::setfill('0') << std::setw(4) << utc_y << '-' << std::setw(2) << utc_m << '-'
      << std::setw(2) << utc_d << 'T' << std::setw(2) << utc_h << ':' << std::setw(2) << utc_min
      << ':' << std::setw(2) << utc_s << frac_part << 'Z';
  return oss.str();
}

}  // namespace herculoids::domain
