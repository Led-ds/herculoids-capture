# Herculoids-Capture

Módulo C++20 de aquisição de sinais I/Q e persistência de sessões do ecossistema **Hydra21**.

## Escopo das Entregas (HC-001 a HC-004)

- **HC-001**: Reprodução em blocos limitados (*streaming*) de arquivos I/Q SigMF `cu8` e publicação atômica de sessões locais.
- **HC-002**: Persistência de múltiplos segmentos (`--segment-samples` + `recording.sigmf-collection`), conciliação SigMF `1.2.0` ↔ `capture/1` ([manifest.capture-v1.schema.json](schemas/manifest.capture-v1.schema.json)), verificador de integridade (`verify --session <dir>`) e segurança de caminhos/symlinks.
- **HC-003**: Máquina de estados formal, cancelamento cooperativo (`SIGINT`/`SIGTERM`), limites operacionais, validação de disco, lock concorrente, OpenSSL `libcrypto` 3.0.2 (Apache-2.0) e diagnósticos (`--json`, `--diagnostics-dir`).
- **HC-004**: Testes multiprocesso reais e recuperação segura após `SIGKILL` (sem tocar sessões ou processos irmãos ativos), compatibilidade explícita opt-in `--contract-version 0.1.0-provisional` e validação ponta a ponta com executáveis reais do `spaceGhost-spectrum` ([INTEROPERABILITY_HC004.md](docs/INTEROPERABILITY_HC004.md)).
- Sem dependência de hardware SDR físico, `librtlsdr` ou FFT.

## Documentos de Referência Ausentes

Durante a pré-implementação (HC-001), o **Documento Mestre / Caderno Técnico v0.1.0** do ecossistema Hydra21 não foi encontrado no diretório de trabalho (`herculoids-capture`). Todas as decisões que dependem de alinhamento com o ecossistema permanecem marcadas como **Proposta** em [docs/GOVERNANCE.md](docs/GOVERNANCE.md) e nos ADRs em [docs/adr/](docs/adr/).

## Dependências, Versões Fixadas e Licenças

> **Licença do projeto**: ainda não definida (pendente de autorização formal).

| Componente | Versão Fixada | Licença | Origem |
|---|---|---|---|
| Compilador C++20 | `g++ 11.4.0` (Ubuntu 22.04) | GPL-3.0-or-later (GCC Runtime Exception) | Sistema |
| CMake | `3.30.5` | BSD-3-Clause | Provisionado localmente em `.tools/` (ou sistema `>= 3.24`) |
| Ninja | `1.11.1.4` | Apache-2.0 | Provisionado localmente em `.tools/` (ou sistema) |
| `nlohmann/json` | `3.11.3` (`SHA256: d6c65aca...`) | MIT | `FetchContent` / `find_package` |
| `GoogleTest` | `1.14.0` (`SHA256: 8ad598c7...`) | BSD-3-Clause | `FetchContent` / `find_package` |
| `OpenSSL (libcrypto)` | `3.0.2` | Apache-2.0 | Sistema (`libssl-dev`) |

## Build, Testes e Execução

Se `cmake` e `ninja` não estiverem no `PATH` global, adicione `.tools/bin` ao `PATH`:

```bash
export PATH="$PWD/.tools/bin:$PATH"
```

### Configurar e compilar (Debug + Ninja)

```bash
cmake --preset debug
cmake --build --preset debug
ctest --preset debug --output-on-failure
```

### Build com ASan + UBSan

```bash
cmake --preset asan-ubsan
cmake --build --preset asan-ubsan
ctest --preset asan-ubsan --output-on-failure
```

### Executar demonstração CLI (HC-001 single-segment, HC-002 multi-segment e verify)

```bash
# HC-001 (segmento único)
./build/debug/herculoids-capture \
  --input tests/fixtures/tone_pos2000hz_8ksps_cu8.iq \
  --output /tmp/herculoids_demo \
  --sample-rate 8000 \
  --chunk-samples 3 \
  --session-id hc001-demo

# HC-002 (múltiplos segmentos: 3 + 3 + 2 amostras)
./build/debug/herculoids-capture replay \
  --input tests/fixtures/tone_pos2000hz_8ksps_cu8.iq \
  --output /tmp/herculoids_demo \
  --sample-rate 8000 \
  --chunk-samples 5 \
  --segment-samples 3 \
  --session-id hc002-segmented

# Verificação de integridade e conciliação SigMF <-> capture/1
./build/debug/herculoids-capture verify --session /tmp/herculoids_demo/hc002-segmented
```

### Argumentos da CLI

| Argumento | Obrigatório | Descrição |
|---|---|---|
| `-i, --input <path>` | Sim | Arquivo I/Q bruto `cu8` (2 bytes/amostra complexa: `I, Q`) |
| `-o, --output <dir>` | Sim | Diretório raiz onde a sessão será publicada |
| `-r, --sample-rate <hz>` | Sim | Taxa de amostragem em Hz (`> 0`) |
| `--session-id <id>` | Não | Identificador explícito da sessão (gerado automaticamente se omitido) |
| `--chunk-samples <n>` | Não | Amostras complexas por bloco de leitura (padrão: `4096`) |
| `--utc-start <iso8601>` | Não | UTC real de início da captura (omitido/`null` quando desconhecido) |
| `--center-freq <hz>` | Não | Frequência central RF em Hz (omitida/`null` quando desconhecida) |
| `--gain <db>` | Não | Ganho do receptor em dB (omitido/`null` quando desconhecido) |
| `--description <text>` | Não | Descrição opcional no bloco `global` do SigMF |
| `-h, --help` | Não | Exibe ajuda de uso |

## Documentação Adicional

- [Interoperabilidade C++ ↔ Python (HC-004)](docs/INTEROPERABILITY_HC004.md)
- [Contrato Provisório com Python](docs/CONTRACT_PYTHON_PROVISIONAL.md)
- [Governança e Decisões](docs/GOVERNANCE.md)
- [Backlog](docs/BACKLOG.md)
- [Schema do Manifesto](schemas/manifest.v0.1.0-provisional.schema.json)
- [ADRs](docs/adr/)
