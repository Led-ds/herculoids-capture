# Homologação Contratual e Integração Real — HC-005

> **Distinção de governança**: este documento comprova **compatibilidade técnica demonstrada** entre os executáveis reais do ecossistema Hydra21. Ele **não** declara ratificação formal definitiva do contrato `capture/1` (que depende de aprovação conjunta do responsável pelo Hydra21 sobre `RA21-DM-001`).

## 1. Versões e Commits Verificados

| Módulo | Linguagem / Stack | Versão / Tag | Commit |
|---|---|---|---|
| **Herculoids-Capture** | C++20, CMake 3.30.5, OpenSSL 3.0.2 | `0.4.0` (baseline HC-001..HC-004.A) | `72e0a80fe05016d4f5591cfb2b1f54ff49d3168d` (branch `feat/hc-005-007-capture-completion`) |
| **SpaceGhost-Spectrum** | Python 3.10.12, NumPy 2.2.6, SciPy 1.15.3 | `0.1.0` (`SG-002.2` / `v0.1.0`) | `5e36231` (somente leitura e execução) |
| **Impossibles-Observatory** | Java 21.0.12, JavaFX 21.0.5, SQLite 3.47.1.0 | `0.6.0` (`IO-006` / `v0.6.0`) | `a985c7c` (somente leitura) |

## 2. Comparação com Documento Mestre (`RA21-DM-001`) e Caderno Técnico (`RA21-CT-001`)

| Aspecto | Proposto em `RA21-DM-001` §7.2 | Implementado em C++ (`capture/1`) e Python (`v0.1.0`) | Estratégia de Compatibilidade |
|---|---|---|---|
| Chave de versão | `schema_version: "capture/1"` | `contract_version: "capture/1"` | Manter `contract_version` em `capture/1` para não quebrar Python/JavaFX; avaliar alinhamento em `capture/2` (ADR-0007) |
| Origem vs Modalidade | `origin` (`SINTETICO`/`ARQUIVO_EXTERNO`/`CAPTURA_LOCAL`) + `ingestion_mode` (`GENERATED_REPLAY`/`FILE_REPLAY`/`SDR_CAPTURE`) | `source_kind: "file_iq"` (não comprova isoladamente se dado é sintético ou físico) | Preservar `source_kind` por retrocompatibilidade; documentar explicitamente a distinção e propor campos aditivos via ADR-0007 |
| Horários | `acquisition_start_utc`, `acquisition_end_utc`, `ingest_start_utc`, `ingest_end_utc` | `utc_start` no manifesto (`null` se desconhecido) + `ingestion_started_utc`/`ingestion_finished_utc` em diagnósticos | Nunca copiar horário de ingestão para `utc_start` |
| Estados | `PLANEJADA`, `EM_ANDAMENTO`, `FINALIZADA`, `CANCELADA`, `FALHA` | `Created`, `Staging`, `Ingesting`, `Finalizing`, `Completed`, `Cancelled`, `Failed`, `Interrupted` (`status: "completed"` no manifesto) | Mapeamento 1:1 documentado; manter `"completed"` em `capture/1` |
| Identificador | UUID string | `hc-YYYYMMDDTHHMMSSZ-<8hex>` (ou explícito na allowlist segura) | Compatível com UUIDs (allowlist aceita `[A-Za-z0-9._-]`) |
| Layout de arquivos | `capture-manifest.json` + `raw/segment-000001.iq` | `manifest.json` + SigMF `1.2.0` (`recording.sigmf-data/.meta` ou `segment_XXXX.sigmf-data/.meta` + `recording.sigmf-collection`) | Mantido SigMF `1.2.0` por interoperabilidade padrão e suporte completo em `spaceGhost-spectrum v0.1.0` |

## 3. Matriz de Compatibilidade C++ ↔ Python ↔ JavaFX

