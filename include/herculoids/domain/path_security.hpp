#pragma once

#include <filesystem>
#include <string>
#include <string_view>

namespace herculoids::domain {

/**
 * @brief Valida identificador de sessão com allowlist estrita: [A-Za-z0-9][A-Za-z0-9._-]{0,127}.
 *
 * Rejeita vazio, prefixo '.' (evita colisão com diretórios ocultos de staging/lock),
 * separadores de caminho, '..' e caracteres de controle.
 */
[[nodiscard]] bool is_safe_session_id(std::string_view session_id) noexcept;

/**
 * @brief Valida nome de arquivo relativo simples dentro do diretório da sessão.
 *
 * Rejeita caminhos absolutos, subdiretórios, '..', prefixo '.' e caracteres fora da allowlist.
 */
[[nodiscard]] bool is_safe_relative_filename(std::string_view filename) noexcept;

/**
 * @brief Resolve @p relative_filename estritamente como filho direto de @p base_dir.
 * @throws CaptureException(ErrorCode::UnsafePath) se o nome violar as regras de segurança.
 */
[[nodiscard]] std::filesystem::path resolve_safe_child_path(
    const std::filesystem::path& base_dir,
    std::string_view relative_filename);

}  // namespace herculoids::domain
