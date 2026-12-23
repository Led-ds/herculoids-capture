#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string>

#include "herculoids/domain/cancellation.hpp"
#include "herculoids/domain/sample_format.hpp"
#include "herculoids/domain/session_metadata.hpp"

namespace herculoids::domain {

/**
 * @brief Bloco de amostras complexas I/Q retornado por uma leitura incremental.
 */
struct SampleChunk {
  std::size_t sample_count = 0;
  std::size_t byte_count = 0;
  bool eof = false;
};

/**
 * @brief Porta de entrada para fontes de amostras I/Q em streaming por blocos limitados.
 */
class ISampleSource {
 public:
  virtual ~ISampleSource() = default;

  /// Formato das amostras complexas entregues pela fonte (ex.: SampleFormat::Cu8).
  [[nodiscard]] virtual SampleFormat format() const noexcept = 0;

  /// Identificador da origem de dados (ex.: "file_iq").
  [[nodiscard]] virtual std::string source_kind() const = 0;

  /// Tamanho total estimado em bytes quando conhecido (ex.: arquivo regular); nullopt para fluxos.
  [[nodiscard]] virtual std::optional<std::uint64_t> expected_total_bytes() const noexcept {
    return std::nullopt;
  }

  /**
   * @brief Lê até @p max_samples amostras complexas no buffer pré-alocado.
   * @param buffer Espaço de destino com tamanho >= max_samples * bytes_per_sample(format()).
   * @param max_samples Limite superior de amostras complexas a ler neste bloco.
   * @throws CaptureException em erro de I/O ou amostra truncada (número ímpar de bytes em cu8).
   */
  [[nodiscard]] virtual SampleChunk read_chunk(std::span<std::uint8_t> buffer,
                                               std::size_t max_samples) = 0;
};

/**
 * @brief Porta de escrita transacional de uma sessão em diretório temporário (staging).
 *
 * Implementações devem garantir que sessões não finalizadas jamais sejam promovidas ao
 * diretório final, limpando recursos temporários via RAII em caso de erro ou cancelamento.
 */
class ISessionWriter {
 public:
  virtual ~ISessionWriter() = default;

  /// Anexa bytes alinhados ao tamanho de amostra, segmentando e atualizando hashes em streaming.
  virtual void append_bytes(std::span<const std::uint8_t> bytes) = 0;

  /**
   * @brief Finaliza metadados SigMF, manifesto capture/1 e publica atomicamente a sessão.
   * @param metadata Metadados validados da sessão.
   * @param chunks_processed Contagem de blocos processados na ingestão.
   * @param cancellation Token opcional verificado antes da publicação atômica final.
   */
  [[nodiscard]] virtual SessionSummary commit(const SessionMetadata& metadata,
                                              std::uint64_t chunks_processed,
                                              const CancellationToken* cancellation = nullptr) = 0;

  /// Aborta a sessão de forma idempotente e remove quaisquer artefatos temporários de staging.
  virtual void abort() noexcept = 0;
};

/**
 * @brief Porta de persistência responsável por abrir sessões com proteção contra sobrescrita e concorrência.
 */
class ISessionRepository {
 public:
  virtual ~ISessionRepository() = default;

  /**
   * @brief Inicia uma nova sessão em staging com lock exclusivo para o session_id informado.
   * @param output_root Diretório raiz de publicação das sessões.
   * @param session_id Identificador validado da sessão.
   * @param max_samples_per_segment Limite opcional de amostras por segmento SigMF.
   */
  [[nodiscard]] virtual std::unique_ptr<ISessionWriter> begin_session(
      const std::filesystem::path& output_root,
      const std::string& session_id,
      std::optional<std::uint64_t> max_samples_per_segment = std::nullopt,
      SampleFormat format = SampleFormat::Cu8) = 0;
};

/**
 * @brief Porta para verificação pós-publicação de integridade e conciliação SigMF <-> capture/1.
 */
class ISessionVerifier {
 public:
  virtual ~ISessionVerifier() = default;

  /// Audita hashes, alinhamento cu8, segurança de caminhos e conciliação de metadados da sessão.
  [[nodiscard]] virtual VerificationReport verify(
      const std::filesystem::path& session_dir) = 0;
};

/**
 * @brief Porta para consulta de espaço livre em disco (permite injeção determinística em testes).
 */
class IDiskSpaceProvider {
 public:
  virtual ~IDiskSpaceProvider() = default;

  /// Retorna bytes disponíveis para escrita no sistema de arquivos de @p target_dir.
  [[nodiscard]] virtual std::uint64_t available_bytes(
      const std::filesystem::path& target_dir) const = 0;
};

/**
 * @brief Porta geradora de identificadores únicos de sessão.
 */
class ISessionIdGenerator {
 public:
  virtual ~ISessionIdGenerator() = default;

  /// Gera um identificador único compatível com a allowlist de segurança de caminhos.
  [[nodiscard]] virtual std::string generate() = 0;
};

}  // namespace herculoids::domain
