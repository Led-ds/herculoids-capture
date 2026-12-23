#pragma once

#include <cstddef>
#include <string_view>

namespace herculoids::domain {

/**
 * @brief Formatos de amostras complexas I/Q suportados pelo domínio.
 *
 * Em HC-001..HC-003 apenas Cu8 (unsigned 8-bit intercalado I, Q) está ativo;
 * CF32_LE permanece no backlog conforme governança.
 */
enum class SampleFormat {
  Cu8,
};

/// Retorna o número de bytes por amostra complexa (2 bytes para cu8: 1 byte I + 1 byte Q).
[[nodiscard]] constexpr std::size_t bytes_per_sample(SampleFormat format) noexcept {
  switch (format) {
    case SampleFormat::Cu8:
      return 2U;
  }
  return 0U;
}

/// Retorna o identificador de datatype compatível com SigMF (ex.: "cu8").
[[nodiscard]] std::string_view sigmf_datatype(SampleFormat format) noexcept;

/// Offset nominal de decodificação cu8 acordado com o consumidor Python (127.5).
[[nodiscard]] double cu8_offset() noexcept;

/// Fator de escala nominal de decodificação cu8 acordado com o consumidor Python (127.5).
[[nodiscard]] double cu8_scale() noexcept;

}  // namespace herculoids::domain
