#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include <nlohmann/json.hpp>

#include "herculoids/application/replay_session_service.hpp"
#include "herculoids/domain/cancellation.hpp"
#include "herculoids/domain/capture_error.hpp"
#include "herculoids/infrastructure/sigmf_session_repository.hpp"
#include "herculoids/infrastructure/sigmf_session_verifier.hpp"
#include "herculoids/infrastructure/sources/rtlsdr/rtlsdr_driver.hpp"
#include "herculoids/infrastructure/sources/rtlsdr/rtlsdr_sample_source.hpp"
#include "herculoids/infrastructure/system_clock.hpp"
#include "herculoids/presentation/cli_parser.hpp"

namespace {

using herculoids::infrastructure::rtlsdr::IRtlSdrDevice;
using herculoids::infrastructure::rtlsdr::IRtlSdrDriver;
using herculoids::infrastructure::rtlsdr::RtlSdrConfig;
using herculoids::infrastructure::rtlsdr::RtlSdrDeviceInfo;
using herculoids::infrastructure::rtlsdr::RtlSdrSampleSource;

class TempDirGuard {
 public:
  explicit TempDirGuard(const std::string& name)
      : path_(std::filesystem::temp_directory_path() / ("herculoids_hc007_" + name)) {
    std::filesystem::remove_all(path_);
    std::filesystem::create_directories(path_);
  }
  ~TempDirGuard() {
    std::error_code ec;
    std::filesystem::remove_all(path_, ec);
  }
  const std::filesystem::path& path() const { return path_; }

 private:
  std::filesystem::path path_;
};

struct FakeDeviceTelemetry {
  std::atomic<bool> closed{false};
  std::atomic<int> active_callbacks{0};
  std::atomic<bool> closed_while_callback_active{false};
};

class FakeRtlSdrDevice final : public IRtlSdrDevice {
 public:
  FakeRtlSdrDevice(std::vector<std::vector<std::uint8_t>> blocks,
                   int async_return_code,
                   int delay_ms_per_block,
                   std::shared_ptr<FakeDeviceTelemetry> telemetry,
                   bool reject_rate = false)
      : blocks_(std::move(blocks)),
        async_return_code_(async_return_code),
        delay_ms_per_block_(delay_ms_per_block),
        telemetry_(std::move(telemetry)),
        reject_rate_(reject_rate) {}

  ~FakeRtlSdrDevice() override { close(); }

  int set_center_freq(std::uint32_t freq_hz) override {
    // Simula ajuste discreto de PLL do sintonizador (+10 Hz de diferença reportada)
    applied_freq_hz_ = freq_hz + 10U;
    return 0;
  }
  std::uint32_t get_center_freq() const override { return applied_freq_hz_; }

  int set_sample_rate(std::uint32_t rate_hz) override {
    if (reject_rate_) {
      return -1;
    }
    applied_rate_hz_ = rate_hz;
    return 0;
  }
  std::uint32_t get_sample_rate() const override { return applied_rate_hz_; }

  int set_tuner_gain_mode(bool) override { return 0; }
  int set_tuner_gain_tenth_db(int tenth_db) override {
    // Simula quantização de ganho do tuner (arredonda para múltiplo de 5 décimos de dB)
    applied_gain_tenth_db_ = (tenth_db / 5) * 5;
    return 0;
  }
  int get_tuner_gain_tenth_db() const override { return applied_gain_tenth_db_; }

  int set_freq_correction_ppm(int ppm) override {
    applied_ppm_ = ppm;
    return 0;
  }
  int get_freq_correction_ppm() const override { return applied_ppm_; }

  int reset_buffer() override { return 0; }

