#include "herculoids/domain/sample_format.hpp"

#include <cmath>
#include <cstdint>
#include <cstring>

namespace herculoids::domain {

std::string_view sigmf_datatype(SampleFormat format) noexcept {
  switch (format) {
    case SampleFormat::Cu8:
      return "cu8";
    case SampleFormat::Cf32Le:
      return "cf32_le";
  }
  return "unknown";
}

std::optional<SampleFormat> parse_sample_format(std::string_view raw) noexcept {
  if (raw == "cu8" || raw == "CU8") {
    return SampleFormat::Cu8;
  }
  if (raw == "cf32_le" || raw == "CF32_LE") {
    return SampleFormat::Cf32Le;
  }
  return std::nullopt;
}

double cu8_offset() noexcept { return 127.5; }

double cu8_scale() noexcept { return 127.5; }

std::uint64_t count_non_finite_cf32_le_samples(std::span<const std::uint8_t> bytes) noexcept {
  std::uint64_t non_finite = 0;
  const std::size_t sample_count = bytes.size() / 8U;
  for (std::size_t s = 0; s < sample_count; ++s) {
    const std::size_t base = s * 8U;
    // Decodificação explícita little-endian independente da arquitetura do host
    const std::uint32_t i_bits =
        static_cast<std::uint32_t>(bytes[base]) |
        (static_cast<std::uint32_t>(bytes[base + 1U]) << 8U) |
        (static_cast<std::uint32_t>(bytes[base + 2U]) << 16U) |
        (static_cast<std::uint32_t>(bytes[base + 3U]) << 24U);
    const std::uint32_t q_bits =
        static_cast<std::uint32_t>(bytes[base + 4U]) |
        (static_cast<std::uint32_t>(bytes[base + 5U]) << 8U) |
        (static_cast<std::uint32_t>(bytes[base + 6U]) << 16U) |
        (static_cast<std::uint32_t>(bytes[base + 7U]) << 24U);

    float i_val = 0.0F;
    float q_val = 0.0F;
    std::memcpy(&i_val, &i_bits, sizeof(float));
    std::memcpy(&q_val, &q_bits, sizeof(float));

    if (!std::isfinite(i_val) || !std::isfinite(q_val)) {
      ++non_finite;
    }
  }
  return non_finite;
}

}  // namespace herculoids::domain
