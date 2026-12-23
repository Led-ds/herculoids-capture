# Radioastronomia Amadora — Hidrogênio 21 cm
## Documento Mestre de Projeto e Arquitetura

| Controle | Informação |
|---|---|
| Identificador | RA21-DM-001 |
| Versão | 0.1.0 |
| Data | 22/12/2026 |
| Estado | Proposta para revisão e aprovação |
| Responsável pelo projeto | Alex Soares (asoares) |
| Natureza | Projeto pessoal de estudo e experimentação científica, inicialmente sem finalidade comercial |
| Fase | Planejamento de software — sem aquisição de hardware |
| Documentos subordinados | RA21-CT-001 (Herculoids-Capture); RA21-CT-002 (SpaceGhost-Spectrum); RA21-CT-003 (Impossibles-Observatory) |

> Este documento é a referência comum dos três sistemas. As escolhas explicitamente acordadas são distinguidas das recomendações arquiteturais ainda sujeitas à aprovação. Nenhum componente está sendo declarado implementado ou homologado.

## Sumário

1. Contexto, propósito e objetivos
2. Escopo e limites
3. Princípios científicos e de engenharia
4. Arquitetura integrada
5. Tecnologias e política de dependências
6. Modelo conceitual e estados
7. Contratos de integração e dados
8. Requisitos funcionais e não funcionais
9. Estratégia de validação científica e técnica
10. Plano de entregas e marcos
11. Governança, versionamento e documentação
12. Riscos e decisões pendentes
13. Critérios de conclusão e glossário

---

## 1. Contexto, propósito e objetivos

### 1.1 Finalidade

Desenvolver uma estação independente da estação Meteor, capaz de realizar observações passivas da linha espectral do hidrogênio neutro (H I), cuja frequência de repouso de referência adotada é 1420,4058 MHz, registrar as condições de aquisição, analisar os espectros e reproduzir os resultados de maneira rastreável.

O termo «reproduzir» significa tanto reprocessar os mesmos dados digitais com parâmetros identificáveis quanto repetir uma observação em condições documentadas. Não significa necessariamente obter valores idênticos de observações físicas distintas.

### 1.2 Problema

Uma captura de rádio isolada não constitui, por si só, evidência de emissão astronômica. É necessário distinguir sinais de origem desconhecida, interferência, efeitos instrumentais, artefatos de processamento e uma feição espectral compatível com H I. O projeto precisa conectar aquisição, análise, controles experimentais e histórico, preservando dados brutos e as decisões que levaram a cada resultado.

### 1.3 Objetivos

| ID | Objetivo | Evidência de atendimento |
|---|---|---|
| OBJ-01 | Construir uma cadeia de observação independente, modular e local. | Três sistemas integrados por contratos versionados. |
| OBJ-02 | Aprender processamento de sinal e radioastronomia na prática. | Experimentos sintéticos documentados, FFT, espectro médio e controles. |
| OBJ-03 | Adquirir e preservar dados I/Q sem depender de software comercial de observação. | Pacotes de captura íntegros, com metadados e origem. |
| OBJ-04 | Identificar uma feição espectral sintética conhecida sem produzir detecções indevidas no conjunto de controle. | Relatório automatizado com parâmetros, resultados e tolerâncias. |
| OBJ-05 | Reprocessar observações sem alterar os dados originais. | Dois processamentos rastreáveis de uma mesma entrada, com versões e resultados independentes. |
| OBJ-06 | Apresentar espectros, qualidade e histórico em uma aplicação desktop. | Painel com sessões, gráficos, filtros, detalhes e exportação. |
| OBJ-07 | Preparar a futura validação com dados reais e repetição observacional. | Protocolo experimental, registro de calibração, controle de interferência e critérios de evidência. |
| OBJ-08 | Manter documentação, decisões e testes auditáveis. | Documento Mestre, cadernos técnicos, ADRs, backlog e evidências de aceite. |

### 1.4 Indicadores de sucesso

- Software inicial executável sem antena, receptor ou conexão com um SDR.
- Um conjunto de dados sintéticos positivos e negativos, com verdade conhecida e sementes registradas.
- Cada espectro associado à entrada original por identificador e hash, algoritmo e configuração.
- Gráficos com grandeza, unidade, origem e referência de frequência explícitas.
- Nenhum resultado sintético apresentado como observação real; nenhum candidato apresentado automaticamente como H I confirmado.
- Em fase futura, documentação que permita repetir aquisições reais e comparar condições equivalentes.

