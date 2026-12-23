# Herculoids-Capture
## Caderno Técnico — Aquisição e preservação de I/Q

| Controle | Informação |
|---|---|
| ID | RA21-CT-001 |
| Versão | 0.1.0 |
| Data | 22/12/2026 |
| Estado | Proposta para revisão |
| Linguagem | C++ |
| Documento superior | RA21-DM-001, v0.1.0 |
| Marco | M2; integração M3; SDR real somente em M7 |

## 1. Missão e delimitação

Receber amostras complexas I/Q em blocos, preservar seu conteúdo e contexto de aquisição, entregar pacotes íntegros e reproduzíveis ao SpaceGhost-Spectrum e fornecer status ao Impossibles-Observatory. É a camada de aquisição/ingestão, não o responsável por calcular FFT, detectar hidrogênio ou apresentar interpretação astronômica.

Começar pelo replay de arquivos locais (sem SDR, antena ou compra). A futura fonte SDR usará driver aberto, isolado por adaptador. A ingestão de fixture mantém a marcação SINTETICO e usa GENERATED_REPLAY; arquivo externo usa FILE_REPLAY, e aquisição física SDR_CAPTURE. A modalidade não modifica a origem.

### Objetivos específicos

| ID | Objetivo | Evidência |
|---|---|---|
| HC-OBJ-01 | Desacoplar origem do fluxo de persistência. | Mesmos testes de contrato para fontes simuladas e replay. |
| HC-OBJ-02 | Ler e escrever arquivos sem carregar toda a captura em memória. | Benchmark de memória e I/O com fixture de tamanho controlado. |
| HC-OBJ-03 | Garantir integridade, ordem e contagem de amostras. | Manifesto, hashes, validação de truncamento e reconstituição. |
| HC-OBJ-04 | Tornar interrupções explícitas e seguras. | Testes de cancelamento, erro de leitura e falha de disco. |
| HC-OBJ-05 | Preparar integração com SDR sem dependência dele na fase inicial. | Interfaces e adaptador futuro; testes offline. |

## 2. Tecnologia proposta

- C++20, RAII, STL, tipos de tamanho explícito e propriedade de recursos bem definida.
- CMake + presets, CTest; um framework de testes (Catch2 ou GoogleTest, ADR pendente).
- JSON: biblioteca candidata nlohmann/json; hashing SHA-256 por biblioteca mantida (escolha após verificação de licença/compatibilidade). Não implementar primitivas criptográficas próprias.
- Driver futuro: librtlsdr/RTL-SDR aberto, encapsulado em adapter; build opcional. Validar versão e comportamento antes da integração.
- Ferramentas sugeridas: compilador Clang/GCC, clang-format, clang-tidy, sanitizers quando suportados, CI Linux e macOS. Windows fica condicionado a testes.
- Evitar framework pesado de UI, servidor web, broker, banco de dados e FFT no núcleo.

## 3. Arquitetura lógica

```mermaid
flowchart TB
  CLI[CLI / interface de processo]
  USE[CaptureSession / orquestrador]
  DOM[Domínio: sessão, parâmetros, segmentos]
  SRC[Port: IQSource]
  STOR[Port: SegmentWriter / ManifestStore]
  FILE[Adapter: FileReplaySource]
  MOCK[Adapter: MemoryReferenceSource]
  SDR[Adapter futuro: RTLSDRSource]
  FS[Adapter: Filesystem]
  CLI --> USE
  USE --> DOM
  USE --> SRC
  USE --> STOR
  FILE -. implementa .-> SRC
  MOCK -. implementa .-> SRC
  SDR -. implementa .-> SRC
  FS -. implementa .-> STOR
```

A dependência de código aponta das implementações para interfaces de domínio/aplicação. O orquestrador não conhece USB nem detalhes de arquivo. O domínio não depende de JSON, biblioteca SDR ou terminal.

