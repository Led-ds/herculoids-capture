# Backlog — Herculoids-Capture

## Entregue

- **HC-001 (Concluído)**: CLI funcional de reprodução de arquivos I/Q `cu8` em blocos limitados, arquitetura hexagonal, persistência atômica SigMF + `manifest.json`, fixture de 8 amostras (`+2000 Hz` a `8000 sps`), testes unitários/aceite (GoogleTest + CTest + ASan/UBSan) e governança inicial.
- **HC-002 (Concluído)**: Auditoria completa de SHA-256/SHA-512 (vetores NIST FIPS 180-4 e fronteiras de bloco), persistência de múltiplos segmentos (`--segment-samples` + `recording.sigmf-collection`), conciliação SigMF `1.2.0` ↔ contrato `capture/1` (`schemas/manifest.capture-v1.schema.json`), verificador de integridade (`verify --session <dir>`), proteção contra corrupção, sobrescrita, symlinks e caminhos inseguros, além de regressão completa do HC-001.
- **HC-003 (Concluído)**: Máquina de estados formal (`SessionStateMachine`), cancelamento cooperativo (`CancellationToken` + `SIGINT`/`SIGTERM`), preservação de diagnósticos (`--diagnostics-dir`) sem promover sessões incompletas, limites operacionais (bloco, buffer, segmento, sessão, espaço livre em disco), lock exclusivo concorrente por `session_id`, substituição de SHA-256/512 próprios por OpenSSL `libcrypto` 3.0.2 (Apache-2.0), separação de logs (`stderr`) e saída estruturada (`--json` em `stdout`), documentação Doxygen em português e benchmark controlado.
- **HC-004 (Concluído)**: Resiliência multiprocesso real (`fork`/`exec` concorrendo pelo mesmo `session_id`) e recuperação segura após `SIGKILL` (lock `flock` com verificação de inode + limpeza de staging órfão sem tocar processos ativos), opção explícita `--contract-version 0.1.0-provisional` (single-segment) mantendo `capture/1` como padrão, e validação ponta a ponta com executáveis reais do `spaceGhost-spectrum` (`+2.000 Hz`, `-2.000 Hz` I/Q invertido, rejeição de corrupção, `fc = null` relativo e preservação de hashes), com incompatibilidades de `capture/1` e multi-segmento documentadas em [INTEROPERABILITY_HC004.md](INTEROPERABILITY_HC004.md).

- **HC-005 (Concluído — Homologação Técnica)**: Validação real ponta a ponta de `capture/1` (segmento único e multissegmento) e `0.1.0-provisional` contra `spaceGhost-spectrum v0.1.0` (`SG-002.2`) e verificação de compatibilidade com `impossibles-observatory v0.6.0` (`IO-006`). Matriz, evidências e proposta de alinhamento com `RA21-DM-001` em [HOMOLOGATION_HC005.md](HOMOLOGATION_HC005.md) e [ADR-0007](adr/ADR-0007-capture-v1-alignment-and-origin-ingestion-separation.md). *(Ratificação formal do contrato permanece pendente de aprovação do responsável pelo Hydra21.)*

- **HC-006 (Concluído)**: Suporte completo a `cf32_le` (8 bytes/amostra, preservação bit a bit, contabilização diagnóstica de não finitos sem substituição silenciosa), validação estrita RFC 3339 com normalização para UTC, apontamento da antena via CLI (`--az-deg`, `--el-deg`, `--ra-deg`, `--dec-deg`, `--pointing-frame`), `.clang-format`, `.clang-tidy`, preset `tsan` e workflow CI GitHub Actions. *(Nota: `spaceGhost-spectrum v0.1.0` ainda aceita apenas `cu8`, rejeitando `cf32_le` explicitamente.)*

- **HC-007 (Concluído — Offline / Driver Simulado)**: Adaptador opcional `RtlSdrSampleSource` (`include/herculoids/infrastructure/sources/rtlsdr/`), opção CMake `HERCULOIDS_ENABLE_RTLSDR=OFF` por padrão, fila limitada produtor-consumidor com contabilidade explícita de perdas observáveis e indeterminadas, RAII seguro de cancelamento/fechamento, subcomandos CLI `list-devices` e `acquire`, e suíte de testes sem hardware (`FakeRtlSdrDriver`) validada sob Debug, Release, ASan/UBSan e ThreadSanitizer.

## Pendências Posteriores à Pré-Release Técnica

- **Ratificação formal conjunta de `capture/1` (e proposta ADR-0007)** pelo responsável do Hydra21.
- **Suporte a `cf32_le` no `spaceGhost-spectrum`** (atualmente `v0.1.0` aceita apenas `cu8`).
- **Homologação física com receptor RTL-SDR real** ([PHYSICAL_HOMOLOGATION_PLAN.md](PHYSICAL_HOMOLOGATION_PLAN.md)) com `-DHERCULOIDS_ENABLE_RTLSDR=ON`.
- **Definição da licença oficial do repositório** pelo responsável do projeto.