## 2. Escopo e limites

### 2.1 Frente de software — incluída agora

| Sistema | Linguagem | Responsabilidade central |
|---|---|---|
| Herculoids-Capture | C++ | Ingestão de amostras I/Q, reprodução de arquivos e futura aquisição SDR com driver aberto; persistência e manifesto. |
| SpaceGhost-Spectrum | Python | Geração de dados sintéticos, DSP, FFT/PSD, média, controles, análise de qualidade e resultados espectrais. |
| Impossibles-Observatory | Java desktop | Catálogo e histórico local, visualização, coordenação de jobs e apresentação de evidências. |

Inclui definição de interfaces, contratos de arquivos, testes, armazenamento local, diagnóstico, automação de build, documentação e preparação para futura aquisição física. A arquitetura deve funcionar sem nenhum dos equipamentos já adquiridos.

### 2.2 Excluído desta fase

- Compra, seleção de fornecedor, orçamento e construção de antena/receptor, LNA, filtro, cabos ou montagem.
- Transmissão de rádio; a estação é exclusivamente receptora no escopo atual.
- Integração com a estação Meteor e decodificação de imagens de satélites.
- Confirmação científica de emissão astronômica real ou publicação de uma descoberta.
- Rastreamento motorizado, controle remoto da antena, operação autônoma 24/7, nuvem, multiusuário, autenticação distribuída e aplicação comercial.
- Machine learning como condição de detecção; algoritmos determinísticos vêm primeiro.

### 2.3 Evolução prevista, condicionada a aprovação

Importação de observações públicas com metadados suficientes; integração com receptor físico; calibração instrumental; observações repetidas; correção Doppler com referência explicitada; mapas e estudos de perfis; análise adicional de interferência. A disponibilidade do ambiente físico e a avaliação científica definirão o avanço. Nenhum equipamento é pré-selecionado neste documento.

## 3. Princípios científicos e de engenharia

### 3.1 Referências e unidades

- Frequência de repouso adotada: 1420,4058 MHz (1.420.405.800 Hz). A frequência observada pode diferir devido a movimento relativo e efeitos de instrumentação.
- Frequência central do receptor (Hz) não é a frequência medida de um candidato. O eixo é construído pela frequência central somada aos deslocamentos de frequência calculados da amostragem complexa, seguindo a convenção I+jQ.
- Amostras I/Q são valores em banda-base, e não medições já expressas em unidades físicas de fluxo.
- A etapa inicial utiliza potência/PSD relativa, com unidade e normalização declaradas. Não apresentar kelvin, jansky, fluxo ou temperatura de brilho sem cadeia de calibração correspondente.
- Separar resolução de espaçamento de bins: espaçamento nominal = taxa de amostragem / tamanho da FFT; a janela e a cadeia instrumental afetam resolução efetiva.
- Registro temporal em UTC; para estudos futuros, posição, apontamento, referência de velocidade e correções devem ter proveniência documentada.

### 3.2 Evidência e rigor

1. Dados de entrada imutáveis; produtos derivados nunca sobrescrevem o bruto.
2. Origem explícita: SINTETICO, ARQUIVO_EXTERNO ou CAPTURA_LOCAL. O replay preserva a origem e acrescenta a modalidade de ingestão.
3. Controles positivos, negativos e casos de interferência são necessários antes de interpretar dados reais.
4. Critérios de detecção congelados antes da avaliação do conjunto de teste. Um pico isolado não basta para declarar H I.
5. Comparação entre observações requer compatibilidade de grandeza, normalização, referência de frequência e condições documentadas; diferenças devem permanecer visíveis.
6. Separar qualidade técnica, detecção algorítmica e interpretação científica.
7. Reprodutibilidade requer versão do software, configuração, seed quando aplicável e hashes das entradas, não apenas uma imagem do espectro.

### 3.3 Diretrizes arquiteturais

- Separação de responsabilidades e dependência dirigida a contratos, não a implementações internas de outros sistemas.
- Arquitetura modular, testável e evolutiva; evitar microserviços e mensageria distribuída prematuramente.
- Processamento fora da thread de UI; buffers limitados e estratégia explícita de perda de dados.
- Software próprio sobre bibliotecas abertas e drivers maduros; não reinventar FFT ou driver USB por princípio. Métodos e parâmetros da análise serão compreensíveis e verificáveis.
- Local-first; nenhum custo recorrente de nuvem como condição para começar.
- Observabilidade (logs estruturados, códigos de erro, estado e métricas) e falhas explícitas desde o início.

