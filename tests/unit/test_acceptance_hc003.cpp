#include <gtest/gtest.h>

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include <nlohmann/json.hpp>

#include "herculoids/application/replay_session_service.hpp"
#include "herculoids/domain/cancellation.hpp"
#include "herculoids/domain/capture_error.hpp"
#include "herculoids/domain/ports.hpp"
#include "herculoids/infrastructure/file_iq_sample_source.hpp"
#include "herculoids/infrastructure/sigmf_session_repository.hpp"
#include "herculoids/infrastructure/sigmf_session_verifier.hpp"
#include "herculoids/infrastructure/system_clock.hpp"

namespace {

class TempDirGuard {
 public:
  explicit TempDirGuard(const std::string& name)
      : path_(std::filesystem::temp_directory_path() / ("herculoids_hc003_" + name)) {
    std::filesystem::remove_all(path_);
    std::filesystem::create_directories(path_);
  }
  ~TempDirGuard() {
    std::error_code ec;
    std::filesystem::remove_all(path_, ec);
  }
  const std::filesystem::path& path() const { return path_; }

 private:
  std::filesystem::path path_;
};

class FixedDiskSpaceProvider final : public herculoids::domain::IDiskSpaceProvider {
 public:
  explicit FixedDiskSpaceProvider(std::uint64_t bytes) : bytes_(bytes) {}
  std::uint64_t available_bytes(const std::filesystem::path&) const override { return bytes_; }

 private:
  std::uint64_t bytes_;
};

// Fonte controlada que dispara cancelamento após ler N blocos (para testar cancelamento no meio
// da leitura/escrita ou exatamente antes da finalização).
class CancellingSampleSource final : public herculoids::domain::ISampleSource {
 public:
  CancellingSampleSource(std::size_t total_samples,
                         std::size_t cancel_after_chunks,
                         herculoids::domain::CancellationToken& token)
      : remaining_bytes_(total_samples * 2U),
        cancel_after_chunks_(cancel_after_chunks),
        token_(token) {}

  herculoids::domain::SampleFormat format() const noexcept override {
    return herculoids::domain::SampleFormat::Cu8;
  }

  std::string source_kind() const override { return "file_iq"; }

  std::optional<std::uint64_t> expected_total_bytes() const noexcept override {
    return remaining_bytes_;
  }

  herculoids::domain::SampleChunk read_chunk(std::span<std::uint8_t> buffer,
                                             std::size_t max_samples) override {
    const std::size_t to_write = std::min(remaining_bytes_, max_samples * 2U);
    for (std::size_t i = 0; i < to_write; ++i) {
      buffer[i] = static_cast<std::uint8_t>((i & 1U) == 0U ? 255U : 128U);
    }
    remaining_bytes_ -= to_write;
    ++chunks_read_;
    if (chunks_read_ == cancel_after_chunks_) {
      token_.cancel("Cancelamento disparado no bloco " + std::to_string(chunks_read_));
    }
    return {to_write / 2U, to_write, remaining_bytes_ == 0U};
  }

 private:
  std::size_t remaining_bytes_;
  std::size_t cancel_after_chunks_;
  std::size_t chunks_read_ = 0;
  herculoids::domain::CancellationToken& token_;
};

// Wrapper de repositório que dispara cancelamento exatamente durante commit() (Finalizing).
class FinalizeInterruptingRepository final : public herculoids::domain::ISessionRepository {
 public:
  FinalizeInterruptingRepository(herculoids::domain::ISessionRepository& inner,
                                 herculoids::domain::CancellationToken& token)
      : inner_(inner), token_(token) {}

  std::unique_ptr<herculoids::domain::ISessionWriter> begin_session(
      const std::filesystem::path& output_root,
      const std::string& session_id,
      std::optional<std::uint64_t> max_samples_per_segment,
      herculoids::domain::SampleFormat format) override {
    auto inner_writer =
        inner_.begin_session(output_root, session_id, max_samples_per_segment, format);
    return std::make_unique<InterruptingWriter>(std::move(inner_writer), token_);
  }

 private:
  class InterruptingWriter final : public herculoids::domain::ISessionWriter {
   public:
    InterruptingWriter(std::unique_ptr<herculoids::domain::ISessionWriter> inner,
                       herculoids::domain::CancellationToken& token)
        : inner_(std::move(inner)), token_(token) {}

    void append_bytes(std::span<const std::uint8_t> bytes) override { inner_->append_bytes(bytes); }

