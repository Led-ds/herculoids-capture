# ADR-0009: Adaptador Opcional RTL-SDR (`HERCULOIDS_ENABLE_RTLSDR=OFF`) e Fila Limitada

- **Status**: Aceita (HC-007 — Offline / Simulado; homologação física pendente)
- **Data**: 2026-12-23

## Contexto

O Herculoids-Capture deve suportar futuramente receptores RTL-SDR via `librtlsdr` sem jamais introduzir dependência de hardware no domínio, na aplicação ou no build padrão offline.

## Decisão

1. **Isolamento completo em `infrastructure/sources/rtlsdr/`**:
   - Porta interna `IRtlSdrDriver` / `IRtlSdrDevice` isola todas as chamadas C da `librtlsdr` (`rtl-sdr.h`).
   - `RtlSdrSampleSource` implementa `domain::ISampleSource` e reutiliza integralmente `ReplaySessionService`, `SigMfSessionRepository`, `SessionStateMachine` e `SigMfSessionVerifier`.
2. **Build opcional**:
   - Opção CMake `HERCULOIDS_ENABLE_RTLSDR=OFF` por padrão.
   - Quando `ON`, valida `librtlsdr` via `PkgConfig` (`pkg_check_modules(RTLSDR REQUIRED IMPORTED_TARGET librtlsdr)`).
   - `librtlsdr` (Osmocom `rtl-sdr`, licença **GPL-2.0-or-later**) não é vinculada no build padrão offline.
3. **Modelo Produtor-Consumidor com Fila Limitada e Contabilidade de Perdas**:
   - Thread produtora executa `read_async`; callback nunca bloqueia e, sob fila cheia, contabiliza explicitamente `observable_dropped_blocks` e `observable_dropped_bytes` (sem descarte silencioso nem preenchimento com zeros).
   - Perdas abaixo do callback (camada USB/driver) permanecem declaradas como indeterminadas (`driver_level_losses_indeterminate = true`).
   - Destrutor RAII chama `cancel_async()` e realiza `join()` da thread produtora antes de chamar `close()`, garantindo que o dispositivo nunca seja fechado com callbacks ativos.
4. **Restrições de Segurança RF**:
   - Sem transmissão RF; sem ativação automática de `bias-tee` ou acessórios.

## Consequências

- 100% dos testes (incluindo ThreadSanitizer) executam sem hardware físico via `FakeRtlSdrDriver`.
- A homologação física permanece como etapa posterior ([PHYSICAL_HOMOLOGATION_PLAN.md](../PHYSICAL_HOMOLOGATION_PLAN.md)).