| Cenário / Capacidade | Herculoids-Capture (C++) | SpaceGhost-Spectrum (`v0.1.0`) | Impossibles-Observatory (`v0.6.0`) | Status |
|---|---|---|---|---|
| `capture/1` segmento único (`cu8`) | Produtor padrão | Consumidor (`analyze-iq` / `analyze-scientific`) | Orquestrador CLI + importador `analysis/1` & `spectrum/v1` | **Compatível** |
| `capture/1` múltiplos segmentos + `.sigmf-collection` | Produtor (`--segment-samples`) | Consumidor incremental streaming (`SG-002.2`) | Consome produtos derivados do Python | **Compatível** |
| `0.1.0-provisional` legado (segmento único) | Produtor opt-in (`--contract-version`) | Consumidor legado suportado | Consome produtos derivados do Python | **Compatível** |
| Frequência central desconhecida (`fc = null`) | Preserva `null` / ausente no SigMF | Análise relativa (`center_frequency_hz: null`) | Exibe eixo relativo sem inventar `fc` | **Compatível** |
| Corrupção / truncamento / segmento ausente | Detectado em `verify` | Rejeitado antes do DSP (`ValueError`/`FileNotFoundError`) | Rejeita pacotes inválidos (`IO-006`) | **Compatível** |

## 4. Evidências da Integração Real C++ → Python

Comandos executados sobre os binários reais (`build/debug/herculoids-capture` e `spaceGhost-spectrum/.venv/bin/spaceghost-spectrum`):

| # | Cenário | Contrato | SHA-256 Bruto | Resultado Real Python (`--fft-size 8`) | Hash Preservado? |
|---|---|---|---|---|---|
| 1 | Fixture positiva (`+2.000 Hz`, `fc=null`) | `capture/1` (1 seg) | `068560175e4c6cb71201c0c57a424c7350910b15fb01202474e17e60b4dc4a79` | `Pico: +2000.0 Hz (+51.14 dB) \| Candidato: +2000.0 Hz` (`fc=null`) | Sim |
| 2 | Fixture negativa I/Q invertido (`-2.000 Hz`) | `capture/1` (1 seg) | `06af1fd44424e605c55be6cd20285e64a23d121f8338135572c0c39b91d2ee0f` | `Pico: -2000.0 Hz (+51.14 dB) \| Candidato: -2000.0 Hz` (`fc=null`) | Sim |
| 3 | Legado provisório (`+2.000 Hz`) | `0.1.0-provisional` | `068560175e4c6cb71201c0c57a424c7350910b15fb01202474e17e60b4dc4a79` | `Pico: +2000.0 Hz (+51.14 dB) \| Candidato: +2000.0 Hz` | Sim |
| 4 | Multi-segmento (`--segment-samples 3`, `3+3+2`) | `capture/1` (3 segs) | `068560175e4c6cb71201c0c57a424c7350910b15fb01202474e17e60b4dc4a79` | `segmentos=3 \| Pico: +2000.0 Hz (+51.14 dB) \| Candidato: +2000.0 Hz` | Sim |
| 5 | Corrompido (1 bit invertido) | `capture/1` | `9274c440...` ≠ `06856017...` | Rejeitado antes do DSP (`ValueError: Falha de integridade SHA-256`) | N/A |
| 6 | Truncado (15 bytes) | `capture/1` | — | Rejeitado antes do DSP (`ValueError: Tamanho incompatível`) | N/A |
| 7 | Segmento ausente (`segment_0001.sigmf-data` removido) | `capture/1` | — | Rejeitado antes do DSP (`FileNotFoundError: segments[1].data`) | N/A |

- **Produtos científicos verificados**: `spectrum.json` em `schema_version: "spectrum/v1"`, `source_kind: "file_iq"`, `center_frequency_hz: null` (sem invenção de frequência absoluta e sem classificação como observação física).
- **Consumo JavaFX (`impossibles-observatory v0.6.0`)**: confirmado em `docs/homologation-IO-006.md` que o `JobCoordinator` consome diretamente `herculoids-capture replay --contract-version capture/1 --json` e `verify --json`, seguido pelo `spaceghost-spectrum`, mantendo compatibilidade plena.