  int read_async(AsyncCallback callback, std::uint32_t, std::uint32_t) override {
    for (const auto& blk : blocks_) {
      if (cancelled_.load(std::memory_order_acquire)) {
        return 0;
      }
      if (delay_ms_per_block_ > 0) {
        std::this_thread::sleep_for(std::chrono::milliseconds(delay_ms_per_block_));
      }
      if (cancelled_.load(std::memory_order_acquire)) {
        return 0;
      }
      telemetry_->active_callbacks.fetch_add(1, std::memory_order_acq_rel);
      callback(blk.data(), blk.size());
      telemetry_->active_callbacks.fetch_sub(1, std::memory_order_acq_rel);
    }
    return cancelled_.load(std::memory_order_acquire) ? 0 : async_return_code_;
  }

  int cancel_async() noexcept override {
    cancelled_.store(true, std::memory_order_release);
    return 0;
  }

  void close() noexcept override {
    if (telemetry_->active_callbacks.load(std::memory_order_acquire) > 0) {
      telemetry_->closed_while_callback_active.store(true, std::memory_order_release);
    }
    telemetry_->closed.store(true, std::memory_order_release);
  }

 private:
  std::vector<std::vector<std::uint8_t>> blocks_;
  int async_return_code_ = 0;
  int delay_ms_per_block_ = 0;
  std::shared_ptr<FakeDeviceTelemetry> telemetry_;
  bool reject_rate_ = false;
  std::atomic<bool> cancelled_{false};
  std::uint32_t applied_freq_hz_ = 0;
  std::uint32_t applied_rate_hz_ = 0;
  int applied_gain_tenth_db_ = 0;
  int applied_ppm_ = 0;
};

class FakeRtlSdrDriver final : public IRtlSdrDriver {
 public:
  FakeRtlSdrDriver(std::vector<RtlSdrDeviceInfo> devices,
                   std::vector<std::vector<std::uint8_t>> blocks,
                   int async_rc = 0,
                   int delay_ms = 0,
                   bool reject_rate = false)
      : devices_(std::move(devices)),
        blocks_(std::move(blocks)),
        async_rc_(async_rc),
        delay_ms_(delay_ms),
        reject_rate_(reject_rate),
        telemetry_(std::make_shared<FakeDeviceTelemetry>()) {}

  std::uint32_t device_count() const override { return static_cast<std::uint32_t>(devices_.size()); }

  std::optional<RtlSdrDeviceInfo> device_info(std::uint32_t index) const override {
    if (index >= devices_.size()) {
      return std::nullopt;
    }
    return devices_[index];
  }

  std::vector<RtlSdrDeviceInfo> list_devices() const override { return devices_; }

  std::unique_ptr<IRtlSdrDevice> open(std::uint32_t index) override {
    if (index >= devices_.size()) {
      throw herculoids::domain::CaptureException(herculoids::domain::ErrorCode::InputNotFound,
                                                 "Dispositivo inexistente.");
    }
    return std::make_unique<FakeRtlSdrDevice>(blocks_, async_rc_, delay_ms_, telemetry_,
                                              reject_rate_);
  }

  const FakeDeviceTelemetry& telemetry() const { return *telemetry_; }

