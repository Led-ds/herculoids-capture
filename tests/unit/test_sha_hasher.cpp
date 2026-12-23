#include <gtest/gtest.h>

#include <cstdint>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "herculoids/infrastructure/sha_hasher.hpp"

namespace {

std::span<const std::uint8_t> as_bytes(std::string_view s) {
  return {reinterpret_cast<const std::uint8_t*>(s.data()), s.size()};
}

std::string sha256_once(std::string_view s) {
  herculoids::infrastructure::Sha256Hasher h;
  h.update(as_bytes(s));
  return h.finalize_hex();
}

std::string sha512_once(std::string_view s) {
  herculoids::infrastructure::Sha512Hasher h;
  h.update(as_bytes(s));
  return h.finalize_hex();
}

TEST(ShaHasherAuditTest, Sha256NistFips180_4Vectors) {
  EXPECT_EQ(sha256_once(""),
            "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
  EXPECT_EQ(sha256_once("abc"),
            "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
  // Exact 56-byte boundary where padding spills into a second 64-byte block
  EXPECT_EQ(sha256_once("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq"),
            "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
}

TEST(ShaHasherAuditTest, Sha256OneMillionAsVector) {
  herculoids::infrastructure::Sha256Hasher h;
  const std::vector<std::uint8_t> block(1000, static_cast<std::uint8_t>('a'));
  for (int i = 0; i < 1000; ++i) {
    h.update(block);
  }
  EXPECT_EQ(h.finalize_hex(),
            "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
}

TEST(ShaHasherAuditTest, Sha512NistFips180_4Vectors) {
  EXPECT_EQ(sha512_once(""),
            "cf83e1357eefb8bdf1542850d66d8007d620e4050b5715dc83f4a921d36ce9ce"
            "47d0d13c5d85f2b0ff8318d2877eec2f63b931bd47417a81a538327af927da3e");
  EXPECT_EQ(sha512_once("abc"),
            "ddaf35a193617abacc417349ae20413112e6fa4e89a97ea20a9eeee64b55d39a"
            "2192992a274fc1a836ba3c23a3feebbd454d4423643ce80e2a9ac94fa54ca49f");
  // Exact 112-byte boundary where padding spills into a second 128-byte block
  EXPECT_EQ(sha512_once("abcdefghbcdefghicdefghijdefghijkefghijklfghijklmghijklmnhijklmno"
                        "ijklmnopjklmnopqklmnopqrlmnopqrsmnopqrstnopqrstu"),
            "8e959b75dae313da8cf4f72814fc143f8f7779c6eb9f7fa17299aeadb6889018"
            "501d289e4900f7e4331b99dec4b5433ac7d329eeb6dd26545e96e55b874be909");
}

TEST(ShaHasherAuditTest, StreamingByteByByteMatchesSingleShotAtBlockBoundaries) {
  for (std::size_t len : {0U, 1U, 55U, 56U, 63U, 64U, 65U, 111U, 112U, 127U, 128U, 129U, 300U}) {
    std::vector<std::uint8_t> data(len);
    for (std::size_t i = 0; i < len; ++i) {
      data[i] = static_cast<std::uint8_t>((i * 37U + 13U) & 0xFFU);
    }

    herculoids::infrastructure::Sha256Hasher h256_once;
    h256_once.update(data);
    herculoids::infrastructure::Sha256Hasher h256_stream;
    for (std::size_t i = 0; i < len; ++i) {
      h256_stream.update(std::span<const std::uint8_t>(&data[i], 1));
    }
    EXPECT_EQ(h256_stream.finalize_hex(), h256_once.finalize_hex()) << "len=" << len;

    herculoids::infrastructure::Sha512Hasher h512_once;
    h512_once.update(data);
    herculoids::infrastructure::Sha512Hasher h512_stream;
    for (std::size_t i = 0; i < len; ++i) {
      h512_stream.update(std::span<const std::uint8_t>(&data[i], 1));
    }
    EXPECT_EQ(h512_stream.finalize_hex(), h512_once.finalize_hex()) << "len=" << len;
  }
}

TEST(ShaHasherAuditTest, FinalizeIsIdempotentAndUpdateAfterFinalizeThrows) {
  herculoids::infrastructure::Sha256Hasher h256;
  h256.update(as_bytes("abc"));
  const std::string d1 = h256.finalize_hex();
  const std::string d2 = h256.finalize_hex();
  EXPECT_EQ(d1, d2);
  EXPECT_THROW(h256.update(as_bytes("d")), std::logic_error);

  herculoids::infrastructure::Sha512Hasher h512;
  h512.update(as_bytes("abc"));
  const std::string e1 = h512.finalize_hex();
  const std::string e2 = h512.finalize_hex();
  EXPECT_EQ(e1, e2);
  EXPECT_THROW(h512.update(as_bytes("d")), std::logic_error);
}

}  // namespace
