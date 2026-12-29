#include <crypto/hex_base.h>
#include <crypto/randomx_pow.h>

#include <primitives/block.h>
#include <randomx.h>

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

#include <boost/test/unit_test.hpp>

BOOST_AUTO_TEST_SUITE(randomx_tests)

BOOST_AUTO_TEST_CASE(kvanta5_randomx_v2_known_answer)
{
    constexpr std::string_view key{"test key 000"};

    using Hash = std::array<uint8_t, RANDOMX_HASH_SIZE>;

    std::unique_ptr<
        randomx_cache,
        decltype(&randomx_release_cache)
    > cache(
        randomx_alloc_cache(RANDOMX_FLAG_DEFAULT),
        randomx_release_cache
    );

    BOOST_REQUIRE(cache.get() != nullptr);

    randomx_init_cache(
        cache.get(),
        key.data(),
        key.size()
    );

    std::unique_ptr<
        randomx_vm,
        decltype(&randomx_destroy_vm)
    > reference(
        randomx_create_vm(
            RANDOMX_FLAG_V2,
            cache.get(),
            nullptr
        ),
        randomx_destroy_vm
    );

    BOOST_REQUIRE(reference.get() != nullptr);

    randomx_flags flags =
        RANDOMX_FLAG_V2 |
        (randomx_get_flags() &
            (RANDOMX_FLAG_HARD_AES | RANDOMX_FLAG_JIT));

    if (flags & RANDOMX_FLAG_JIT) {
        flags |= RANDOMX_FLAG_SECURE;
    }

    std::unique_ptr<
        randomx_vm,
        decltype(&randomx_destroy_vm)
    > optimized(
        randomx_create_vm(
            flags,
            cache.get(),
            nullptr
        ),
        randomx_destroy_vm
    );

    BOOST_REQUIRE(optimized.get() != nullptr);

    struct TestVector
    {
        std::string_view input;
        std::string_view expected;
    };

    constexpr TestVector vectors[] = {
        {
            "This is a test",
            "ff94ab4633ba71cf4fb650a54d63b1beaa7f18d52cb315ae526a555e4a6ac533"
        },
        {
            "Lorem ipsum dolor sit amet",
            "6a7156430f85b42134c9e4b4a270fadc63fcb1189da5bb4a33d7a7d385b2c3dc"
        }
    };

    for (const auto& vector : vectors) {
        Hash a{};
        Hash b{};

        randomx_calculate_hash(
            reference.get(),
            vector.input.data(),
            vector.input.size(),
            a.data()
        );

        randomx_calculate_hash(
            optimized.get(),
            vector.input.data(),
            vector.input.size(),
            b.data()
        );

        BOOST_CHECK_EQUAL(
            HexStr(a),
            std::string(vector.expected)
        );

        BOOST_CHECK_EQUAL(
            HexStr(b),
            std::string(vector.expected)
        );

        BOOST_CHECK(a == b);
    }
}

BOOST_AUTO_TEST_CASE(kvanta5_randomx_header_serialization)
{
    CBlockHeader header;

    header.nVersion = 0x01020304;
    header.hashPrevBlock = uint256{1};
    header.hashMerkleRoot = uint256{2};
    header.nTime = 0x11223344;
    header.nBits = 0x2100ffff;
    header.nNonce = 0x55667788;

    const uint256 seed{3};

    // Independently construct the expected 80-byte wire header.
    std::array<uint8_t, 80> wire{};

    // Version.
    wire[0] = 0x04;
    wire[1] = 0x03;
    wire[2] = 0x02;
    wire[3] = 0x01;

    // Previous block hash.
    wire[4] = 0x01;

    // Merkle root.
    wire[36] = 0x02;

    // Timestamp.
    wire[68] = 0x44;
    wire[69] = 0x33;
    wire[70] = 0x22;
    wire[71] = 0x11;

    // nBits.
    wire[72] = 0xff;
    wire[73] = 0xff;
    wire[74] = 0x00;
    wire[75] = 0x21;

    // Nonce.
    wire[76] = 0x88;
    wire[77] = 0x77;
    wire[78] = 0x66;
    wire[79] = 0x55;

    // Independently construct the raw 32-byte seed.
    std::array<uint8_t, 32> rawSeed{};
    rawSeed[0] = 3;

    std::unique_ptr<
        randomx_cache,
        decltype(&randomx_release_cache)
    > cache(
        randomx_alloc_cache(RANDOMX_FLAG_DEFAULT),
        randomx_release_cache
    );

    BOOST_REQUIRE(cache.get() != nullptr);

    randomx_init_cache(
        cache.get(),
        rawSeed.data(),
        rawSeed.size()
    );

    std::unique_ptr<
        randomx_vm,
        decltype(&randomx_destroy_vm)
    > vm(
        randomx_create_vm(
            RANDOMX_FLAG_V2,
            cache.get(),
            nullptr
        ),
        randomx_destroy_vm
    );

    BOOST_REQUIRE(vm.get() != nullptr);

    uint256 expected;

    randomx_calculate_hash(
        vm.get(),
        wire.data(),
        wire.size(),
        expected.data()
    );

    const uint256 blockId = header.GetHash();

    BOOST_CHECK_EQUAL(
        GetRandomXPoWHash(header, seed).ToString(),
        expected.ToString()
    );

    // Repeated hashing must produce identical results.
    BOOST_CHECK_EQUAL(
        GetRandomXPoWHash(header, seed).ToString(),
        expected.ToString()
    );

    // RandomX hashing must not change the SHA256d block identifier.
    BOOST_CHECK_EQUAL(
        header.GetHash().ToString(),
        blockId.ToString()
    );

    // Change the seed and independently verify cache reinitialization.
    rawSeed[0] = 4;

    randomx_init_cache(
        cache.get(),
        rawSeed.data(),
        rawSeed.size()
    );

    randomx_vm_set_cache(
        vm.get(),
        cache.get()
    );

    uint256 expectedNewSeed;

    randomx_calculate_hash(
        vm.get(),
        wire.data(),
        wire.size(),
        expectedNewSeed.data()
    );

    BOOST_CHECK(expectedNewSeed != expected);

    BOOST_CHECK_EQUAL(
        GetRandomXPoWHash(header, uint256{4}).ToString(),
        expectedNewSeed.ToString()
    );

    // Switching back to the previous seed must restore
    // the original deterministic result.
    BOOST_CHECK_EQUAL(
        GetRandomXPoWHash(header, seed).ToString(),
        expected.ToString()
    );
}

BOOST_AUTO_TEST_SUITE_END()
