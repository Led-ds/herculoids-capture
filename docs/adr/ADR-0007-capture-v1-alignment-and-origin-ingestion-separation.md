# ADR-0007: Alinhamento de `capture/1` com `RA21-DM-001` e Separação entre Origem e Modalidade

- **Status**: Proposta (aguardando ratificação conjunta dos três módulos do Hydra21)
- **Data**: 2026-12-23

## Contexto

A homologação HC-005 confirmou interoperabilidade técnica completa de `capture/1` (segmento único e multissegmento) entre `herculoids-capture` (C++), `spaceGhost-spectrum v0.1.0` (Python) e `impossibles-observatory v0.6.0` (JavaFX). Entretanto, o Documento Mestre (`RA21-DM-001` §7.2) propõe diferenciar explicitamente **origem dos dados** (`SINTETICO`, `ARQUIVO_EXTERNO`, `CAPTURA_LOCAL`) de **modalidade de ingestão** (`GENERATED_REPLAY`, `FILE_REPLAY`, `SDR_CAPTURE`), enquanto `capture/1` atual utiliza apenas `source_kind` (`"file_iq"`).

## Decisão Proposta

1. **Preservar `capture/1` sem quebras unilaterais**: não remover nem renomear chaves existentes (`contract_version`, `source_kind`, `utc_start`, `status`) enquanto `spaceGhost-spectrum` e `impossibles-observatory` estiverem acoplados ao schema atual.
2. **Aprovação necessária para evolução (`capture/2` ou extensão acordada)**: adicionar os campos explícitos `origin` e `ingestion_mode` (além de eventual `schema_version`) somente mediante ratificação conjunta nos três repositórios.
3. **Regra imediata de integridade científica**: documentar explicitamente que `source_kind = "file_iq"` indica apenas a interface de entrada, **nunca** provando isoladamente que o dado seja sintético ou uma observação astronômica física.

## Consequências

- Zero quebra de compatibilidade com `spaceGhost-spectrum v0.1.0` e `impossibles-observatory v0.6.0`.
- Caminho claro e rastreável para ratificação formal do contrato compartilhado pelo responsável do Hydra21.
