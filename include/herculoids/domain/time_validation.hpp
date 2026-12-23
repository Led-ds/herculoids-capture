#pragma once

#include <string>
#include <string_view>

namespace herculoids::domain {

/**
 * @brief Valida estritamente um timestamp RFC 3339 e o normaliza para UTC ('Z').
 *
 * Aceita YYYY-MM-DD[T|t]HH:MM:SS(.frac)?(Z|z|[+-]HH:MM), verificando calendário real
 * (incluindo anos bissextos), faixa de hora/minuto/segundo e offset. Preserva a fração de
 * segundos exatamente como fornecida (até 9 dígitos).
 *
 * @param raw Timestamp RFC 3339 fornecido pelo chamador.
 * @return Timestamp normalizado em UTC terminando com 'Z'.
 * @throws CaptureException(ErrorCode::InvalidArgument) se o formato ou data/hora forem inválidos.
 */
[[nodiscard]] std::string validate_and_normalize_rfc3339_utc(std::string_view raw);

}  // namespace herculoids::domain
