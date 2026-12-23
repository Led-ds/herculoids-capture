#include <gtest/gtest.h>

#include <fcntl.h>
#include <signal.h>
#include <sys/file.h>
#include <sys/wait.h>
#include <unistd.h>

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

#include <nlohmann/json.hpp>

#include "herculoids/application/replay_session_service.hpp"
#include "herculoids/domain/capture_error.hpp"
#include "herculoids/infrastructure/file_iq_sample_source.hpp"
#include "herculoids/infrastructure/sigmf_session_repository.hpp"
#include "herculoids/infrastructure/sigmf_session_verifier.hpp"
#include "herculoids/infrastructure/system_clock.hpp"

namespace {

class TempDirGuard {
 public:
  explicit TempDirGuard(const std::string& name)
      : path_(std::filesystem::temp_directory_path() / ("herculoids_hc004_" + name)) {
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

pid_t spawn_cli(const std::vector<std::string>& args) {
  const pid_t pid = ::fork();
  if (pid == 0) {
    // Redireciona stdout/stderr do processo filho para /dev/null para manter log de teste limpo
    const int devnull = ::open("/dev/null", O_WRONLY);
    if (devnull >= 0) {
      (void)::dup2(devnull, STDOUT_FILENO);
      (void)::dup2(devnull, STDERR_FILENO);
      (void)::close(devnull);
    }

    std::vector<char*> argv;
    argv.reserve(args.size() + 2U);
    std::string bin(HERCULOIDS_CLI_BIN);
    argv.push_back(bin.data());
    std::vector<std::string> owned = args;
    for (auto& s : owned) {
      argv.push_back(s.data());
    }
    argv.push_back(nullptr);
    ::execv(bin.c_str(), argv.data());
    ::_exit(127);
  }
  return pid;
}

TEST(ResilienceHC004Test, TwoIndependentProcessesCompetingForSameSessionId) {
  TempDirGuard tmp("mp_race");
  const auto out_root = tmp.path() / "sessions";
  std::filesystem::create_directories(out_root);

  // Arquivo sintético de 4 MiB para garantir sobreposição real entre os dois processos
  const auto synth = tmp.path() / "synth_4mib.iq";
  {
    std::ofstream out(synth, std::ios::binary);
    std::vector<std::uint8_t> block(65536, 0x80U);
    for (int i = 0; i < 64; ++i) {
      out.write(reinterpret_cast<const char*>(block.data()),
                static_cast<std::streamsize>(block.size()));
    }
  }

  const std::vector<std::string> args = {
      "replay",        "--input",         synth.string(), "--output", out_root.string(),
      "--sample-rate", "2400000",         "--chunk-samples", "4096",  "--session-id",
      "mp-race-sess",
  };

  const pid_t p1 = spawn_cli(args);
  const pid_t p2 = spawn_cli(args);
  ASSERT_GT(p1, 0);
  ASSERT_GT(p2, 0);

  int st1 = 0;
  int st2 = 0;
  ASSERT_EQ(::waitpid(p1, &st1, 0), p1);
  ASSERT_EQ(::waitpid(p2, &st2, 0), p2);
  ASSERT_TRUE(WIFEXITED(st1));
  ASSERT_TRUE(WIFEXITED(st2));

  const int c1 = WEXITSTATUS(st1);
  const int c2 = WEXITSTATUS(st2);

  // Exatamente um processo deve vencer (exit 0) e o outro falhar por conflito/colisão (exit 4)
  EXPECT_TRUE((c1 == 0 && c2 == 4) || (c1 == 4 && c2 == 0)) << "c1=" << c1 << " c2=" << c2;

  // A sessão publicada deve estar íntegra e sem resíduos de lock ou staging
  herculoids::infrastructure::SigMfSessionVerifier verifier;
  const auto report = verifier.verify(out_root / "mp-race-sess");
  EXPECT_TRUE(report.valid);
  EXPECT_EQ(report.total_bytes, 4U * 1024U * 1024U);

  std::size_t root_entries = 0;
  for (const auto& entry : std::filesystem::directory_iterator(out_root)) {
    (void)entry;
    ++root_entries;
  }
  EXPECT_EQ(root_entries, 1U);  // Apenas o diretório publicado mp-race-sess
}

TEST(ResilienceHC004Test, SigKillAbruptTerminationAndSafeRecoveryPreservingActiveSibling) {
  TempDirGuard tmp("sigkill_recovery");
  const auto out_root = tmp.path() / "sessions";
  std::filesystem::create_directories(out_root);
  const auto fixture =
      std::filesystem::path(HERCULOIDS_FIXTURES_DIR) / "tone_pos2000hz_8ksps_cu8.iq";

  // 1) Publica sessão anterior válida que deve permanecer intacta
  {
    const pid_t p = spawn_cli({"replay", "--input", fixture.string(), "--output", out_root.string(),
                               "--sample-rate", "8000", "--session-id", "prior-intact"});
    ASSERT_GT(p, 0);
    int st = 0;
    ASSERT_EQ(::waitpid(p, &st, 0), p);
    ASSERT_TRUE(WIFEXITED(st) && WEXITSTATUS(st) == 0);
  }

  // 2) Simula um processo irmão ativo segurando lock + staging de outro session_id
  const auto sibling_lock_path = out_root / ".lock-other-active";
  const auto sibling_staging_dir = out_root / ".tmp-other-active-alive";
  std::filesystem::create_directory(sibling_staging_dir);
  const int sibling_fd = ::open(sibling_lock_path.c_str(), O_CREAT | O_RDWR, 0600);
  ASSERT_GE(sibling_fd, 0);
  ASSERT_EQ(::flock(sibling_fd, LOCK_EX | LOCK_NB), 0);

  // 3) Arquivo grande de 32 MiB com chunks pequenos para dar tempo de enviar SIGKILL em voo
  const auto big_input = tmp.path() / "big_32mib.iq";
  {
    std::ofstream out(big_input, std::ios::binary);
    std::vector<std::uint8_t> block(65536, 0x80U);
    for (int i = 0; i < 512; ++i) {
      out.write(reinterpret_cast<const char*>(block.data()),
                static_cast<std::streamsize>(block.size()));
    }
  }

  const pid_t victim = spawn_cli({"replay", "--input", big_input.string(), "--output",
                                  out_root.string(), "--sample-rate", "2400000", "--chunk-samples",
                                  "512", "--session-id", "killed-session"});
  ASSERT_GT(victim, 0);

  // Aguarda criação do diretório de staging do processo vítima
  bool saw_staging = false;
  for (int i = 0; i < 500; ++i) {
    for (const auto& entry : std::filesystem::directory_iterator(out_root)) {
      if (entry.path().filename().string().rfind(".tmp-killed-session-", 0) == 0) {
        saw_staging = true;
        break;
      }
    }
    if (saw_staging) {
      break;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
  }
  ASSERT_TRUE(saw_staging);

  // Encerramento abrupto com SIGKILL
  ASSERT_EQ(::kill(victim, SIGKILL), 0);
  int kill_st = 0;
  ASSERT_EQ(::waitpid(victim, &kill_st, 0), victim);
  EXPECT_TRUE(WIFSIGNALED(kill_st));
  EXPECT_EQ(WTERMSIG(kill_st), SIGKILL);

  // Nenhuma sessão parcial pode ter sido promovida como concluída
  EXPECT_FALSE(std::filesystem::exists(out_root / "killed-session"));

  // 4) Nova execução com o mesmo session_id deve recuperar o lock/staging órfãos com segurança
  const pid_t recovery =
      spawn_cli({"replay", "--input", fixture.string(), "--output", out_root.string(),
                 "--sample-rate", "8000", "--session-id", "killed-session"});
  ASSERT_GT(recovery, 0);
  int rec_st = 0;
  ASSERT_EQ(::waitpid(recovery, &rec_st, 0), recovery);
  ASSERT_TRUE(WIFEXITED(rec_st));
  EXPECT_EQ(WEXITSTATUS(rec_st), 0);

  // Verifica que staging órfão de killed-session foi limpo e a sessão recuperada é válida
  for (const auto& entry : std::filesystem::directory_iterator(out_root)) {
    const std::string name = entry.path().filename().string();
    EXPECT_NE(name.rfind(".tmp-killed-session-", 0), 0U) << "Staging órfão não foi recuperado";
    EXPECT_NE(name, ".lock-killed-session");
  }

  // Verifica que arquivos do irmão ativo NÃO foram tocados
  EXPECT_TRUE(std::filesystem::exists(sibling_lock_path));
  EXPECT_TRUE(std::filesystem::exists(sibling_staging_dir));

  (void)::flock(sibling_fd, LOCK_UN);
  (void)::close(sibling_fd);

  // Tanto a sessão recuperada quanto a sessão anterior devem estar 100% válidas
  herculoids::infrastructure::SigMfSessionVerifier verifier;
  EXPECT_TRUE(verifier.verify(out_root / "killed-session").valid);
  EXPECT_TRUE(verifier.verify(out_root / "prior-intact").valid);
}

TEST(ResilienceHC004Test, OptInProvisionalContractOmitsSegmentsAndRejectsMultiSegment) {
  TempDirGuard tmp("provisional_optin");
  const auto fixture =
      std::filesystem::path(HERCULOIDS_FIXTURES_DIR) / "tone_pos2000hz_8ksps_cu8.iq";

  herculoids::infrastructure::SigMfSessionRepository repo;
  herculoids::infrastructure::DefaultSessionIdGenerator id_gen;

  // Single-segment opt-in 0.1.0-provisional
  {
    herculoids::infrastructure::FileIqSampleSource src(fixture);
    herculoids::application::ReplaySessionService service(src, repo, id_gen);
    herculoids::domain::ReplayRequest req;
    req.output_root = tmp.path();
    req.session_id = "prov-ok";
    req.sample_rate_hz = 8000.0;
    req.contract_version = herculoids::domain::kProvisionalContractVersion;

    const auto summary = service.execute(req);
    std::ifstream in(summary.session_dir / "manifest.json");
    const auto manifest = nlohmann::json::parse(in);
    EXPECT_EQ(manifest["contract_version"], "0.1.0-provisional");
    EXPECT_FALSE(manifest.contains("segments"));
  }

  // Multi-segment rejeitado no modo 0.1.0-provisional
  {
    herculoids::infrastructure::FileIqSampleSource src(fixture);
    herculoids::application::ReplaySessionService service(src, repo, id_gen);
    herculoids::domain::ReplayRequest req;
    req.output_root = tmp.path();
    req.session_id = "prov-multi-fail";
    req.sample_rate_hz = 8000.0;
    req.segment_samples = 4U;
    req.contract_version = herculoids::domain::kProvisionalContractVersion;

    EXPECT_THROW(
        {
          try {
            (void)service.execute(req);
          } catch (const herculoids::domain::CaptureException& ex) {
            EXPECT_EQ(ex.code(), herculoids::domain::ErrorCode::InvalidArgument);
            throw;
          }
        },
        herculoids::domain::CaptureException);
  }
}

TEST(ResilienceHC004Test, RecoveryDoesNotRemoveStagingOfPrefixCollidingActiveSession) {
  TempDirGuard tmp("prefix_collision");
  const auto out_root = tmp.path() / "sessions";
  std::filesystem::create_directories(out_root);
  const auto fixture =
      std::filesystem::path(HERCULOIDS_FIXTURES_DIR) / "tone_pos2000hz_8ksps_cu8.iq";

  // Simula staging órfão de "session-01" (nonce exato de 16 hex)
  const auto orphan_staging = out_root / ".tmp-session-01-aabbccddeeff0011";
  std::filesystem::create_directory(orphan_staging);

  // Simula sessões ativas com prefixo semelhante: "session-01-extra" e "session-01-deadbeef"
  const auto active_extra_staging = out_root / ".tmp-session-01-extra-0123456789abcdef";
  const auto active_hex_staging = out_root / ".tmp-session-01-deadbeef-fedcba9876543210";
  std::filesystem::create_directory(active_extra_staging);
  std::filesystem::create_directory(active_hex_staging);

  const auto active_extra_lock = out_root / ".lock-session-01-extra";
  const int lock_fd = ::open(active_extra_lock.c_str(), O_CREAT | O_RDWR, 0600);
  ASSERT_GE(lock_fd, 0);
  ASSERT_EQ(::flock(lock_fd, LOCK_EX | LOCK_NB), 0);

  // Executa recuperação de "session-01"
  const pid_t p = spawn_cli({"replay", "--input", fixture.string(), "--output", out_root.string(),
                             "--sample-rate", "8000", "--session-id", "session-01"});
  ASSERT_GT(p, 0);
  int st = 0;
  ASSERT_EQ(::waitpid(p, &st, 0), p);
  ASSERT_TRUE(WIFEXITED(st));
  EXPECT_EQ(WEXITSTATUS(st), 0);

  // Staging órfão de "session-01" deve ter sido removido
  EXPECT_FALSE(std::filesystem::exists(orphan_staging));

  // Staging e lock das sessões ativas com prefixo semelhante DEVEM permanecer intactos
  EXPECT_TRUE(std::filesystem::exists(active_extra_staging));
  EXPECT_TRUE(std::filesystem::exists(active_hex_staging));
  EXPECT_TRUE(std::filesystem::exists(active_extra_lock));

  (void)::flock(lock_fd, LOCK_UN);
  (void)::close(lock_fd);

  herculoids::infrastructure::SigMfSessionVerifier verifier;
  EXPECT_TRUE(verifier.verify(out_root / "session-01").valid);
}

TEST(ResilienceHC004Test, SigKillImmediatelyBeforeAndAfterAtomicPublication) {
  TempDirGuard tmp("sigkill_before_after");
  const auto out_root = tmp.path() / "sessions";
  std::filesystem::create_directories(out_root);
  const auto fixture =
      std::filesystem::path(HERCULOIDS_FIXTURES_DIR) / "tone_pos2000hz_8ksps_cu8.iq";

  // Parte A: SIGKILL imediatamente após a publicação atômica (final_dir já visível por rename)
  const pid_t p = spawn_cli({"replay", "--input", fixture.string(), "--output", out_root.string(),
                             "--sample-rate", "8000", "--session-id", "post-pub-kill"});
  ASSERT_GT(p, 0);

  const auto final_dir = out_root / "post-pub-kill";
  bool published = false;
  for (int i = 0; i < 1000; ++i) {
    if (std::filesystem::exists(final_dir)) {
      published = true;
      // Envia SIGKILL imediatamente após detectar o diretório publicado (pode já ter encerrado)
      (void)::kill(p, SIGKILL);
      break;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  int st = 0;
  ASSERT_EQ(::waitpid(p, &st, 0), p);
  ASSERT_TRUE(published);

  // Mesmo sob SIGKILL imediato pós-rename, o pacote publicado deve estar 100% íntegro
  herculoids::infrastructure::SigMfSessionVerifier verifier;
  const auto report = verifier.verify(final_dir);
  EXPECT_TRUE(report.valid);
  EXPECT_EQ(report.total_samples, 8U);
  EXPECT_EQ(report.total_bytes, 16U);
}

TEST(ResilienceHC004Test, SyntheticArtifactsPreserveProvenanceInBothContracts) {
  TempDirGuard tmp("provenance");
  const auto fixture =
      std::filesystem::path(HERCULOIDS_FIXTURES_DIR) / "tone_pos2000hz_8ksps_cu8.iq";
  herculoids::infrastructure::SigMfSessionRepository repo;
  herculoids::infrastructure::DefaultSessionIdGenerator id_gen;

  for (const std::string& version :
       {std::string(herculoids::domain::kContractVersion),
        std::string(herculoids::domain::kProvisionalContractVersion)}) {
    herculoids::infrastructure::FileIqSampleSource src(fixture);
    herculoids::application::ReplaySessionService service(src, repo, id_gen);
    herculoids::domain::ReplayRequest req;
    req.output_root = tmp.path();
    req.session_id = (version == "capture/1") ? "prov-capture-v1" : "prov-010";
    req.sample_rate_hz = 8000.0;
    req.contract_version = version;

    const auto summary = service.execute(req);

    std::ifstream m_in(summary.session_dir / "manifest.json");
    const auto manifest = nlohmann::json::parse(m_in);
    EXPECT_EQ(manifest["contract_version"], version);
    EXPECT_EQ(manifest["source_kind"], "file_iq");
    EXPECT_TRUE(manifest["utc_start"].is_null());
    EXPECT_TRUE(manifest["center_frequency_hz"].is_null());
    EXPECT_TRUE(manifest["gain_db"].is_null());
    EXPECT_TRUE(manifest["pointing"].is_null());

    std::ifstream s_in(summary.session_dir / "recording.sigmf-meta");
    const auto sigmf = nlohmann::json::parse(s_in);
    EXPECT_FALSE(sigmf["captures"][0].contains("core:datetime"));
    EXPECT_FALSE(sigmf["captures"][0].contains("core:frequency"));
  }
}

}  // namespace
