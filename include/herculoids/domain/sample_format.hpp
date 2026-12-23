#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace herculoids::domain {

/**
 * @brief Formatos de amostras complexas I/Q suportados pelo domínio.
 *
 * - Cu8: 2 bytes/amostra complexa (I uint8, Q uint8 intercalados).
 * - Cf32Le: 8 bytes/amostra complexa (I float32 IEEE-754 LE, Q float32 IEEE-754 LE intercalados).
 */
enum class SampleFormat {
  Cu8,
  Cf32Le,
};

/// Retorna o número de bytes por amostra complexa (2 para cu8; 8 para cf32_le).
[[nodiscard]] constexpr std::size_t bytes_per_sample(SampleFormat format) noexcept {
  switch (format) {
    case SampleFormat::Cu8:
      return 2U;
    case SampleFormat::Cf32Le:
      return 8U;
  }
  return 0U;
}

/// Retorna o identificador de datatype compatível com SigMF ("cu8" ou "cf32_le").
[[nodiscard]] std::string_view sigmf_datatype(SampleFormat format) noexcept;

/// Converte string de formato ("cu8", "CU8", "cf32_le", "CF32_LE") para SampleFormat.
[[nodiscard]] std::optional<SampleFormat> parse_sample_format(std::string_view raw) noexcept;

/// Offset nominal de decodificação cu8 acordado com o consumidor Python (127.5).
[[nodiscard]] double cu8_offset() noexcept;

/// Fator de escala nominal de decodificação cu8 acordado com o consumidor Python (127.5).
[[nodiscard]] double cu8_scale() noexcept;

/**
 * @brief Conta quantas amostras complexas cf32_le possuem componente I ou Q não finito (NaN/Inf).
 *
 * Política HC-006: os bytes brutos nunca são alterados ou substituídos silenciosamente; valores
 * não finitos são apenas contabilizados para diagnóstico explícito.
 */
[[nodiscard]] std::uint64_t count_non_finite_cf32_le_samples(
    std::span<const std::uint8_t> bytes) noexcept;

}  // namespace herculoids::domain
