#include "herculoids/infrastructure/sigmf_session_repository.hpp"

#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <limits>
#include <optional>
#include <random>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "herculoids/domain/capture_error.hpp"
#include "herculoids/domain/path_security.hpp"
#include "herculoids/domain/sample_format.hpp"
#include "herculoids/infrastructure/sha_hasher.hpp"

namespace herculoids::infrastructure {

namespace {

std::string generate_nonce() {
  std::random_device rd;
  std::mt19937_64 gen(rd());
  std::uniform_int_distribution<std::uint64_t> dist;
  std::ostringstream oss;
  oss << std::hex << std::setfill('0') << std::setw(16) << dist(gen);
  return oss.str();
}

/**
 * @brief Solicita persistência física (best-effort) via fsync.
 *
 * Nota arquitetural: rename() garante atomicidade de publicação no mesmo filesystem;
 * fsync() eleva a probabilidade de durabilidade após queda de energia, mas a garantia
 * completa depende também do journaling/barriers do filesystem e do cache do disco.
 */
void fsync_path(const std::filesystem::path& path, bool is_directory) {
  const int flags = is_directory ? (O_RDONLY | O_DIRECTORY) : O_RDONLY;
  const int fd = ::open(path.c_str(), flags);
  if (fd >= 0) {
    (void)::fsync(fd);
    (void)::close(fd);
  }
}

domain::ErrorCode map_errno_to_error_code(int err) noexcept {
  if (err == EACCES || err == EPERM || err == EROFS) {
    return domain::ErrorCode::PermissionDenied;
  }
  if (err == ENOSPC || err == EDQUOT) {
    return domain::ErrorCode::InsufficientDiskSpace;
  }
  return domain::ErrorCode::OutputError;
}

/**
 * @brief Lock exclusivo por session_id gerenciado por RAII (open + flock + verificação de inode).
 *
 * Impede que dois processos concorrentes com o mesmo session_id gravem ou publiquem
 * simultaneamente no mesmo destino. Caso um processo anterior tenha sido encerrado
 * abruptamente com SIGKILL, o kernel libera o flock automaticamente e a próxima execução
 * recupera o arquivo de lock órfão com segurança, sem jamais interferir em processos ativos.
 */
class ExclusiveSessionLock {
 public:
  explicit ExclusiveSessionLock(std::filesystem::path lock_path)
      : lock_path_(std::move(lock_path)) {
    constexpr int kMaxAttempts = 4;
    for (int attempt = 0; attempt < kMaxAttempts; ++attempt) {
      errno = 0;
      const int fd = ::open(lock_path_.c_str(), O_CREAT | O_RDWR, 0600);
      if (fd < 0) {
        const int err = errno;
        throw domain::CaptureException(
            map_errno_to_error_code(err),
            "Falha ao abrir lock da sessão '" + lock_path_.string() + "': " + std::strerror(err));
      }

      if (::flock(fd, LOCK_EX | LOCK_NB) != 0) {
        const int err = errno;
        (void)::close(fd);
        if (err == EWOULDBLOCK || err == EAGAIN) {
          throw domain::CaptureException(
              domain::ErrorCode::SessionLockConflict,
              "Outro processo ativo já detém o lock exclusivo da sessão: " + lock_path_.string());
        }
        throw domain::CaptureException(
            map_errno_to_error_code(err),
            "Falha ao travar lock exclusivo da sessão '" + lock_path_.string() +
                "': " + std::strerror(err));
      }

      // Valida que o descritor travado corresponde ao mesmo inode ainda visível no diretório
      // (neutraliza corrida caso o detentor anterior tenha dado unlink logo antes do flock).
      struct stat st_fd {};
      struct stat st_path {};
      if (::fstat(fd, &st_fd) == 0 && ::stat(lock_path_.c_str(), &st_path) == 0 &&
          st_fd.st_dev == st_path.st_dev && st_fd.st_ino == st_path.st_ino) {
        fd_ = fd;
        const std::string pid_line = "pid=" + std::to_string(::getpid()) + "\n";

        // Trunca o arquivo de lock tratando EINTR e verificando o retorno efetivamente.
        int trunc_rc = 0;
        do {
          trunc_rc = ::ftruncate(fd_, 0);
        } while (trunc_rc != 0 && errno == EINTR);
        if (trunc_rc != 0) {
          const int err = errno;
          release();
          throw domain::CaptureException(
              map_errno_to_error_code(err),
              "Falha ao truncar lock da sessão '" + lock_path_.string() +
                  "': " + std::strerror(err));
        }

        // Escreve o PID completo tratando escritas parciais e interrupções EINTR.
        std::size_t written = 0;
        while (written < pid_line.size()) {
          const ssize_t n = ::pwrite(fd_, pid_line.data() + written, pid_line.size() - written,
                                     static_cast<off_t>(written));
          if (n < 0) {
            if (errno == EINTR) {
              continue;
            }
            const int err = errno;
            release();
            throw domain::CaptureException(
                map_errno_to_error_code(err),
                "Falha ao gravar PID no lock da sessão '" + lock_path_.string() +
                    "': " + std::strerror(err));
          }
          if (n == 0) {
            release();
            throw domain::CaptureException(
                domain::ErrorCode::OutputError,
                "Escrita incompleta (0 bytes) no lock da sessão: " + lock_path_.string());
          }
          written += static_cast<std::size_t>(n);
        }
        return;
      }

      (void)::flock(fd, LOCK_UN);
      (void)::close(fd);
    }

    throw domain::CaptureException(
        domain::ErrorCode::SessionLockConflict,
        "Conflito concorrente persistente ao adquirir lock da sessão: " + lock_path_.string());
  }

