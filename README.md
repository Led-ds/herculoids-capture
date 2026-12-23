# Herculoids-Capture (`v0.7.0` — Pré-Release Técnica Offline)

Módulo C++20 de aquisição de sinais I/Q e persistência de sessões do ecossistema **Hydra21**.

> **Aviso**: a versão `0.7.0` é uma **pré-release técnica offline** (`HERCULOIDS_ENABLE_RTLSDR=OFF`). Não representa um instrumento cientificamente calibrado nem homologado em observações astronômicas reais.

## Escopo das Entregas (HC-001 a HC-007 + HC-REL-001)

- **HC-001..HC-004**: Replay streaming SigMF `cu8`, multi-segmento + `recording.sigmf-collection`, verificador `verify`, máquina de estados, cancelamento cooperativo, limites, OpenSSL 3.0.2, lock multiprocesso recuperável após `SIGKILL` e interoperabilidade real.
- **HC-005**: Homologação técnica ponta a ponta de `capture/1` (segmento único e multissegmento) com `spaceGhost-spectrum v0.1.0` e compatibilidade com `impossibles-observatory v0.6.0` ([HOMOLOGATION_HC005.md](docs/HOMOLOGATION_HC005.md)).
- **HC-006**: Suporte a `cf32_le`, validação estrita RFC 3339, apontamento validado com coerência de referencial, `.clang-format`, `.clang-tidy`, preset `tsan` e CI GitHub Actions.
- **HC-007**: Adaptador opcional `RtlSdrSampleSource` (`HERCULOIDS_ENABLE_RTLSDR=OFF` por padrão), fila limitada com parada segura em saturação, CLI `list-devices` e `acquire`, e plano de homologação física ([PHYSICAL_HOMOLOGATION_PLAN.md](docs/PHYSICAL_HOMOLOGATION_PLAN.md)).
- **HC-REL-001**: Versão candidata `0.7.0`, `--version`, empacotamento `CMake install` / `CPack` (`TGZ`) e nota de release ([RELEASE_v0.7.0.md](docs/RELEASE_v0.7.0.md)).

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

- [Nota de Pré-Release v0.7.0](docs/RELEASE_v0.7.0.md)
- [Homologação Contratual HC-005](docs/HOMOLOGATION_HC005.md)
- [Plano de Homologação Física (RTL-SDR)](docs/PHYSICAL_HOMOLOGATION_PLAN.md)
- [Interoperabilidade C++ ↔ Python (HC-004)](docs/INTEROPERABILITY_HC004.md)
- [Contrato Provisório com Python](docs/CONTRACT_PYTHON_PROVISIONAL.md)
- [Governança e Decisões](docs/GOVERNANCE.md)
- [Backlog](docs/BACKLOG.md)
- [Schema do Manifesto](schemas/manifest.v0.1.0-provisional.schema.json)
- [ADRs](docs/adr/)
