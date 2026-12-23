#include <gtest/gtest.h>

#include "herculoids/domain/capture_error.hpp"
#include "herculoids/domain/session_state.hpp"

namespace {

using herculoids::domain::CaptureException;
using herculoids::domain::ErrorCode;
using herculoids::domain::SessionState;
using herculoids::domain::SessionStateMachine;

TEST(SessionStateTest, AllowsHappyPathLifecycle) {
  SessionStateMachine sm;
  EXPECT_EQ(sm.current(), SessionState::Created);
  EXPECT_FALSE(sm.is_finished());

  sm.transition_to(SessionState::Staging);
  sm.transition_to(SessionState::Ingesting);
  sm.transition_to(SessionState::Finalizing);
  sm.transition_to(SessionState::Completed);

  EXPECT_EQ(sm.current(), SessionState::Completed);
  EXPECT_TRUE(sm.is_finished());
  EXPECT_EQ(herculoids::domain::to_string(sm.current()), "completed");
}

TEST(SessionStateTest, AllowsCancellationFailureAndInterruptionPaths) {
  {
    SessionStateMachine sm;
    sm.transition_to(SessionState::Staging);
    sm.transition_to(SessionState::Ingesting);
    sm.transition_to(SessionState::Cancelled);
    EXPECT_TRUE(sm.is_finished());
    EXPECT_EQ(herculoids::domain::to_string(sm.current()), "cancelled");
  }
  {
    SessionStateMachine sm;
    sm.transition_to(SessionState::Staging);
    sm.transition_to(SessionState::Ingesting);
    sm.transition_to(SessionState::Finalizing);
    sm.transition_to(SessionState::Interrupted);
    EXPECT_TRUE(sm.is_finished());
    EXPECT_EQ(herculoids::domain::to_string(sm.current()), "interrupted");
  }
  {
    SessionStateMachine sm;
    sm.transition_to(SessionState::Failed);
    EXPECT_TRUE(sm.is_finished());
    EXPECT_EQ(herculoids::domain::to_string(sm.current()), "failed");
  }
}

TEST(SessionStateTest, RejectsReopeningTerminalStatesAndIllegalJumps) {
  // Pulo ilegal: Created -> Completed sem passar por Staging/Ingesting/Finalizing
  {
    SessionStateMachine sm;
    EXPECT_THROW(
        {
          try {
            sm.transition_to(SessionState::Completed);
          } catch (const CaptureException& ex) {
            EXPECT_EQ(ex.code(), ErrorCode::InvalidStateTransition);
            throw;
          }
        },
        CaptureException);
  }

  // Estados terminais nunca podem ser reabertos
  for (SessionState terminal : {SessionState::Completed, SessionState::Cancelled,
                                SessionState::Failed, SessionState::Interrupted}) {
    SessionStateMachine sm(terminal);
    EXPECT_TRUE(sm.is_finished());
    EXPECT_THROW(sm.transition_to(SessionState::Staging), CaptureException);
    EXPECT_THROW(sm.transition_to(SessionState::Ingesting), CaptureException);
    EXPECT_THROW(sm.transition_to(SessionState::Completed), CaptureException);
  }
}

}  // namespace
