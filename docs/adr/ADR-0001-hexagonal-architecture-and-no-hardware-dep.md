# ADR-0001: Arquitetura Hexagonal Simplificada e Desacoplamento de Hardware

- **Status**: Aceita (HC-001)
- **Data**: 2026-12-22

## Contexto

O Herculoids-Capture precisará suportar múltiplas fontes de amostras I/Q (arquivos gravados para replay/testes e, futuramente, receptores SDR via `librtlsdr`) e múltiplos destinos ou formatos de persistência, sem acoplar a lógica de sessão ao hardware físico.

## Decisão

Adotar uma arquitetura hexagonal simplificada com quatro camadas:
1. `domain`: tipos de dados (`SampleFormat`, `SessionMetadata`, `SessionSummary`), erros (`CaptureException`) e portas (`ISampleSource`, `ISessionRepository`, `ISessionWriter`, `ISessionIdGenerator`).
2. `application`: caso de uso `ReplaySessionService`, recebendo portas por injeção de dependência.
3. `infrastructure`: adaptadores concretos (`FileIqSampleSource`, `SigMfSessionRepository`, `Sha256Hasher`/`Sha512Hasher`, `DefaultSessionIdGenerator`).
4. `presentation`: parser de argumentos e binário CLI `herculoids-capture`.

Nenhum alvo CMake em HC-001 depende de `librtlsdr` ou hardware físico.

## Consequências

- Testes unitários podem injetar dublês de fonte e repositório em memória sem tocar disco ou hardware.
- A introdução futura do adaptador `librtlsdr` exigirá apenas uma nova implementação de `ISampleSource` em `infrastructure`, mantendo o domínio e a aplicação intactos.