| Componente | Responsabilidade |
|---|---|
| CaptureConfig | Validar taxa, centro, formato, limite de tamanho e metadados, preservando desconhecidos. |
| IQSource | Abrir, entregar blocos, informar fim/erro e fechar; metadados e perdas observáveis. |
| SampleBlock | Dados e quantidade complexa, offset sequencial; posse/lifetime explícitos. |
| CaptureSession | Coordenar estado, cancelamento, métricas, fonte e persistência. |
| SegmentWriter | Rotacionar segmentos por limite configurado, contar bytes, calcular hash. |
| ManifestStore | Serializar/validar o contrato capture/1 e finalizar pacote. |
| CaptureMetrics | Blocos, amostras, bytes, duração, perdas se mensuráveis, falhas. |
| FileReplaySource | Leitura incremental de CU8/CF32_LE sem depender de dispositivo. |
| RTLSDRSource (futuro) | Adaptar configuração, callbacks e erros do driver; isolamento de detalhes de hardware. |

## 4. Estrutura proposta de repositório

```text
Herculoids-Capture/
  CMakeLists.txt
  CMakePresets.json
  include/herculoids/
    domain/
    application/
    ports/
  src/
    domain/
    application/
    infrastructure/
      replay/
      storage/
      sdr/              # posterior
    cli/
  tests/
    unit/
    contract/
    integration/
    fixtures/
  docs/
    architecture/
    adr/
    operations/
  README.md
  AGENTS.md
  CHANGELOG.md
```

Fixtures grandes ficam fora do Git ou são geradas deterministicamente; fixtures contratuais pequenas devem ser versionadas.

## 5. Casos de uso e requisitos

| ID | Caso / requisito | Critério de aceite |
|---|---|---|
| HC-RF-01 | Validar configuração e arquivo | Rejeitar formato desconhecido, arquivo truncado ou tamanho fora da política; para metadado essencial ausente, permitir apenas importação documental com ressalva e bloquear análise absoluta; informar razão. |
| HC-RF-02 | Reproduzir I/Q | Ler blocos em ordem, preservar bytes e contagem; cada amostra contém par I/Q completo. |
| HC-RF-03 | Persistir segmentos | Nome previsível, caminho relativo seguro, contagem/byte_count e hash corretos. |
| HC-RF-04 | Finalizar sessão | Manifesto capture/1 válido somente após segmentos reconciliados; seleção de origem explícita. |
| HC-RF-05 | Cancelar captura | Liberar recursos; manifestar CANCELADA, sem resultado apresentado como completo. |
| HC-RF-06 | Diagnosticar falha | Erro específico e estado FALHA, preservando informação útil e sem sobrescrever bruto anterior. |
| HC-RF-07 | Expor status | Progresso por contagem/bytes se total conhecido; indeterminado se não. |
| HC-RF-08 | Adquirir via SDR (futuro) | Adaptador opcional, com configuração validada, captura em blocos e perdas declaradas. |

### Fluxo de replay

1. Receber arquivo, metadados, ID novo e diretório de saída autorizado.
2. Validar tamanho e formato declarado (extensão não é evidência de conteúdo), rejeitar caminhos inseguros e confirmar espaço/cotas.
3. Abrir fonte e writer; criar estrutura temporária.
4. Ler bloco alinhado ao tamanho da amostra; escrever na ordem, contabilizar e atualizar hash.
5. Ao EOF, certificar ausência de bytes incompletos e reconciliar contagens.
6. Fechar arquivos, finalizar manifesto e tornar pacote disponível para consumidores.
7. Em falha/cancelamento, interromper e registrar estado; proteger segmentos completos, invalidar pacote parcial para processamento automático.

```mermaid
sequenceDiagram
  participant UI as CLI/Observatory
  participant S as CaptureSession
  participant F as IQSource
  participant W as SegmentWriter
  participant M as ManifestStore
  UI->>S: iniciar replay(config)
  S->>F: abrir
  loop blocos alinhados
    S->>F: ler
    F-->>S: bloco / status
    S->>W: persistir e contabilizar
  end
  S->>W: fechar / reconciliar
  S->>M: finalizar manifesto
  S-->>UI: estado/caminho
```

### Erros e estados

