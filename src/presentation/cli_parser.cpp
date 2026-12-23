#include "herculoids/presentation/cli_parser.hpp"

#include <cstdint>
#include <limits>
#include <string>

#include "herculoids/domain/capture_error.hpp"

namespace herculoids::presentation {

namespace {

double parse_double(const std::string& flag, const std::string& raw) {
  try {
    std::size_t idx = 0;
    const double val = std::stod(raw, &idx);
    if (idx != raw.size()) {
      throw domain::CaptureException(domain::ErrorCode::InvalidArgument,
                                     "Invalid numeric value for " + flag + ": '" + raw + "'");
    }
    return val;
  } catch (const domain::CaptureException&) {
    throw;
  } catch (const std::exception&) {
    throw domain::CaptureException(domain::ErrorCode::InvalidArgument,
                                   "Invalid numeric value for " + flag + ": '" + raw + "'");
  }
}

std::uint64_t parse_u64_positive(const std::string& flag, const std::string& raw) {
  if (raw.empty() || raw[0] == '-') {
    throw domain::CaptureException(domain::ErrorCode::InvalidArgument,
                                   "Invalid positive integer for " + flag + ": '" + raw + "'");
  }
  try {
    std::size_t idx = 0;
    const unsigned long long val = std::stoull(raw, &idx);
    if (idx != raw.size() || val == 0ULL) {
      throw domain::CaptureException(domain::ErrorCode::InvalidArgument,
                                     "Invalid positive integer for " + flag + ": '" + raw + "'");
    }
    return static_cast<std::uint64_t>(val);
  } catch (const domain::CaptureException&) {
    throw;
  } catch (const std::exception&) {
    throw domain::CaptureException(domain::ErrorCode::InvalidArgument,
                                   "Invalid positive integer for " + flag + ": '" + raw + "'");
  }
}

std::uint64_t parse_u64_non_negative(const std::string& flag, const std::string& raw) {
  if (raw.empty() || raw[0] == '-') {
    throw domain::CaptureException(domain::ErrorCode::InvalidArgument,
                                   "Invalid non-negative integer for " + flag + ": '" + raw + "'");
  }
  try {
    std::size_t idx = 0;
    const unsigned long long val = std::stoull(raw, &idx);
    if (idx != raw.size()) {
      throw domain::CaptureException(domain::ErrorCode::InvalidArgument,
                                     "Invalid non-negative integer for " + flag + ": '" + raw +
                                         "'");
    }
    return static_cast<std::uint64_t>(val);
  } catch (const domain::CaptureException&) {
    throw;
  } catch (const std::exception&) {
    throw domain::CaptureException(domain::ErrorCode::InvalidArgument,
                                   "Invalid non-negative integer for " + flag + ": '" + raw + "'");
  }
}

std::size_t parse_size(const std::string& flag, const std::string& raw) {
  const std::uint64_t val = parse_u64_positive(flag, raw);
  if (val > static_cast<std::uint64_t>(std::numeric_limits<std::size_t>::max())) {
    throw domain::CaptureException(domain::ErrorCode::InvalidArgument,
                                   "Value out of range for " + flag + ": '" + raw + "'");
  }
  return static_cast<std::size_t>(val);
}

int parse_int(const std::string& flag, const std::string& raw) {
  try {
    std::size_t idx = 0;
    const int val = std::stoi(raw, &idx);
    if (idx != raw.size()) {
      throw domain::CaptureException(domain::ErrorCode::InvalidArgument,
                                     "Invalid integer for " + flag + ": '" + raw + "'");
    }
    return val;
  } catch (const domain::CaptureException&) {
    throw;
  } catch (const std::exception&) {
    throw domain::CaptureException(domain::ErrorCode::InvalidArgument,
                                   "Invalid integer for " + flag + ": '" + raw + "'");
  }
}

std::string require_value(int& i, int argc, const char* const* argv, const std::string& flag) {
  if (i + 1 >= argc) {
    throw domain::CaptureException(domain::ErrorCode::InvalidArgument,
                                   "Missing value for option: " + flag);
  }
  return std::string(argv[++i]);
}

}  // namespace

CliOptions parse_cli_args(int argc, const char* const* argv) {
  CliOptions opts;
  int start_idx = 1;

  if (argc > 1) {
    const std::string first(argv[1]);
    if (first == "replay") {
      opts.command = CliCommand::Replay;
      start_idx = 2;
    } else if (first == "verify") {
      opts.command = CliCommand::Verify;
      start_idx = 2;
    } else if (first == "list-devices") {
      opts.command = CliCommand::ListDevices;
      start_idx = 2;
    } else if (first == "acquire") {
      opts.command = CliCommand::Acquire;
      start_idx = 2;
    }
  }

  bool has_input = false;
  bool has_output = false;
  bool has_sample_rate = false;
  bool has_verify_session = false;

  for (int i = start_idx; i < argc; ++i) {
    const std::string arg(argv[i]);
    if (arg == "-h" || arg == "--help") {
      opts.show_help = true;
      return opts;
    } else if (arg == "-V" || arg == "--version") {
      opts.show_version = true;
    } else if (arg == "--json") {
      opts.json_output = true;
    } else if (arg == "--verify") {
      opts.command = CliCommand::Verify;
      opts.verify_session_dir = require_value(i, argc, argv, arg);
      has_verify_session = true;
    } else if (arg == "--session" || arg == "-s") {
      opts.verify_session_dir = require_value(i, argc, argv, arg);
      has_verify_session = true;
    } else if (arg == "-i" || arg == "--input") {
      opts.input_path = require_value(i, argc, argv, arg);
      has_input = true;
    } else if (arg == "-o" || arg == "--output") {
      opts.output_dir = require_value(i, argc, argv, arg);
      has_output = true;
    } else if (arg == "-r" || arg == "--sample-rate") {
      opts.sample_rate_hz = parse_double(arg, require_value(i, argc, argv, arg));
      has_sample_rate = true;
    } else if (arg == "--format" || arg == "-f") {
      const std::string raw_fmt = require_value(i, argc, argv, arg);
      const auto parsed = domain::parse_sample_format(raw_fmt);
      if (!parsed.has_value()) {
        throw domain::CaptureException(
            domain::ErrorCode::InvalidArgument,
            "Unsupported --format value: '" + raw_fmt + "' (supported: cu8, cf32_le).");
      }
      opts.format = *parsed;
    } else if (arg == "--az-deg") {
      if (!opts.pointing.has_value()) {
        opts.pointing.emplace();
      }
      opts.pointing->az_deg = parse_double(arg, require_value(i, argc, argv, arg));
    } else if (arg == "--el-deg") {
      if (!opts.pointing.has_value()) {
        opts.pointing.emplace();
      }
      opts.pointing->el_deg = parse_double(arg, require_value(i, argc, argv, arg));
    } else if (arg == "--ra-deg") {
      if (!opts.pointing.has_value()) {
        opts.pointing.emplace();
      }
      opts.pointing->ra_deg = parse_double(arg, require_value(i, argc, argv, arg));
    } else if (arg == "--dec-deg") {
      if (!opts.pointing.has_value()) {
        opts.pointing.emplace();
      }
      opts.pointing->dec_deg = parse_double(arg, require_value(i, argc, argv, arg));
    } else if (arg == "--pointing-frame") {
      if (!opts.pointing.has_value()) {
        opts.pointing.emplace();
      }
      opts.pointing->frame = require_value(i, argc, argv, arg);
    } else if (arg == "--chunk-samples") {
      opts.chunk_samples = parse_size(arg, require_value(i, argc, argv, arg));
    } else if (arg == "--segment-samples") {
      opts.segment_samples = parse_u64_positive(arg, require_value(i, argc, argv, arg));
    } else if (arg == "--max-chunk-samples") {
      opts.limits.max_chunk_samples = parse_size(arg, require_value(i, argc, argv, arg));
    } else if (arg == "--max-buffer-bytes") {
      opts.limits.max_buffer_bytes = parse_size(arg, require_value(i, argc, argv, arg));
    } else if (arg == "--max-session-samples") {
      opts.limits.max_session_samples = parse_u64_positive(arg, require_value(i, argc, argv, arg));
    } else if (arg == "--max-session-bytes") {
      opts.limits.max_session_bytes = parse_u64_positive(arg, require_value(i, argc, argv, arg));
    } else if (arg == "--min-free-disk-bytes") {
      opts.limits.min_free_disk_bytes =
          parse_u64_non_negative(arg, require_value(i, argc, argv, arg));
    } else if (arg == "--diagnostics-dir") {
      opts.diagnostics_dir = require_value(i, argc, argv, arg);
    } else if (arg == "--contract-version") {
      opts.contract_version = require_value(i, argc, argv, arg);
    } else if (arg == "--session-id") {
      opts.session_id = require_value(i, argc, argv, arg);
    } else if (arg == "--utc-start") {
      opts.utc_start = require_value(i, argc, argv, arg);
    } else if (arg == "--center-freq") {
      opts.center_frequency_hz = parse_double(arg, require_value(i, argc, argv, arg));
    } else if (arg == "--gain") {
      opts.gain_db = parse_double(arg, require_value(i, argc, argv, arg));
    } else if (arg == "--device") {
      opts.rtlsdr_device_index =
          static_cast<std::uint32_t>(parse_u64_non_negative(arg, require_value(i, argc, argv, arg)));
    } else if (arg == "--max-samples") {
      opts.acquire_max_samples = parse_u64_positive(arg, require_value(i, argc, argv, arg));
    } else if (arg == "--auto-gain") {
      opts.rtlsdr_auto_gain = true;
    } else if (arg == "--ppm") {
      opts.rtlsdr_ppm = parse_int(arg, require_value(i, argc, argv, arg));
    } else if (arg == "--queue-blocks") {
      opts.rtlsdr_queue_blocks = parse_size(arg, require_value(i, argc, argv, arg));
    } else if (arg == "--read-block-bytes") {
      opts.rtlsdr_read_block_bytes =
          static_cast<std::uint32_t>(parse_u64_positive(arg, require_value(i, argc, argv, arg)));
    } else if (arg == "--description") {
      opts.description = require_value(i, argc, argv, arg);
    } else {
      throw domain::CaptureException(domain::ErrorCode::InvalidArgument,
                                     "Unknown option: " + arg);
    }
  }

  if (opts.show_version || opts.command == CliCommand::ListDevices) {
    return opts;
  }

  if (opts.command == CliCommand::Verify) {
    if (!has_verify_session) {
      throw domain::CaptureException(domain::ErrorCode::InvalidArgument,
                                     "Missing required option for verify: --session (-s) <dir>");
    }
    return opts;
  }

  if (opts.command == CliCommand::Acquire) {
    if (!has_output) {
      throw domain::CaptureException(domain::ErrorCode::InvalidArgument,
                                     "Missing required option for acquire: --output (-o)");
    }
    if (!has_sample_rate) {
      throw domain::CaptureException(domain::ErrorCode::InvalidArgument,
                                     "Missing required option for acquire: --sample-rate (-r)");
    }
    if (!opts.center_frequency_hz.has_value()) {
      throw domain::CaptureException(domain::ErrorCode::InvalidArgument,
                                     "Missing required option for acquire: --center-freq <hz>");
    }
    if (opts.acquire_max_samples == 0U) {
      throw domain::CaptureException(domain::ErrorCode::InvalidArgument,
                                     "Missing required option for acquire: --max-samples <n>");
    }
    return opts;
  }

  if (!has_input) {
    throw domain::CaptureException(domain::ErrorCode::InvalidArgument,
                                   "Missing required option: --input (-i)");
  }
  if (!has_output) {
    throw domain::CaptureException(domain::ErrorCode::InvalidArgument,
                                   "Missing required option: --output (-o)");
  }
  if (!has_sample_rate) {
    throw domain::CaptureException(domain::ErrorCode::InvalidArgument,
                                   "Missing required option: --sample-rate (-r)");
  }

  return opts;
}

void print_usage(std::ostream& out, const char* program_name) {
  out << "Herculoids-Capture v" << domain::kAppVersion
      << " (capture/1) — I/Q replay, lifecycle, limits, diagnostics & verification\n\n"
      << "Usage:\n"
      << "  " << program_name
      << " [replay] --input <file.iq> --output <sessions_dir> --sample-rate <hz> [options]\n"
      << "  " << program_name << " verify --session <session_dir> [--json]\n"
      << "  " << program_name << " list-devices [--json]\n"
      << "  " << program_name
      << " acquire --output <dir> --sample-rate <hz> --center-freq <hz> --max-samples <n> [options]\n"
      << "  " << program_name << " --verify <session_dir> [--json]\n\n"
      << "Replay required arguments:\n"
      << "  -i, --input <path>            Input raw cu8 I/Q file (2 bytes/sample: I, Q)\n"
      << "  -o, --output <dir>            Root output directory for published sessions\n"
      << "  -r, --sample-rate <hz>        Sample rate in Hz (e.g. 8000)\n\n"
      << "Replay optional arguments:\n"
      << "  -f, --format <cu8|cf32_le>    Input I/Q sample format (default: cu8)\n"
      << "  --session-id <id>             Explicit session identifier (auto-generated if omitted)\n"
      << "  --chunk-samples <n>           Complex samples per read block (default: "
      << domain::kDefaultChunkSamples << ")\n"
      << "  --segment-samples <n>         Split output into SigMF segments of at most N samples\n"
      << "  --max-chunk-samples <n>       Upper limit for chunk_samples\n"
      << "  --max-buffer-bytes <n>        Upper limit for in-memory read buffer (bytes)\n"
      << "  --max-session-samples <n>     Upper limit for total samples per session\n"
      << "  --max-session-bytes <n>       Upper limit for total bytes per session\n"
      << "  --min-free-disk-bytes <n>     Minimum free disk safety margin in bytes\n"
      << "  --diagnostics-dir <dir>       Persist diagnostic JSON records (including cancelled/failed)\n"
      << "  --contract-version <ver>      Manifest contract: 'capture/1' (default) or '0.1.0-provisional'\n"
      << "  --utc-start <rfc3339>         Real UTC capture start (strict RFC 3339; omit if unknown)\n"
      << "  --center-freq <hz>            Center frequency in Hz (omit if unknown)\n"
      << "  --gain <db>                   Receiver gain in dB (omit if unknown)\n"
      << "  --az-deg <deg>                Antenna azimuth in degrees [0, 360) (omit if unknown)\n"
      << "  --el-deg <deg>                Antenna elevation in degrees [-90, 90] (omit if unknown)\n"
      << "  --ra-deg <deg>                Right ascension in degrees [0, 360) (omit if unknown)\n"
      << "  --dec-deg <deg>               Declination in degrees [-90, 90] (omit if unknown)\n"
      << "  --pointing-frame <frame>      Coordinate frame: AltAz, ICRS, J2000, Galactic\n"
      << "  --description <text>          Optional SigMF global description\n"
      << "  --json                        Emit machine-readable JSON on stdout (logs remain on stderr)\n\n"
      << "Verify arguments:\n"
      << "  -s, --session <dir>           Published session directory to verify\n"
      << "  --verify <dir>                Shortcut for 'verify --session <dir>'\n"
      << "  -V, --version                 Show binary version and compiled capabilities\n"
      << "  -h, --help                    Show this help message\n\n"
      << "Exit codes:\n"
      << "  0    Success\n"
      << "  1    Runtime, I/O, or verification failure\n"
      << "  2    Invalid CLI arguments or operational limit violation\n"
      << "  3    Insufficient disk space or permission denied\n"
      << "  4    Session collision, concurrent lock conflict, or unsafe path\n"
      << "  130  Cooperative cancellation or interruption (SIGINT/SIGTERM)\n";
}

}  // namespace herculoids::presentation
