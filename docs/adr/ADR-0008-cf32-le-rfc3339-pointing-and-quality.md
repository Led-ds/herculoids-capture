# ADR-0008: Suporte a `cf32_le`, Validação Estrita RFC 3339 e Apontamento da Antena

- **Status**: Aceita (HC-006)
- **Data**: 2026-12-23

## Contexto

O Caderno Técnico (`RA21-CT-001`) exige suporte a `CU8` (2 bytes/amostra) e `CF32_LE` (8 bytes/amostra IEEE-754 float32 little-endian), validação estrita de timestamps UTC e registro opcional de apontamento da antena sem inventar coordenadas ou horários.

## Decisão

1. **Formato `cf32_le`**:
   - Adicionado `SampleFormat::Cf32Le` (`8` bytes/amostra complexa, `core:datatype = "cf32_le"`, `iq_encoding` com `endianness = "little"` e `float_format = "ieee754_binary32"`).
   - **Política para valores não finitos (`NaN`/`±Inf`)**: os bytes brutos **nunca** são alterados ou substituídos silenciosamente; amostras não finitas são contabilizadas em `diagnostics.non_finite_samples` para transparência científica.
   - `0.1.0-provisional` permanece restrito a `cu8`; `cf32_le` requer `capture/1`.
2. **Validação RFC 3339 (`validate_and_normalize_rfc3339_utc`)**:
   - Rejeita datas inexistentes (ex.: `2026-02-29`), fusos ausentes e caracteres extras.
   - Normaliza offsets válidos (`±HH:MM`) para UTC (`Z`), preservando frações de segundo (1..9 dígitos).
   - Mantém separação estrita entre `utc_start` (aquisição original, `null` se desconhecido) e `ingestion_started_utc` / `ingestion_finished_utc` (evento local de ingestão).
3. **Apontamento (`Pointing`)**:
   - Validação de faixas físicas: `az_deg` e `ra_deg` em `[0, 360)`, `el_deg` e `dec_deg` em `[-90, 90]`, `frame` em `{AltAz, ICRS, J2000, Galactic}`. Campos não informados permanecem `null`.
4. **Qualidade & CI**:
   - Adicionados `.clang-format`, `.clang-tidy`, preset `tsan` (ThreadSanitizer separado de ASan) e workflow GitHub Actions `.github/workflows/ci.yml` sem dependência de hardware.

## Consequências

- Compatibilidade 100% preservada com `cu8` e todos os testes HC-001..HC-005.
- Caso `spaceGhost-spectrum v0.1.0` ainda não suporte `cf32_le`, a incompatibilidade fica registrada sem modificar o projeto Python.