## 4. Arquitetura integrada

### 4.1 Diagrama de contexto

```mermaid
flowchart LR
    SIM["Gerador sintético<br/>SpaceGhost"]
    EXT["Arquivo I/Q externo"]
    SDR["Receptor SDR<br/>(fase futura)"]
    CAP["Herculoids-Capture<br/>C++"]
    RAW[("Sessões e manifestos<br/>dados brutos")]
    ANA["SpaceGhost-Spectrum<br/>Python"]
    DER[("Execuções de análise<br/>produtos derivados")]
    OBS["Impossibles-Observatory<br/>Java desktop"]
    CAT[("Catálogo local")]
    U["Observador"]
    SIM -->|fixture I/Q + verdade| CAP
    EXT --> CAP
    SDR -. futura .-> CAP
    CAP --> RAW
    RAW --> ANA
    ANA --> DER
    RAW --> OBS
    DER --> OBS
    OBS <--> CAT
    U <--> OBS
    OBS -. comando local .-> CAP
    OBS -. comando local .-> ANA
```

O gerador sintético também pode alimentar diretamente os testes unitários de DSP do SpaceGhost. A trilha integrada de aceite atravessa o Capture para validar o contrato completo.

### 4.2 Fluxo principal

1. Criar uma sessão planejada e identificar sua origem.
2. Receber dados I/Q de fixture, arquivo externo ou, futuramente, SDR.
3. Capturar/reproduzir em blocos, acompanhar integridade e finalizar pacote.
4. Validar manifesto e hash antes de iniciar processamento.
5. Carregar amostras de forma incremental; calcular e agregar espectros.
6. Registrar resultados, qualidade, parâmetros, decisão algorítmica e artefatos.
7. Indexar sessão e análise no Java; visualizar dados e comparar apenas quando permitido.
8. Reprocessar preservando os dados originais e o histórico anterior.

### 4.3 Distribuição e integração

Proposta: executáveis/processos locais independentes, com contratos de linha de comando e arquivos JSON versionados. O Java poderá iniciar processos com argumentos explícitos, acompanhar status, solicitar cancelamento e importar resultados. A UI não irá controlar diretamente o driver nem recalcular a análise científica. Inicialmente não haverá servidor HTTP obrigatório; evolução para IPC/API só mediante necessidade demonstrada.

A pasta de observações é a fonte primária dos artefatos; o banco do painel guarda índice, histórico de interação e referências. O catálogo deverá ser reconstruível a partir dos manifestos válidos, ressalvados dados locais de usuário, como anotações, mantidos em backup próprio.

## 5. Tecnologias e política de dependências

| Camada | Proposta inicial | Justificativa / condição |
|---|---|---|
| Aquisição | C++20, CMake, CTest; driver aberto RTL-SDR planejado | I/O, buffers e interface nativa; hardware somente em fase posterior. |
| Teste C++ | Catch2 ou GoogleTest (escolher um) | Testes automatizados sem SDR obrigatório. |
| DSP | Python 3; NumPy, SciPy, Matplotlib, pytest | FFT, processamento numérico e validação; gráficos diagnósticos. |
| Metadados | JSON UTF-8, JSON Schema; SHA-256 | Contratos interoperáveis e verificáveis. |
| Desktop | Java 21, JavaFX, Maven, JUnit 5 | Aplicação local e familiaridade com Java; ferramentas específicas serão confirmadas. |
| Catálogo | SQLite via JDBC, migrações SQL versionadas | Armazenamento embarcado; sem servidor obrigatório. |
| Gráficos desktop | JavaFX Charts inicialmente | Adequado ao primeiro painel; revisar após benchmark de volume. |
| Controle de versão | Git, CI local/hosted conforme disponibilidade | Builds e testes reprodutíveis; não depende de serviço pago. |

Todas as bibliotecas são candidatas: a compatibilidade, licença, versões concretas e empacotamento deverão ser verificados antes de congelar o ambiente. O driver RTL-SDR é uma direção de integração, não indicação de compra de modelo específico. Docker pode auxiliar CI, mas não será exigido para uso desktop/USB.

## 6. Modelo conceitual e estados

### 6.1 Entidades e relações