    herculoids::domain::SessionSummary commit(
        const herculoids::domain::SessionMetadata& metadata,
        std::uint64_t chunks_processed,
        const herculoids::domain::CancellationToken* cancellation) override {
      token_.cancel("Interrupção abrupta durante finalização");
      return inner_->commit(metadata, chunks_processed, cancellation);
    }

    void abort() noexcept override { inner_->abort(); }

   private:
    std::unique_ptr<herculoids::domain::ISessionWriter> inner_;
    herculoids::domain::CancellationToken& token_;
  };

  herculoids::domain::ISessionRepository& inner_;
  herculoids::domain::CancellationToken& token_;
};

TEST(AcceptanceHC003Test, CooperativeCancellationDuringReadWritePreservesDiagnosticsAndCleansStaging) {
  TempDirGuard tmp("cancel_midstream");
  const auto out_root = tmp.path() / "sessions";
  const auto diag_dir = tmp.path() / "diagnostics";

  herculoids::domain::CancellationToken token;
  CancellingSampleSource source(100, 2, token);  // cancela após o 2º bloco
  herculoids::infrastructure::SigMfSessionRepository repo;
  herculoids::infrastructure::DefaultSessionIdGenerator id_gen;
  herculoids::application::ReplaySessionService service(source, repo, id_gen);

  herculoids::domain::ReplayRequest req;
  req.output_root = out_root;
  req.session_id = "cancelled-session";
  req.sample_rate_hz = 8000.0;
  req.chunk_samples = 10;
  req.diagnostics_dir = diag_dir;

  EXPECT_THROW(
      {
        try {
          (void)service.execute(req, &token);
        } catch (const herculoids::domain::CaptureException& ex) {
          EXPECT_EQ(ex.code(), herculoids::domain::ErrorCode::Cancelled);
          throw;
        }
      },
      herculoids::domain::CaptureException);

  // Sessão incompleta não pode ser promovida e staging/lock devem ter sido limpos
  EXPECT_FALSE(std::filesystem::exists(out_root / "cancelled-session"));
  std::size_t out_entries = 0;
  for (const auto& e : std::filesystem::directory_iterator(out_root)) {
    (void)e;
    ++out_entries;
  }
  EXPECT_EQ(out_entries, 0U);

  // Registro de diagnóstico deve existir indicando estado terminal "cancelled"
  const auto diag_file = diag_dir / "cancelled-session.diagnostic.json";
  ASSERT_TRUE(std::filesystem::exists(diag_file));
  std::ifstream in(diag_file);
  const auto diag = nlohmann::json::parse(in);
  EXPECT_EQ(diag["terminal_state"], "cancelled");
  EXPECT_EQ(diag["session_id"], "cancelled-session");
  EXPECT_FALSE(diag["error_reason"].is_null());
}

TEST(AcceptanceHC003Test, InterruptionDuringFinalizationDoesNotPromoteSession) {
  TempDirGuard tmp("interrupt_finalize");
  const auto out_root = tmp.path() / "sessions";
  const auto diag_dir = tmp.path() / "diagnostics";
  const auto fixture =
      std::filesystem::path(HERCULOIDS_FIXTURES_DIR) / "tone_pos2000hz_8ksps_cu8.iq";

  herculoids::domain::CancellationToken token;
  herculoids::infrastructure::FileIqSampleSource source(fixture);
  herculoids::infrastructure::SigMfSessionRepository real_repo;
  FinalizeInterruptingRepository repo(real_repo, token);
  herculoids::infrastructure::DefaultSessionIdGenerator id_gen;
  herculoids::application::ReplaySessionService service(source, repo, id_gen);

  herculoids::domain::ReplayRequest req;
  req.output_root = out_root;
  req.session_id = "interrupted-session";
  req.sample_rate_hz = 8000.0;
  req.diagnostics_dir = diag_dir;

  EXPECT_THROW(
      {
        try {
          (void)service.execute(req, &token);
        } catch (const herculoids::domain::CaptureException& ex) {
          EXPECT_EQ(ex.code(), herculoids::domain::ErrorCode::Interrupted);
          throw;
        }
      },
      herculoids::domain::CaptureException);

  EXPECT_FALSE(std::filesystem::exists(out_root / "interrupted-session"));

  const auto diag_file = diag_dir / "interrupted-session.diagnostic.json";
  ASSERT_TRUE(std::filesystem::exists(diag_file));
  std::ifstream in(diag_file);
  const auto diag = nlohmann::json::parse(in);
  EXPECT_EQ(diag["terminal_state"], "interrupted");
}

TEST(AcceptanceHC003Test, RejectsInsufficientDiskSpaceBeforeWriting) {
  TempDirGuard tmp("disk_full");
  const auto out_root = tmp.path() / "sessions";
  const auto diag_dir = tmp.path() / "diagnostics";
  const auto fixture =
      std::filesystem::path(HERCULOIDS_FIXTURES_DIR) / "tone_pos2000hz_8ksps_cu8.iq";

  herculoids::infrastructure::FileIqSampleSource source(fixture);
  herculoids::infrastructure::SigMfSessionRepository repo;
  herculoids::infrastructure::DefaultSessionIdGenerator id_gen;
  FixedDiskSpaceProvider tiny_disk(512U);  // Menor que min_free_disk_bytes padrão (1 MiB)
  herculoids::application::ReplaySessionService service(source, repo, id_gen, &tiny_disk);

  herculoids::domain::ReplayRequest req;
  req.output_root = out_root;
  req.session_id = "disk-full-session";
  req.sample_rate_hz = 8000.0;
  req.diagnostics_dir = diag_dir;

  EXPECT_THROW(
      {
        try {
          (void)service.execute(req);
        } catch (const herculoids::domain::CaptureException& ex) {
          EXPECT_EQ(ex.code(), herculoids::domain::ErrorCode::InsufficientDiskSpace);
          throw;
        }
      },
      herculoids::domain::CaptureException);

  EXPECT_FALSE(std::filesystem::exists(out_root / "disk-full-session"));
}

TEST(AcceptanceHC003Test, EnforcesMemoryBufferBlockSegmentAndSessionLimits) {
  TempDirGuard tmp("limits");
  const auto fixture =
      std::filesystem::path(HERCULOIDS_FIXTURES_DIR) / "tone_pos2000hz_8ksps_cu8.iq";
  herculoids::infrastructure::SigMfSessionRepository repo;
  herculoids::infrastructure::DefaultSessionIdGenerator id_gen;

  // 1) chunk_samples acima de max_chunk_samples
  {
    herculoids::infrastructure::FileIqSampleSource src(fixture);
    herculoids::application::ReplaySessionService service(src, repo, id_gen);
    herculoids::domain::ReplayRequest req;
    req.output_root = tmp.path();
    req.session_id = "limit-chunk";
    req.sample_rate_hz = 8000.0;
    req.chunk_samples = 16;
    req.limits.max_chunk_samples = 8;
    EXPECT_THROW(
        {
          try {
            (void)service.execute(req);
          } catch (const herculoids::domain::CaptureException& ex) {
            EXPECT_EQ(ex.code(), herculoids::domain::ErrorCode::LimitExceeded);
            throw;
          }
        },
        herculoids::domain::CaptureException);
  }

  // 2) buffer em memória acima de max_buffer_bytes
  {
    herculoids::infrastructure::FileIqSampleSource src(fixture);
    herculoids::application::ReplaySessionService service(src, repo, id_gen);
    herculoids::domain::ReplayRequest req;
    req.output_root = tmp.path();
    req.session_id = "limit-buffer";
    req.sample_rate_hz = 8000.0;
    req.chunk_samples = 8;  // 16 bytes
    req.limits.max_buffer_bytes = 8;
    EXPECT_THROW(
        {
          try {
            (void)service.execute(req);
          } catch (const herculoids::domain::CaptureException& ex) {
            EXPECT_EQ(ex.code(), herculoids::domain::ErrorCode::LimitExceeded);
            throw;
          }
        },
        herculoids::domain::CaptureException);
  }

  // 3) sessão excedendo max_session_samples (8 amostras na fixture > limite 4)
  {
    herculoids::infrastructure::FileIqSampleSource src(fixture);
    herculoids::application::ReplaySessionService service(src, repo, id_gen);
    herculoids::domain::ReplayRequest req;
    req.output_root = tmp.path();
    req.session_id = "limit-session";
    req.sample_rate_hz = 8000.0;
    req.chunk_samples = 2;
    req.limits.max_session_samples = 4U;
    EXPECT_THROW(
        {
          try {
            (void)service.execute(req);
          } catch (const herculoids::domain::CaptureException& ex) {
            EXPECT_EQ(ex.code(), herculoids::domain::ErrorCode::LimitExceeded);
            throw;
          }
        },
        herculoids::domain::CaptureException);
    EXPECT_FALSE(std::filesystem::exists(tmp.path() / "limit-session"));
  }
}

TEST(AcceptanceHC003Test, ConcurrentPublicationSameSessionIdAllowsExactlyOneAndKeepsIntegrity) {
  TempDirGuard tmp("concurrent");
  const auto out_root = tmp.path() / "sessions";
  std::filesystem::create_directories(out_root);

  // Cria arquivo sintético de 512 KiB (262144 amostras) para sobrepor as duas threads no tempo
  const auto synth_input = tmp.path() / "synth.iq";
  {
    std::ofstream out(synth_input, std::ios::binary);
    std::vector<std::uint8_t> block(65536, 0x80U);
    for (int i = 0; i < 8; ++i) {
      out.write(reinterpret_cast<const char*>(block.data()),
                static_cast<std::streamsize>(block.size()));
    }
  }

  std::atomic<int> successes{0};
  std::atomic<int> conflicts{0};
  std::atomic<bool> start_flag{false};

  auto worker = [&]() {
    while (!start_flag.load(std::memory_order_acquire)) {
      std::this_thread::yield();
    }
    try {
      herculoids::infrastructure::FileIqSampleSource src(synth_input);
      herculoids::infrastructure::SigMfSessionRepository repo;
      herculoids::infrastructure::DefaultSessionIdGenerator id_gen;
      herculoids::application::ReplaySessionService service(src, repo, id_gen);

      herculoids::domain::ReplayRequest req;
      req.output_root = out_root;
      req.session_id = "race-session";
      req.sample_rate_hz = 2400000.0;
      req.chunk_samples = 4096;
      (void)service.execute(req);
      ++successes;
    } catch (const herculoids::domain::CaptureException& ex) {
      if (ex.code() == herculoids::domain::ErrorCode::SessionLockConflict ||
          ex.code() == herculoids::domain::ErrorCode::SessionAlreadyExists) {
        ++conflicts;
      }
    }
  };

  std::thread t1(worker);
  std::thread t2(worker);
  start_flag.store(true, std::memory_order_release);
  t1.join();
  t2.join();

  EXPECT_EQ(successes.load(), 1);
  EXPECT_EQ(conflicts.load(), 1);

  // A sessão vencedora deve passar integralmente pelo verificador SigMF + capture/1
  herculoids::infrastructure::SigMfSessionVerifier verifier;
  const auto report = verifier.verify(out_root / "race-session");
  EXPECT_TRUE(report.valid);
  EXPECT_EQ(report.total_bytes, 512U * 1024U);
}

TEST(AcceptanceHC003Test, PreviousSessionsRemainIntactAfterFailedOrCancelledRuns) {
  TempDirGuard tmp("intact_prev");
  const auto out_root = tmp.path() / "sessions";
  const auto fixture =
      std::filesystem::path(HERCULOIDS_FIXTURES_DIR) / "tone_pos2000hz_8ksps_cu8.iq";

  // Publica sessão anterior válida
  {
    herculoids::infrastructure::FileIqSampleSource src(fixture);
    herculoids::infrastructure::SigMfSessionRepository repo;
    herculoids::infrastructure::DefaultSessionIdGenerator id_gen;
    herculoids::application::ReplaySessionService service(src, repo, id_gen);

    herculoids::domain::ReplayRequest req;
    req.output_root = out_root;
    req.session_id = "existing-valid";
    req.sample_rate_hz = 8000.0;
    const auto summary = service.execute(req);
    EXPECT_EQ(summary.diagnostics.terminal_state, herculoids::domain::SessionState::Completed);
    EXPECT_GE(summary.diagnostics.duration_ms, 0.0);
    EXPECT_FALSE(summary.diagnostics.ingestion_started_utc.empty());
  }

  // Executa nova sessão que é cancelada no mesmo out_root
  {
    herculoids::domain::CancellationToken token;
    token.cancel("Cancelamento prévio");
    herculoids::infrastructure::FileIqSampleSource src(fixture);
    herculoids::infrastructure::SigMfSessionRepository repo;
    herculoids::infrastructure::DefaultSessionIdGenerator id_gen;
    herculoids::application::ReplaySessionService service(src, repo, id_gen);

    herculoids::domain::ReplayRequest req;
    req.output_root = out_root;
    req.session_id = "new-cancelled";
    req.sample_rate_hz = 8000.0;
    EXPECT_THROW((void)service.execute(req, &token), herculoids::domain::CaptureException);
  }

  // Sessão anterior permanece 100% íntegra
  herculoids::infrastructure::SigMfSessionVerifier verifier;
  const auto report = verifier.verify(out_root / "existing-valid");
  EXPECT_TRUE(report.valid);
  EXPECT_EQ(report.total_samples, 8U);
}

}  // namespace
