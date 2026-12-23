# Changelog — Herculoids-Capture

Registro das entregas da baseline offline de aquisição e persistência I/Q do ecossistema **Hydra21**.

> **Licença do projeto**: pendente de definição formal pelo responsável do repositório (nenhuma licença foi atribuída automaticamente).

## [0.7.0] — 2026-12-23 — Pré-Release Técnica Offline (HC-005 a HC-REL-001)

### HC-REL-001 — Auditoria Final, Endurecimento e Empacotamento `0.7.0`
- Correção real dos warnings de `ftruncate` e `pwrite` no build Release (`src/infrastructure/sigmf_session_repository.cpp`) com tratamento de `EINTR`, escritas parciais e propagação tipada de erro.
- Política conservadora de parada segura em saturação da fila limitada do adaptador RTL-SDR (`ErrorCode::LimitExceeded`, sem descarte silencioso, sem preenchimento artificial e sem promoção de sessão com lacunas).
- Validação de coerência entre referenciais de apontamento (`AltAz`, `ICRS`, `J2000`, `Galactic`) e coordenadas informadas.
- Adicionada flag `--version` (`-V`) com suporte a `--json`, regras `CMake install` + `CPack` (`TGZ`), job de CI com `HERCULOIDS_ENABLE_RTLSDR=ON` (sem hardware) e [RELEASE_v0.7.0.md](docs/RELEASE_v0.7.0.md).

### HC-005 — Alinhamento e Homologação Contratual
- Validação integrada ponta a ponta entre `herculoids-capture`, `spaceGhost-spectrum v0.1.0` (`SG-002.2`) e verificação de compatibilidade com `impossibles-observatory v0.6.0` (`IO-006`) em [HOMOLOGATION_HC005.md](docs/HOMOLOGATION_HC005.md) e [ADR-0007](docs/adr/ADR-0007-capture-v1-alignment-and-origin-ingestion-separation.md).

### HC-006 — `cf32_le`, RFC 3339, Apontamento e Qualidade
- Suporte completo ao formato SigMF `cf32_le` (8 bytes/amostra IEEE-754 LE) com preservação bit a bit e contagem diagnóstica de amostras não finitas sem substituição silenciosa ([ADR-0008](docs/adr/ADR-0008-cf32-le-rfc3339-pointing-and-quality.md)).
- Validação estrita RFC 3339 com normalização UTC (`validate_and_normalize_rfc3339_utc`) e apontamento validado via CLI (`--az-deg`, `--el-deg`, `--ra-deg`, `--dec-deg`, `--pointing-frame`).
- Adicionados `.clang-format`, `.clang-tidy`, preset `tsan` (ThreadSanitizer) e CI GitHub Actions (`.github/workflows/ci.yml`).

### HC-007 — Adaptador Opcional RTL-SDR (Offline / Simulado)
- Adaptador `RtlSdrSampleSource` isolado em `infrastructure/sources/rtlsdr/` sob `HERCULOIDS_ENABLE_RTLSDR=OFF` por padrão, com fila limitada produtor-consumidor, contabilidade explícita de perdas, RAII seguro e subcomandos CLI `list-devices` e `acquire` ([ADR-0009](docs/adr/ADR-0009-optional-rtlsdr-adapter-and-bounded-queue.md), [PHYSICAL_HOMOLOGATION_PLAN.md](docs/PHYSICAL_HOMOLOGATION_PLAN.md)).

## [0.4.0] — 2026-12-22 — Baseline HC-001 a HC-004.A

### HC-001 — Replay I/Q `cu8` e Publicação Atômica
- Arquitetura hexagonal simplificada (`domain`, `application`, `infrastructure`, `presentation`) em C++20 sem dependência de hardware ou `librtlsdr`.
- Leitura em blocos limitados (`FileIqSampleSource`) com preservação exata de bytes e detecção de arquivo inexistente, vazio ou amostra truncada (bytes ímpares em `cu8`).
- Persistência em diretório oculto de staging com limpeza RAII e publicação atômica (`recording.sigmf-data`, `recording.sigmf-meta` SigMF `1.2.0`, `manifest.json`).
- Fixture contratual de 8 amostras complexas (`tone_pos2000hz_8ksps_cu8.iq`, `+2.000 Hz` a `8.000 sps`) e normalização acordada (`offset = 127.5`, `scale = 127.5`).