| Entidade | Identidade | Papel |
|---|---|---|
| Sessão de observação | session_id (UUID) | Unidade de aquisição/ingestão; origem, intervalo, apontamento, configuração e status. |
| Segmento I/Q | segment_id | Bloco/arquivo de amostras com contagem, posição, formato, tamanho e hash. |
| Configuração de análise | hash de configuração | Janela, FFT, overlap, agregação, critérios de qualidade e limiares. |
| Execução de análise | analysis_id (UUID) | Uma sessão + parâmetros e versão; saída reproduzível. |
| Produto espectral | artifact_id | Eixo, potência/PSD, unidade, máscaras, incerteza quando disponível e arquivo. |
| Candidato espectral | candidate_id | Feição medida, frequência, largura/estimativa, métrica de destaque e classificação. |
| Avaliação científica | assessment_id | Interpretação manual/experimental com justificativa, controles e referências. |
| Anotação | note_id | Observação do usuário, vinculada à sessão/análise; não modifica dados técnicos. |

Uma sessão tem zero ou mais segmentos e execuções; cada execução concluída tem produtos e pode ter zero ou mais candidatos. Avaliações não substituem o resultado algorítmico.

### 6.2 Estados

- Captura: PLANEJADA → EM_ANDAMENTO → FINALIZADA; saída alternativa CANCELADA ou FALHA. Pacote incompleto não equivale a FINALIZADA.
- Análise: PENDENTE → EXECUTANDO → CONCLUIDA; saídas FALHA ou CANCELADA.
- Qualidade dos dados: VALIDA, COM_RESSALVAS, INVALIDA ou INSUFICIENTE; categoria independente do ciclo de execução.
- Resultado algorítmico: CANDIDATO_DETECTADO, NENHUM_CANDIDATO, INCONCLUSIVO. Resultado negativo não prova ausência de H I.
- Interpretação: NAO_AVALIADA, COMPATIVEL_COM_HI_SOB_CONDICOES, INCONCLUSIVA, NAO_COMPATIVEL. Somente após método, controles e evidências adequados; nenhuma conclusão astronômica na fase sintética.

Estados terminais não são reabertos; nova tentativa recebe novo identificador. Retomar captura parcial exigirá política específica; não será parte do MVP.

## 7. Contratos de integração e dados

### 7.1 Layout de armazenamento proposto

```text
observatory-data/
  sessions/<session_id>/
    capture-manifest.json
    raw/
      segment-000001.iq
    analyses/<analysis_id>/
      analysis-manifest.json
      spectrum.csv
      quality.json
      candidates.json
      diagnostic.png             # opcional
  fixtures/<fixture_id>/          # datasets sintéticos + verdade de referência
  catalog/observatory.db
  logs/
```

Armazenar caminhos relativos à sessão, utilizar escrita temporária + finalização atômica dentro do mesmo volume quando suportada. Arquivos .partial jamais são tratados como finalizados. Preservar o manifesto de erro e os segmentos íntegros de captura interrompida para diagnóstico; não liberar análise automática do conjunto incompleto no MVP.

### 7.2 Manifesto de captura — contrato capture/1 (proposto)

| Campo | Tipo / unidade | Obrigação |
|---|---|---|
| schema_version | string: capture/1 | Sim |
| session_id | UUID string | Sim |
| origin | SINTETICO / ARQUIVO_EXTERNO / CAPTURA_LOCAL | Sim |
| ingestion_mode | GENERATED_REPLAY / FILE_REPLAY / SDR_CAPTURE | Sim |
| acquisition_start_utc, acquisition_end_utc | ISO 8601 UTC; null quando desconhecido para arquivo externo | Chaves obrigatórias; sem inventar horário |
| ingest_start_utc, ingest_end_utc | ISO 8601 UTC | Sim para pacote finalizado |
| center_frequency_hz, sample_rate_hz | inteiros positivos | Sim para análise de frequência absoluta |
| gain_db | número ou null | Chave obrigatória; null se desconhecido |
| sample_format | CU8 / CF32_LE | Sim; I/Q intercalados, I antes de Q |
| sample_count, lost_sample_count | inteiros ≥ 0 ou null para perdas indeterminadas | Contagem de amostras complexas; perdas null quando não mensuráveis |
| pointing | objeto ou null | frame, azimuth/elevation ou coordenadas celestes, site/época quando disponíveis |
| source_reference | objeto ou null | Dataset, fixture, arquivo original ou identificador do dispositivo, conforme origem |
| capture_status | enum §6.2 | Sim |
| segments | array | path relativo, byte_count, sample_count, sha256, ordem |
| software | objeto | nome, versão, commit quando disponível, driver quando aplicável |
| warnings | array | Códigos de falhas, perdas, desconexão ou metadados faltantes |

