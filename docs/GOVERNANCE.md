# Governança — Herculoids-Capture

## 1. Documentos de Referência e Governança

- **Documento Mestre (`RA21-DM-001`, v0.1.0)** e **Caderno Técnico (`RA21-CT-001`, v0.1.0)**: incorporados em `docs/` como *Proposta para revisão*.
- **Parecer Consolidado do Conselho de IAs**: não presente neste diretório.
- **Estado do contrato `capture/1`**: compatibilidade técnica integral demonstrada entre C++, Python (`v0.1.0`) e JavaFX (`v0.6.0`) em [HOMOLOGATION_HC005.md](HOMOLOGATION_HC005.md); a **ratificação formal definitiva** permanece pendente de aprovação do responsável pelo Hydra21 (ADR-0007).

## 2. Registro de Decisões

| ID | Decisão | Status | Referência |
|---|---|---|---|
| ADR-0001 | Arquitetura hexagonal simplificada sem dependência de hardware/librtlsdr no core | Aceita (HC-001) | [ADR-0001](adr/ADR-0001-hexagonal-architecture-and-no-hardware-dep.md) |
| ADR-0002 | SigMF `cu8` + publicação atômica via diretório staging + SHA-256/SHA-512 | Proposta (Contrato Provisório) | [ADR-0002](adr/ADR-0002-sigmf-cu8-and-atomic-session-publication.md) |
| ADR-0003 | Dependências fixadas (`nlohmann/json 3.11.3`, `GoogleTest 1.14.0`, `CMake 3.30.5`, `Ninja 1.11.1.4`) | Aceita (HC-001) | [ADR-0003](adr/ADR-0003-pinned-dependencies-and-build-toolchain.md) |
| ADR-0004 | Persistência multi-segmento, contrato `capture/1`, auditoria SHA-256/512 e verificação de integridade | Aceita (HC-002) | [ADR-0004](adr/ADR-0004-multi-segment-capture-v1-and-integrity-verification.md) |
| ADR-0005 | Substituição de SHA-256/512 próprios por OpenSSL `libcrypto` 3.0.2 (Apache-2.0) | Aceita (HC-003) | [ADR-0005](adr/ADR-0005-openssl-libcrypto-for-sha256-sha512.md) |
| ADR-0006 | Máquina de estados, cancelamento cooperativo, limites operacionais e lock concorrente | Aceita (HC-003) / Proposta para contrato compartilhado | [ADR-0006](adr/ADR-0006-session-lifecycle-limits-and-concurrency-locking.md) |
| ADR-0007 | Alinhamento `capture/1` com `RA21-DM-001` e separação entre origem e modalidade | Proposta (aguarda ratificação conjunta) | [ADR-0007](adr/ADR-0007-capture-v1-alignment-and-origin-ingestion-separation.md) |
| ADR-0008 | Suporte a `cf32_le`, validação RFC 3339, apontamento e CI offline | Aceita (HC-006) | [ADR-0008](adr/ADR-0008-cf32-le-rfc3339-pointing-and-quality.md) |
| ADR-0009 | Adaptador opcional RTL-SDR (`HERCULOIDS_ENABLE_RTLSDR=OFF`) e fila limitada | Aceita (HC-007 — Offline) | [ADR-0009](adr/ADR-0009-optional-rtlsdr-adapter-and-bounded-queue.md) |

## 3. Decisões Pendentes (Propostas)

1. **Schema definitivo de `pointing`**: campos `ra_deg`, `dec_deg`, `az_deg`, `el_deg`, `frame` (J2000/ICRS/AltAz) aguardam alinhamento com o módulo de controle/efemérides do Hydra21.
2. **Política de `session_id`**: formato atual `hc-YYYYMMDDTHHMMSSZ-<8hex>` é provisório; confirmar se o ecossistema exigirá UUIDv7 ou prefixo de observatório.
3. **Suporte a formatos além de `cu8`** (`cf32_le`, `ci16_le`): reservado para etapas futuras após estabilização do `cu8`.
4. **Validação estrita de ISO-8601 em `--utc-start`**: atualmente aceita string fornecida pelo chamador; propor validação estrita RFC 3339 em HC-002.
5. **Política de lint estático (`clang-tidy` / `cppcheck`)**: ferramentas não estavam instaladas no host de desenvolvimento; recomenda-se padronizar em CI/container.