  ~ExclusiveSessionLock() { release(); }

  ExclusiveSessionLock(const ExclusiveSessionLock&) = delete;
  ExclusiveSessionLock& operator=(const ExclusiveSessionLock&) = delete;

  ExclusiveSessionLock(ExclusiveSessionLock&& other) noexcept
      : lock_path_(std::move(other.lock_path_)), fd_(other.fd_) {
    other.fd_ = -1;
  }

  void release() noexcept {
    if (fd_ >= 0) {
      // Remove o arquivo de lock enquanto ainda detém o flock exclusivo.
      std::error_code ec;
      std::filesystem::remove(lock_path_, ec);
      (void)::flock(fd_, LOCK_UN);
      (void)::close(fd_);
      fd_ = -1;
    }
  }

 private:
  std::filesystem::path lock_path_;
  int fd_ = -1;
};

/**
 * @brief Valida se @p suffix corresponde exatamente ao nonce hexadecimal de 16 caracteres.
 *
 * Impede colisão de prefixo entre session_ids semelhantes (ex.: "session-01" vs "session-01-extra"),
 * garantindo que somente diretórios no formato exato ".tmp-<session_id>-<16hex>" sejam recuperados.
 */
bool is_exact_staging_nonce(std::string_view suffix) noexcept {
  if (suffix.size() != 16U) {
    return false;
  }
  for (char c : suffix) {
    const bool is_lower_hex = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
    if (!is_lower_hex) {
      return false;
    }
  }
  return true;
}

/**
 * @brief Remove diretórios de staging abandonados (.tmp-<session_id>-<16hex>) após encerramento abrupto.
 *
 * Deve ser chamado exclusivamente enquanto o lock exclusivo de @p session_id estiver adquirido,
 * garantindo que nenhum diretório de staging de processos ativos ou de outras sessões (mesmo com
 * prefixo semelhante, como "session-01" e "session-01-extra") seja tocado.
 */
void recover_abandoned_staging(const std::filesystem::path& output_root,
                               const std::string& session_id) noexcept {
  const std::string prefix = ".tmp-" + session_id + "-";
  std::error_code ec;
  for (const auto& entry : std::filesystem::directory_iterator(output_root, ec)) {
    if (ec) {
      break;
    }
    const std::string name = entry.path().filename().string();
    if (name.rfind(prefix, 0) == 0 && entry.is_directory(ec)) {
      const std::string_view suffix = std::string_view(name).substr(prefix.size());
      if (is_exact_staging_nonce(suffix)) {
        std::filesystem::remove_all(entry.path(), ec);
      }
    }
  }
}

std::string write_json_file_and_sha512(const std::filesystem::path& path,
                                       const nlohmann::json& doc) {
  errno = 0;
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  if (!out.is_open()) {
    const int err = errno;
    throw domain::CaptureException(map_errno_to_error_code(err),
                                   "Failed to open output file for writing: " + path.string());
  }
  const std::string serialized = doc.dump(2) + "\n";
  errno = 0;
  out.write(serialized.data(), static_cast<std::streamsize>(serialized.size()));
  out.flush();
  const bool ok = out.good();
  const int err = errno;
  out.close();
  if (!ok || out.fail()) {
    throw domain::CaptureException(map_errno_to_error_code(err),
                                   "Failed to write output file: " + path.string());
  }
  fsync_path(path, false);

  Sha512Hasher hasher;
  hasher.update(std::span<const std::uint8_t>(
      reinterpret_cast<const std::uint8_t*>(serialized.data()), serialized.size()));
  return hasher.finalize_hex();
}

std::string format_segment_name(std::uint64_t index, bool multi_segment_mode) {
  if (!multi_segment_mode) {
    return "recording";
  }
  std::ostringstream oss;
  oss << "segment_" << std::setw(4) << std::setfill('0') << index;
  return oss.str();
}

nlohmann::json build_sigmf_meta(const domain::SessionMetadata& metadata,
                                const domain::SegmentSummary& segment,
                                bool is_first_segment) {
  nlohmann::json global = {
      {"core:datatype", std::string(domain::sigmf_datatype(metadata.format))},
      {"core:sample_rate", metadata.sample_rate_hz},
      {"core:version", domain::kSigMfVersion},
      {"core:sha512", segment.sha512},
      {"core:recorder", domain::kRecorderName},
  };
  if (metadata.description.has_value() && !metadata.description->empty()) {
    global["core:description"] = *metadata.description;
  }

  nlohmann::json capture = {
      {"core:sample_start", 0},
  };
  // Anexa utc_start apenas ao segmento 0 quando conhecido; jamais inventa horários.
  if (is_first_segment && metadata.utc_start.has_value() && !metadata.utc_start->empty()) {
    capture["core:datetime"] = *metadata.utc_start;
  }
  if (metadata.center_frequency_hz.has_value()) {
    capture["core:frequency"] = *metadata.center_frequency_hz;
  }

  return nlohmann::json{
      {"global", std::move(global)},
      {"captures", nlohmann::json::array({std::move(capture)})},
      {"annotations", nlohmann::json::array()},
  };
}

nlohmann::json build_sigmf_collection(
    const domain::SessionMetadata& metadata,
    const std::vector<std::pair<std::string, std::string>>& stream_hashes) {
  nlohmann::json streams = nlohmann::json::array();
  for (const auto& [name, meta_sha512] : stream_hashes) {
    streams.push_back(nlohmann::json{
        {"name", name},
        {"hash", meta_sha512},
    });
  }

  nlohmann::json collection = {
      {"core:version", domain::kSigMfVersion},
      {"core:streams", std::move(streams)},
  };
  if (metadata.description.has_value() && !metadata.description->empty()) {
    collection["core:description"] = *metadata.description;
  }

  return nlohmann::json{
      {"collection", std::move(collection)},
  };
}

nlohmann::json build_manifest(const domain::SessionSummary& summary) {
  const auto& meta = summary.metadata;

  nlohmann::json pointing_json = nullptr;
  if (meta.pointing.has_value()) {
    pointing_json = nlohmann::json{
        {"ra_deg", meta.pointing->ra_deg.has_value() ? nlohmann::json(*meta.pointing->ra_deg)
                                                     : nlohmann::json(nullptr)},
        {"dec_deg", meta.pointing->dec_deg.has_value() ? nlohmann::json(*meta.pointing->dec_deg)
                                                       : nlohmann::json(nullptr)},
        {"az_deg", meta.pointing->az_deg.has_value() ? nlohmann::json(*meta.pointing->az_deg)
                                                     : nlohmann::json(nullptr)},
        {"el_deg", meta.pointing->el_deg.has_value() ? nlohmann::json(*meta.pointing->el_deg)
                                                     : nlohmann::json(nullptr)},
        {"frame", meta.pointing->frame.has_value() ? nlohmann::json(*meta.pointing->frame)
                                                   : nlohmann::json(nullptr)},
    };
  }

  nlohmann::json segments_json = nlohmann::json::array();
  for (const auto& seg : summary.segments) {
    segments_json.push_back(nlohmann::json{
        {"index", seg.index},
        {"name", seg.name},
        {"data", seg.data_file},
        {"meta", seg.meta_file},
        {"session_sample_offset", seg.session_sample_offset},
        {"sample_count", seg.sample_count},
        {"byte_count", seg.byte_count},
        {"sha256", seg.sha256},
        {"sha512", seg.sha512},
    });
  }

  nlohmann::json files_json = {
      {"manifest", "manifest.json"},
  };
  if (summary.collection_file.has_value()) {
    files_json["collection"] = *summary.collection_file;
  } else if (summary.segments.size() == 1U) {
    files_json["data"] = summary.segments.front().data_file;
    files_json["meta"] = summary.segments.front().meta_file;
  }

  nlohmann::json iq_encoding;
  if (meta.format == domain::SampleFormat::Cu8) {
    iq_encoding = {
        {"format", "cu8"},
        {"bytes_per_sample", 2},
        {"order", "interleaved_iq"},
        {"offset", domain::cu8_offset()},
        {"scale", domain::cu8_scale()},
    };
  } else {
    iq_encoding = {
        {"format", "cf32_le"},
        {"bytes_per_sample", 8},
        {"order", "interleaved_iq"},
        {"endianness", "little"},
        {"float_format", "ieee754_binary32"},
    };
  }

  nlohmann::json manifest = {
      {"contract_version", meta.contract_version},
      {"session_id", meta.session_id},
      {"source_kind", meta.source_kind},
      {"utc_start", meta.utc_start.has_value() ? nlohmann::json(*meta.utc_start)
                                               : nlohmann::json(nullptr)},
      {"center_frequency_hz", meta.center_frequency_hz.has_value()
                                  ? nlohmann::json(*meta.center_frequency_hz)
                                  : nlohmann::json(nullptr)},
      {"gain_db", meta.gain_db.has_value() ? nlohmann::json(*meta.gain_db)
                                           : nlohmann::json(nullptr)},
      {"sample_rate_hz", meta.sample_rate_hz},
      {"pointing", std::move(pointing_json)},
      {"datatype", std::string(domain::sigmf_datatype(meta.format))},
      {"iq_encoding", std::move(iq_encoding)},
      {"total_samples", summary.total_samples},
      {"total_bytes", summary.total_bytes},
      {"integrity",
       {
           {"algorithm", summary.integrity.algorithm},
           {"recording_data_sha256", summary.integrity.recording_data_sha256},
           {"recording_data_sha512", summary.integrity.recording_data_sha512},
       }},
      {"status", summary.status},
      {"files", std::move(files_json)},
  };

  if (meta.contract_version != domain::kProvisionalContractVersion) {
    manifest["segments"] = std::move(segments_json);
  }
  return manifest;
}

class SigMfSessionWriter final : public domain::ISessionWriter {
 public:
  SigMfSessionWriter(std::filesystem::path staging_dir,
                     std::filesystem::path final_dir,
                     ExclusiveSessionLock session_lock,
                     std::optional<std::uint64_t> max_samples_per_segment,
                     domain::SampleFormat format)
      : staging_dir_(std::move(staging_dir)),
        final_dir_(std::move(final_dir)),
        session_lock_(std::move(session_lock)),
        format_(format),
        sample_bytes_(domain::bytes_per_sample(format)),
        multi_segment_mode_(max_samples_per_segment.has_value()) {
    if (max_samples_per_segment.has_value()) {
      if (*max_samples_per_segment == 0U ||
          *max_samples_per_segment > std::numeric_limits<std::uint64_t>::max() / sample_bytes_) {
        cleanup_staging();
        throw domain::CaptureException(domain::ErrorCode::InvalidArgument,
                                       "Invalid max_samples_per_segment value.");
      }
      max_bytes_per_segment_ = (*max_samples_per_segment) * sample_bytes_;
    }
  }