CU8: inteiros sem sinal de 8 bits, 2 bytes por amostra complexa; convenção de normalização adotada será registrada no schema (candidata: (x−127,5)/127,5). CF32_LE: dois floats de 32 bits little-endian, 8 bytes por amostra. Dados provenientes de outros formatos requerem conversão explícita e registro de proveniência. Ausência de frequência central/taxa não pode ser suprida por valores presumidos: importar somente como pacote documental/com ressalvas; bloquear a análise absoluta até resolver metadados.

### 7.3 Manifesto de análise — contrato analysis/1 (proposto)

| Grupo | Campos mínimos |
|---|---|
| Identificação | schema_version, analysis_id, session_id, status, created_at_utc, completed_at_utc |
| Proveniência | hash do manifesto de captura, lista de hashes brutos, versão/commit de software, versões de dependências relevantes |
| Parâmetros | fft_size, overlap_samples, window, detrend/DC policy, estimator, normalization, averaging, search_region_hz, detector_config, config_sha256 |
| Referências | frequency_reference (e.g. base observada/topocêntrica quando documentada; UNKNOWN se não), rest_frequency_hz, doppler_correction (NONE ou configuração futura) |
| Qualidade | quality_status, warnings, effective_segments, excluded_segments, mask_summary |
| Resultado | detection_status, candidate_count, detector_version |
| Artefatos | path relativo, media_type, sha256, byte_count, descrição e unidades |

O arquivo spectrum.csv terá cabeçalho versionado, no mínimo frequency_hz, spectral_value, is_valid. A unidade, escala linear/logarítmica, normalização e referência estarão explícitas em metadados. Valores inválidos devem ser mascarados, não convertidos silenciosamente em zero. O gráfico PNG é opcional e não constitui fonte primária dos valores.

### 7.4 Interfaces de processos (proposta, não comandos implementados)

| Processo | Operação | Entrada | Saída |
|---|---|---|---|
| Capture | replay | arquivo + metadados + diretório destino | manifest/segmentos e status |
| Capture | acquire (futuro) | configuração validada | pacote de captura |
| Spectrum | synthesize | seed + perfil + plano experimental | fixture I/Q e ground truth segregado |
| Spectrum | analyze | manifesto validado + configuração | pacote de análise |
| Observatory | import/catalog/reprocess | diretório/IDs | catálogo, histórico ou nova execução |

Convenções de automação propostas: sucesso 0; erro de entrada 2; falha de I/O/integridade 3; falha de processamento 4; cancelamento controlado 5. Logs estruturados em stderr e status de máquina em arquivo dedicado ou stdout, a escolher em ADR. Caminhos e argumentos sem construção de comandos por concatenação de shell.

### 7.5 Capacidade e retenção

Volume bruto = sample_rate × bytes por amostra complexa × duração. Exemplos puramente dimensionais: 2 MS/s em CU8 ≈ 4 MB/s ou 14,4 GB/h; em CF32_LE ≈ 16 MB/s ou 57,6 GB/h (GB decimal, sem overhead). Isso não define taxa operacional. Aplicar cotas, aviso de espaço e limite de sessão; retenção inicial sob decisão explícita do usuário, sem exclusão silenciosa. Backups com hashes e cópia de dados do catálogo.

## 8. Requisitos funcionais e não funcionais

Prioridade M = MVP sem hardware; F = fase futura; P = pós-MVP/planejado. Detalhes de aceite por módulo constam dos cadernos.

| ID | Prioridade | Requisito | Sistema |
|---|---|---|---|
| RF-001 | M | Gerar I/Q sintético positivo/negativo com seed e verdade conhecida. | Spectrum |
| RF-002 | M | Ingerir arquivo I/Q com leitura em blocos e metadados validados. | Capture |
| RF-003 | M | Finalizar pacote bruto com manifesto e hashes; identificar captura parcial. | Capture |
| RF-004 | F | Capturar via adaptador de driver SDR com controle de parâmetros. | Capture |
| RF-005 | M | Validar integridade, formato e metadados antes de realizar DSP. | Spectrum |
| RF-006 | M | Calcular espectro médio com frequência, escala e normalização explícitas. | Spectrum |
| RF-007 | M | Avaliar qualidade e executar detecção determinística; registrar controles. | Spectrum |
| RF-008 | M | Persistir resultados versionados sem sobrescrever aquisições. | Spectrum |
| RF-009 | M | Importar, indexar e consultar sessões/análises no desktop. | Observatory |
| RF-010 | M | Exibir espectro, candidatos, qualidade, origem e proveniência. | Observatory |
| RF-011 | M | Iniciar/repetir análise em processo separado com histórico e status. | Observatory |
| RF-012 | M | Exportar pacote/relatório técnico com referência e limitações. | Observatory |
| RF-013 | F | Registrar calibração, apontamento e condições de observações físicas repetidas. | Capture / Spectrum / Observatory |
| RF-014 | P | Comparar análises com indicação de incompatibilidades. | Observatory |

