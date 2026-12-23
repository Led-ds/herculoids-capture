# Interoperabilidade C++ ↔ Python (HC-004)

Validação executada com os binários reais de **Herculoids-Capture (`0.4.0`, C++20)** e **SpaceGhost-Spectrum (`0.1.0` / incremento `SG-002`, Python `3.10.12`)**, sem alterar o código-fonte do projeto Python e sem inventar metadados.

## 1. Matriz de Compatibilidade C++ (`capture/1`) ↔ Python (`SG-002`)

| Aspecto | Herculoids-Capture (padrão `capture/1`) | Herculoids-Capture (`--contract-version 0.1.0-provisional`) | SpaceGhost-Spectrum (`SG-002`) | Compatibilidade |
|---|---|---|---|---|
| `contract_version` | `"capture/1"` | `"0.1.0-provisional"` | Exige `"0.1.0-provisional"` | Incompatível no padrão `capture/1`; **compatível** com opt-in `0.1.0-provisional` |
| Chave `segments[]` no `manifest.json` | Presente (1 ou N segmentos) | Ausente | Rejeita chaves extras (`keys != _MANIFEST_REQUIRED_KEYS`) | Incompatível em `capture/1`; **compatível** em `0.1.0-provisional` |
| Multi-segmento (`segment_XXXX` + `.sigmf-collection`) | Suportado em `capture/1` | Rejeitado explicitamente | Não suportado (exige `files: {data, meta, manifest}`) | **Incompatível** (proposto para backlog Python SG-003) |
| Encapsulamento SigMF | `1.2.0` (`core:datatype = "cu8"`, `core:sha512`) | `1.2.0` (`core:datatype = "cu8"`, `core:sha512`) | Exige SigMF `1.2.0` (`cu8`, `core:sha512`) | **Compatível** |
| Ordem e normalização `cu8` | Intercalado `[I, Q]`, `offset = 127.5`, `scale = 127.5` | Intercalado `[I, Q]`, `offset = 127.5`, `scale = 127.5` | `((raw - 127.5) / 127.5)`, `I + 1j*Q` | **Compatível** (confirmado em `+2.000 Hz` e `-2.000 Hz`) |
| Integridade (`SHA-256` / `SHA-512`) | OpenSSL 3.0.2 (`libcrypto`) | OpenSSL 3.0.2 (`libcrypto`) | `hashlib.sha256` / `sha512` | **Compatível** (rejeição bit a bit confirmada) |
| Metadados desconhecidos (`fc`, `utc_start`, `gain`, `pointing`) | `null` no manifesto, ausentes no SigMF | `null` no manifesto, ausentes no SigMF | Aceita `null` e opera em eixo relativo sem inventar `fc` | **Compatível** |
| Proveniência / fixture sintética | `source_kind = "file_iq"` (não declara observação física) | `source_kind = "file_iq"` | `source_kind = "file_iq"` em `spectrum/v1` | **Compatível** |

## 2. Mapeamento entre `0.1.0-provisional` e `capture/1`

- `0.1.0-provisional` (HC-001 / SG-002): exatamente 15 chaves obrigatórias em `manifest.json`, modo single-segment (`recording.sigmf-data`, `recording.sigmf-meta`, `manifest.json`).
- `capture/1` (HC-002 / HC-003 / HC-004): evolui `contract_version` para `"capture/1"` e adiciona `segments[]` (com índices, offsets, contagens e hashes por segmento) + suporte opcional a `files.collection = "recording.sigmf-collection"` para sessões multi-segmento.
- O contrato `capture/1` permanece **não ratificado como definitivo** até revisão conjunta com o Documento Mestre (`RA21-DM-001`, ainda ausente neste repositório).

## 3. Evidências dos Cenários Executados com Binários Reais

1. **Fixture original (`+2.000 Hz`, `8.000 sps`, `fc = null`, `--contract-version 0.1.0-provisional`)**:
   - C++ publicou 16 bytes (`SHA-256 = 068560175e4c6cb71201c0c57a424c7350910b15fb01202474e17e60b4dc4a79`).
   - Python (`spaceghost-spectrum analyze-iq --fft-size 8`): `Pico: +2000.0 Hz (+51.14 dB) | Candidato: +2000.0 Hz`, `fc=null (desconhecida)`, `center_frequency_hz: None`.
   - Hash `SHA-256` dos dados brutos idêntico antes e depois do processamento Python.
2. **Fixture com I/Q invertidos (`-2.000 Hz`, `--contract-version 0.1.0-provisional`)**:
   - C++ publicou 16 bytes (`SHA-256 = 06af1fd44424e605c55be6cd20285e64a23d121f8338135572c0c39b91d2ee0f`).
   - Python: `Pico: -2000.0 Hz (+51.14 dB) | Candidato: -2000.0 Hz`.
