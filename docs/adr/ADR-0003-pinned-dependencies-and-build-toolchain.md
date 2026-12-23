# ADR-0003: Dependências Fixadas e Toolchain de Build

- **Status**: Aceita (HC-001)
- **Data**: 2026-12-22

## Contexto

O ambiente local possuía `g++ 11.4.0`, `make`, `git` e `python3`, mas não tinha `cmake`, `ninja`, `nlohmann/json` nem `googletest` instalados globalmente. O build precisa ser reproduzível com versões fixadas e sem alterações globais no sistema operacional.

## Decisão

1. Fixar `nlohmann/json` na versão `3.11.3` (com `URL_HASH SHA256`) e `GoogleTest` na versão `1.14.0` (com `URL_HASH SHA256`) no `CMakeLists.txt`, usando `find_package(... EXACT QUIET)` com fallback para `FetchContent`.
2. Provisionar `cmake==3.30.5` e `ninja==1.11.1.4` em ambiente virtual local `.tools/` (ignorado pelo Git) quando não disponíveis no sistema.
3. Fornecer `CMakePresets.json` com presets `debug`, `release` e `asan-ubsan` usando Ninja.

## Consequências

- Builds reproduzíveis e isolados no diretório do projeto, sem exigir privilégios de administrador (`sudo`).
- O primeiro configure com `FetchContent` requer acesso de rede para baixar os tarballs verificados por SHA-256, ficando em cache no diretório `build/`.
