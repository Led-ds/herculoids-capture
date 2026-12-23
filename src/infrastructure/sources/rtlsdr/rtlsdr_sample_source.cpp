#include "herculoids/infrastructure/sources/rtlsdr/rtlsdr_sample_source.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <string>
#include <utility>

#include "herculoids/domain/capture_error.hpp"

namespace herculoids::infrastructure::rtlsdr {

RtlSdrSampleSource::RtlSdrSampleSource(IRtlSdrDriver& driver,
                                       const RtlSdrConfig& config,
                                       const domain::CancellationToken* cancellation)
    : config_(config), cancellation_(cancellation) {
  if (config_.center_frequency_hz == 0U) {
    throw domain::CaptureException(domain::ErrorCode::InvalidArgument,
                                   "RTL-SDR center_frequency_hz deve ser maior que zero.");
  }
  if (config_.sample_rate_hz == 0U) {
    throw domain::CaptureException(domain::ErrorCode::InvalidArgument,
                                   "RTL-SDR sample_rate_hz deve ser maior que zero.");
  }
  if (config_.max_samples == 0U) {
    throw domain::CaptureException(domain::ErrorCode::InvalidArgument,
                                   "RTL-SDR max_samples deve ser maior que zero.");
  }
  if (config_.queue_capacity_blocks == 0U) {
    throw domain::CaptureException(domain::ErrorCode::InvalidArgument,
                                   "RTL-SDR queue_capacity_blocks deve ser maior que zero.");
  }
  if (config_.read_block_bytes == 0U || (config_.read_block_bytes % 2U) != 0U) {
    throw domain::CaptureException(domain::ErrorCode::InvalidArgument,
                                   "RTL-SDR read_block_bytes deve ser positivo e par (cu8).");
  }
  if (config_.manual_gain_db.has_value() && !std::isfinite(*config_.manual_gain_db)) {
    throw domain::CaptureException(domain::ErrorCode::InvalidArgument,
                                   "RTL-SDR manual_gain_db deve ser finito.");
  }
  if (config_.max_samples > std::numeric_limits<std::uint64_t>::max() / 2U) {
    throw domain::CaptureException(domain::ErrorCode::InvalidArgument,
                                   "RTL-SDR max_samples excede limite de contagem de bytes.");
  }
  max_bytes_ = config_.max_samples * 2U;

  if (driver.device_count() == 0U || config_.device_index >= driver.device_count()) {
    throw domain::CaptureException(domain::ErrorCode::InputNotFound,
                                   "Nenhum dispositivo RTL-SDR disponível no índice " +
                                       std::to_string(config_.device_index) + ".");
  }

  device_ = driver.open(config_.device_index);
  if (!device_) {
    throw domain::CaptureException(domain::ErrorCode::InputReadError,
                                   "Driver RTL-SDR retornou handle nulo ao abrir dispositivo.");
  }

  // Configura parâmetros no dispositivo e registra solicitado vs efetivamente aceito
  if (device_->set_sample_rate(config_.sample_rate_hz) != 0) {
    throw domain::CaptureException(domain::ErrorCode::InvalidArgument,
                                   "Driver RTL-SDR rejeitou sample_rate_hz=" +
                                       std::to_string(config_.sample_rate_hz));
  }
  if (device_->set_center_freq(config_.center_frequency_hz) != 0) {
    throw domain::CaptureException(domain::ErrorCode::InvalidArgument,
                                   "Driver RTL-SDR rejeitou center_frequency_hz=" +
                                       std::to_string(config_.center_frequency_hz));
  }

  if (config_.manual_gain_db.has_value()) {
    if (device_->set_tuner_gain_mode(true) != 0) {
      throw domain::CaptureException(domain::ErrorCode::InputReadError,
                                     "Falha ao habilitar modo de ganho manual no RTL-SDR.");
    }
    const int tenth_db = static_cast<int>(std::llround((*config_.manual_gain_db) * 10.0));
    if (device_->set_tuner_gain_tenth_db(tenth_db) != 0) {
      throw domain::CaptureException(domain::ErrorCode::InvalidArgument,
                                     "Driver RTL-SDR rejeitou ganho manual solicitado.");
    }
    report_.manual_gain_requested = true;
    report_.requested_gain_db = config_.manual_gain_db;
    report_.applied_gain_db = static_cast<double>(device_->get_tuner_gain_tenth_db()) / 10.0;
  } else {
    if (device_->set_tuner_gain_mode(false) != 0) {
      throw domain::CaptureException(domain::ErrorCode::InputReadError,
                                     "Falha ao configurar ganho automático no RTL-SDR.");
    }
    report_.manual_gain_requested = false;
    report_.requested_gain_db = std::nullopt;
    report_.applied_gain_db = std::nullopt;
  }

  if (config_.freq_correction_ppm.has_value()) {
    const int rc = device_->set_freq_correction_ppm(*config_.freq_correction_ppm);
    // Nota: em librtlsdr, set_freq_correction(0) pode retornar -2 quando já está em 0.
    if (rc != 0 && !(*config_.freq_correction_ppm == 0 && rc == -2)) {
      throw domain::CaptureException(domain::ErrorCode::InvalidArgument,
                                     "Driver RTL-SDR rejeitou correção ppm=" +
                                         std::to_string(*config_.freq_correction_ppm));
    }
    report_.requested_ppm = config_.freq_correction_ppm;
  }

  if (device_->reset_buffer() != 0) {
    throw domain::CaptureException(domain::ErrorCode::InputReadError,
                                   "Falha ao limpar buffer inicial do RTL-SDR.");
  }

  report_.requested_center_freq_hz = config_.center_frequency_hz;
  report_.applied_center_freq_hz = device_->get_center_freq();
  report_.requested_sample_rate_hz = config_.sample_rate_hz;
  report_.applied_sample_rate_hz = device_->get_sample_rate();
  report_.applied_ppm = device_->get_freq_correction_ppm();

  // Inicia thread produtora consumindo callbacks assíncronos do driver
  producer_thread_ = std::thread([this]() {
    const int rc = device_->read_async(
        [this](const std::uint8_t* data, std::size_t len) { on_driver_block(data, len); }, 0U,
        config_.read_block_bytes);
    {
      std::lock_guard<std::mutex> lock(mutex_);
      if (rc != 0 && !stop_requested_.load(std::memory_order_acquire)) {
        producer_error_ = "Erro USB ou desconexão do dispositivo RTL-SDR (código=" +
                          std::to_string(rc) + ").";
      }
      producer_done_ = true;
    }
    cv_.notify_all();
  });
}

RtlSdrSampleSource::~RtlSdrSampleSource() { stop_and_join(); }

void RtlSdrSampleSource::stop_and_join() noexcept {
  stop_requested_.store(true, std::memory_order_release);
  if (device_) {
    (void)device_->cancel_async();
  }
  cv_.notify_all();
  if (producer_thread_.joinable()) {
    producer_thread_.join();
  }
  // Garante fechamento do dispositivo somente após o término definitivo de todos os callbacks
  if (device_) {
    device_->close();
  }
}

void RtlSdrSampleSource::on_driver_block(const std::uint8_t* data, std::size_t len) {
  if (stop_requested_.load(std::memory_order_acquire)) {
    return;
  }
  if (cancellation_ != nullptr && cancellation_->is_cancelled()) {
    stop_requested_.store(true, std::memory_order_release);
    (void)device_->cancel_async();
    cv_.notify_all();
    return;
  }
  if (data == nullptr || len == 0U) {
    return;
  }

  std::lock_guard<std::mutex> lock(mutex_);
  if (len % 2U != 0U) {
    producer_error_ = "Bloco RTL-SDR truncado (número ímpar de bytes em cu8).";
    stop_requested_.store(true, std::memory_order_release);
    (void)device_->cancel_async();
    cv_.notify_all();
    return;
  }

  // Política conservadora HC-REL-001: callback USB nunca bloqueia; em saturação da fila limitada,
  // contabiliza a perda observável e dispara parada segura para impedir promoção de sessão com
  // lacunas como captura contínua e cientificamente válida (nunca preenche lacunas com zeros).
  if (queue_.size() >= config_.queue_capacity_blocks) {
    dropped_blocks_.fetch_add(1U, std::memory_order_relaxed);
    dropped_bytes_.fetch_add(len, std::memory_order_relaxed);
    if (!producer_error_.has_value()) {
      producer_error_ =
          "Saturação da fila limitada RTL-SDR (backpressure): perda observável detectada; "
          "captura interrompida por política conservadora sem preenchimento artificial.";
      producer_error_code_ = domain::ErrorCode::LimitExceeded;
    }
    stop_requested_.store(true, std::memory_order_release);
    (void)device_->cancel_async();
    cv_.notify_all();
    return;
  }

  queue_.emplace_back(data, data + len);
  cv_.notify_one();
}

domain::SampleFormat RtlSdrSampleSource::format() const noexcept {
  return domain::SampleFormat::Cu8;
}

std::string RtlSdrSampleSource::source_kind() const { return "rtlsdr"; }

std::optional<std::uint64_t> RtlSdrSampleSource::expected_total_bytes() const noexcept {
  return max_bytes_;
}

domain::SampleChunk RtlSdrSampleSource::read_chunk(std::span<std::uint8_t> buffer,
                                                   std::size_t max_samples) {
  if (max_samples == 0U || buffer.size() < max_samples * 2U) {
    throw domain::CaptureException(domain::ErrorCode::InvalidArgument,
                                   "Buffer inválido ou max_samples == 0 em RtlSdrSampleSource.");
  }

  if (bytes_delivered_ >= max_bytes_) {
    stop_and_join();
    return {0U, 0U, true};
  }

  const std::uint64_t remaining_cap = max_bytes_ - bytes_delivered_;
  const std::size_t desired_bytes =
      static_cast<std::size_t>(std::min<std::uint64_t>(max_samples * 2U, remaining_cap));

  std::size_t filled = 0;
  while (filled < desired_bytes) {
    if (cancellation_ != nullptr && cancellation_->is_cancelled()) {
      stop_and_join();
      throw domain::CaptureException(domain::ErrorCode::Cancelled, cancellation_->reason());
    }

    if (pending_offset_ < pending_.size()) {
      const std::size_t avail = pending_.size() - pending_offset_;
      const std::size_t take = std::min(desired_bytes - filled, avail);
      std::memcpy(buffer.data() + filled, pending_.data() + pending_offset_, take);
      pending_offset_ += take;
      filled += take;
      if (pending_offset_ == pending_.size()) {
        pending_.clear();
        pending_offset_ = 0;
      }
      continue;
    }

    std::unique_lock<std::mutex> lock(mutex_);
    cv_.wait(lock, [this]() {
      return !queue_.empty() || producer_done_ || producer_error_.has_value() ||
             (cancellation_ != nullptr && cancellation_->is_cancelled());
    });

    if (cancellation_ != nullptr && cancellation_->is_cancelled()) {
      lock.unlock();
      stop_and_join();
      throw domain::CaptureException(domain::ErrorCode::Cancelled, cancellation_->reason());
    }

    if (producer_error_.has_value()) {
      const std::string err = *producer_error_;
      const domain::ErrorCode err_code = producer_error_code_;
      lock.unlock();
      stop_and_join();
      throw domain::CaptureException(err_code, err);
    }

    if (!queue_.empty()) {
      pending_ = std::move(queue_.front());
      queue_.pop_front();
      pending_offset_ = 0;
      continue;
    }

    if (producer_done_) {
      break;
    }
  }

  bytes_delivered_ += filled;
  const bool reached_eof = (bytes_delivered_ >= max_bytes_) || (filled == 0U);
  if (reached_eof) {
    stop_and_join();
  }

  return domain::SampleChunk{
      .sample_count = filled / 2U,
      .byte_count = filled,
      .eof = reached_eof,
  };
}

RtlSdrAcquisitionReport RtlSdrSampleSource::report() const {
  RtlSdrAcquisitionReport r = report_;
  r.observable_dropped_blocks = dropped_blocks_.load(std::memory_order_relaxed);
  r.observable_dropped_bytes = dropped_bytes_.load(std::memory_order_relaxed);
  return r;
}

}  // namespace herculoids::infrastructure::rtlsdr
