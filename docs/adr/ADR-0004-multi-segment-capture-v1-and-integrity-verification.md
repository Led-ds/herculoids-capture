# ADR-0004: Persistência Multi-Segmento, Contrato `capture/1` e Verificação de Integridade

- **Status**: Aceita (HC-002)
- **Data**: 2026-12-22

## Contexto

Com a evolução de HC-001 para HC-002, sessões precisam suportar particionamento em múltiplos segmentos sem carregar dados inteiros em memória, conciliar metadados SigMF `1.2.0` com o contrato `capture/1`, oferecer verificação pós-publicação contra corrupção/adulteração e bloquear caminhos inseguros, symlinks e sobrescritas.

## Decisão

1. **Contrato `capture/1`**:
   - `manifest.json` adota `"contract_version": "capture/1"` e inclui o array `segments[]` (mesmo para sessões de segmento único), preservando `files.data`/`files.meta` no modo single-segment para regressão total com HC-001.
2. **Múltiplos Segmentos + SigMF Collection**:
   - Quando `--segment-samples <N>` é informado, os dados são fatiados em fronteiras exatas de amostra (`2 * N` bytes), gerando pares `segment_0000.sigmf-data/.sigmf-meta`, `segment_0001...` e um arquivo `recording.sigmf-collection` (SigMF `1.2.0`) listando cada stream e o SHA-512 do respectivo `.sigmf-meta`.
   - Os hashes globais `manifest.integrity.recording_data_sha256` e `recording_data_sha512` continuam refletindo o fluxo contíguo completo da sessão.
   - `core:datetime` só é anexado ao segmento `0` quando `utc_start` é conhecido (nunca inventado para segmentos subsequentes).
3. **Auditoria de Hash & Durabilidade**:
   - `Sha256Hasher` e `Sha512Hasher` auditados contra vetores oficiais NIST FIPS 180-4 (incluindo fronteiras exatas de padding `55/56/63/64` e `111/112/127/128` bytes, 1 milhão de `'a'`s e streaming byte a byte), com rejeição de `update()` após `finalize_hex()` e proteção contra overflow de contagem de bits no SHA-256.
   - Adicionado `fsync` em arquivos e diretórios antes e após o `rename` atômico de publicação.
4. **Verificação e Segurança de Caminhos**:
   - Nova porta `ISessionVerifier` (`SigMfSessionVerifier` + `VerifySessionService`) exposta via `herculoids-capture verify --session <dir>`.
   - `path_security`: allowlist estrita para `session_id` e nomes de arquivos relativos, rejeição de `..`, prefixo `.`, separadores e symlinks.

## Consequências

- Qualquer corrupção de 1 bit em dados, truncamento, divergência entre SigMF e `capture/1`, adulteração de `.sigmf-collection` ou tentativa de path traversal/symlink é detectada de forma determinística.
- Regressão completa do fluxo HC-001 mantida.
