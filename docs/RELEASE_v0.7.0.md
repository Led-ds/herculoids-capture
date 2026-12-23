# Pré-Release Técnica — Herculoids-Capture v0.7.0 (Offline)

> **Aviso de Escopo**: esta é uma **pré-release técnica offline** (`HERCULOIDS_ENABLE_RTLSDR=OFF`) destinada à auditoria de engenharia e integração com o ecossistema **Hydra21**. **Não** representa um instrumento cientificamente calibrado nem homologado em observações astronômicas reais.

## 1. Escopo da Pré-Release `0.7.0`
- Replay I/Q em streaming com preservação bit a bit para `cu8` (2 B/amostra) e `cf32_le` (8 B/amostra IEEE-754 LE, política conservadora de preservação e contagem diagnóstica de valores não finitos sem confundir integridade binária com validade científica).
- Persistência multi-segmento SigMF `1.2.0` (`recording.sigmf-collection`) + manifesto `capture/1` (com opt-in legado `--contract-version 0.1.0-provisional`).
- Verificador pós-publicação (`verify`), máquina de estados formal, cancelamento cooperativo (`SIGINT`/`SIGTERM`), lock exclusivo concorrente recuperável após `SIGKILL` com proteção contra colisão de prefixo (`is_exact_staging_nonce`), validação estrita RFC 3339 e coerência de apontamento (`AltAz`, `ICRS`, `J2000`, `Galactic`).
- Adaptador opcional `RtlSdrSampleSource` isolado sob `HERCULOIDS_ENABLE_RTLSDR=OFF` por padrão, com política conservadora de parada segura em saturação da fila limitada (validado exclusivamente com `FakeRtlSdrDriver`; homologação física pendente em [PHYSICAL_HOMOLOGATION_PLAN.md](PHYSICAL_HOMOLOGATION_PLAN.md)).

## 2. Requisitos de Instalação (Pacote Offline Linux x86_64)
- Sistema operacional: Linux `x86_64` (testado em Ubuntu 22.04 LTS, glibc `>= 2.35`).
- Dependência dinâmica principal: `OpenSSL 3.0` (`libcrypto.so.3`), `libstdc++.so.6`, `libgcc_s.so.1`, `libc.so.6`.
- Nenhuma dependência de `librtlsdr` ou hardware USB conectado.

## 3. Licenciamento e Pendência Crítica antes de Distribuição com `librtlsdr`
- **Licença do Herculoids-Capture**: **ainda não definida** (pendente de autorização formal do responsável pelo projeto).
- **Dependências da pré-release offline (`HERCULOIDS_ENABLE_RTLSDR=OFF`)**:
  - `OpenSSL (libcrypto 3.0.2)`: **Apache-2.0**
  - `nlohmann/json (3.11.3)`: **MIT**
  - `GoogleTest (1.14.0)` *(somente testes)*: **BSD-3-Clause**
- **Atenção para distribuição futura com `HERCULOIDS_ENABLE_RTLSDR=ON`**:
  - `librtlsdr` (Osmocom) é licenciada sob **GPL-2.0-or-later**.
  - A licença **Apache-2.0** (OpenSSL 3.0) é incompatível com GPL-2.0-only, sendo compatível com **GPL-3.0-or-later**. Portanto, antes de distribuir binários pré-compilados com `HERCULOIDS_ENABLE_RTLSDR=ON` vinculados simultaneamente a `OpenSSL 3` e `librtlsdr`, será obrigatório definir a licença do projeto e confirmar a compatibilidade de distribuição sob GPL-3.0+. O pacote offline `v0.7.0` não vincula `librtlsdr`.

## 4. Compatibilidade e Pendências
- **Compatível com `SpaceGhost-Spectrum v0.1.0` (`SG-002.2`)**: `cu8` em `capture/1` (segmento único e multissegmento) e `0.1.0-provisional`.
- **Incompatibilidades documentadas no consumidor Python `v0.1.0`**: `cf32_le` e `source_kind = "rtlsdr"` ainda não são aceitos pelo `SpaceGhost-Spectrum v0.1.0`.
- **Ratificação contratual**: `capture/1` permanece tecnicamente validado, mas **não formalmente ratificado** sem aprovação conjunta do responsável pelo Hydra21 ([ADR-0007](adr/ADR-0007-capture-v1-alignment-and-origin-ingestion-separation.md)).
