# Contrato Provisório com Python (`0.1.0-provisional`)

> **Status**: Proposta / Provisório (aguardando validação contra o Documento Mestre / Caderno Técnico v0.1.0 e integração com o módulo Python do Hydra21).

## 1. Formato de Amostras I/Q (`cu8`)

- **Padrão de encapsulamento**: SigMF `1.2.0`.
- **Datatype**: `cu8` (complex unsigned 8-bit integer).
- **Layout binário**: 2 bytes por amostra complexa, intercalados na ordem `[I_0, Q_0, I_1, Q_1, ...]`.
  - Byte `2n`: componente em fase `I[n]` (`uint8`, `0..255`).
  - Byte `2n + 1`: componente em quadratura `Q[n]` (`uint8`, `0..255`).
- **Conversão no consumidor Python**:
  O lado Python **deve** interpretar `cu8` aplicando **offset `127.5`** e **escala `127.5`**:
  ```python
  raw = np.fromfile("recording.sigmf-data", dtype=np.uint8)
  i = (raw[0::2].astype(np.float64) - 127.5) / 127.5
  q = (raw[1::2].astype(np.float64) - 127.5) / 127.5
  iq = i + 1j * q
  ```

## 2. Estrutura de uma Sessão Publicada

Cada sessão é publicada atomicamente em `<output_dir>/<session_id>/` contendo:

1. `recording.sigmf-data`: cópia fiel dos bytes brutos `cu8` recebidos da fonte.
2. `recording.sigmf-meta`: JSON SigMF `1.2.0` contendo:
   - `global.core:datatype`: `"cu8"`
   - `global.core:sample_rate`: taxa de amostragem em Hz
   - `global.core:version`: `"1.2.0"`
   - `global.core:sha512`: digest SHA-512 em hexadecimal de `recording.sigmf-data`
   - `global.core:recorder`: `"herculoids-capture/0.1.0"`
   - `captures[0].core:sample_start`: `0`
   - `captures[0].core:datetime`: incluído **apenas** quando o UTC real de início é conhecido
   - `captures[0].core:frequency`: incluído **apenas** quando a frequência central real é conhecida
   - `annotations`: `[]`
3. `manifest.json`: validado pelo schema [schemas/manifest.v0.1.0-provisional.schema.json](../schemas/manifest.v0.1.0-provisional.schema.json), contendo:
   - `contract_version`: `"0.1.0-provisional"`
   - `session_id`: identificador único da sessão
   - `source_kind`: `"file_iq"` (em HC-001)
   - `utc_start`: ISO-8601 UTC ou `null`
   - `center_frequency_hz`: número em Hz ou `null`
   - `gain_db`: número em dB ou `null`
   - `sample_rate_hz`: taxa de amostragem em Hz (`> 0`)
   - `pointing`: objeto de apontamento ou `null`
   - `datatype`: `"cu8"`
   - `iq_encoding`: `{ "format": "cu8", "bytes_per_sample": 2, "order": "interleaved_iq", "offset": 127.5, "scale": 127.5 }`
   - `total_samples`: total de amostras complexas (`total_bytes / 2`)
   - `total_bytes`: total de bytes de `recording.sigmf-data`
   - `integrity`: `{ "algorithm": "sha256", "recording_data_sha256": "<hex>", "recording_data_sha512": "<hex>" }`
   - `status`: `"completed"` (sessões incompletas nunca são publicadas)
   - `files`: mapa com nomes dos arquivos gerados

## 3. Regra de Não-Invenção de Metadados

Metadados de hardware ou observação desconhecidos (`utc_start`, `center_frequency_hz`, `gain_db`, `pointing`) **devem permanecer `null` no `manifest.json` e ausentes no `recording.sigmf-meta`**. O horário do relógio local de execução da CLI de replay **não** deve ser gravado como `utc_start` da observação.

## 4. Requisito para o Teste de Integração Python Futuro

O teste de integração futuro no módulo Python usando a fixture [tone_pos2000hz_8ksps_cu8.iq](../tests/fixtures/tone_pos2000hz_8ksps_cu8.iq) (8 amostras complexas a `8.000` amostras/s repetindo duas vezes `(255,128), (128,255), (0,128), (128,0)`) **não deve se limitar a conferir quantidade de bytes**:

1. Deve decodificar `recording.sigmf-data` com `offset = 127.5` e `scale = 127.5`.
2. Deve calcular a FFT complexa e verificar que o pico espectral principal ocorre exatamente em **`+2.000 Hz`** (`+Fs / 4`), com energia desprezível na imagem negativa (`-2.000 Hz`).
3. Deve possuir um teste negativo (ou verificação explícita de sinal) confirmando que uma inversão `I/Q` deslocaria o pico para **`-2.000 Hz`**, garantindo que a convenção de sinal de frequência e ordem `I, Q` esteja correta ponta a ponta entre C++ e Python.

## 5. Comparação e Pontos de Alinhamento Pendentes com o Contrato `capture/1` (HC-003)

> **Nota**: Como o Documento Mestre / Caderno Técnico e o parecer consolidado do Conselho de IAs não estão presentes neste diretório, o contrato `capture/1` implementado em [manifest.capture-v1.schema.json](../schemas/manifest.capture-v1.schema.json) **não** é declarado definitivo.

| Aspecto | Implementação Atual (`capture/1` local) | Ponto Pendente de Ratificação |
|---|---|---|
| Identificador de contrato | `"contract_version": "capture/1"` | Confirmar se o nome exato do campo no ecossistema é `contract_version` ou `schema_version` |
| Estados de sessão | Manifesto publicado sempre `"status": "completed"`; estados terminais anormais (`cancelled`, `failed`, `interrupted`) em registros de diagnóstico | Ratificar nomenclatura final de estados terminais compartilhados |
| Identificador de sessão | `hc-YYYYMMDDTHHMMSSZ-<8hex>` (allowlist `[A-Za-z0-9][A-Za-z0-9._-]{0,127}`) | Confirmar se o ecossistema exigirá UUIDv7 ou prefixo de estação |
| Origem e modalidade de ingestão | `source_kind: "file_iq"` | Confirmar separação entre `source_kind` e eventual campo `ingestion_mode` (`replay` vs `live`) |
| Horários | `utc_start` (observação RF real, `null` se desconhecido) separado de `ingestion_started_utc` / `ingestion_finished_utc` (diagnósticos operacionais) | Ratificar que timestamps de ingestão permaneçam fora de `utc_start` |
| Formatos I/Q | `cu8` ativo; `cf32_le` no backlog | Priorização de `cf32_le` após integração Python |