  ~SigMfSessionWriter() override {
    if (!committed_) {
      abort();
    }
  }

  void append_bytes(std::span<const std::uint8_t> bytes) override {
    if (committed_ || aborted_) {
      throw domain::CaptureException(domain::ErrorCode::OutputError,
                                     "Cannot append to a finalized or aborted session writer.");
    }
    if (bytes.empty()) {
      return;
    }

    if (bytes.size() % sample_bytes_ != 0U) {
      throw domain::CaptureException(domain::ErrorCode::TruncatedSample,
                                     "Appended byte span is not aligned to complex sample size.");
    }

    std::size_t offset = 0;
    while (offset < bytes.size()) {
      if (!active_segment_.has_value()) {
        open_next_segment();
      }

      std::size_t to_write = bytes.size() - offset;
      if (max_bytes_per_segment_.has_value()) {
        const std::uint64_t remaining_in_seg =
            *max_bytes_per_segment_ - active_segment_->byte_count;
        to_write =
            static_cast<std::size_t>(std::min<std::uint64_t>(to_write, remaining_in_seg));
      }

      const auto slice = bytes.subspan(offset, to_write);
      errno = 0;
      active_segment_->stream.write(reinterpret_cast<const char*>(slice.data()),
                                    static_cast<std::streamsize>(slice.size()));
      if (!active_segment_->stream.good()) {
        const int err = errno;
        throw domain::CaptureException(map_errno_to_error_code(err),
                                       "I/O error while writing " + active_segment_->data_file);
      }

      active_segment_->sha256.update(slice);
      active_segment_->sha512.update(slice);
      active_segment_->byte_count += slice.size();

      session_sha256_.update(slice);
      session_sha512_.update(slice);
      total_bytes_ += slice.size();
      offset += slice.size();

      if (max_bytes_per_segment_.has_value() &&
          active_segment_->byte_count == *max_bytes_per_segment_) {
        close_active_segment();
      }
    }
  }

