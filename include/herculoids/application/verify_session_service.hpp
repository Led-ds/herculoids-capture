#pragma once

#include <filesystem>

#include "herculoids/domain/ports.hpp"
#include "herculoids/domain/session_metadata.hpp"

namespace herculoids::application {

/**
 * @brief Caso de uso de verificação pós-publicação de integridade de sessões locais.
 */
class VerifySessionService {
 public:
  explicit VerifySessionService(domain::ISessionVerifier& verifier);

  /// Valida o caminho informado e delega a auditoria completa ao verificador injetado.
  [[nodiscard]] domain::VerificationReport execute(const std::filesystem::path& session_dir);

 private:
  domain::ISessionVerifier& verifier_;
};

}  // namespace herculoids::application
