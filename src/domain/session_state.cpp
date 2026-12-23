#include "herculoids/domain/session_state.hpp"

#include <string>

#include "herculoids/domain/capture_error.hpp"

namespace herculoids::domain {

std::string_view to_string(SessionState state) noexcept {
  switch (state) {
    case SessionState::Created:
      return "created";
    case SessionState::Staging:
      return "staging";
    case SessionState::Ingesting:
      return "ingesting";
    case SessionState::Finalizing:
      return "finalizing";
    case SessionState::Completed:
      return "completed";
    case SessionState::Cancelled:
      return "cancelled";
    case SessionState::Failed:
      return "failed";
    case SessionState::Interrupted:
      return "interrupted";
  }
  return "unknown";
}

bool can_transition(SessionState from, SessionState to) noexcept {
  switch (from) {
    case SessionState::Created:
      return to == SessionState::Staging || to == SessionState::Cancelled ||
             to == SessionState::Failed;
    case SessionState::Staging:
      return to == SessionState::Ingesting || to == SessionState::Cancelled ||
             to == SessionState::Failed;
    case SessionState::Ingesting:
      return to == SessionState::Finalizing || to == SessionState::Cancelled ||
             to == SessionState::Failed;
    case SessionState::Finalizing:
      return to == SessionState::Completed || to == SessionState::Interrupted ||
             to == SessionState::Failed;
    case SessionState::Completed:
    case SessionState::Cancelled:
    case SessionState::Failed:
    case SessionState::Interrupted:
      return false;
  }
  return false;
}

SessionStateMachine::SessionStateMachine(SessionState initial) noexcept : state_(initial) {}

void SessionStateMachine::transition_to(SessionState next) {
  if (!can_transition(state_, next)) {
    throw CaptureException(ErrorCode::InvalidStateTransition,
                           "Transição de estado ilegal: '" + std::string(to_string(state_)) +
                               "' -> '" + std::string(to_string(next)) + "'.");
  }
  state_ = next;
}

}  // namespace herculoids::domain