  domain::SessionSummary commit(const domain::SessionMetadata& metadata,
                                std::uint64_t chunks_processed,
                                const domain::CancellationToken* cancellation) override {
    if (committed_ || aborted_) {
      throw domain::CaptureException(domain::ErrorCode::OutputError,
                                     "Session writer is already finalized or aborted.");
    }

    if (cancellation != nullptr && cancellation->is_cancelled()) {
      throw domain::CaptureException(domain::ErrorCode::Interrupted,
                                     "Finalização interrompida antes de fechar segmentos: " +
                                         cancellation->reason());
    }

    if (active_segment_.has_value()) {
      close_active_segment();
    }

    const std::size_t sample_size = domain::bytes_per_sample(metadata.format);
    if (total_bytes_ == 0U || segments_.empty()) {
      throw domain::CaptureException(domain::ErrorCode::EmptyInput,
                                     "Cannot commit an empty session.");
    }
    if (total_bytes_ % sample_size != 0U) {
      throw domain::CaptureException(domain::ErrorCode::TruncatedSample,
                                     "Total written bytes is not aligned to sample size.");
    }

    domain::SessionSummary summary;
    summary.metadata = metadata;
    summary.total_bytes = total_bytes_;
    summary.total_samples = total_bytes_ / sample_size;
    summary.chunks_processed = chunks_processed;
    summary.integrity.algorithm = "sha256";
    summary.integrity.recording_data_sha256 = session_sha256_.finalize_hex();
    summary.integrity.recording_data_sha512 = session_sha512_.finalize_hex();
    summary.segments = segments_;
    summary.status = "completed";
    summary.session_dir = final_dir_;

    std::vector<std::pair<std::string, std::string>> stream_hashes;
    stream_hashes.reserve(segments_.size());

    for (std::size_t i = 0; i < segments_.size(); ++i) {
      const auto& seg = segments_[i];
      const nlohmann::json sigmf_meta = build_sigmf_meta(metadata, seg, i == 0U);
      const std::string meta_sha512 =
          write_json_file_and_sha512(staging_dir_ / seg.meta_file, sigmf_meta);
      stream_hashes.emplace_back(seg.name, meta_sha512);
    }

    if (multi_segment_mode_) {
      summary.collection_file = "recording.sigmf-collection";
      const nlohmann::json collection = build_sigmf_collection(metadata, stream_hashes);
      (void)write_json_file_and_sha512(staging_dir_ / *summary.collection_file, collection);
    }

    const nlohmann::json manifest = build_manifest(summary);
    (void)write_json_file_and_sha512(staging_dir_ / "manifest.json", manifest);

    fsync_path(staging_dir_, true);

    // Última verificação cooperativa antes do ponto de não-retorno (rename atômico)
    if (cancellation != nullptr && cancellation->is_cancelled()) {
      throw domain::CaptureException(domain::ErrorCode::Interrupted,
                                     "Finalização interrompida antes da publicação atômica: " +
                                         cancellation->reason());
    }

    std::error_code ec;
    if (std::filesystem::exists(final_dir_, ec) || std::filesystem::is_symlink(final_dir_, ec)) {
      throw domain::CaptureException(domain::ErrorCode::SessionAlreadyExists,
                                     "Target session directory already exists: " +
                                         final_dir_.string());
    }

    std::filesystem::rename(staging_dir_, final_dir_, ec);
    if (ec) {
      throw domain::CaptureException(map_errno_to_error_code(ec.value()),
                                     "Atomic publication failed (rename '" + staging_dir_.string() +
                                         "' -> '" + final_dir_.string() + "'): " + ec.message());
    }

    fsync_path(final_dir_.parent_path(), true);

    committed_ = true;
    session_lock_.release();
    return summary;
  }

