#include "herculoids/application/replay_session_service.hpp"

#include <chrono>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <limits>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "herculoids/domain/capture_error.hpp"
#include "herculoids/domain/path_security.hpp"
#include "herculoids/domain/session_state.hpp"
#include "herculoids/domain/time_validation.hpp"
#include "herculoids/infrastructure/system_clock.hpp"

namespace herculoids::application {

namespace {

void persist_diagnostic_record(const std::optional<std::filesystem::path>& diagnostics_dir,
                               const std::string& session_id,
                               const domain::SessionDiagnostics& diag) noexcept {
  if (!diagnostics_dir.has_value() || diagnostics_dir->empty()) {
    return;
  }
  try {
    std::error_code ec;
    std::filesystem::create_directories(*diagnostics_dir, ec);
    if (ec) {
      return;
    }
    const std::string safe_name =
        domain::is_safe_session_id(session_id) ? session_id : "invalid-session";
    const auto out_path = *diagnostics_dir / (safe_name + ".diagnostic.json");

    const nlohmann::json doc = {
        {"session_id", session_id},
        {"terminal_state", std::string(domain::to_string(diag.terminal_state))},
        {"ingestion_started_utc", diag.ingestion_started_utc},
        {"ingestion_finished_utc", diag.ingestion_finished_utc},
        {"duration_ms", diag.duration_ms},
        {"throughput_samples_per_sec", diag.throughput_samples_per_sec},
        {"throughput_mebibytes_per_sec", diag.throughput_mebibytes_per_sec},
        {"samples_processed", diag.samples_processed},
        {"bytes_processed", diag.bytes_processed},
        {"chunks_processed", diag.chunks_processed},
        {"segment_count", diag.segment_count},
        {"non_finite_samples", diag.non_finite_samples},
        {"error_reason", diag.error_reason.has_value() ? nlohmann::json(*diag.error_reason)
                                                       : nlohmann::json(nullptr)},
    };

    std::ofstream out(out_path, std::ios::binary | std::ios::trunc);
    if (out.is_open()) {
      out << doc.dump(2) << "\n";
      out.flush();
    }
  } catch (...) {
    // Registro de diagnóstico nunca deve mascarar a exceção primária ou impedir limpeza RAII.
  }
}

void validate_pointing(const domain::Pointing& p) {
  if (p.az_deg.has_value() && (!std::isfinite(*p.az_deg) || *p.az_deg < 0.0 || *p.az_deg >= 360.0)) {
    throw domain::CaptureException(domain::ErrorCode::InvalidArgument,
                                   "Apontamento az_deg deve ser finito no intervalo [0, 360).");
  }
  if (p.el_deg.has_value() && (!std::isfinite(*p.el_deg) || *p.el_deg < -90.0 || *p.el_deg > 90.0)) {
    throw domain::CaptureException(domain::ErrorCode::InvalidArgument,
                                   "Apontamento el_deg deve ser finito no intervalo [-90, 90].");
  }
  if (p.ra_deg.has_value() && (!std::isfinite(*p.ra_deg) || *p.ra_deg < 0.0 || *p.ra_deg >= 360.0)) {
    throw domain::CaptureException(domain::ErrorCode::InvalidArgument,
                                   "Apontamento ra_deg deve ser finito no intervalo [0, 360).");
  }
  if (p.dec_deg.has_value() && (!std::isfinite(*p.dec_deg) || *p.dec_deg < -90.0 || *p.dec_deg > 90.0)) {
    throw domain::CaptureException(domain::ErrorCode::InvalidArgument,
                                   "Apontamento dec_deg deve ser finito no intervalo [-90, 90].");
  }

  const bool has_horizontal = p.az_deg.has_value() || p.el_deg.has_value();
  const bool has_equatorial = p.ra_deg.has_value() || p.dec_deg.has_value();
  if (has_horizontal && has_equatorial) {
    throw domain::CaptureException(
        domain::ErrorCode::InvalidArgument,
        "Apontamento incoerente: não misture coordenadas horizontais (az/el) com equatoriais "
        "(ra/dec) na mesma sessão.");
  }

  if (p.frame.has_value()) {
    const auto& f = *p.frame;
    if (f != "AltAz" && f != "ICRS" && f != "J2000" && f != "Galactic") {
      throw domain::CaptureException(
          domain::ErrorCode::InvalidArgument,
          "Referencial de apontamento inválido: '" + f +
              "' (suportados: AltAz, ICRS, J2000, Galactic).");
    }
    if (f == "AltAz" && has_equatorial) {
      throw domain::CaptureException(
          domain::ErrorCode::InvalidArgument,
          "Apontamento incoerente: referencial 'AltAz' não aceita coordenadas ra_deg/dec_deg.");
    }
    if ((f == "ICRS" || f == "J2000") && has_horizontal) {
      throw domain::CaptureException(
          domain::ErrorCode::InvalidArgument,
          "Apontamento incoerente: referencial '" + f +
              "' não aceita coordenadas az_deg/el_deg.");
    }
    if (f == "Galactic" && (has_horizontal || has_equatorial)) {
      throw domain::CaptureException(
          domain::ErrorCode::InvalidArgument,
          "Apontamento incoerente: referencial 'Galactic' não aceita az/el nem ra/dec "
          "(coordenadas galácticas l/b ainda não modeladas).");
    }
  }
}

void finalize_diagnostics(domain::SessionDiagnostics& diag,
                          domain::SessionState terminal_state,
                          std::chrono::steady_clock::time_point start_mono,
                          std::uint64_t samples,
                          std::uint64_t bytes,
                          std::uint64_t chunks,
                          std::uint64_t segments,
                          std::optional<std::string> error_reason = std::nullopt) {
  const auto end_mono = std::chrono::steady_clock::now();
  const double duration_sec =
      std::chrono::duration<double>(end_mono - start_mono).count();

  diag.terminal_state = terminal_state;
  diag.ingestion_finished_utc = infrastructure::utc_now_iso8601();
  diag.duration_ms = duration_sec * 1000.0;
  diag.samples_processed = samples;
  diag.bytes_processed = bytes;
  diag.chunks_processed = chunks;
  diag.segment_count = segments;
  diag.error_reason = std::move(error_reason);

  if (duration_sec > 0.0) {
    diag.throughput_samples_per_sec = static_cast<double>(samples) / duration_sec;
    diag.throughput_mebibytes_per_sec =
        (static_cast<double>(bytes) / (1024.0 * 1024.0)) / duration_sec;
  }
}

}  // namespace

ReplaySessionService::ReplaySessionService(domain::ISampleSource& source,
                                           domain::ISessionRepository& repository,
                                           domain::ISessionIdGenerator& id_generator,
                                           const domain::IDiskSpaceProvider* disk_space)
    : source_(source),
      repository_(repository),
      id_generator_(id_generator),
      disk_space_(disk_space) {}

domain::SessionSummary ReplaySessionService::execute(
    const domain::ReplayRequest& request,
    const domain::CancellationToken* cancellation) {
  const auto start_mono = std::chrono::steady_clock::now();
  domain::SessionDiagnostics diagnostics;
  diagnostics.ingestion_started_utc = infrastructure::utc_now_iso8601();
  domain::SessionStateMachine state_machine(domain::SessionState::Created);

  if (request.output_root.empty()) {
    throw domain::CaptureException(domain::ErrorCode::InvalidArgument,
                                   "Output directory must not be empty.");
  }
  if (!std::isfinite(request.sample_rate_hz) || request.sample_rate_hz <= 0.0) {
    throw domain::CaptureException(domain::ErrorCode::InvalidArgument,
                                   "Sample rate must be a finite positive number (Hz).");
  }
  if (request.chunk_samples == 0U) {
    throw domain::CaptureException(domain::ErrorCode::InvalidArgument,
                                   "Chunk size must be at least 1 complex sample.");
  }
  if (request.limits.max_chunk_samples == 0U || request.limits.max_buffer_bytes == 0U ||
      request.limits.max_segment_samples == 0U) {
    throw domain::CaptureException(domain::ErrorCode::InvalidArgument,
                                   "Operational limits must be strictly positive.");
  }

  const std::size_t sample_bytes = domain::bytes_per_sample(source_.format());
  if (request.chunk_samples > request.limits.max_chunk_samples) {
    throw domain::CaptureException(
        domain::ErrorCode::LimitExceeded,
        "chunk_samples (" + std::to_string(request.chunk_samples) +
            ") exceeds operational limit max_chunk_samples (" +
            std::to_string(request.limits.max_chunk_samples) + ").");
  }
  if (request.chunk_samples > std::numeric_limits<std::size_t>::max() / sample_bytes ||
      request.chunk_samples * sample_bytes > request.limits.max_buffer_bytes) {
    throw domain::CaptureException(
        domain::ErrorCode::LimitExceeded,
        "Requested buffer size (" + std::to_string(request.chunk_samples * sample_bytes) +
            " bytes) exceeds operational limit max_buffer_bytes (" +
            std::to_string(request.limits.max_buffer_bytes) + " bytes).");
  }

  if (request.segment_samples.has_value()) {
    if (*request.segment_samples == 0U) {
      throw domain::CaptureException(domain::ErrorCode::InvalidArgument,
                                     "Segment size must be at least 1 complex sample.");
    }
    if (*request.segment_samples > request.limits.max_segment_samples) {
      throw domain::CaptureException(
          domain::ErrorCode::LimitExceeded,
          "segment_samples (" + std::to_string(*request.segment_samples) +
              ") exceeds operational limit max_segment_samples (" +
              std::to_string(request.limits.max_segment_samples) + ").");
    }
  }

  if (request.contract_version != domain::kContractVersion &&
      request.contract_version != domain::kProvisionalContractVersion) {
    throw domain::CaptureException(
        domain::ErrorCode::InvalidArgument,
        "Unsupported contract_version: '" + request.contract_version +
            "' (supported: 'capture/1', '0.1.0-provisional').");
  }
  if (request.contract_version == domain::kProvisionalContractVersion &&
      request.segment_samples.has_value()) {
    throw domain::CaptureException(
        domain::ErrorCode::InvalidArgument,
        "Contract '0.1.0-provisional' does not support multi-segment persistence (--segment-samples).");
  }
  if (request.limits.max_session_samples.has_value() &&
      *request.limits.max_session_samples == 0U) {
    throw domain::CaptureException(domain::ErrorCode::InvalidArgument,
                                   "max_session_samples must be greater than zero.");
  }
  if (request.limits.max_session_bytes.has_value() && *request.limits.max_session_bytes == 0U) {
    throw domain::CaptureException(domain::ErrorCode::InvalidArgument,
                                   "max_session_bytes must be greater than zero.");
  }

  if (request.center_frequency_hz.has_value() &&
      (!std::isfinite(*request.center_frequency_hz) || *request.center_frequency_hz < 0.0)) {
    throw domain::CaptureException(domain::ErrorCode::InvalidArgument,
                                   "Center frequency must be finite and non-negative (Hz).");
  }
  if (request.contract_version == domain::kProvisionalContractVersion &&
      source_.format() != domain::SampleFormat::Cu8) {
    throw domain::CaptureException(
        domain::ErrorCode::InvalidArgument,
        "Contract '0.1.0-provisional' supports only 'cu8'; use 'capture/1' for 'cf32_le'.");
  }

  std::optional<std::string> normalized_utc_start;
  if (request.utc_start.has_value()) {
    normalized_utc_start = domain::validate_and_normalize_rfc3339_utc(*request.utc_start);
  }
  if (request.pointing.has_value()) {
    validate_pointing(*request.pointing);
  }

  if (request.gain_db.has_value() && !std::isfinite(*request.gain_db)) {
    throw domain::CaptureException(domain::ErrorCode::InvalidArgument,
                                   "Gain must be a finite number (dB).");
  }

  const std::string session_id =
      request.session_id.has_value() ? *request.session_id : id_generator_.generate();
  if (!domain::is_safe_session_id(session_id)) {
    throw domain::CaptureException(
        domain::ErrorCode::UnsafePath,
        "Invalid or unsafe session_id: must match [A-Za-z0-9][A-Za-z0-9._-]{0,127} without '..'.");
  }

  // Validação prévia de cancelamento antes de tocar disco
  if (cancellation != nullptr && cancellation->is_cancelled()) {
    state_machine.transition_to(domain::SessionState::Cancelled);
    finalize_diagnostics(diagnostics, state_machine.current(), start_mono, 0, 0, 0, 0,
                         cancellation->reason());
    persist_diagnostic_record(request.diagnostics_dir, session_id, diagnostics);
    throw domain::CaptureException(domain::ErrorCode::Cancelled, cancellation->reason());
  }

  // Validação prévia de espaço disponível em disco (evita iniciar escrita sem folga mínima)
  infrastructure::FilesystemDiskSpaceProvider default_disk_space;
  const domain::IDiskSpaceProvider& disk_space =
      (disk_space_ != nullptr) ? *disk_space_ : default_disk_space;
  const std::uint64_t expected_data_bytes = source_.expected_total_bytes().value_or(0U);
  const std::uint64_t required_bytes =
      (expected_data_bytes >
       std::numeric_limits<std::uint64_t>::max() - request.limits.min_free_disk_bytes)
          ? std::numeric_limits<std::uint64_t>::max()
          : expected_data_bytes + request.limits.min_free_disk_bytes;
  const std::uint64_t avail_bytes = disk_space.available_bytes(request.output_root);
  if (avail_bytes < required_bytes) {
    state_machine.transition_to(domain::SessionState::Failed);
    const std::string msg = "Espaço insuficiente em disco em '" + request.output_root.string() +
                            "': disponível " + std::to_string(avail_bytes) +
                            " bytes, necessário mínimo " + std::to_string(required_bytes) +
                            " bytes.";
    finalize_diagnostics(diagnostics, state_machine.current(), start_mono, 0, 0, 0, 0, msg);
    persist_diagnostic_record(request.diagnostics_dir, session_id, diagnostics);
    throw domain::CaptureException(domain::ErrorCode::InsufficientDiskSpace, msg);
  }

  std::vector<std::uint8_t> chunk_buffer(request.chunk_samples * sample_bytes);

  auto writer = repository_.begin_session(request.output_root, session_id, request.segment_samples,
                                          source_.format());
  state_machine.transition_to(domain::SessionState::Staging);

  std::uint64_t total_bytes = 0;
  std::uint64_t chunks_processed = 0;
  std::uint64_t non_finite_samples = 0;

  try {
    state_machine.transition_to(domain::SessionState::Ingesting);

    while (true) {
      if (cancellation != nullptr && cancellation->is_cancelled()) {
        throw domain::CaptureException(domain::ErrorCode::Cancelled, cancellation->reason());
      }

      const domain::SampleChunk chunk = source_.read_chunk(chunk_buffer, request.chunk_samples);

      if (cancellation != nullptr && cancellation->is_cancelled()) {
        throw domain::CaptureException(domain::ErrorCode::Cancelled, cancellation->reason());
      }

      if (chunk.byte_count > 0U) {
        const std::uint64_t next_bytes = total_bytes + chunk.byte_count;
        const std::uint64_t next_samples = next_bytes / sample_bytes;

        if (request.limits.max_session_bytes.has_value() &&
            next_bytes > *request.limits.max_session_bytes) {
          throw domain::CaptureException(
              domain::ErrorCode::LimitExceeded,
              "Session byte count (" + std::to_string(next_bytes) +
                  ") exceeds max_session_bytes (" +
                  std::to_string(*request.limits.max_session_bytes) + ").");
        }
        if (request.limits.max_session_samples.has_value() &&
            next_samples > *request.limits.max_session_samples) {
          throw domain::CaptureException(
              domain::ErrorCode::LimitExceeded,
              "Session sample count (" + std::to_string(next_samples) +
                  ") exceeds max_session_samples (" +
                  std::to_string(*request.limits.max_session_samples) + ").");
        }

        const auto chunk_span =
            std::span<const std::uint8_t>(chunk_buffer.data(), chunk.byte_count);
        if (source_.format() == domain::SampleFormat::Cf32Le) {
          non_finite_samples += domain::count_non_finite_cf32_le_samples(chunk_span);
        }
        writer->append_bytes(chunk_span);
        total_bytes = next_bytes;
        ++chunks_processed;
      }

      if (chunk.eof) {
        break;
      }
    }

    if (total_bytes == 0U) {
      throw domain::CaptureException(domain::ErrorCode::EmptyInput,
                                     "Input I/Q stream contains zero samples.");
    }

    state_machine.transition_to(domain::SessionState::Finalizing);

    domain::SessionMetadata metadata;
    metadata.contract_version = request.contract_version;
    metadata.session_id = session_id;
    metadata.source_kind = source_.source_kind();
    metadata.format = source_.format();
    metadata.sample_rate_hz = request.sample_rate_hz;
    metadata.utc_start = normalized_utc_start;
    metadata.center_frequency_hz = request.center_frequency_hz;
    metadata.gain_db = request.gain_db;
    metadata.pointing = request.pointing;
    metadata.description = request.description;

    domain::SessionSummary summary = writer->commit(metadata, chunks_processed, cancellation);
    state_machine.transition_to(domain::SessionState::Completed);

    diagnostics.non_finite_samples = non_finite_samples;
    finalize_diagnostics(diagnostics, state_machine.current(), start_mono, summary.total_samples,
                         summary.total_bytes, summary.chunks_processed,
                         static_cast<std::uint64_t>(summary.segments.size()));
    summary.diagnostics = diagnostics;
    persist_diagnostic_record(request.diagnostics_dir, session_id, diagnostics);
    return summary;
  } catch (const domain::CaptureException& ex) {
    writer->abort();
    if (!state_machine.is_finished()) {
      if (ex.code() == domain::ErrorCode::Cancelled &&
          state_machine.current() != domain::SessionState::Finalizing) {
        state_machine.transition_to(domain::SessionState::Cancelled);
      } else if (ex.code() == domain::ErrorCode::Interrupted ||
                 (ex.code() == domain::ErrorCode::Cancelled &&
                  state_machine.current() == domain::SessionState::Finalizing)) {
        state_machine.transition_to(domain::SessionState::Interrupted);
      } else {
        state_machine.transition_to(domain::SessionState::Failed);
      }
    }
    finalize_diagnostics(diagnostics, state_machine.current(), start_mono,
                         total_bytes / sample_bytes, total_bytes, chunks_processed, 0, ex.what());
    persist_diagnostic_record(request.diagnostics_dir, session_id, diagnostics);
    throw;
  } catch (const std::exception& ex) {
    writer->abort();
    if (!state_machine.is_finished()) {
      state_machine.transition_to(domain::SessionState::Failed);
    }
    finalize_diagnostics(diagnostics, state_machine.current(), start_mono,
                         total_bytes / sample_bytes, total_bytes, chunks_processed, 0, ex.what());
    persist_diagnostic_record(request.diagnostics_dir, session_id, diagnostics);
    throw;
  }
}

}  // namespace herculoids::application