| ID | Requisito não funcional | Critério proposto |
|---|---|---|
| RNF-001 | Reprodutibilidade | Mesma entrada/configuração/versão produz resultado numericamente equivalente dentro de tolerância declarada. |
| RNF-002 | Integridade | Alteração de um byte invalida o hash; rejeição com mensagem; nenhuma análise automática do pacote corrompido. |
| RNF-003 | Portabilidade | Primeira matriz alvo Linux x86_64 e macOS ARM64; Windows/WSL condicionado a testes. |
| RNF-004 | Desempenho | Leitura incremental; tamanho de memória limitado por configuração; benchmark documentado, meta quantitativa congelada após medir. |
| RNF-005 | Resiliência | Falha/cancelamento deixam estado rastreável; segunda execução não substitui a anterior. |
| RNF-006 | Usabilidade | UI responsiva enquanto houver execução; erros acionáveis e valores com unidades. |
| RNF-007 | Segurança local | Validar arquivos não confiáveis, limites de tamanho, caminhos relativos e schema; impedir escape do diretório e sobrescrita acidental. |
| RNF-008 | Manutenibilidade | Testes por camada, ADRs, interfaces pequenas, lint, CI e instruções reprodutíveis de build. |
| RNF-009 | Independência de equipamento | Build, testes de DSP e aceite end-to-end com dados sintéticos sem SDR conectado. |
| RNF-010 | Transparência científica | Origem, máscaras, qualidade e limites visíveis; não atribuir unidade física ou confirmação sem evidência. |

## 9. Estratégia de validação científica e técnica

### 9.1 Plano experimental inicial (proposta)

Construir fixtures com ruído complexo, linha espectral estreita para testar mapeamento de frequência e, separadamente, perfil espectral largo com energia distribuída para simular feição astronômica. Um único tom determinístico não representa uma linha H I real. Gerar controles com ruído, ruído + interferência fora da região e interferência dentro da região; último caso verifica ambiguidade, não confirma natureza do sinal.

Congelar configuração usando conjuntos de desenvolvimento; avaliar em sementes independentes, mantendo a verdade de referência fora do analisador. A tolerância inicial sugerida para tom/bin é até um bin nominal quando escolhido um caso resolvível e afastado de bordas/DC; para perfil largo definir antes do teste tolerância de centro e largura condizente com resolução e SNR. SNR, número de realizações, métricas e limiares serão definidos no protocolo específico e registrados antes da validação. Não prometer taxa zero de falsos positivos universal; exigir controle negativo do cenário mínimo e medir falsos positivos em múltiplas sementes.

### 9.2 Matriz inicial de aceitação

| ID | Cenário | Resultado esperado |
|---|---|---|
| AC-01 | Fixture positiva, metadados completos, hash válido | Centro recuperado na tolerância predefinida; candidato e qualidade registrados. |
| AC-02 | Fixture negativa (ruído) do conjunto de aceite | Nenhum candidato no cenário e limiar congelados; sem ajustar pós-teste. |
| AC-03 | Série de controles positivos/negativos independentes | Relatar sensibilidade e falsos positivos observados, tamanho e condições da amostra; metas a aprovar. |
| AC-04 | Interferência / pico em DC | Máscara/ressalva ou inconclusivo, conforme política; sem rotular H I como confirmado. |
| AC-05 | Hash divergente, formato inválido ou segmento truncado | Bloquear análise; apresentar erro e causa. |
| AC-06 | Reprocessamento com mesma configuração | Novo analysis_id; números equivalentes dentro da tolerância; bruto inalterado. |
| AC-07 | Nova configuração de FFT | Histórico mantém duas análises separadas; informar diferenças de configuração. |
| AC-08 | Interrupção de captura/análise | Pacote não finalizado ou execução cancelada; sem resultado anterior indevidamente reaproveitado. |
| AC-09 | Importação e visualização desktop | Eixo/unidade/origem/qualidade exibidos; tabela e gráfico refletem arquivo derivado. |
| AC-10 | E2E do gerador ao painel | Cadeia completa executada offline e sem hardware; logs, hashes e relatório recuperáveis. |
| AC-11 | Observações reais, controles e repetição (futuro) | Protocolo de apontamento, condições, calibração, RFI e referência de frequência aprovados; conclusão limitada pela qualidade da evidência. |