  void abort() noexcept override {
    if (committed_ || aborted_) {
      return;
    }
    aborted_ = true;
    if (active_segment_.has_value() && active_segment_->stream.is_open()) {
      active_segment_->stream.close();
    }
    active_segment_.reset();
    cleanup_staging();
    session_lock_.release();
  }

 private:
  struct ActiveSegment {
    std::uint64_t index = 0;
    std::string name;
    std::string data_file;
    std::string meta_file;
    std::filesystem::path data_path;
    std::uint64_t session_sample_offset = 0;
    std::uint64_t byte_count = 0;
    std::ofstream stream;
    Sha256Hasher sha256;
    Sha512Hasher sha512;
  };

  void open_next_segment() {
    const std::uint64_t idx = static_cast<std::uint64_t>(segments_.size());
    const std::string name = format_segment_name(idx, multi_segment_mode_);

    ActiveSegment seg;
    seg.index = idx;
    seg.name = name;
    seg.data_file = name + ".sigmf-data";
    seg.meta_file = name + ".sigmf-meta";
    seg.data_path = staging_dir_ / seg.data_file;
    seg.session_sample_offset = total_bytes_ / sample_bytes_;
    errno = 0;
    seg.stream.open(seg.data_path, std::ios::binary | std::ios::trunc);
    if (!seg.stream.is_open()) {
      const int err = errno;
      throw domain::CaptureException(map_errno_to_error_code(err),
                                     "Failed to create staging data file: " +
                                         seg.data_path.string());
    }
    active_segment_.emplace(std::move(seg));
  }

