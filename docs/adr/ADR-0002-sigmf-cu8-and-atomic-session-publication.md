# ADR-0002: Formato SigMF `cu8` e Publicação Atômica de Sessões

- **Status**: Proposta (Contrato Provisório `0.1.0-provisional`)
- **Data**: 2026-12-22

## Contexto

O módulo Python do Hydra21 consumirá sessões gravadas pelo Herculoids-Capture. Sessões parcialmente escritas ou corrompidas não podem ser confundidas com observações válidas, e gravações podem ser grandes demais para caber integralmente em memória RAM.

## Decisão

1. Utilizar SigMF `1.2.0` com `core:datatype = "cu8"` (2 bytes por amostra complexa intercalada `I, Q`), acompanhado de `manifest.json` (`contract_version = "0.1.0-provisional"`).
2. Processar leitura, escrita e cálculo de integridade (SHA-256 e SHA-512) em *streaming* por blocos limitados (`chunk_samples`), mantendo uso de memória `O(chunk_samples)`.
3. Escrever todos os artefatos em diretório temporário oculto no mesmo diretório raiz de saída (`.tmp-<session_id>-<nonce>`), utilizando RAII para limpeza em caso de falha, e publicar a sessão final por `std::filesystem::rename` atômico somente após flush/fechamento de `recording.sigmf-data` e escrita completa de `recording.sigmf-meta` e `manifest.json`.
4. Manter metadados desconhecidos como `null` no manifesto e ausentes no SigMF, jamais inventando valores de observação.

## Consequências

- Consumidores que monitoram o diretório de sessões nunca verão uma sessão incompleta publicada sob o `session_id` final.
- Sujeito a revisão final quando o Documento Mestre / Caderno Técnico v0.1.0 for incorporado.
