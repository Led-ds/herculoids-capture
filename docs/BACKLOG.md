# Backlog — Herculoids-Capture

## Entregue

- **HC-001 (Concluído)**: CLI funcional de reprodução de arquivos I/Q `cu8` em blocos limitados, arquitetura hexagonal, persistência atômica SigMF + `manifest.json`, fixture de 8 amostras (`+2000 Hz` a `8000 sps`), testes unitários/aceite (GoogleTest + CTest + ASan/UBSan) e governança inicial.
- **HC-002 (Concluído)**: Auditoria completa de SHA-256/SHA-512 (vetores NIST FIPS 180-4 e fronteiras de bloco), persistência de múltiplos segmentos (`--segment-samples` + `recording.sigmf-collection`), conciliação SigMF `1.2.0` ↔ contrato `capture/1` (`schemas/manifest.capture-v1.schema.json`), verificador de integridade (`verify --session <dir>`), proteção contra corrupção, sobrescrita, symlinks e caminhos inseguros, além de regressão completa do HC-001.
- **HC-003 (Concluído)**: Máquina de estados formal (`SessionStateMachine`), cancelamento cooperativo (`CancellationToken` + `SIGINT`/`SIGTERM`), preservação de diagnósticos (`--diagnostics-dir`) sem promover sessões incompletas, limites operacionais (bloco, buffer, segmento, sessão, espaço livre em disco), lock exclusivo concorrente por `session_id`, substituição de SHA-256/512 próprios por OpenSSL `libcrypto` 3.0.2 (Apache-2.0), separação de logs (`stderr`) e saída estruturada (`--json` em `stdout`), documentação Doxygen em português e benchmark controlado.
- **HC-004 (Concluído)**: Resiliência multiprocesso real (`fork`/`exec` concorrendo pelo mesmo `session_id`) e recuperação segura após `SIGKILL` (lock `flock` com verificação de inode + limpeza de staging órfão sem tocar processos ativos), opção explícita `--contract-version 0.1.0-provisional` (single-segment) mantendo `capture/1` como padrão, e validação ponta a ponta com executáveis reais do `spaceGhost-spectrum` (`+2.000 Hz`, `-2.000 Hz` I/Q invertido, rejeição de corrupção, `fc = null` relativo e preservação de hashes), com incompatibilidades de `capture/1` e multi-segmento documentadas em [INTEROPERABILITY_HC004.md](INTEROPERABILITY_HC004.md).

## Próximas Etapas (Propostas — Evolução C++ Temporariamente Suspensa Aguardando Alinhamento Python)

- **HC-005 (Pendente de ratificação contratual conjunta e evolução do `spaceGhost-spectrum` SG-003)**:
  - Confrontar `schemas/manifest.capture-v1.schema.json` com o Documento Mestre (`RA21-DM-001`) e o Caderno Técnico do `herculoids-capture` quando disponibilizados.
  - Reexecutar a bateria integrada para `capture/1` e multi-segmento assim que o `spaceGhost-spectrum` implementar suporte a `segments[]` e `.sigmf-collection`.
- **HC-006 — Suporte a `CF32_LE` e Validação Estrita de Metadados**:
  - Suporte ao formato `cf32_le` (8 bytes/amostra complexa IEEE-754 float32) mantendo `cu8` intacto.
  - Validação estrita RFC 3339 para `--utc-start` e suporte a `pointing` via CLI.
  - Integração de `clang-tidy` / `cppcheck` em CI/container.
- **HC-007 — Adaptador `librtlsdr` (Hardware Opcional)**:
  - Novo adaptador `RtlSdrSampleSource` implementando `ISampleSource`, isolado atrás de opção CMake (`HERCULOIDS_ENABLE_RTLSDR=OFF` por padrão).
