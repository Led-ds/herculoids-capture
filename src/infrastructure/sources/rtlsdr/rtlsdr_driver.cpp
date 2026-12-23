#include "herculoids/infrastructure/sources/rtlsdr/rtlsdr_driver.hpp"

#include "herculoids/domain/capture_error.hpp"

#ifdef HERCULOIDS_WITH_RTLSDR
#include <rtl-sdr.h>
#include <array>
#include <cstring>
#endif

namespace herculoids::infrastructure::rtlsdr {

#ifdef HERCULOIDS_WITH_RTLSDR

namespace {

class LibRtlSdrDevice final : public IRtlSdrDevice {
 public:
  explicit LibRtlSdrDevice(rtlsdr_dev_t* handle) noexcept : handle_(handle) {}

  ~LibRtlSdrDevice() override { close(); }

  int set_center_freq(std::uint32_t freq_hz) override {
    return handle_ ? rtlsdr_set_center_freq(handle_, freq_hz) : -1;
  }

  std::uint32_t get_center_freq() const override {
    return handle_ ? rtlsdr_get_center_freq(handle_) : 0U;
  }

  int set_sample_rate(std::uint32_t rate_hz) override {
    return handle_ ? rtlsdr_set_sample_rate(handle_, rate_hz) : -1;
  }

  std::uint32_t get_sample_rate() const override {
    return handle_ ? rtlsdr_get_sample_rate(handle_) : 0U;
  }

  int set_tuner_gain_mode(bool manual) override {
    return handle_ ? rtlsdr_set_tuner_gain_mode(handle_, manual ? 1 : 0) : -1;
  }

  int set_tuner_gain_tenth_db(int tenth_db) override {
    return handle_ ? rtlsdr_set_tuner_gain(handle_, tenth_db) : -1;
  }

  int get_tuner_gain_tenth_db() const override {
    return handle_ ? rtlsdr_get_tuner_gain(handle_) : 0;
  }

  int set_freq_correction_ppm(int ppm) override {
    return handle_ ? rtlsdr_set_freq_correction(handle_, ppm) : -1;
  }

  int get_freq_correction_ppm() const override {
    return handle_ ? rtlsdr_get_freq_correction(handle_) : 0;
  }

  int reset_buffer() override { return handle_ ? rtlsdr_reset_buffer(handle_) : -1; }

  int read_async(AsyncCallback callback, std::uint32_t buf_num, std::uint32_t buf_len) override {
    if (!handle_) {
      return -1;
    }
    struct TrampolineCtx {
      AsyncCallback* cb;
    };
    TrampolineCtx ctx{&callback};
    auto trampoline = [](unsigned char* buf, std::uint32_t len, void* raw_ctx) {
      auto* c = static_cast<TrampolineCtx*>(raw_ctx);
      if (c != nullptr && c->cb != nullptr && *c->cb) {
        (*c->cb)(reinterpret_cast<const std::uint8_t*>(buf), static_cast<std::size_t>(len));
      }
    };
    return rtlsdr_read_async(handle_, trampoline, &ctx, buf_num, buf_len);
  }

  int cancel_async() noexcept override { return handle_ ? rtlsdr_cancel_async(handle_) : 0; }

  void close() noexcept override {
    if (handle_ != nullptr) {
      (void)rtlsdr_close(handle_);
      handle_ = nullptr;
    }
  }

 private:
  rtlsdr_dev_t* handle_ = nullptr;
};

class LibRtlSdrDriver final : public IRtlSdrDriver {
 public:
  std::uint32_t device_count() const override { return rtlsdr_get_device_count(); }

  std::optional<RtlSdrDeviceInfo> device_info(std::uint32_t index) const override {
    if (index >= device_count()) {
      return std::nullopt;
    }
    RtlSdrDeviceInfo info;
    info.index = index;
    const char* name = rtlsdr_get_device_name(index);
    info.name = (name != nullptr) ? name : "";
    std::array<char, 256> manuf{};
    std::array<char, 256> prod{};
    std::array<char, 256> serial{};
    if (rtlsdr_get_device_usb_strings(index, manuf.data(), prod.data(), serial.data()) == 0) {
      info.manufacturer = manuf.data();
      info.product = prod.data();
      info.serial = serial.data();
    }
    return info;
  }

  std::vector<RtlSdrDeviceInfo> list_devices() const override {
    const std::uint32_t count = device_count();
    std::vector<RtlSdrDeviceInfo> result;
    result.reserve(count);
    for (std::uint32_t i = 0; i < count; ++i) {
      if (auto info = device_info(i); info.has_value()) {
        result.push_back(std::move(*info));
      }
    }
    return result;
  }

  std::unique_ptr<IRtlSdrDevice> open(std::uint32_t index) override {
    if (device_count() == 0U || index >= device_count()) {
      throw domain::CaptureException(domain::ErrorCode::InputNotFound,
                                     "Nenhum dispositivo RTL-SDR encontrado no índice " +
                                         std::to_string(index) + ".");
    }
    rtlsdr_dev_t* raw = nullptr;
    const int rc = rtlsdr_open(&raw, index);
    if (rc != 0 || raw == nullptr) {
      throw domain::CaptureException(
          domain::ErrorCode::InputReadError,
          "Falha ao abrir dispositivo RTL-SDR índice " + std::to_string(index) +
              " (código driver=" + std::to_string(rc) + "; verifique se está ocupado ou sem permissão USB).");
    }
    return std::make_unique<LibRtlSdrDevice>(raw);
  }
};

}  // namespace

bool is_rtlsdr_compiled_in() noexcept { return true; }

std::unique_ptr<IRtlSdrDriver> make_system_rtlsdr_driver() {
  return std::make_unique<LibRtlSdrDriver>();
}

#else

bool is_rtlsdr_compiled_in() noexcept { return false; }

std::unique_ptr<IRtlSdrDriver> make_system_rtlsdr_driver() { return nullptr; }

#endif

}  // namespace herculoids::infrastructure::rtlsdr
