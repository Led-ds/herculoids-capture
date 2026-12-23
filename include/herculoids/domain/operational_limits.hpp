#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>

namespace herculoids::domain {

/**
 * @brief Limites operacionais para contenção de memória, disco e tamanho de sessão.
 *
 * Os valores padrão garantem uso de RAM limitado pelo buffer de leitura (<= 32 MiB)
 * e reserva mínima de espaço livre em disco antes de iniciar a persistência.
 */
struct OperationalLimits {
  /// Limite máximo de amostras complexas por bloco de leitura (padrão: 16 Mi amostras = 32 MiB em cu8).
  std::size_t max_chunk_samples = 16U * 1024U * 1024U;

  /// Limite máximo de bytes alocados para o buffer de leitura em memória (padrão: 32 MiB).
  std::size_t max_buffer_bytes = 32U * 1024U * 1024U;

  /// Limite máximo de amostras por segmento quando segmentação está ativa (padrão: 1 Gi amostras = 2 GiB em cu8).
  std::uint64_t max_segment_samples = 1024ULL * 1024ULL * 1024ULL;

  /// Limite opcional de amostras totais permitidas em uma sessão.
  std::optional<std::uint64_t> max_session_samples;

  /// Limite opcional de bytes totais permitidos em uma sessão.
  std::optional<std::uint64_t> max_session_bytes;

  /// Margem mínima de espaço livre exigida no sistema de arquivos de destino (padrão: 1 MiB).
  std::uint64_t min_free_disk_bytes = 1024ULL * 1024ULL;
};

}  // namespace herculoids::domain