  void close_active_segment() {
    if (!active_segment_.has_value()) {
      return;
    }
    errno = 0;
    active_segment_->stream.flush();
    const bool ok = active_segment_->stream.good();
    const int err = errno;
    active_segment_->stream.close();
    if (!ok || active_segment_->stream.fail()) {
      throw domain::CaptureException(map_errno_to_error_code(err),
                                     "Failed to flush/close " + active_segment_->data_file);
    }
    fsync_path(active_segment_->data_path, false);

    domain::SegmentSummary finished;
    finished.index = active_segment_->index;
    finished.name = active_segment_->name;
    finished.data_file = active_segment_->data_file;
    finished.meta_file = active_segment_->meta_file;
    finished.session_sample_offset = active_segment_->session_sample_offset;
    finished.byte_count = active_segment_->byte_count;
    finished.sample_count = active_segment_->byte_count / sample_bytes_;
    finished.sha256 = active_segment_->sha256.finalize_hex();
    finished.sha512 = active_segment_->sha512.finalize_hex();
    segments_.push_back(std::move(finished));

    active_segment_.reset();
  }

  void cleanup_staging() noexcept {
    std::error_code ec;
    std::filesystem::remove_all(staging_dir_, ec);
  }

  std::filesystem::path staging_dir_;
  std::filesystem::path final_dir_;
  ExclusiveSessionLock session_lock_;
  domain::SampleFormat format_ = domain::SampleFormat::Cu8;
  std::size_t sample_bytes_ = 2U;
  bool multi_segment_mode_ = false;
  std::optional<std::uint64_t> max_bytes_per_segment_;
  std::optional<ActiveSegment> active_segment_;
  std::vector<domain::SegmentSummary> segments_;
  Sha256Hasher session_sha256_;
  Sha512Hasher session_sha512_;
  std::uint64_t total_bytes_ = 0;
  bool committed_ = false;
  bool aborted_ = false;
};

}  // namespace

std::unique_ptr<domain::ISessionWriter> SigMfSessionRepository::begin_session(
    const std::filesystem::path& output_root,
    const std::string& session_id,
    std::optional<std::uint64_t> max_samples_per_segment,
    domain::SampleFormat format) {
  if (!domain::is_safe_session_id(session_id)) {
    throw domain::CaptureException(domain::ErrorCode::UnsafePath,
                                   "Unsafe session_id rejected: '" + session_id + "'");
  }

  std::error_code ec;
  if (std::filesystem::exists(output_root, ec)) {
    if (!std::filesystem::is_directory(output_root, ec)) {
      throw domain::CaptureException(domain::ErrorCode::OutputError,
                                     "Output path exists and is not a directory: " +
                                         output_root.string());
    }
  } else {
    std::filesystem::create_directories(output_root, ec);
    if (ec) {
      throw domain::CaptureException(map_errno_to_error_code(ec.value()),
                                     "Failed to create output directory '" + output_root.string() +
                                         "': " + ec.message());
    }
  }

  const std::filesystem::path final_dir =
      domain::resolve_safe_child_path(output_root, session_id);
  if (std::filesystem::exists(final_dir, ec) || std::filesystem::is_symlink(final_dir, ec)) {
    throw domain::CaptureException(domain::ErrorCode::SessionAlreadyExists,
                                   "Session directory already exists (overwrite refused): " +
                                       final_dir.string());
  }

  // Adquire lock exclusivo antes de criar staging para neutralizar corridas concorrentes.
  ExclusiveSessionLock session_lock(output_root / (".lock-" + session_id));

  // Revalida existência após adquirir o lock (evita TOCTOU com execução recém-concluída).
  if (std::filesystem::exists(final_dir, ec) || std::filesystem::is_symlink(final_dir, ec)) {
    throw domain::CaptureException(domain::ErrorCode::SessionAlreadyExists,
                                   "Session directory already exists (overwrite refused): " +
                                       final_dir.string());
  }

  // Recupera diretórios de staging órfãos de um eventual SIGKILL anterior deste session_id.
  recover_abandoned_staging(output_root, session_id);

  const std::filesystem::path staging_dir =
      output_root / (".tmp-" + session_id + "-" + generate_nonce());
  std::filesystem::create_directory(staging_dir, ec);
  if (ec) {
    throw domain::CaptureException(map_errno_to_error_code(ec.value()),
                                   "Failed to create staging directory '" + staging_dir.string() +
                                       "': " + ec.message());
  }

  return std::make_unique<SigMfSessionWriter>(staging_dir, final_dir, std::move(session_lock),
                                              max_samples_per_segment, format);
}

}  // namespace herculoids::infrastructure