3. **Sessão `capture/1` single-segment (padrão C++) → Python SG-002**:
   - C++ `verify` aprovado; Python rejeitou (`exit=1`): `ValueError: manifest.json incompatível com contrato 0.1.0-provisional. Faltando=[], Extras=['segments']`.
4. **Sessão multi-segmento (`--segment-samples 3`, `3+3+2` amostras, `capture/1`)**:
   - C++ `verify` aprovado; recomposição concatenada dos 3 `.sigmf-data` produz exatamente `SHA-256 = 068560175e4c6cb71201c0c57a424c7350910b15fb01202474e17e60b4dc4a79`.
   - Python SG-002 rejeitou (`exit=1`) por não suportar ainda `capture/1`, `segments[]` e `recording.sigmf-collection`.
5. **Sessão corrompida (1 bit invertido em `recording.sigmf-data`)**:
   - Python rejeitou **antes do DSP** (`exit=1`): `ValueError: Falha de integridade SHA-256 em recording.sigmf-data`, sem criar diretório de saída científica.

## 4. Proposta para o Backlog do SpaceGhost-Spectrum (SG-003)

Sem alterar o repositório irmão nesta entrega, propõe-se para o backlog do `spaceGhost-spectrum`:
1. Aceitar `contract_version = "capture/1"` (mantendo retrocompatibilidade com `"0.1.0-provisional"`).
2. Validar e consumir o array `segments[]` e `recording.sigmf-collection` (SigMF `1.2.0`), recompondo segmentos em streaming com verificação de SHA-256/SHA-512 por segmento e global antes do DSP.

## 6. Artefatos e Exemplos Reais Consolidados para o Teste Contratual do Python

Gerados diretamente pelo executável `herculoids-capture` para consumo somente leitura pela suíte contratual futura do `spaceGhost-spectrum`:

- **Fixtures binárias (`tests/fixtures/`)**:
  - `tone_pos2000hz_8ksps_cu8.iq` (`+2.000 Hz` a `8.000 sps`, `SHA-256 = 068560175e4c6cb71201c0c57a424c7350910b15fb01202474e17e60b4dc4a79`).
  - `tone_neg2000hz_8ksps_cu8.iq` (`-2.000 Hz` com `I/Q` invertidos, `SHA-256 = 06af1fd44424e605c55be6cd20285e64a23d121f8338135572c0c39b91d2ee0f`).
- **Exemplos reais de manifestos e coleção (`docs/examples/`)**:
  - `docs/examples/manifest.capture-v1.single-segment.json` (`capture/1`, segmento único).
  - `docs/examples/manifest.capture-v1.multi-segment.json` (`capture/1`, 3 segmentos `3+3+2` amostras).
  - `docs/examples/recording.capture-v1.sigmf-collection` (SigMF `1.2.0` collection multi-segmento).
  - `docs/examples/manifest.0.1.0-provisional.single-segment.json` (`0.1.0-provisional`, opt-in compatível com `SG-002`).
- **Schemas (`schemas/`)**:
  - `schemas/manifest.capture-v1.schema.json`
  - `schemas/manifest.v0.1.0-provisional.schema.json`

## 7. Verificação Complementar de Resiliência (Prefixo Semelhante e `SIGKILL`)

- **Correção reproduzida em HC-004**: `recover_abandoned_staging()` exigia apenas prefixo `.tmp-<session_id>-`, o que permitiria colisão entre `session-01` e `session-01-extra`. Endurecido com validação estrita de sufixo hexadecimal de 16 caracteres (`is_exact_staging_nonce()`), garantindo que a recuperação de `session-01` jamais remova diretórios de staging de `session-01-extra` ou `session-01-deadbeef`.
- **SIGKILL antes e imediatamente após `rename()` atômico**: confirmado que nenhum pacote incompleto é promovido antes da publicação e que uma sessão publicada antes do `SIGKILL` permanece 100% válida no `SigMfSessionVerifier`.

## 5. Esclarecimento da Divergência 16 MiB vs 32 MiB no Relatório HC-003

No comando de benchmark de HC-003, o texto de banner imprimiu `"32 MiB"`, porém o comando gerador escreveu `8 bytes × 2 Mi = 16.777.216 bytes` (**16 MiB**, `8.388.608` amostras complexas `cu8`), exatamente como registrado na tabela final de métricas de HC-003 (`16 MiB`, `13,04 MiB/s`, Max RSS `8.184 KiB`).
