#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>

#include "herculoids/domain/ports.hpp"

namespace herculoids::infrastructure {

/**
 * @brief Repositório de sessões SigMF 1.2.0 + manifesto capture/1 com publicação atômica.
 *
 * Emprega lock exclusivo por session_id, diretório oculto de staging com limpeza RAII,
 * fsync de arquivos/diretórios e rename atômico para o destino final.
 */
class SigMfSessionRepository final : public domain::ISessionRepository {
 public:
  [[nodiscard]] std::unique_ptr<domain::ISessionWriter> begin_session(
      const std::filesystem::path& output_root,
      const std::string& session_id,
      std::optional<std::uint64_t> max_samples_per_segment = std::nullopt,
      domain::SampleFormat format = domain::SampleFormat::Cu8) override;
};

}  // namespace herculoids::infrastructure
