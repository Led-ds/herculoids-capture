#pragma once

#include <string_view>

namespace herculoids::domain {

/**
 * @brief Estados formais do ciclo de vida de uma sessão de captura/replay.
 *
 * Estados terminais (Completed, Cancelled, Failed, Interrupted) não aceitam novas
 * transições, impedindo reabertura ou sobrescrita de sessões finalizadas.
 */
enum class SessionState {
  Created,
  Staging,
  Ingesting,
  Finalizing,
  Completed,
  Cancelled,
  Failed,
  Interrupted,
};

/// Retorna a representação textual padronizada do estado (ex.: "completed", "cancelled").
[[nodiscard]] std::string_view to_string(SessionState state) noexcept;

/// Indica se o estado é terminal (não admite transições subsequentes).
[[nodiscard]] constexpr bool is_terminal(SessionState state) noexcept {
  return state == SessionState::Completed || state == SessionState::Cancelled ||
         state == SessionState::Failed || state == SessionState::Interrupted;
}

/// Verifica se a transição de @p from para @p to é permitida pela máquina de estados.
[[nodiscard]] bool can_transition(SessionState from, SessionState to) noexcept;

/**
 * @brief Máquina de estados determinística para governar o ciclo de vida da sessão.
 *
 * Garante que apenas transições válidas ocorram e que estados terminais sejam imutáveis.
 */
class SessionStateMachine {
 public:
  explicit SessionStateMachine(SessionState initial = SessionState::Created) noexcept;

  /// Retorna o estado atual da sessão.
  [[nodiscard]] SessionState current() const noexcept { return state_; }

  /// Indica se a sessão já atingiu um estado terminal.
  [[nodiscard]] bool is_finished() const noexcept { return is_terminal(state_); }

  /**
   * @brief Executa uma transição de estado validada.
   * @param next Novo estado desejado.
   * @throws CaptureException(ErrorCode::InvalidStateTransition) se a transição for ilegal.
   */
  void transition_to(SessionState next);

 private:
  SessionState state_;
};

}  // namespace herculoids::domain
