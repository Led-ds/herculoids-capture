#include "herculoids/domain/sample_format.hpp"

namespace herculoids::domain {

std::string_view sigmf_datatype(SampleFormat format) noexcept {
  switch (format) {
    case SampleFormat::Cu8:
      return "cu8";
  }
  return "unknown";
}

double cu8_offset() noexcept { return 127.5; }

double cu8_scale() noexcept { return 127.5; }

}  // namespace herculoids::domain