### 9.3 Gate científico

Sem hardware, o aceite certifica apenas o comportamento do software e dos métodos diante de dados conhecidos. Uma alegação de H I em captura física requer validação adicional: caracterização do instrumento, controles RFI, linha de base, observações repetidas, apontamento e referências, avaliação de incerteza e análise independente quando pertinente. O resultado deverá admitir inconclusão.

## 10. Plano de entregas e marcos

A sequência privilegia DSP e contratos antes de acoplar UI ou equipamentos. Não há datas de compra ou compromissos de duração.

| Marco | Entrega | Dependência | Gate |
|---|---|---|---|
| M0 | Aprovar Documento Mestre, cadernos, glossário, schemas e ADRs iniciais | — | Fronteiras e IDs aprovados. |
| M1 | Spectrum: geração de fixtures, FFT/média, controle positivo/negativo | M0 | AC-01/02 e plano AC-03. |
| M2 | Capture: replay, segmentos, manifesto e validação | M0 | AC-05/08 (captura). |
| M3 | Integração Capture → Spectrum; versionamento, reprocessamento | M1/M2 | AC-03/04/05/06/07. |
| M4 | Observatory: catálogo, gráfico, histórico, jobs locais e exportação | M3 | AC-08/09 e critérios do caderno. |
| M5 | Homologação integrada sem hardware, documentação de operação | M4 | AC-10; relatório de evidência e limitações. |
| M6 | Estudo de dados externos e preparação da estação física | M5 + nova autorização | Protocolo de importação e critérios físicos definidos. |
| M7 | Aquisição real, calibração e repetição observacional | M6 + hardware aprovado | AC-11; revisão científica. |

### 10.1 Backlog inicial rastreável

| ID | Tarefa | Entrega |
|---|---|---|
| RA21-001 | Revisar escopo, objetivos e decisão de separação dos módulos | M0 |
| RA21-002 | Definir JSON Schemas, fixtures de contrato e estados | M0 |
| RA21-003 | Registrar ADRs de arquitetura, armazenamento e formatos | M0 |
| SG-001 | Gerador sintético e ground truth segregado | M1 |
| SG-002 | Implementar pipeline espectral determinístico | M1 |
| SG-003 | Protocolo de controle e testes independentes | M1/M3 |
| HC-001 | Definir adaptadores e fonte replay em blocos | M2 |
| HC-002 | Manifesto, integridade e persistência segura | M2 |
| HC-003 | Cancelamento, falhas, métricas e testes de I/O | M2 |
| RA21-004 | Integrar captura e análise com fixtures contratuais | M3 |
| IO-001 | Catálogo local e migrações | M4 |
| IO-002 | Importação, tela de detalhe e gráfico | M4 |
| IO-003 | Controle de jobs, histórico, exportação | M4 |
| RA21-005 | Aceite integrado, documentação e pacote de demonstração | M5 |

M6/M7 ficam em backlog futuro sem autorização de execução nesta fase.

## 11. Governança, versionamento e documentação

### 11.1 Organização

Proposta de três repositórios: Herculoids-Capture, SpaceGhost-Spectrum e Impossibles-Observatory. Cada um mantém README, caderno técnico próprio, AGENTS.md, changelog, ADRs locais, testes, CI e documentação de build. Contratos compartilhados devem ter uma única fonte de verdade (repositório dedicado leve de documentação/contratos ou diretório canônico a definir por ADR); os demais consomem versões fixadas, não cópias divergentes. Nenhum repositório será criado nesta etapa.

### 11.2 Controle de mudanças

- Versão semântica de software e schema explícito; compatibilidade analisada separadamente.
- Mudança incompatível de contrato exige nova versão, fixture, documentação, migração/estratégia de leitura e aceite consumidor.
- Proteger branch principal com revisão e testes (adaptar à realidade de projeto individual).
- Definition of Ready: requisito/ID, escopo, dependências, critérios e dados de teste definidos.
- Definition of Done: implementação revisada, testes executados, contratos atualizados, evidências salvas, sem alteração de requisitos silenciosa.
- Manter diário experimental com hipótese, entrada, configuração, resultado, limitações, próxima ação.

