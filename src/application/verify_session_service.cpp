#include "herculoids/application/verify_session_service.hpp"

#include "herculoids/domain/capture_error.hpp"

namespace herculoids::application {

VerifySessionService::VerifySessionService(domain::ISessionVerifier& verifier)
    : verifier_(verifier) {}

domain::VerificationReport VerifySessionService::execute(
    const std::filesystem::path& session_dir) {
  if (session_dir.empty()) {
    throw domain::CaptureException(domain::ErrorCode::InvalidArgument,
                                   "Session directory path must not be empty.");
  }
  return verifier_.verify(session_dir);
}

}  // namespace herculoids::application
