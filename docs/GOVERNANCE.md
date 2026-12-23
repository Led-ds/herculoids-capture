# Governança — Herculoids-Capture

## 1. Documentos Ausentes Registrados

- **Documento Mestre (`RA21-DM-001`)**, **Caderno Técnico do Herculoids-Capture** e **Parecer Consolidado do Conselho de IAs**: não encontrados no diretório `herculoids-capture` até HC-004.
- Foi localizado (somente leitura) em `~/Documentos/workspace/Hydra21/spaceGhost-spectrum/docs/` o documento `SpaceGhost-Spectrum_Caderno_Tecnico_v0.1.0.md` (`RA21-CT-002`, estado *Proposta para revisão*).
- Impacto: o contrato `capture/1` permanece **não ratificado como definitivo**, mantendo compatibilidade com HC-001/HC-002/HC-003 e interoperabilidade explícita opt-in (`--contract-version 0.1.0-provisional`) documentada em [INTEROPERABILITY_HC004.md](INTEROPERABILITY_HC004.md).

## 2. Registro de Decisões

| ID | Decisão | Status | Referência |
|---|---|---|---|
| ADR-0001 | Arquitetura hexagonal simplificada sem dependência de hardware/librtlsdr no core | Aceita (HC-001) | [ADR-0001](adr/ADR-0001-hexagonal-architecture-and-no-hardware-dep.md) |
| ADR-0002 | SigMF `cu8` + publicação atômica via diretório staging + SHA-256/SHA-512 | Proposta (Contrato Provisório) | [ADR-0002](adr/ADR-0002-sigmf-cu8-and-atomic-session-publication.md) |
| ADR-0003 | Dependências fixadas (`nlohmann/json 3.11.3`, `GoogleTest 1.14.0`, `CMake 3.30.5`, `Ninja 1.11.1.4`) | Aceita (HC-001) | [ADR-0003](adr/ADR-0003-pinned-dependencies-and-build-toolchain.md) |
| ADR-0004 | Persistência multi-segmento, contrato `capture/1`, auditoria SHA-256/512 e verificação de integridade | Aceita (HC-002) | [ADR-0004](adr/ADR-0004-multi-segment-capture-v1-and-integrity-verification.md) |
| ADR-0005 | Substituição de SHA-256/512 próprios por OpenSSL `libcrypto` 3.0.2 (Apache-2.0) | Aceita (HC-003) | [ADR-0005](adr/ADR-0005-openssl-libcrypto-for-sha256-sha512.md) |
| ADR-0006 | Máquina de estados, cancelamento cooperativo, limites operacionais e lock concorrente | Aceita (HC-003) / Proposta para contrato compartilhado | [ADR-0006](adr/ADR-0006-session-lifecycle-limits-and-concurrency-locking.md) |

## 3. Decisões Pendentes (Propostas)

1. **Schema definitivo de `pointing`**: campos `ra_deg`, `dec_deg`, `az_deg`, `el_deg`, `frame` (J2000/ICRS/AltAz) aguardam alinhamento com o módulo de controle/efemérides do Hydra21.
2. **Política de `session_id`**: formato atual `hc-YYYYMMDDTHHMMSSZ-<8hex>` é provisório; confirmar se o ecossistema exigirá UUIDv7 ou prefixo de observatório.
3. **Suporte a formatos além de `cu8`** (`cf32_le`, `ci16_le`): reservado para etapas futuras após estabilização do `cu8`.
4. **Validação estrita de ISO-8601 em `--utc-start`**: atualmente aceita string fornecida pelo chamador; propor validação estrita RFC 3339 em HC-002.
5. **Política de lint estático (`clang-tidy` / `cppcheck`)**: ferramentas não estavam instaladas no host de desenvolvimento; recomenda-se padronizar em CI/container.
