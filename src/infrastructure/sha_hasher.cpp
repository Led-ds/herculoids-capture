#include "herculoids/infrastructure/sha_hasher.hpp"

#include <openssl/evp.h>

#include <array>
#include <iomanip>
#include <sstream>
#include <stdexcept>

namespace herculoids::infrastructure {

namespace {

std::string bytes_to_hex(std::span<const unsigned char> digest) {
  std::ostringstream oss;
  oss << std::hex << std::setfill('0');
  for (unsigned char byte : digest) {
    oss << std::setw(2) << static_cast<unsigned int>(byte);
  }
  return oss.str();
}

}  // namespace

void Sha256Hasher::ContextDeleter::operator()(evp_md_ctx_st* ctx) const noexcept {
  if (ctx != nullptr) {
    EVP_MD_CTX_free(ctx);
  }
}

Sha256Hasher::Sha256Hasher() : ctx_(EVP_MD_CTX_new()) {
  if (!ctx_) {
    throw std::runtime_error("Falha ao alocar EVP_MD_CTX para SHA-256.");
  }
  if (EVP_DigestInit_ex(ctx_.get(), EVP_sha256(), nullptr) != 1) {
    throw std::runtime_error("Falha ao inicializar digest SHA-256 no OpenSSL.");
  }
}

Sha256Hasher::~Sha256Hasher() = default;
Sha256Hasher::Sha256Hasher(Sha256Hasher&&) noexcept = default;
Sha256Hasher& Sha256Hasher::operator=(Sha256Hasher&&) noexcept = default;

void Sha256Hasher::update(std::span<const std::uint8_t> data) {
  if (finalized_) {
    throw std::logic_error("Cannot call Sha256Hasher::update() after finalize_hex().");
  }
  if (data.empty()) {
    return;
  }
  if (EVP_DigestUpdate(ctx_.get(), data.data(), data.size()) != 1) {
    throw std::runtime_error("Falha ao atualizar digest SHA-256 no OpenSSL.");
  }
}

std::string Sha256Hasher::finalize_hex() {
  if (!finalized_) {
    std::array<unsigned char, EVP_MAX_MD_SIZE> digest{};
    unsigned int digest_len = 0;
    if (EVP_DigestFinal_ex(ctx_.get(), digest.data(), &digest_len) != 1) {
      throw std::runtime_error("Falha ao finalizar digest SHA-256 no OpenSSL.");
    }
    cached_hex_ = bytes_to_hex(std::span<const unsigned char>(digest.data(), digest_len));
    finalized_ = true;
  }
  return cached_hex_;
}

void Sha512Hasher::ContextDeleter::operator()(evp_md_ctx_st* ctx) const noexcept {
  if (ctx != nullptr) {
    EVP_MD_CTX_free(ctx);
  }
}

Sha512Hasher::Sha512Hasher() : ctx_(EVP_MD_CTX_new()) {
  if (!ctx_) {
    throw std::runtime_error("Falha ao alocar EVP_MD_CTX para SHA-512.");
  }
  if (EVP_DigestInit_ex(ctx_.get(), EVP_sha512(), nullptr) != 1) {
    throw std::runtime_error("Falha ao inicializar digest SHA-512 no OpenSSL.");
  }
}

Sha512Hasher::~Sha512Hasher() = default;
Sha512Hasher::Sha512Hasher(Sha512Hasher&&) noexcept = default;
Sha512Hasher& Sha512Hasher::operator=(Sha512Hasher&&) noexcept = default;

void Sha512Hasher::update(std::span<const std::uint8_t> data) {
  if (finalized_) {
    throw std::logic_error("Cannot call Sha512Hasher::update() after finalize_hex().");
  }
  if (data.empty()) {
    return;
  }
  if (EVP_DigestUpdate(ctx_.get(), data.data(), data.size()) != 1) {
    throw std::runtime_error("Falha ao atualizar digest SHA-512 no OpenSSL.");
  }
}

std::string Sha512Hasher::finalize_hex() {
  if (!finalized_) {
    std::array<unsigned char, EVP_MAX_MD_SIZE> digest{};
    unsigned int digest_len = 0;
    if (EVP_DigestFinal_ex(ctx_.get(), digest.data(), &digest_len) != 1) {
      throw std::runtime_error("Falha ao finalizar digest SHA-512 no OpenSSL.");
    }
    cached_hex_ = bytes_to_hex(std::span<const unsigned char>(digest.data(), digest_len));
    finalized_ = true;
  }
  return cached_hex_;
}

}  // namespace herculoids::infrastructure