 private:
  std::vector<RtlSdrDeviceInfo> devices_;
  std::vector<std::vector<std::uint8_t>> blocks_;
  int async_rc_;
  int delay_ms_;
  bool reject_rate_;
  std::shared_ptr<FakeDeviceTelemetry> telemetry_;
};

TEST(HC007RtlSdrTest, FailsCleanlyWhenNoDeviceAvailable) {
  FakeRtlSdrDriver empty_driver({}, {});
  EXPECT_EQ(empty_driver.device_count(), 0U);

  RtlSdrConfig cfg;
  cfg.center_frequency_hz = 1420405800U;
  cfg.sample_rate_hz = 2400000U;
  cfg.max_samples = 8U;

  EXPECT_THROW(
      {
        try {
          RtlSdrSampleSource src(empty_driver, cfg);
        } catch (const herculoids::domain::CaptureException& ex) {
          EXPECT_EQ(ex.code(), herculoids::domain::ErrorCode::InputNotFound);
          throw;
        }
      },
      herculoids::domain::CaptureException);
}

TEST(HC007RtlSdrTest, RejectsInvalidConfigAndDriverRejection) {
  const std::vector<RtlSdrDeviceInfo> devs = {{0, "Fake RTL2832U", "Hydra", "Sim", "0001"}};
  FakeRtlSdrDriver driver_reject(devs, {}, 0, 0, true);

  RtlSdrConfig cfg;
  cfg.center_frequency_hz = 1420405800U;
  cfg.sample_rate_hz = 2400000U;
  cfg.max_samples = 8U;
  EXPECT_THROW((void)RtlSdrSampleSource(driver_reject, cfg), herculoids::domain::CaptureException);

  cfg.max_samples = 0U;
  FakeRtlSdrDriver driver_ok(devs, {});
  EXPECT_THROW((void)RtlSdrSampleSource(driver_ok, cfg), herculoids::domain::CaptureException);
}

TEST(HC007RtlSdrTest, CapturesKnownCu8SamplesPreservingDataManifestAndAppliedParams) {
  TempDirGuard tmp("capture_known");
  const std::vector<RtlSdrDeviceInfo> devs = {{0, "Fake RTL2832U", "Hydra", "Sim", "0001"}};
  // Mesma fixture de 16 bytes (+2000 Hz a 8000 sps) entregue em 2 blocos de 8 bytes
  const std::vector<std::vector<std::uint8_t>> blocks = {
      {255, 128, 128, 255, 0, 128, 128, 0},
      {255, 128, 128, 255, 0, 128, 128, 0},
  };
  FakeRtlSdrDriver driver(devs, blocks);

  RtlSdrConfig cfg;
  cfg.device_index = 0;
  cfg.center_frequency_hz = 1420405800U;
  cfg.sample_rate_hz = 8000U;
  cfg.manual_gain_db = 29.7;
  cfg.freq_correction_ppm = 12;
  cfg.max_samples = 8U;
  cfg.queue_capacity_blocks = 8U;
  cfg.read_block_bytes = 8U;

  {
    RtlSdrSampleSource source(driver, cfg);
    const auto rep = source.report();
    EXPECT_EQ(rep.requested_center_freq_hz, 1420405800U);
    EXPECT_EQ(rep.applied_center_freq_hz, 1420405810U);  // Diferença solicitada vs aceita registrada
    ASSERT_TRUE(rep.applied_gain_db.has_value());
    EXPECT_DOUBLE_EQ(*rep.applied_gain_db, 29.5);  // Quantização de ganho registrada
    EXPECT_EQ(rep.applied_ppm, 12);
    EXPECT_TRUE(rep.driver_level_losses_indeterminate);

    herculoids::infrastructure::SigMfSessionRepository repo;
    herculoids::infrastructure::DefaultSessionIdGenerator id_gen;
    herculoids::application::ReplaySessionService service(source, repo, id_gen);

    herculoids::domain::ReplayRequest req;
    req.output_root = tmp.path();
    req.session_id = "rtlsdr-sim-01";
    req.sample_rate_hz = static_cast<double>(rep.applied_sample_rate_hz);
    req.center_frequency_hz = static_cast<double>(rep.applied_center_freq_hz);
    req.gain_db = rep.applied_gain_db;
    req.chunk_samples = 3;

    const auto summary = service.execute(req);
    EXPECT_EQ(summary.metadata.source_kind, "rtlsdr");
    EXPECT_EQ(summary.total_samples, 8U);
    EXPECT_EQ(summary.total_bytes, 16U);
    EXPECT_EQ(summary.integrity.recording_data_sha256,
              "068560175e4c6cb71201c0c57a424c7350910b15fb01202474e17e60b4dc4a79");

    herculoids::infrastructure::SigMfSessionVerifier verifier;
    EXPECT_TRUE(verifier.verify(summary.session_dir).valid);
  }

  // Verifica liberação RAII limpa sem fechar durante callback ativo
  EXPECT_TRUE(driver.telemetry().closed.load());
  EXPECT_FALSE(driver.telemetry().closed_while_callback_active.load());
  EXPECT_EQ(driver.telemetry().active_callbacks.load(), 0);
}

TEST(HC007RtlSdrTest, SimulatedDisconnectOrUsbErrorDoesNotPromotePartialSession) {
  TempDirGuard tmp("disconnect");
  const std::vector<RtlSdrDeviceInfo> devs = {{0, "Fake RTL2832U", "Hydra", "Sim", "0001"}};
  const std::vector<std::vector<std::uint8_t>> blocks = {{255, 128, 128, 255}};
  FakeRtlSdrDriver driver(devs, blocks, -5 /* erro USB simulado */);

  RtlSdrConfig cfg;
  cfg.center_frequency_hz = 1420405800U;
  cfg.sample_rate_hz = 8000U;
  cfg.max_samples = 100U;  // Exige mais amostras do que chegam antes da desconexão

  {
    RtlSdrSampleSource source(driver, cfg);
    herculoids::infrastructure::SigMfSessionRepository repo;
    herculoids::infrastructure::DefaultSessionIdGenerator id_gen;
    herculoids::application::ReplaySessionService service(source, repo, id_gen);

    herculoids::domain::ReplayRequest req;
    req.output_root = tmp.path();
    req.session_id = "rtlsdr-disconnect";
    req.sample_rate_hz = 8000.0;
    req.chunk_samples = 4;

    EXPECT_THROW(
        {
          try {
            (void)service.execute(req);
          } catch (const herculoids::domain::CaptureException& ex) {
            EXPECT_EQ(ex.code(), herculoids::domain::ErrorCode::InputReadError);
            throw;
          }
        },
        herculoids::domain::CaptureException);
  }

  EXPECT_FALSE(std::filesystem::exists(tmp.path() / "rtlsdr-disconnect"));
  EXPECT_TRUE(driver.telemetry().closed.load());
  EXPECT_FALSE(driver.telemetry().closed_while_callback_active.load());
}

TEST(HC007RtlSdrTest, CooperativeCancellationStopsCleanlyWithoutPromotingPartialSession) {
  TempDirGuard tmp("cancel");
  const std::vector<RtlSdrDeviceInfo> devs = {{0, "Fake RTL2832U", "Hydra", "Sim", "0001"}};
  std::vector<std::vector<std::uint8_t>> many_blocks(50, std::vector<std::uint8_t>(16, 0x80U));
  FakeRtlSdrDriver driver(devs, many_blocks, 0, 5 /* 5ms por bloco */);

  herculoids::domain::CancellationToken token;
  std::thread canceller([&token]() {
    std::this_thread::sleep_for(std::chrono::milliseconds(15));
    token.cancel("Cancelado durante aquisição simulada");
  });

  RtlSdrConfig cfg;
  cfg.center_frequency_hz = 1420405800U;
  cfg.sample_rate_hz = 8000U;
  cfg.max_samples = 400U;

  {
    RtlSdrSampleSource source(driver, cfg, &token);
    herculoids::infrastructure::SigMfSessionRepository repo;
    herculoids::infrastructure::DefaultSessionIdGenerator id_gen;
    herculoids::application::ReplaySessionService service(source, repo, id_gen);

    herculoids::domain::ReplayRequest req;
    req.output_root = tmp.path();
    req.session_id = "rtlsdr-cancelled";
    req.sample_rate_hz = 8000.0;
    req.chunk_samples = 8;

    EXPECT_THROW((void)service.execute(req, &token), herculoids::domain::CaptureException);
  }
  canceller.join();

  EXPECT_FALSE(std::filesystem::exists(tmp.path() / "rtlsdr-cancelled"));
  EXPECT_TRUE(driver.telemetry().closed.load());
  EXPECT_FALSE(driver.telemetry().closed_while_callback_active.load());
}

TEST(HC007RtlSdrTest, QueuePressureTriggersConservativeSafeStopAndNeverPromotesLossySession) {
  TempDirGuard tmp("queue_saturation");
  const std::vector<RtlSdrDeviceInfo> devs = {{0, "Fake RTL2832U", "Hydra", "Sim", "0001"}};
  // 20 blocos entregues rapidamente para uma fila de capacidade 1 enquanto o consumidor atrasa
  std::vector<std::vector<std::uint8_t>> burst(20, std::vector<std::uint8_t>(16, 0x80U));
  FakeRtlSdrDriver driver(devs, burst, 0, 0);

  RtlSdrConfig cfg;
  cfg.center_frequency_hz = 1420405800U;
  cfg.sample_rate_hz = 8000U;
  cfg.max_samples = 160U;
  cfg.queue_capacity_blocks = 1U;
  cfg.read_block_bytes = 16U;

  {
    RtlSdrSampleSource source(driver, cfg);
    std::this_thread::sleep_for(std::chrono::milliseconds(20));

    herculoids::infrastructure::SigMfSessionRepository repo;
    herculoids::infrastructure::DefaultSessionIdGenerator id_gen;
    herculoids::application::ReplaySessionService service(source, repo, id_gen);

    herculoids::domain::ReplayRequest req;
    req.output_root = tmp.path();
    req.session_id = "rtlsdr-saturated";
    req.sample_rate_hz = 8000.0;
    req.chunk_samples = 8;

    EXPECT_THROW(
        {
          try {
            (void)service.execute(req);
          } catch (const herculoids::domain::CaptureException& ex) {
            EXPECT_EQ(ex.code(), herculoids::domain::ErrorCode::LimitExceeded);
            throw;
          }
        },
        herculoids::domain::CaptureException);

    const auto rep = source.report();
    EXPECT_GT(rep.observable_dropped_blocks, 0U);
    EXPECT_EQ(rep.observable_dropped_bytes, rep.observable_dropped_blocks * 16U);
  }

  // Sessão com perda por saturação jamais pode ser promovida como concluída
  EXPECT_FALSE(std::filesystem::exists(tmp.path() / "rtlsdr-saturated"));
  EXPECT_TRUE(driver.telemetry().closed.load());
  EXPECT_FALSE(driver.telemetry().closed_while_callback_active.load());
}

TEST(HC007RtlSdrTest, ParsesListDevicesAndAcquireCliCommands) {
  const std::vector<const char*> list_args = {"herculoids-capture", "list-devices", "--json"};
  const auto list_opts =
      herculoids::presentation::parse_cli_args(static_cast<int>(list_args.size()), list_args.data());
  EXPECT_EQ(list_opts.command, herculoids::presentation::CliCommand::ListDevices);
  EXPECT_TRUE(list_opts.json_output);

  const std::vector<const char*> acq_args = {
      "herculoids-capture", "acquire",      "-o",      "out",         "-r",      "2400000",
      "--center-freq",      "1420405800",   "--max-samples", "65536", "--device", "0",
      "--ppm",              "15",           "--auto-gain",
  };
  const auto acq_opts =
      herculoids::presentation::parse_cli_args(static_cast<int>(acq_args.size()), acq_args.data());
  EXPECT_EQ(acq_opts.command, herculoids::presentation::CliCommand::Acquire);
  EXPECT_EQ(acq_opts.acquire_max_samples, 65536U);
  EXPECT_TRUE(acq_opts.rtlsdr_auto_gain);
  ASSERT_TRUE(acq_opts.rtlsdr_ppm.has_value());
  EXPECT_EQ(*acq_opts.rtlsdr_ppm, 15);
}

}  // namespace
