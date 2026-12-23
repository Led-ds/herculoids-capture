# ADR-0005: Substituição de SHA-256/SHA-512 Próprios por OpenSSL `libcrypto`

- **Status**: Aceita (HC-003)
- **Data**: 2026-12-22

## Contexto

Nas entregas HC-001 e HC-002, `Sha256Hasher` e `Sha512Hasher` (`src/infrastructure/sha_hasher.cpp`) foram implementados internamente segundo FIPS 180-4 para zerar dependências externas iniciais. A auditoria de HC-003 exigiu substituir implementações criptográficas próprias por uma biblioteca consolidada, mantida e com licença compatível, preservando integralmente os hashes gerados e todos os testes existentes.

## Decisão

Adotar **OpenSSL `libcrypto` (`OpenSSL::Crypto`)**, versão **3.0.2** (pacote `libssl-dev 3.0.2-0ubuntu1.31` no host, `find_package(OpenSSL 3.0 REQUIRED)` no CMake), sob licença **Apache-2.0**, utilizando a API moderna `EVP_MD_CTX` (`EVP_sha256()` e `EVP_sha512()`) encapsulada em RAII (`std::unique_ptr<EVP_MD_CTX, ContextDeleter>`).

## Consequências

- Elimina manutenção de código criptográfico próprio e aproveita otimizações nativas (SHA-NI/AVX2).
- Mantém 100% de compatibilidade com os digests produzidos em HC-001 e HC-002, validados pelos 5 testes NIST FIPS 180-4 em `test_sha_hasher.cpp` e pelos testes de aceite.
- Licença Apache-2.0 compatível com o ecossistema Hydra21.
