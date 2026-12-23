#pragma once

#include <stdexcept>
#include <string>

namespace herculoids::domain {

/**
 * @brief Códigos de erro de domínio e infraestrutura do Herculoids-Capture.
 *
 * Mapeados na camada de apresentação para códigos de saída documentados da CLI.
 */
enum class ErrorCode {
  InvalidArgument,
  UnsafePath,
  InputNotFound,
  InputReadError,
  TruncatedSample,
  EmptyInput,
  OutputError,
  PermissionDenied,
  InsufficientDiskSpace,
  SessionAlreadyExists,
  SessionLockConflict,
  LimitExceeded,
  InvalidStateTransition,
  Cancelled,
  Interrupted,
  IntegrityError,
};

/**
 * @brief Exceção tipada lançada pelos casos de uso e adaptadores do Herculoids-Capture.
 */
class CaptureException : public std::runtime_error {
 public:
  /// Constrói a exceção associando um ErrorCode semântico a uma mensagem diagnóstica.
  CaptureException(ErrorCode code, std::string message)
      : std::runtime_error(std::move(message)), code_(code) {}

  /// Retorna o código de erro estruturado associado à falha.
  [[nodiscard]] ErrorCode code() const noexcept { return code_; }

 private:
  ErrorCode code_;
};

}  // namespace herculoids::domain
