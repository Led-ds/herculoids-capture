#include <csignal>
#include <iomanip>
#include <iostream>

#include <nlohmann/json.hpp>

#include "herculoids/application/replay_session_service.hpp"
#include "herculoids/application/verify_session_service.hpp"
#include "herculoids/domain/cancellation.hpp"
#include "herculoids/domain/capture_error.hpp"
#include "herculoids/domain/session_state.hpp"
#include "herculoids/infrastructure/file_iq_sample_source.hpp"
#include "herculoids/infrastructure/sigmf_session_repository.hpp"
#include "herculoids/infrastructure/sigmf_session_verifier.hpp"
#include "herculoids/infrastructure/sources/rtlsdr/rtlsdr_driver.hpp"
#include "herculoids/infrastructure/sources/rtlsdr/rtlsdr_sample_source.hpp"
#include "herculoids/infrastructure/system_clock.hpp"
#include "herculoids/presentation/cli_parser.hpp"

namespace {

herculoids::domain::CancellationToken* g_active_cancellation = nullptr;

extern "C" void handle_termination_signal(int) {
  if (g_active_cancellation != nullptr) {
    g_active_cancellation->request_cancel_signal_safe();
  }
}

int exit_code_for_error(herculoids::domain::ErrorCode code) noexcept {
  using herculoids::domain::ErrorCode;
  switch (code) {
    case ErrorCode::InvalidArgument:
    case ErrorCode::LimitExceeded:
      return 2;
    case ErrorCode::InsufficientDiskSpace:
    case ErrorCode::PermissionDenied:
      return 3;
    case ErrorCode::SessionAlreadyExists:
    case ErrorCode::SessionLockConflict:
    case ErrorCode::UnsafePath:
      return 4;
    case ErrorCode::Cancelled:
    case ErrorCode::Interrupted:
      return 130;
    case ErrorCode::InputNotFound:
    case ErrorCode::InputReadError:
    case ErrorCode::TruncatedSample:
    case ErrorCode::EmptyInput:
    case ErrorCode::OutputError:
    case ErrorCode::InvalidStateTransition:
    case ErrorCode::IntegrityError:
      return 1;
  }
  return 1;
}

}  // namespace

