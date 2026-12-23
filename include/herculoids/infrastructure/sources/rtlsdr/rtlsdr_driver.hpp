#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace herculoids::infrastructure::rtlsdr {

/**
 * @brief Metadados de identificação de um receptor RTL-SDR enumerado pelo driver.
 */
struct RtlSdrDeviceInfo {
  std::uint32_t index = 0;
  std::string name;
  std::string manufacturer;
  std::string product;
  std::string serial;
};

/**
 * @brief Interface abstrata de um dispositivo RTL-SDR aberto (gerenciado por RAII).
 *
 * Isola totalmente o driver C `librtlsdr` para permitir testes determinísticos sem hardware.
 * Não expõe transmissão RF nem habilita alimentação de acessórios (bias-tee) automaticamente.
 */
class IRtlSdrDevice {
 public:
  using AsyncCallback = std::function<void(const std::uint8_t* data, std::size_t len)>;

  virtual ~IRtlSdrDevice() = default;

  /// Configura frequência central em Hz. Retorna 0 em sucesso ou código de erro negativo do driver.
  virtual int set_center_freq(std::uint32_t freq_hz) = 0;
  [[nodiscard]] virtual std::uint32_t get_center_freq() const = 0;

  /// Configura taxa de amostragem em Hz. Retorna 0 em sucesso ou código negativo.
  virtual int set_sample_rate(std::uint32_t rate_hz) = 0;
  [[nodiscard]] virtual std::uint32_t get_sample_rate() const = 0;

  /// Seleciona ganho manual (true) ou automático (false).
  virtual int set_tuner_gain_mode(bool manual) = 0;

  /// Configura ganho manual em décimos de dB (ex.: 297 = 29.7 dB).
  virtual int set_tuner_gain_tenth_db(int tenth_db) = 0;
  [[nodiscard]] virtual int get_tuner_gain_tenth_db() const = 0;

  /// Configura correção de frequência em ppm (quando suportada).
  virtual int set_freq_correction_ppm(int ppm) = 0;
  [[nodiscard]] virtual int get_freq_correction_ppm() const = 0;

  /// Limpa buffers internos do dispositivo antes de iniciar leitura.
  virtual int reset_buffer() = 0;

  /**
   * @brief Inicia leitura assíncrona em blocos, invocando @p callback até cancel_async() ou erro.
   * @return 0 em encerramento normal/cancelado ou código negativo em erro USB/desconexão.
   */
  virtual int read_async(AsyncCallback callback, std::uint32_t buf_num, std::uint32_t buf_len) = 0;

  /// Solicita parada cooperativa da leitura assíncrona em andamento.
  virtual int cancel_async() noexcept = 0;

  /// Fecha o handle do dispositivo de forma idempotente (nunca deve ocorrer com callback ativo).
  virtual void close() noexcept = 0;
};

/**
 * @brief Porta abstrata do driver RTL-SDR para enumeração e abertura de dispositivos.
 */
class IRtlSdrDriver {
 public:
  virtual ~IRtlSdrDriver() = default;

  [[nodiscard]] virtual std::uint32_t device_count() const = 0;
  [[nodiscard]] virtual std::optional<RtlSdrDeviceInfo> device_info(std::uint32_t index) const = 0;
  [[nodiscard]] virtual std::vector<RtlSdrDeviceInfo> list_devices() const = 0;

  /**
   * @brief Abre o receptor pelo índice informado.
   * @throws domain::CaptureException em ausência de dispositivo, ocupação ou erro USB.
   */
  [[nodiscard]] virtual std::unique_ptr<IRtlSdrDevice> open(std::uint32_t index) = 0;
};

/// Indica se o binário foi compilado com suporte real a librtlsdr (HERCULOIDS_ENABLE_RTLSDR=ON).
[[nodiscard]] bool is_rtlsdr_compiled_in() noexcept;

/// Retorna o driver real librtlsdr quando compilado com suporte, ou nullptr em build offline.
[[nodiscard]] std::unique_ptr<IRtlSdrDriver> make_system_rtlsdr_driver();

}  // namespace herculoids::infrastructure::rtlsdr
