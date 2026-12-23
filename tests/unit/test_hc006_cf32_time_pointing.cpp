#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "herculoids/application/replay_session_service.hpp"
#include "herculoids/domain/capture_error.hpp"
#include "herculoids/domain/sample_format.hpp"
#include "herculoids/domain/time_validation.hpp"
#include "herculoids/infrastructure/file_iq_sample_source.hpp"
#include "herculoids/infrastructure/sigmf_session_repository.hpp"
#include "herculoids/infrastructure/sigmf_session_verifier.hpp"
#include "herculoids/infrastructure/system_clock.hpp"
#include "herculoids/presentation/cli_parser.hpp"

namespace {

class TempDirGuard {
 public:
  explicit TempDirGuard(const std::string& name)
      : path_(std::filesystem::temp_directory_path() / ("herculoids_hc006_" + name)) {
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

void append_f32_le(std::vector<std::uint8_t>& out, float value) {
  std::uint32_t bits = 0;
  std::memcpy(&bits, &value, sizeof(float));
  out.push_back(static_cast<std::uint8_t>(bits & 0xFFU));
  out.push_back(static_cast<std::uint8_t>((bits >> 8U) & 0xFFU));
  out.push_back(static_cast<std::uint8_t>((bits >> 16U) & 0xFFU));
  out.push_back(static_cast<std::uint8_t>((bits >> 24U) & 0xFFU));
}

std::vector<std::uint8_t> read_all(const std::filesystem::path& p) {
  std::ifstream in(p, std::ios::binary);
  return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(in),
                                   std::istreambuf_iterator<char>());
}

TEST(HC006Cf32LeTest, ReplaysMultiSegmentPreservingExactBytesEndiannessAndNonFiniteCount) {
  TempDirGuard tmp("cf32_multi");
  const auto input = tmp.path() / "tone_cf32.iq";

  // 8 amostras complexas cf32_le (64 bytes), incluindo 1 amostra com NaN e 1 com +Inf
  std::vector<std::uint8_t> raw;
  const std::vector<std::pair<float, float>> samples = {
      {1.0F, 0.0F},
      {0.0F, 1.0F},
      {-1.0F, 0.0F},
      {0.0F, -1.0F},
      {0.5F, -0.25F},
      {std::numeric_limits<float>::quiet_NaN(), 0.0F},
      {0.0F, std::numeric_limits<float>::infinity()},
      {-0.75F, 0.125F},
  };
  for (const auto& [i_val, q_val] : samples) {
    append_f32_le(raw, i_val);
    append_f32_le(raw, q_val);
  }
  ASSERT_EQ(raw.size(), 64U);

  {
    std::ofstream out(input, std::ios::binary);
    out.write(reinterpret_cast<const char*>(raw.data()), static_cast<std::streamsize>(raw.size()));
  }

  herculoids::infrastructure::FileIqSampleSource src(input,
                                                     herculoids::domain::SampleFormat::Cf32Le);
  herculoids::infrastructure::SigMfSessionRepository repo;
  herculoids::infrastructure::DefaultSessionIdGenerator id_gen;
  herculoids::application::ReplaySessionService service(src, repo, id_gen);

  herculoids::domain::ReplayRequest req;
  req.output_root = tmp.path() / "sessions";
  req.session_id = "cf32-multi-01";
  req.sample_rate_hz = 8000.0;
  req.chunk_samples = 3;     // cruza fronteira de segmento
  req.segment_samples = 3U;  // 3 + 3 + 2 amostras = 24 + 24 + 16 bytes

  const auto summary = service.execute(req);
  EXPECT_EQ(summary.metadata.format, herculoids::domain::SampleFormat::Cf32Le);
  EXPECT_EQ(summary.total_samples, 8U);
  EXPECT_EQ(summary.total_bytes, 64U);
  EXPECT_EQ(summary.segments.size(), 3U);
  // Política HC-006: contabiliza NaN/Inf sem alterar os bytes brutos
  EXPECT_EQ(summary.diagnostics.non_finite_samples, 2U);

  // Recomposição exata dos 64 bytes originais (endianness e NaN/Inf preservados bit a bit)
  std::vector<std::uint8_t> reconstructed;
  for (const auto& seg : summary.segments) {
    const auto part = read_all(summary.session_dir / seg.data_file);
    reconstructed.insert(reconstructed.end(), part.begin(), part.end());
  }
  EXPECT_EQ(reconstructed, raw);

  // Verificador SigMF + capture/1 deve aprovar cf32_le
  herculoids::infrastructure::SigMfSessionVerifier verifier;
  const auto report = verifier.verify(summary.session_dir);
  EXPECT_TRUE(report.valid);
  EXPECT_EQ(report.total_samples, 8U);
  EXPECT_EQ(report.total_bytes, 64U);
}

TEST(HC006Cf32LeTest, DetectsTruncatedCf32LeNotMultipleOf8Bytes) {
  TempDirGuard tmp("cf32_trunc");
  const auto input = tmp.path() / "trunc_cf32.iq";
  {
    std::ofstream out(input, std::ios::binary);
    const std::vector<std::uint8_t> bad(12, 0x00U);  // 1.5 amostras cf32_le
    out.write(reinterpret_cast<const char*>(bad.data()), static_cast<std::streamsize>(bad.size()));
  }

  herculoids::infrastructure::FileIqSampleSource src(input,
                                                     herculoids::domain::SampleFormat::Cf32Le);
  herculoids::infrastructure::SigMfSessionRepository repo;
  herculoids::infrastructure::DefaultSessionIdGenerator id_gen;
  herculoids::application::ReplaySessionService service(src, repo, id_gen);

  herculoids::domain::ReplayRequest req;
  req.output_root = tmp.path() / "sessions";
  req.session_id = "cf32-bad";
  req.sample_rate_hz = 8000.0;

  EXPECT_THROW(
      {
        try {
          (void)service.execute(req);
        } catch (const herculoids::domain::CaptureException& ex) {
          EXPECT_EQ(ex.code(), herculoids::domain::ErrorCode::TruncatedSample);
          throw;
        }
      },
      herculoids::domain::CaptureException);
}

TEST(HC006TimeValidationTest, ValidatesAndNormalizesRfc3339Utc) {
  EXPECT_EQ(herculoids::domain::validate_and_normalize_rfc3339_utc("2026-12-23T14:00:00Z"),
            "2026-12-23T14:00:00Z");
  EXPECT_EQ(herculoids::domain::validate_and_normalize_rfc3339_utc("2026-12-23T11:00:00.125-03:00"),
            "2026-12-23T14:00:00.125Z");
  EXPECT_EQ(herculoids::domain::validate_and_normalize_rfc3339_utc("2024-02-29T23:30:00-01:00"),
            "2024-03-01T00:30:00Z");

  // Entradas inválidas devem ser rejeitadas
  for (const char* bad : {
           "",
           "2026-12-23",
           "2026-12-23 14:00:00Z",
           "2026-12-23T14:00:00",
           "2026-02-29T12:00:00Z",  // 2026 não é bissexto
           "2026-13-01T00:00:00Z",
           "2026-12-23T24:00:00Z",
           "2026-12-23T14:00:00+25:00",
           "2026-12-23T14:00:00.Z",
           "2026-12-23T14:00:00Zextra",
       }) {
    EXPECT_THROW((void)herculoids::domain::validate_and_normalize_rfc3339_utc(bad),
                 herculoids::domain::CaptureException)
        << "Should reject: " << bad;
  }
}

TEST(HC006PointingTest, PersistsValidPointingAndRejectsOutOfRangeCoordinates) {
  TempDirGuard tmp("pointing");
  const auto fixture =
      std::filesystem::path(HERCULOIDS_FIXTURES_DIR) / "tone_pos2000hz_8ksps_cu8.iq";
  herculoids::infrastructure::SigMfSessionRepository repo;
  herculoids::infrastructure::DefaultSessionIdGenerator id_gen;

  // Apontamento AltAz válido (sem inventar RA/Dec)
  {
    herculoids::infrastructure::FileIqSampleSource src(fixture);
    herculoids::application::ReplaySessionService service(src, repo, id_gen);
    herculoids::domain::ReplayRequest req;
    req.output_root = tmp.path();
    req.session_id = "pointing-valid";
    req.sample_rate_hz = 8000.0;
    req.utc_start = "2026-12-23T11:00:00-03:00";
    req.pointing = herculoids::domain::Pointing{
        .ra_deg = std::nullopt,
        .dec_deg = std::nullopt,
        .az_deg = 180.5,
        .el_deg = 45.25,
        .frame = "AltAz",
    };

    const auto summary = service.execute(req);
    std::ifstream in(summary.session_dir / "manifest.json");
    const auto manifest = nlohmann::json::parse(in);
    EXPECT_EQ(manifest["utc_start"], "2026-12-23T14:00:00Z");
    EXPECT_DOUBLE_EQ(manifest["pointing"]["az_deg"].get<double>(), 180.5);
    EXPECT_DOUBLE_EQ(manifest["pointing"]["el_deg"].get<double>(), 45.25);
    EXPECT_EQ(manifest["pointing"]["frame"], "AltAz");
    EXPECT_TRUE(manifest["pointing"]["ra_deg"].is_null());
    EXPECT_TRUE(manifest["pointing"]["dec_deg"].is_null());
  }

  // Elevação fora de [-90, 90] deve falhar
  {
    herculoids::infrastructure::FileIqSampleSource src(fixture);
    herculoids::application::ReplaySessionService service(src, repo, id_gen);
    herculoids::domain::ReplayRequest req;
    req.output_root = tmp.path();
    req.session_id = "pointing-invalid";
    req.sample_rate_hz = 8000.0;
    req.pointing = herculoids::domain::Pointing{
        .ra_deg = std::nullopt,
        .dec_deg = std::nullopt,
        .az_deg = 90.0,
        .el_deg = 95.0,
        .frame = "AltAz",
    };
    EXPECT_THROW((void)service.execute(req), herculoids::domain::CaptureException);
  }

  // Combinações incoerentes de referencial e coordenadas devem ser rejeitadas
  const std::vector<herculoids::domain::Pointing> incoherent = {
      {.ra_deg = 120.0, .dec_deg = 10.0, .az_deg = std::nullopt, .el_deg = std::nullopt, .frame = "AltAz"},
      {.ra_deg = std::nullopt, .dec_deg = std::nullopt, .az_deg = 90.0, .el_deg = 45.0, .frame = "ICRS"},
      {.ra_deg = std::nullopt, .dec_deg = std::nullopt, .az_deg = 90.0, .el_deg = 45.0, .frame = "J2000"},
      {.ra_deg = 120.0, .dec_deg = 10.0, .az_deg = std::nullopt, .el_deg = std::nullopt, .frame = "Galactic"},
      {.ra_deg = 120.0, .dec_deg = std::nullopt, .az_deg = 90.0, .el_deg = std::nullopt, .frame = std::nullopt},
  };
  for (std::size_t i = 0; i < incoherent.size(); ++i) {
    herculoids::infrastructure::FileIqSampleSource src(fixture);
    herculoids::application::ReplaySessionService service(src, repo, id_gen);
    herculoids::domain::ReplayRequest req;
    req.output_root = tmp.path();
    req.session_id = "pointing-bad-frame-" + std::to_string(i);
    req.sample_rate_hz = 8000.0;
    req.pointing = incoherent[i];
    EXPECT_THROW((void)service.execute(req), herculoids::domain::CaptureException)
        << "Should reject incoherent pointing case " << i;
  }
}

TEST(HC006CliTest, ParsesFormatAndPointingFlags) {
  const std::vector<const char*> args = {
      "herculoids-capture", "replay",    "-i",         "in.iq",  "-o",
      "out",                "-r",        "8000",       "-f",     "cf32_le",
      "--az-deg",           "120.0",     "--el-deg",   "30.0",   "--pointing-frame",
      "AltAz",
  };
  const auto opts =
      herculoids::presentation::parse_cli_args(static_cast<int>(args.size()), args.data());
  EXPECT_EQ(opts.format, herculoids::domain::SampleFormat::Cf32Le);
  ASSERT_TRUE(opts.pointing.has_value());
  EXPECT_DOUBLE_EQ(*opts.pointing->az_deg, 120.0);
  EXPECT_DOUBLE_EQ(*opts.pointing->el_deg, 30.0);
  EXPECT_EQ(*opts.pointing->frame, "AltAz");
}

}  // namespace
