#pragma once

#include "herculoids/domain/cancellation.hpp"
#include "herculoids/domain/ports.hpp"
#include "herculoids/domain/session_metadata.hpp"

namespace herculoids::application {

/**
 * @brief Caso de uso de replay de amostras I/Q para uma sessão local SigMF + capture/1.
 *
 * Orquestra validação de limites operacionais, checagem prévia de espaço em disco, máquina de
 * estados da sessão, cancelamento cooperativo, persistência transacional e coleta de diagnósticos.
 */
class ReplaySessionService {
 public:
  /**
   * @brief Constrói o serviço injetando fonte, repositório, gerador de ID e provedor de disco opcional.
   * @param source Fonte de amostras I/Q em streaming.
   * @param repository Repositório transacional de sessões.
   * @param id_generator Gerador de identificadores quando session_id não é informado.
   * @param disk_space Provedor opcional de espaço livre em disco (usa o sistema de arquivos se nulo).
   */
  ReplaySessionService(domain::ISampleSource& source,
                       domain::ISessionRepository& repository,
                       domain::ISessionIdGenerator& id_generator,
                       const domain::IDiskSpaceProvider* disk_space = nullptr);

  /**
   * @brief Executa o replay completo respeitando limites operacionais e cancelamento cooperativo.
   * @param request Parâmetros, limites e metadados opcionais do replay.
   * @param cancellation Token opcional para cancelamento cooperativo durante leitura/escrita/finalização.
   * @return Resumo da sessão publicada com métricas de diagnóstico.
   * @throws CaptureException em erro de validação, limites, disco, cancelamento, interrupção ou I/O.
   */
  [[nodiscard]] domain::SessionSummary execute(
      const domain::ReplayRequest& request,
      const domain::CancellationToken* cancellation = nullptr);

 private:
  domain::ISampleSource& source_;
  domain::ISessionRepository& repository_;
  domain::ISessionIdGenerator& id_generator_;
  const domain::IDiskSpaceProvider* disk_space_;
};

}  // namespace herculoids::application
