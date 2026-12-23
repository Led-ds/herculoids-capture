#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <ostream>
#include <string>

#include "herculoids/domain/operational_limits.hpp"
#include "herculoids/domain/session_metadata.hpp"

namespace herculoids::presentation {

/// Subcomandos suportados pela ferramenta CLI herculoids-capture.
enum class CliCommand {
  Replay,
  Verify,
  ListDevices,
  Acquire,
};

/**
 * @brief Opções validadas extraídas da linha de comando.
 */
struct CliOptions {
  CliCommand command = CliCommand::Replay;
  bool show_help = false;
  bool show_version = false;
  bool json_output = false;

  // Opções de replay
  std::filesystem::path input_path;
  std::filesystem::path output_dir;
  domain::SampleFormat format = domain::SampleFormat::Cu8;
  double sample_rate_hz = 0.0;
  std::size_t chunk_samples = domain::kDefaultChunkSamples;
  std::optional<std::uint64_t> segment_samples;
  std::optional<std::string> session_id;
  std::optional<std::string> utc_start;
  std::optional<double> center_frequency_hz;
  std::optional<double> gain_db;
  std::optional<domain::Pointing> pointing;
  std::optional<std::string> description;
  std::optional<std::filesystem::path> diagnostics_dir;
  std::string contract_version = domain::kContractVersion;
  domain::OperationalLimits limits;

  // Opções de verificação
  std::filesystem::path verify_session_dir;

  // Opções de aquisição RTL-SDR (HC-007)
  std::uint32_t rtlsdr_device_index = 0;
  std::uint64_t acquire_max_samples = 0;
  bool rtlsdr_auto_gain = false;
  std::optional<int> rtlsdr_ppm;
  std::size_t rtlsdr_queue_blocks = 16U;
  std::uint32_t rtlsdr_read_block_bytes = 16384U;
};

/// Interpreta argumentos da CLI. Lança CaptureException(InvalidArgument) em uso incorreto.
[[nodiscard]] CliOptions parse_cli_args(int argc, const char* const* argv);

/// Imprime resumo de uso, flags suportadas e códigos de saída documentados.
void print_usage(std::ostream& out, const char* program_name);

}  // namespace herculoids::presentation
