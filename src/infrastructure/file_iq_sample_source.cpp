#include "herculoids/infrastructure/file_iq_sample_source.hpp"

#include <cerrno>
#include <limits>
#include <string>
#include <utility>

#include "herculoids/domain/capture_error.hpp"

namespace herculoids::infrastructure {

FileIqSampleSource::FileIqSampleSource(std::filesystem::path file_path,
                                       domain::SampleFormat format)
    : file_path_(std::move(file_path)), format_(format) {
  std::error_code ec;
  const auto status = std::filesystem::status(file_path_, ec);
  if (ec) {
    if (ec.value() == EACCES || ec.value() == EPERM) {
      throw domain::CaptureException(domain::ErrorCode::PermissionDenied,
                                     "Sem permissão para acessar arquivo I/Q: " +
                                         file_path_.string());
    }
    if (ec.value() == ENOENT) {
      throw domain::CaptureException(domain::ErrorCode::InputNotFound,
                                     "Input I/Q file does not exist: " + file_path_.string());
    }
  }
  if (!std::filesystem::exists(status)) {
    throw domain::CaptureException(domain::ErrorCode::InputNotFound,
                                   "Input I/Q file does not exist: " + file_path_.string());
  }
  if (!std::filesystem::is_regular_file(status)) {
    throw domain::CaptureException(domain::ErrorCode::InputReadError,
                                   "Input path is not a regular file: " + file_path_.string());
  }

  const auto size = std::filesystem::file_size(file_path_, ec);
  if (!ec) {
    file_size_bytes_ = static_cast<std::uint64_t>(size);
  }

  errno = 0;
  stream_.open(file_path_, std::ios::binary);
  if (!stream_.is_open()) {
    if (errno == EACCES || errno == EPERM) {
      throw domain::CaptureException(domain::ErrorCode::PermissionDenied,
                                     "Sem permissão de leitura no arquivo I/Q: " +
                                         file_path_.string());
    }
    throw domain::CaptureException(domain::ErrorCode::InputReadError,
                                   "Failed to open input I/Q file: " + file_path_.string());
  }
}

domain::SampleFormat FileIqSampleSource::format() const noexcept { return format_; }

std::string FileIqSampleSource::source_kind() const { return "file_iq"; }

std::optional<std::uint64_t> FileIqSampleSource::expected_total_bytes() const noexcept {
  return file_size_bytes_;
}

domain::SampleChunk FileIqSampleSource::read_chunk(std::span<std::uint8_t> buffer,
                                                   std::size_t max_samples) {
  if (max_samples == 0U) {
    throw domain::CaptureException(domain::ErrorCode::InvalidArgument,
                                   "max_samples must be greater than zero.");
  }

  const std::size_t sample_size = domain::bytes_per_sample(format_);
  if (max_samples > std::numeric_limits<std::size_t>::max() / sample_size) {
    throw domain::CaptureException(domain::ErrorCode::InvalidArgument,
                                   "Requested chunk byte size overflows size_t.");
  }

  const std::size_t bytes_to_read = max_samples * sample_size;
  if (buffer.size() < bytes_to_read) {
    throw domain::CaptureException(domain::ErrorCode::InvalidArgument,
                                   "Provided buffer is smaller than requested chunk byte size.");
  }

  if (eof_reached_) {
    return domain::SampleChunk{0U, 0U, true};
  }

  stream_.read(reinterpret_cast<char*>(buffer.data()),
               static_cast<std::streamsize>(bytes_to_read));

  if (stream_.bad()) {
    throw domain::CaptureException(domain::ErrorCode::InputReadError,
                                   "I/O error while reading input file: " + file_path_.string());
  }

  const std::streamsize raw_count = stream_.gcount();
  if (raw_count < 0) {
    throw domain::CaptureException(domain::ErrorCode::InputReadError,
                                   "Unexpected negative read count on file: " + file_path_.string());
  }

  const auto bytes_read = static_cast<std::size_t>(raw_count);
  // Em cu8 cada amostra complexa exige exatamente 2 bytes (I, Q); sobra ímpar indica truncamento.
  if (bytes_read % sample_size != 0U) {
    throw domain::CaptureException(
        domain::ErrorCode::TruncatedSample,
        "Truncated I/Q sample detected in file '" + file_path_.string() +
            "': read " + std::to_string(bytes_read) + " bytes, which is not a multiple of " +
            std::to_string(sample_size) + " bytes per complex sample.");
  }

  const bool at_eof = stream_.eof() || (bytes_read == 0U);
  if (at_eof) {
    eof_reached_ = true;
  }

  return domain::SampleChunk{
      .sample_count = bytes_read / sample_size,
      .byte_count = bytes_read,
      .eof = at_eof,
  };
}

}  // namespace herculoids::infrastructure