Código de máquina proposto: INVALID_CONFIG, UNSUPPORTED_FORMAT, INCOMPLETE_SAMPLE, READ_ERROR, WRITE_ERROR, DISK_QUOTA, SOURCE_DISCONNECTED (futuro), SEGMENT_MISMATCH, CANCELLED. Mensagem legível acompanha código e contexto sem caminho sensível desnecessário. Estados seguem §6.2 do Mestre.

## 6. Dados e concorrência

- Contrato capture/1 e layout do Documento Mestre são normativos quando ratificados: CU8 (2 bytes/amostra complexa) ou CF32_LE (8 bytes/amostra complexa); I antes de Q. Não converter silenciosamente.
- Preservar origem do arquivo e, se conhecido, UTC da observação original; UTC de replay/ingestão é outro campo. Não inventar horários, ganho, apontamento ou perda.
- No replay inicial, preferir pipeline síncrono incremental; não precisar de threads para provar contrato.
- Para SDR futuro, avaliar produtor/consumidor com fila limitada e política de backpressure. Se callback não puder bloquear, perdas devem ser medidas quando possível e declaradas, inclusive quando indeterminadas. Não preencher lacunas com zeros sem política explícita.
- Cancelamento cooperativo, RAII para handles e fechamento, sem deadlock. Escrita temporária e finalização no mesmo volume; falha durante finalização não promove pacote parcial.
- Limites: tamanho de bloco, segmento, total de sessão e fila são configurações validadas; não fixar tamanho arbitrário antes de benchmark. Guardar parâmetros realmente aplicados, inclusive diferenças do solicitado informadas pelo driver futuro.
- Status/logs não podem monopolizar a aquisição; limitar frequência de telemetria.

## 7. Estratégia de testes

| Teste | Dado | Aceite |
|---|---|---|
| HC-T01 | Arquivo CU8 pequeno conhecido | Hash e bytes dos segmentos reproduzem entrada; contagem exata. |
| HC-T02 | Arquivo CF32_LE conhecido | Preservar endianness e pares; round-trip. |
| HC-T03 | Entrada com byte faltante | Falha INCOMPLETE_SAMPLE; sem manifesto final válido. |
| HC-T04 | Múltiplos segmentos | Ordem, offsets, contagens e hashes reconciliados. |
| HC-T05 | Metadado desconhecido (ganho/UTC original) | Null explícito; origem preservada; não inventar dado. |
| HC-T06 | Simular falha de disco/leitura/cancelamento | Estado correto; liberação de recursos; parcial não aprovado. |
| HC-T07 | Path traversal ou colisão de sessão | Rejeição; nenhum arquivo externo atingido. |
| HC-T08 | Arquivo grande gerado localmente | Memória limitada por buffers; relatório de throughput e limites. |
| HC-T09 | Manifesto gravado consumido pelo Spectrum | Schema/hash validados por teste contratual; AC-10 preparatório. |
| HC-T10 | Build sem SDR | Testes e replay bem sucedidos em ambiente sem equipamento. |
| HC-T11 | Adaptador SDR (futuro) | Config, desconexão, perdas e cancelamento; teste físico controlado. |

## 8. Backlog, Definition of Done e decisões

| Item | Entrega | Dependência |
|---|---|---|
| HC-001 | Port IQSource, replay e layout de amostras | RA21-002 |
| HC-002 | SegmentWriter, manifesto e integridade | HC-001 |
| HC-003 | Estados, cancelamento, limites e diagnósticos | HC-002 |
| HC-004 | Fixture contratual E2E com SpaceGhost | HC-003 / SG-002 |
| HC-F01 | Selecionar e homologar driver/receptor | Aprovação da fase física |

Done em M2: build reproduzível, testes HC-T01 a HC-T10 executados conforme aplicáveis, docs de uso e erros, pacotes válidos aceitos por Spectrum, nenhum SDR necessário. Não prometer desempenho antes de benchmark. ADRs locais: framework de teste, estratégia de segmentação, limites, biblioteca de JSON/hash; integração SDR depende de decisão futura.

**Importante:** este caderno é desenho arquitetural; adaptação do driver, construção física e qualquer implementação estão fora da entrega atual.
