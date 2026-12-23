#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <span>
#include <string>

#include "herculoids/domain/ports.hpp"

namespace herculoids::infrastructure {

/**
 * @brief Adaptador de leitura incremental (streaming) de arquivos I/Q brutos em blocos limitados.
 *
 * Gerencia o descritor de arquivo por RAII (std::ifstream), preserva exatamente os bytes
 * originais e detecta entrada inexistente, sem permissão, erro de leitura ou amostra truncada.
 */
class FileIqSampleSource final : public domain::ISampleSource {
 public:
  /**
   * @brief Abre o arquivo I/Q em modo binário validando existência e tipo regular.
   * @param file_path Caminho do arquivo de entrada.
   * @param format Formato das amostras complexas (padrão: SampleFormat::Cu8).
   * @throws CaptureException(InputNotFound / PermissionDenied / InputReadError).
   */
  explicit FileIqSampleSource(std::filesystem::path file_path,
                              domain::SampleFormat format = domain::SampleFormat::Cu8);

  [[nodiscard]] domain::SampleFormat format() const noexcept override;
  [[nodiscard]] std::string source_kind() const override;
  [[nodiscard]] std::optional<std::uint64_t> expected_total_bytes() const noexcept override;
  [[nodiscard]] domain::SampleChunk read_chunk(std::span<std::uint8_t> buffer,
                                               std::size_t max_samples) override;

 private:
  std::filesystem::path file_path_;
  domain::SampleFormat format_;
  std::ifstream stream_;
  std::optional<std::uint64_t> file_size_bytes_;
  bool eof_reached_ = false;
};

}  // namespace herculoids::infrastructure
