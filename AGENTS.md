# AGENTS.md — Herculoids-Capture

Diretrizes operacionais para agentes de engenharia atuando no repositório `herculoids-capture` (ecossistema Hydra21).

## Escopo e Fronteiras

1. **Diretório exclusivo**: altere apenas arquivos dentro de `herculoids-capture`. Não modifique projetos irmãos, não execute compras de hardware, não publique em repositórios remotos e não faça deploy.
2. **Sem hardware na base core**: o núcleo (`herculoids_core`) e a CLI de reprodução não podem depender de `librtlsdr` ou de dispositivo físico conectado. Futuros drivers SDR devem ser adaptadores isolados na camada `infrastructure`.
3. **Integridade científica**: nunca invente metadados de observação (`utc_start`, `center_frequency_hz`, `gain_db`, `pointing`). Quando desconhecidos, mantenha ausentes (no SigMF opcional) ou `null` (no `manifest.json`).

## Arquitetura

- `include/herculoids/domain/` e `src/domain/`: tipos de domínio, erros e interfaces (portas). Sem dependência de I/O, CLI ou bibliotecas externas.
- `include/herculoids/application/` e `src/application/`: casos de uso orquestrando portas via injeção de dependência.
- `include/herculoids/infrastructure/` e `src/infrastructure/`: adaptadores concretos (leitura de arquivo I/Q em blocos, persistência atômica SigMF + manifesto, hash SHA-256/SHA-512).
- `include/herculoids/presentation/` e `src/presentation/`: parser CLI e ponto de entrada `main`.

## Qualidade e Verificação

- Padrão: **C++20**, `-Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow`.
- Testes obrigatórios com **GoogleTest + CTest** (`cmake --preset debug && cmake --build --preset debug && ctest --preset debug`).
- Validação de memória obrigatória sempre que suportada pelo compilador: preset `asan-ubsan`.
- Sessões incompletas ou inválidas nunca podem ser publicadas no diretório final (usar staging + lock exclusivo + `rename` atômico + cleanup RAII).

## Padrão de Documentação do Código

- Adicionar pequenos comentários em **português** nas classes e métodos relevantes, utilizando preferencialmente formato **Doxygen** (`/** ... */` e `///`) nas interfaces públicas (`include/herculoids/`).
- Explicar responsabilidades, parâmetros, invariantes, gerenciamento de recursos (RAII), decisões arquiteturais e tratamentos de exceção, especialmente em operações de I/Q, segmentação, hashing, persistência, integridade e gerenciamento de estados.
- Não comentar operações triviais nem repetir o que já está evidente pelo nome do método; nunca alterar comportamento apenas para adicionar comentários.
