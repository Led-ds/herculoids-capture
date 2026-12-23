#pragma once

#include <cstdint>
#include <memory>
#include <span>
#include <string>

struct evp_md_ctx_st;

namespace herculoids::infrastructure {

/**
 * @brief Calculador incremental (streaming) de digest SHA-256 baseado em OpenSSL EVP.
 *
 * Mantém contexto criptográfico gerenciado por RAII sem carregar gravações inteiras em memória.
 * Após a chamada a finalize_hex(), novas chamadas a update() lançam std::logic_error.
 */
class Sha256Hasher {
 public:
  /// Inicializa o contexto EVP_MD_CTX para SHA-256. Lança std::runtime_error em falha do OpenSSL.
  Sha256Hasher();
  ~Sha256Hasher();

  Sha256Hasher(const Sha256Hasher&) = delete;
  Sha256Hasher& operator=(const Sha256Hasher&) = delete;
  Sha256Hasher(Sha256Hasher&&) noexcept;
  Sha256Hasher& operator=(Sha256Hasher&&) noexcept;

  /// Alimenta bytes no cálculo incremental do hash. Lança std::logic_error se já finalizado.
  void update(std::span<const std::uint8_t> data);

  /// Finaliza o digest de forma idempotente e retorna 64 caracteres hexadecimais minúsculos.
  [[nodiscard]] std::string finalize_hex();

 private:
  struct ContextDeleter {
    void operator()(evp_md_ctx_st* ctx) const noexcept;
  };

  std::unique_ptr<evp_md_ctx_st, ContextDeleter> ctx_;
  bool finalized_ = false;
  std::string cached_hex_;
};

/**
 * @brief Calculador incremental (streaming) de digest SHA-512 baseado em OpenSSL EVP.
 *
 * Utilizado para conciliação de integridade do contrato capture/1 e do campo SigMF core:sha512.
 * Após finalize_hex(), chamadas adicionais a update() lançam std::logic_error.
 */
class Sha512Hasher {
 public:
  /// Inicializa o contexto EVP_MD_CTX para SHA-512. Lança std::runtime_error em falha do OpenSSL.
  Sha512Hasher();
  ~Sha512Hasher();

  Sha512Hasher(const Sha512Hasher&) = delete;
  Sha512Hasher& operator=(const Sha512Hasher&) = delete;
  Sha512Hasher(Sha512Hasher&&) noexcept;
  Sha512Hasher& operator=(Sha512Hasher&&) noexcept;

  /// Alimenta bytes no cálculo incremental do hash. Lança std::logic_error se já finalizado.
  void update(std::span<const std::uint8_t> data);

  /// Finaliza o digest de forma idempotente e retorna 128 caracteres hexadecimais minúsculos.
  [[nodiscard]] std::string finalize_hex();

 private:
  struct ContextDeleter {
    void operator()(evp_md_ctx_st* ctx) const noexcept;
  };

  std::unique_ptr<evp_md_ctx_st, ContextDeleter> ctx_;
  bool finalized_ = false;
  std::string cached_hex_;
};

}  // namespace herculoids::infrastructure
