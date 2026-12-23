#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "herculoids/domain/operational_limits.hpp"
#include "herculoids/domain/sample_format.hpp"
#include "herculoids/domain/session_state.hpp"

namespace herculoids::domain {

inline constexpr const char* kAppVersion = "0.7.0";
inline constexpr const char* kContractVersion = "capture/1";
inline constexpr const char* kProvisionalContractVersion = "0.1.0-provisional";
inline constexpr const char* kSigMfVersion = "1.2.0";
inline constexpr const char* kRecorderName = "herculoids-capture/0.7.0";
inline constexpr std::size_t kDefaultChunkSamples = 4096U;

/**
 * @brief Coordenadas opcionais de apontamento da antena quando conhecidas.
 */
struct Pointing {
  std::optional<double> ra_deg;
  std::optional<double> dec_deg;
  std::optional<double> az_deg;
  std::optional<double> el_deg;
  std::optional<std::string> frame;
};

/**
 * @brief Digests criptográficos (SHA-256 e SHA-512) sobre o fluxo contíguo de amostras da sessão.
 */
struct IntegrityInfo {
  std::string algorithm = "sha256";
  std::string recording_data_sha256;
  std::string recording_data_sha512;
};

/**
 * @brief Metadados e integridade de um segmento individual persistido em formato SigMF.
 */
struct SegmentSummary {
  std::uint64_t index = 0;
  std::string name;
  std::string data_file;
  std::string meta_file;
  std::uint64_t session_sample_offset = 0;
  std::uint64_t sample_count = 0;
  std::uint64_t byte_count = 0;
  std::string sha256;
  std::string sha512;
};

/**
 * @brief Metadados científicos e de contrato associados a uma sessão.
 *
 * Campos de observação desconhecidos (utc_start, center_frequency_hz, gain_db, pointing)
 * devem permanecer std::nullopt para jamais inventar valores de hardware ou aquisição.
 */
struct SessionMetadata {
  std::string contract_version = kContractVersion;
  std::string session_id;
  std::string source_kind = "file_iq";
  SampleFormat format = SampleFormat::Cu8;
  double sample_rate_hz = 0.0;
  std::optional<std::string> utc_start;
  std::optional<double> center_frequency_hz;
  std::optional<double> gain_db;
  std::optional<Pointing> pointing;
  std::optional<std::string> description;
};

/**
 * @brief Métricas operacionais de ingestão coletadas com relógio monotônico e UTC de evento.
 *
 * Os timestamps ingestion_started_utc e ingestion_finished_utc registram exclusivamente o
 * processamento local de ingestão, nunca substituindo o utc_start real da observação.
 */
struct SessionDiagnostics {
  SessionState terminal_state = SessionState::Completed;
  std::string ingestion_started_utc;
  std::string ingestion_finished_utc;
  double duration_ms = 0.0;
  double throughput_samples_per_sec = 0.0;
  double throughput_mebibytes_per_sec = 0.0;
  std::uint64_t samples_processed = 0;
  std::uint64_t bytes_processed = 0;
  std::uint64_t chunks_processed = 0;
  std::uint64_t segment_count = 0;
  /// Contagem de amostras não finitas (NaN/Inf) observadas em cf32_le sem alterar bytes brutos.
  std::uint64_t non_finite_samples = 0;
  std::optional<std::string> error_reason;
};

/**
 * @brief Resumo consolidado de uma sessão publicada com sucesso.
 */
struct SessionSummary {
  SessionMetadata metadata;
  std::uint64_t total_samples = 0;
  std::uint64_t total_bytes = 0;
  std::uint64_t chunks_processed = 0;
  IntegrityInfo integrity;
  std::vector<SegmentSummary> segments;
  std::optional<std::string> collection_file;
  std::string status = "completed";
  std::filesystem::path session_dir;
  SessionDiagnostics diagnostics;
};

/**
 * @brief Parâmetros de entrada do caso de uso de replay de arquivo I/Q para sessão local.
 */
struct ReplayRequest {
  std::filesystem::path output_root;
  std::optional<std::string> session_id;
  double sample_rate_hz = 0.0;
  std::size_t chunk_samples = kDefaultChunkSamples;
  std::optional<std::uint64_t> segment_samples;
  std::optional<std::string> utc_start;
  std::optional<double> center_frequency_hz;
  std::optional<double> gain_db;
  std::optional<Pointing> pointing;
  std::optional<std::string> description;
  OperationalLimits limits;
  std::optional<std::filesystem::path> diagnostics_dir;
  /// Versão do contrato de manifesto (padrão "capture/1"; "0.1.0-provisional" opt-in single-segment).
  std::string contract_version = kContractVersion;
};

/**
 * @brief Relatório estruturado produzido pela verificação de integridade de uma sessão.
 */
struct VerificationReport {
  bool valid = false;
  std::string session_id;
  std::string contract_version;
  std::uint64_t segment_count = 0;
  std::uint64_t total_samples = 0;
  std::uint64_t total_bytes = 0;
  std::vector<std::string> errors;
};

}  // namespace herculoids::domain
