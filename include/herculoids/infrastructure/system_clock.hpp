#pragma once

#include <cstdint>
#include <filesystem>
#include <string>

#include "herculoids/domain/ports.hpp"

namespace herculoids::infrastructure {

/**
 * @brief Gerador padrão de identificadores de sessão no formato hc-YYYYMMDDTHHMMSSZ-<8hex>.
 */
class DefaultSessionIdGenerator final : public domain::ISessionIdGenerator {
 public:
  [[nodiscard]] std::string generate() override;
};

/**
 * @brief Provedor real de espaço disponível em disco baseado em std::filesystem::space().
 */
class FilesystemDiskSpaceProvider final : public domain::IDiskSpaceProvider {
 public:
  [[nodiscard]] std::uint64_t available_bytes(
      const std::filesystem::path& target_dir) const override;
};

/**
 * @brief Retorna o instante atual do relógio do sistema em ISO-8601 UTC (com milissegundos).
 *
 * Uso restrito a eventos operacionais de ingestão; nunca deve substituir o utc_start
 * científico da observação RF.
 */
[[nodiscard]] std::string utc_now_iso8601();

}  // namespace herculoids::infrastructure