### HC-002 — Persistência Multi-Segmento, Contrato `capture/1` e Integridade
- Suporte a múltiplos segmentos via `--segment-samples <n>` (`segment_XXXX.sigmf-data/.sigmf-meta` + `recording.sigmf-collection` SigMF `1.2.0`).
- Evolução do manifesto para `capture/1` (`schemas/manifest.capture-v1.schema.json`) com conciliação estrita SigMF ↔ `capture/1`.
- Verificador pós-publicação (`herculoids-capture verify --session <dir>`) validando hashes em streaming, alinhamento `cu8`, metadados e `recording.sigmf-collection`.
- Proteção contra sobrescrita, corrupção, travessia de caminhos e symlinks (`path_security`), além de `fsync` em arquivos e diretórios.

### HC-003 — Estados, Cancelamento, Limites, Diagnósticos e Auditoria de Hashing
- Máquina de estados formal (`SessionStateMachine`: `Created`, `Staging`, `Ingesting`, `Finalizing`, `Completed`, `Cancelled`, `Failed`, `Interrupted`) impedindo reabertura de estados terminais.
- Cancelamento cooperativo (`CancellationToken` + `SIGINT`/`SIGTERM`, código de saída `130`).
- Limites operacionais de bloco, buffer em RAM, segmento, sessão e validação prévia de espaço livre em disco (`IDiskSpaceProvider`).
- Lock exclusivo concorrente por `session_id`, diagnósticos com relógio monotônico + UTC de evento de ingestão, logs em `stderr`, saída estruturada `--json` em `stdout` e persistência opcional em `--diagnostics-dir`.
- Substituição da implementação própria de SHA-256/SHA-512 por **OpenSSL `libcrypto` 3.0.2** (`EVP_MD_CTX` sob RAII, licença Apache-2.0; [ADR-0005](docs/adr/ADR-0005-openssl-libcrypto-for-sha256-sha512.md)).
- Documentação Doxygen em português nas interfaces públicas (`include/herculoids/`) e diretriz registrada no `AGENTS.md`.

### HC-004 / HC-004.A — Resiliência Multiprocesso, `SIGKILL` e Interoperabilidade Real C++ ↔ Python
- Endurecimento do lock exclusivo (`open` + `flock` + verificação de inode) com recuperação segura de locks e diretórios de staging órfãos após `SIGKILL`.
- Correção de colisão de prefixo em `recover_abandoned_staging()` exigindo nonce hexadecimal exato de 16 caracteres (`is_exact_staging_nonce()`), garantindo isolamento entre identificadores como `session-01` e `session-01-extra`.
- Flag explícita opt-in `--contract-version 0.1.0-provisional` (single-segment), mantendo `capture/1` como padrão.
- Validação ponta a ponta com executáveis reais do `spaceGhost-spectrum` (`+2.000 Hz`, `-2.000 Hz` com `I/Q` invertidos, rejeição de corrupção antes do DSP, `fc = null` relativo e preservação de hashes), registrando objetivamente as incompatibilidades de `capture/1` e multi-segmento no consumidor Python `SG-002` ([INTEROPERABILITY_HC004.md](docs/INTEROPERABILITY_HC004.md)).
- Consolidação de fixture negativa (`tests/fixtures/tone_neg2000hz_8ksps_cu8.iq`) e exemplos reais em `docs/examples/`.

## [Pendente]
- **HC-005**: Ratificação contratual conjunta de `capture/1` após evolução do `spaceGhost-spectrum` (`SG-003`).
- **HC-006**: Suporte a `CF32_LE`, validação RFC 3339 e análise estática em CI.
- **HC-007**: Adaptador opcional `librtlsdr` (hardware físico).
