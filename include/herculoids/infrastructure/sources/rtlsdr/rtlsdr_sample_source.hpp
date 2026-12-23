#pragma once

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <thread>
#include <vector>

#include "herculoids/domain/cancellation.hpp"
#include "herculoids/domain/capture_error.hpp"
#include "herculoids/domain/ports.hpp"
#include "herculoids/infrastructure/sources/rtlsdr/rtlsdr_driver.hpp"

namespace herculoids::infrastructure::rtlsdr {

/**
 * @brief Parâmetros solicitados para aquisição via adaptador RTL-SDR.
 */
struct RtlSdrConfig {
  std::uint32_t device_index = 0;
  std::uint32_t center_frequency_hz = 0;
  std::uint32_t sample_rate_hz = 0;
  /// Ganho manual em dB; std::nullopt seleciona ganho automático (AGC).
  std::optional<double> manual_gain_db;
  std::optional<int> freq_correction_ppm;
  /// Total máximo de amostras complexas a adquirir antes de encerrar com EOF (obrigatório > 0).
  std::uint64_t max_samples = 0;
  /// Capacidade máxima da fila limitada produtor-consumidor em número de blocos.
  std::size_t queue_capacity_blocks = 16U;
  /// Tamanho de cada bloco USB em bytes (múltiplo de 2 para cu8).
  std::uint32_t read_block_bytes = 16384U;
};

/**
 * @brief Registro transparente dos parâmetros solicitados vs efetivamente aceitos pelo driver,
 * além da contabilidade de perdas observáveis e indeterminadas.
 */
struct RtlSdrAcquisitionReport {
  std::uint32_t requested_center_freq_hz = 0;
  std::uint32_t applied_center_freq_hz = 0;
  std::uint32_t requested_sample_rate_hz = 0;
  std::uint32_t applied_sample_rate_hz = 0;
  bool manual_gain_requested = false;
  std::optional<double> requested_gain_db;
  std::optional<double> applied_gain_db;
  std::optional<int> requested_ppm;
  int applied_ppm = 0;
  /// Blocos descartados por pressão na fila limitada (nunca descartados silenciosamente).
  std::uint64_t observable_dropped_blocks = 0;
  std::uint64_t observable_dropped_bytes = 0;
  /// Perdas abaixo da camada de callback (USB/driver) permanecem indeterminadas (true).
  bool driver_level_losses_indeterminate = true;
};

/**
 * @brief Fonte de amostras I/Q cu8 baseada em RTL-SDR implementando domain::ISampleSource.
 *
 * Opera em modelo produtor-consumidor com fila limitada: a thread produtora recebe callbacks do
 * driver sem bloquear indefinidamente (contabilizando explicitamente qualquer descarte por
 * backpressure) e read_chunk() consome blocos alinhados em cu8. O destrutor RAII garante
 * cancelamento e join da thread produtora antes de fechar o dispositivo.
 */
class RtlSdrSampleSource final : public domain::ISampleSource {
 public:
  RtlSdrSampleSource(IRtlSdrDriver& driver,
                     const RtlSdrConfig& config,
                     const domain::CancellationToken* cancellation = nullptr);
  ~RtlSdrSampleSource() override;

  RtlSdrSampleSource(const RtlSdrSampleSource&) = delete;
  RtlSdrSampleSource& operator=(const RtlSdrSampleSource&) = delete;

  [[nodiscard]] domain::SampleFormat format() const noexcept override;
  [[nodiscard]] std::string source_kind() const override;
  [[nodiscard]] std::optional<std::uint64_t> expected_total_bytes() const noexcept override;
  [[nodiscard]] domain::SampleChunk read_chunk(std::span<std::uint8_t> buffer,
                                               std::size_t max_samples) override;

  /// Retorna relatório de parâmetros solicitados vs aplicados e perdas observáveis.
  [[nodiscard]] RtlSdrAcquisitionReport report() const;

 private:
  void stop_and_join() noexcept;
  void on_driver_block(const std::uint8_t* data, std::size_t len);

  std::unique_ptr<IRtlSdrDevice> device_;
  RtlSdrConfig config_;
  const domain::CancellationToken* cancellation_;
  RtlSdrAcquisitionReport report_;

  mutable std::mutex mutex_;
  std::condition_variable cv_;
  std::deque<std::vector<std::uint8_t>> queue_;
  std::vector<std::uint8_t> pending_;
  std::size_t pending_offset_ = 0;

  std::uint64_t bytes_delivered_ = 0;
  std::uint64_t max_bytes_ = 0;
  bool producer_done_ = false;
  std::optional<std::string> producer_error_;
  domain::ErrorCode producer_error_code_ = domain::ErrorCode::InputReadError;
  std::atomic<bool> stop_requested_{false};
  std::atomic<std::uint64_t> dropped_blocks_{0};
  std::atomic<std::uint64_t> dropped_bytes_{0};
  std::thread producer_thread_;
};

}  // namespace herculoids::infrastructure::rtlsdr