### 11.3 ADRs iniciais

| ID | Tema | Estado |
|---|---|---|
| ADR-001 | Três sistemas desacoplados (C++/Python/Java desktop) | Princípio acordado; desenho para revisão |
| ADR-002 | Operação local por processos e pacotes de arquivos | Proposto |
| ADR-003 | Formatos I/Q e convenções de normalização | Proposto |
| ADR-004 | Esquema de manifesto e política de integridade | Proposto |
| ADR-005 | Persistência bruta imutável, derivados e catálogo SQLite | Proposto |
| ADR-006 | Método espectral, controle e detecção conservadora | Proposto |
| ADR-007 | JavaFX desktop e estratégia de visualização | Proposto |
| ADR-008 | Dependências abertas, licenciamento e builds | Proposto |
| ADR-009 | Organização dos contratos e compatibilidade entre versões | Pendente |

### 11.4 Revisão pelo Conselho de IAs (opcional)

Se Alex decidir utilizar o mesmo modelo do ATRACA+, encaminhar esta versão a revisores para questionamento de arquitetura, RF/DSP, reprodutibilidade e casos de falha; registrar divergências antes de aprovar ADRs. Pareceres de IAs não substituem testes nem revisão científica de observações reais. Não houve consulta externa nesta preparação.

## 12. Riscos e decisões pendentes

| Risco | Impacto | Mitigação |
|---|---|---|
| Pico instrumental/RFI confundido com emissão astronômica | Conclusão incorreta | Controles, máscaras documentadas, inconclusão e revisão. |
| Frequência deslocada ou eixo incorreto | Centro medido errado | Seed, convenções I/Q, testes de offset positivo/negativo, referência explícita. |
| Perda de amostras/arquivo incompleto | Espectro enviesado | Monitorar backpressure, marcar perdas, validar contagens e hashes. |
| Dados volumosos | Falta de disco/memória | Leitura em blocos, cotas e previsão de volume. |
| Acoplamento entre módulos | Evolução difícil | Schema versionado, CLIs estáveis e testes de contrato. |
| Dependência mal licenciada ou incompatível | Build/distribuição prejudicados | Revisão e lockfile, SBOM quando oportuno. |
| Seleção de critérios após observar resultados | Viés de avaliação | Protocolo congelado, separação de desenvolvimento/teste. |
| Complexidade precoce | Atraso | Iterações locais pequenas, sem nuvem/ML obrigatórios. |

Decisões para ratificação: (D1) layout e origem dos contratos; (D2) formatos e normalização; (D3) estimador, limites de análise e detector; (D4) política de tamanho de dados e retenção; (D5) plataforma desktop/empacotamento; (D6) uso do Conselho de IAs. Hardware, orçamento, cadência de observação e apontamento ficam abertos até a fase autorizada.

## 13. Critérios de conclusão e glossário

### 13.1 Critério do MVP de software

Um usuário consegue gerar uma fixture com verdade conhecida, ingeri-la pelo Capture, processá-la pelo Spectrum, consultar e reprocessar pelo Observatory e recuperar um pacote de evidência rastreável, tudo sem hardware. O controle negativo, a proteção contra corrupção e a separação de origem devem passar. O relatório do MVP deve explicitar que o projeto ainda não realizou detecção física confirmada.

### 13.2 Glossário

| Termo | Definição |
|---|---|
| H I | Hidrogênio neutro; linha espectral de interesse. |
| I/Q | Componentes em fase e quadratura de amostra complexa de rádio. |
| SDR | Rádio definido por software. |
| FFT | Transformada rápida de Fourier; cálculo eficiente da DFT. |
| PSD | Densidade espectral de potência; normalização e unidades devem ser definidas. |
| RFI | Interferência de radiofrequência. |
| SNR | Relação sinal-ruído, dependente da definição de sinal e ruído utilizada. |
| Fixture | Entrada controlada destinada a teste, acompanhada de metadados. |
| Ground truth | Verdade de referência, separada do algoritmo sob teste. |
| Manifesto | Metadados versionados, identidade, arquivos e verificações de integridade. |
| ADR | Registro de decisão arquitetural. |
| Gate | Critério de aprovação antes de avançar de fase. |

## Histórico

| Versão | Mudança |
|---|---|
| 0.1.0 | Primeira proposta de escopo, arquitetura integrada, contratos, critérios de aceite, governança e roadmap. |

**Encaminhamento:** revisar e ratificar M0. Não iniciar implementação, aquisição física ou compra até decisão de Alex.