int main(int argc, char* argv[]) {
  const char* program_name = (argc > 0 && argv[0] != nullptr) ? argv[0] : "herculoids-capture";

  herculoids::domain::CancellationToken cancellation;
  g_active_cancellation = &cancellation;
  std::signal(SIGINT, handle_termination_signal);
  std::signal(SIGTERM, handle_termination_signal);

  bool json_output = false;

  try {
    const auto opts = herculoids::presentation::parse_cli_args(argc, argv);
    json_output = opts.json_output;

    if (opts.show_help) {
      herculoids::presentation::print_usage(std::cout, program_name);
      return 0;
    }

    if (opts.show_version) {
      const bool rtlsdr_on = herculoids::infrastructure::rtlsdr::is_rtlsdr_compiled_in();
      if (json_output) {
        std::cout << nlohmann::json{
                         {"name", "herculoids-capture"},
                         {"version", herculoids::domain::kAppVersion},
                         {"contract_version", herculoids::domain::kContractVersion},
                         {"sigmf_version", herculoids::domain::kSigMfVersion},
                         {"rtlsdr_compiled_in", rtlsdr_on},
                     }
                         .dump(2)
                  << "\n";
      } else {
        std::cout << "herculoids-capture " << herculoids::domain::kAppVersion
                  << " (contract: " << herculoids::domain::kContractVersion
                  << ", sigmf: " << herculoids::domain::kSigMfVersion
                  << ", rtlsdr: " << (rtlsdr_on ? "ON" : "OFF") << ")\n";
      }
      return 0;
    }

    if (opts.command == herculoids::presentation::CliCommand::ListDevices) {
      auto driver = herculoids::infrastructure::rtlsdr::make_system_rtlsdr_driver();
      if (!driver) {
        std::cerr << "[ERROR] Suporte a librtlsdr não foi compilado neste build "
                     "(reconfigure com -DHERCULOIDS_ENABLE_RTLSDR=ON).\n";
        if (json_output) {
          std::cout << nlohmann::json{{"command", "list-devices"},
                                      {"rtlsdr_compiled_in", false},
                                      {"devices", nlohmann::json::array()}}
                           .dump(2)
                    << "\n";
        }
        return 1;
      }
      const auto devices = driver->list_devices();
      if (json_output) {
        nlohmann::json arr = nlohmann::json::array();
        for (const auto& d : devices) {
          arr.push_back({{"index", d.index},
                         {"name", d.name},
                         {"manufacturer", d.manufacturer},
                         {"product", d.product},
                         {"serial", d.serial}});
        }
        std::cout << nlohmann::json{{"command", "list-devices"},
                                    {"rtlsdr_compiled_in", true},
                                    {"devices", std::move(arr)}}
                         .dump(2)
                  << "\n";
      } else {
        std::cout << "RTL-SDR devices found: " << devices.size() << "\n";
        for (const auto& d : devices) {
          std::cout << "  [" << d.index << "] " << d.name << " (serial=" << d.serial << ")\n";
        }
      }
      return 0;
    }

    if (opts.command == herculoids::presentation::CliCommand::Acquire) {
      auto driver = herculoids::infrastructure::rtlsdr::make_system_rtlsdr_driver();
      if (!driver) {
        std::cerr << "[ERROR] Suporte a librtlsdr não foi compilado neste build "
                     "(reconfigure com -DHERCULOIDS_ENABLE_RTLSDR=ON).\n";
        return 1;
      }
      herculoids::infrastructure::rtlsdr::RtlSdrConfig cfg;
      cfg.device_index = opts.rtlsdr_device_index;
      cfg.center_frequency_hz = static_cast<std::uint32_t>(*opts.center_frequency_hz);
      cfg.sample_rate_hz = static_cast<std::uint32_t>(opts.sample_rate_hz);
      cfg.manual_gain_db = opts.rtlsdr_auto_gain ? std::nullopt : opts.gain_db;
      cfg.freq_correction_ppm = opts.rtlsdr_ppm;
      cfg.max_samples = opts.acquire_max_samples;
      cfg.queue_capacity_blocks = opts.rtlsdr_queue_blocks;
      cfg.read_block_bytes = opts.rtlsdr_read_block_bytes;

      herculoids::infrastructure::rtlsdr::RtlSdrSampleSource source(*driver, cfg, &cancellation);
      herculoids::infrastructure::SigMfSessionRepository repository;
      herculoids::infrastructure::DefaultSessionIdGenerator id_generator;
      herculoids::application::ReplaySessionService service(source, repository, id_generator);

      herculoids::domain::ReplayRequest request;
      request.output_root = opts.output_dir;
      request.session_id = opts.session_id;
      request.sample_rate_hz = static_cast<double>(source.report().applied_sample_rate_hz);
      request.chunk_samples = opts.chunk_samples;
      request.segment_samples = opts.segment_samples;
      request.utc_start = opts.utc_start;
      request.center_frequency_hz = static_cast<double>(source.report().applied_center_freq_hz);
      request.gain_db = source.report().applied_gain_db;
      request.pointing = opts.pointing;
      request.description = opts.description;
      request.diagnostics_dir = opts.diagnostics_dir;
      request.contract_version = opts.contract_version;
      request.limits = opts.limits;

      const auto summary = service.execute(request, &cancellation);
      const auto acq_report = source.report();
      std::cerr << "[INFO] Aquisição RTL-SDR concluída: dropped_blocks="
                << acq_report.observable_dropped_blocks
                << " dropped_bytes=" << acq_report.observable_dropped_bytes << "\n";
      if (json_output) {
        std::cout << nlohmann::json{
                         {"command", "acquire"},
                         {"status", summary.status},
                         {"session_id", summary.metadata.session_id},
                         {"session_dir", summary.session_dir.string()},
                         {"total_samples", summary.total_samples},
                         {"total_bytes", summary.total_bytes},
                         {"sha256", summary.integrity.recording_data_sha256},
                         {"observable_dropped_blocks", acq_report.observable_dropped_blocks},
                         {"observable_dropped_bytes", acq_report.observable_dropped_bytes},
                         {"driver_level_losses_indeterminate",
                          acq_report.driver_level_losses_indeterminate},
                     }
                         .dump(2)
                  << "\n";
      } else {
        std::cout << "RTL-SDR session published: " << summary.session_dir.string() << "\n";
      }
      return 0;
    }

    if (opts.command == herculoids::presentation::CliCommand::Verify) {
      std::cerr << "[INFO] Verificando sessão em " << opts.verify_session_dir.string() << "\n";
      herculoids::infrastructure::SigMfSessionVerifier verifier;
      herculoids::application::VerifySessionService service(verifier);
      const auto report = service.execute(opts.verify_session_dir);

      if (json_output) {
        const nlohmann::json out = {
            {"command", "verify"},
            {"valid", report.valid},
            {"session_id", report.session_id},
            {"contract_version", report.contract_version},
            {"segments", report.segment_count},
            {"total_samples", report.total_samples},
            {"total_bytes", report.total_bytes},
            {"errors", report.errors},
        };
        std::cout << out.dump(2) << "\n";
        return report.valid ? 0 : 1;
      }

      if (report.valid) {
        std::cout << "Session verification PASSED.\n"
                  << "  session_id:       " << report.session_id << "\n"
                  << "  contract_version: " << report.contract_version << "\n"
                  << "  segments:         " << report.segment_count << "\n"
                  << "  total_samples:    " << report.total_samples << "\n"
                  << "  total_bytes:      " << report.total_bytes << "\n";
        return 0;
      }

      std::cerr << "[ERROR] Session verification FAILED (" << report.errors.size()
                << " issue(s)):\n";
      for (const auto& err : report.errors) {
        std::cerr << "  - " << err << "\n";
      }
      return 1;
    }

    std::cerr << "[INFO] Iniciando replay de '" << opts.input_path.string() << "' para '"
              << opts.output_dir.string() << "'\n";

    herculoids::infrastructure::FileIqSampleSource source(opts.input_path, opts.format);
    herculoids::infrastructure::SigMfSessionRepository repository;
    herculoids::infrastructure::DefaultSessionIdGenerator id_generator;
    herculoids::application::ReplaySessionService service(source, repository, id_generator);

    herculoids::domain::ReplayRequest request;
    request.output_root = opts.output_dir;
    request.session_id = opts.session_id;
    request.sample_rate_hz = opts.sample_rate_hz;
    request.chunk_samples = opts.chunk_samples;
    request.segment_samples = opts.segment_samples;
    request.utc_start = opts.utc_start;
    request.center_frequency_hz = opts.center_frequency_hz;
    request.gain_db = opts.gain_db;
    request.pointing = opts.pointing;
    request.description = opts.description;
    request.diagnostics_dir = opts.diagnostics_dir;
    request.contract_version = opts.contract_version;
    request.limits = opts.limits;

    const auto summary = service.execute(request, &cancellation);

    std::cerr << "[INFO] Sessão '" << summary.metadata.session_id << "' publicada em "
              << std::fixed << std::setprecision(2) << summary.diagnostics.duration_ms << " ms ("
              << summary.diagnostics.throughput_mebibytes_per_sec << " MiB/s)\n";

    if (json_output) {
      const nlohmann::json out = {
          {"command", "replay"},
          {"status", summary.status},
          {"terminal_state", std::string(herculoids::domain::to_string(
                                 summary.diagnostics.terminal_state))},
          {"contract_version", summary.metadata.contract_version},
          {"session_id", summary.metadata.session_id},
          {"session_dir", summary.session_dir.string()},
          {"datatype", std::string(herculoids::domain::sigmf_datatype(summary.metadata.format))},
          {"sample_rate_hz", summary.metadata.sample_rate_hz},
          {"segments", summary.segments.size()},
          {"total_samples", summary.total_samples},
          {"total_bytes", summary.total_bytes},
          {"chunks_processed", summary.chunks_processed},
          {"sha256", summary.integrity.recording_data_sha256},
          {"diagnostics",
           {
               {"ingestion_started_utc", summary.diagnostics.ingestion_started_utc},
               {"ingestion_finished_utc", summary.diagnostics.ingestion_finished_utc},
               {"duration_ms", summary.diagnostics.duration_ms},
               {"throughput_samples_per_sec", summary.diagnostics.throughput_samples_per_sec},
               {"throughput_mebibytes_per_sec", summary.diagnostics.throughput_mebibytes_per_sec},
               {"non_finite_samples", summary.diagnostics.non_finite_samples},
           }},
      };
      std::cout << out.dump(2) << "\n";
      return 0;
    }

    std::cout << "Session published successfully.\n"
              << "  contract_version: " << summary.metadata.contract_version << "\n"
              << "  session_id:       " << summary.metadata.session_id << "\n"
              << "  session_dir:      " << summary.session_dir.string() << "\n"
              << "  datatype:         " << herculoids::domain::sigmf_datatype(summary.metadata.format)
              << "\n"
              << "  sample_rate_hz:   " << summary.metadata.sample_rate_hz << "\n"
              << "  segments:         " << summary.segments.size() << "\n"
              << "  total_samples:    " << summary.total_samples << "\n"
              << "  total_bytes:      " << summary.total_bytes << "\n"
              << "  chunks_processed: " << summary.chunks_processed << "\n"
              << "  sha256:           " << summary.integrity.recording_data_sha256 << "\n"
              << "  duration_ms:      " << std::fixed << std::setprecision(2)
              << summary.diagnostics.duration_ms << "\n"
              << "  status:           " << summary.status << "\n";
    return 0;
  } catch (const herculoids::domain::CaptureException& ex) {
    const int code = exit_code_for_error(ex.code());
    std::cerr << "[ERROR] " << ex.what() << "\n";
    if (json_output) {
      const nlohmann::json err = {
          {"status", "error"},
          {"exit_code", code},
          {"message", ex.what()},
      };
      std::cout << err.dump(2) << "\n";
    } else if (ex.code() == herculoids::domain::ErrorCode::InvalidArgument) {
      herculoids::presentation::print_usage(std::cerr, program_name);
    }
    return code;
  } catch (const std::exception& ex) {
    std::cerr << "[ERROR] Unexpected error: " << ex.what() << "\n";
    return 1;
  }
}
