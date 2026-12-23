#pragma once

#include <atomic>
#include <mutex>
#include <string>

namespace herculoids::domain {

/**
 * @brief Token thread-safe para cancelamento cooperativo durante replay e finalização.
 *
 * Pode ser sinalizado por manipuladores de sinal POSIX (via flag atômica) ou programaticamente
 * em testes e orquestradores, interrompendo o processamento sem corromper sessões publicadas.
 */
class CancellationToken {
 public:
  CancellationToken() = default;

  /// Solicita cancelamento cooperativo registrando opcionalmente o motivo.
  void cancel(std::string reason = "Cancelado pelo operador") {
    {
      std::lock_guard<std::mutex> lock(reason_mutex_);
      if (reason_.empty()) {
        reason_ = std::move(reason);
      }
    }
    cancelled_.store(true, std::memory_order_release);
  }

  /// Sinalização lock-free segura para uso em sinalização assíncrona.
  void request_cancel_signal_safe() noexcept {
    cancelled_.store(true, std::memory_order_release);
  }

  /// Indica se o cancelamento já foi solicitado.
  [[nodiscard]] bool is_cancelled() const noexcept {
    return cancelled_.load(std::memory_order_acquire);
  }

  /// Retorna o motivo do cancelamento (ou texto padrão quando sinalizado via sinal POSIX).
  [[nodiscard]] std::string reason() const {
    std::lock_guard<std::mutex> lock(reason_mutex_);
    return reason_.empty() ? "Cancelamento cooperativo solicitado" : reason_;
  }

 private:
  std::atomic<bool> cancelled_{false};
  mutable std::mutex reason_mutex_;
  std::string reason_;
};

}  // namespace herculoids::domain
