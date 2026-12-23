# ADR-0006: Máquina de Estados, Cancelamento Cooperativo, Limites e Lock Concorrente

- **Status**: Aceita (HC-003) / Estados detalhados propostos para ratificação no contrato compartilhado
- **Data**: 2026-12-22

## Contexto

Para operar com segurança em sessões maiores e sob concorrência ou sinais do sistema operacional (`SIGINT`/`SIGTERM`), é necessário formalizar transições de estado, limitar o consumo de memória e disco, impedir corridas entre duas instâncias com o mesmo `session_id` e distinguir claramente atomicidade de publicação vs durabilidade física.

## Decisão

1. **Máquina de Estados (`SessionStateMachine`)**:
   - Estados: `Created` → `Staging` → `Ingesting` → `Finalizing` → `Completed`, com saídas terminais para `Cancelled`, `Failed` e `Interrupted`.
   - Estados terminais são imutáveis (qualquer tentativa de transição subsequente lança `InvalidStateTransition`).
   - Sessões publicadas continuam emitindo `"status": "completed"` no `manifest.json` para compatibilidade total com HC-001/HC-002; estados de término anormal são preservados em registros de diagnóstico (`--diagnostics-dir`) sem promover sessões incompletas.
2. **Cancelamento Cooperativo**:
   - `CancellationToken` baseado em `std::atomic<bool>`, integrado a `SIGINT`/`SIGTERM` na CLI (código de saída `130`), checado antes da abertura, em cada bloco e antes do `rename` atômico final.
3. **Limites Operacionais e Disco**:
   - `OperationalLimits` limita `max_chunk_samples`, `max_buffer_bytes` (32 MiB padrão), `max_segment_samples`, `max_session_samples`, `max_session_bytes` e `min_free_disk_bytes` (1 MiB padrão), com checagem prévia via `IDiskSpaceProvider`.
4. **Proteção Concorrente**:
   - Lock exclusivo por `session_id` (`O_CREAT | O_EXCL` + `flock(LOCK_EX | LOCK_NB)`) em `.lock-<session_id>`, liberado por RAII ao concluir ou abortar.
5. **Atomicidade vs Durabilidade**:
   - `rename()` no mesmo filesystem assegura **atomicidade de publicação**.
   - `fsync()` em arquivos e diretórios fornece **durabilidade best-effort**; durabilidade estrita contra queda de energia depende também das opções de montagem (barriers/journaling) e do cache físico do controlador de disco.

## Consequências

- Execuções concorrentes com o mesmo `session_id` resultam em exatamente uma publicação íntegra e conflito explícito (`exit_code=4`) na concorrente.
- Logs operacionais vão para `stderr`, enquanto saída estruturada (`--json`) vai exclusivamente para `stdout`.
