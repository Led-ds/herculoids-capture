#pragma once

#include <filesystem>

#include "herculoids/domain/ports.hpp"

namespace herculoids::infrastructure {

/**
 * @brief Verificador de integridade de sessões SigMF 1.2.0 + capture/1.
 *
 * Recalcula hashes SHA-256/SHA-512 em streaming, valida alinhamento cu8, rejeita symlinks
 * e travessia de diretórios e concilia todos os metadados entre .sigmf-meta, .sigmf-collection
 * e manifest.json.
 */
class SigMfSessionVerifier final : public domain::ISessionVerifier {
 public:
  [[nodiscard]] domain::VerificationReport verify(
      const std::filesystem::path& session_dir) override;
};

}  // namespace herculoids::infrastructure
