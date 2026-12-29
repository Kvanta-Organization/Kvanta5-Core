// Copyright (c) 2015-2026 The Bitcoin Core developers
// Copyright (c) 2026 The Kvanta5 Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#include <chain.h>
#include <chainparams.h>
#include <pow.h>
#include <crypto/randomx_pow.h>
#include <test/util/random.h>
#include <test/util/setup_common.h>
#include <util/chaintype.h>

#include <boost/test/unit_test.hpp>

BOOST_FIXTURE_TEST_SUITE(pow_tests, BasicTestingSetup)

BOOST_AUTO_TEST_CASE(CheckProofOfWork_test_negative_target)
{
    const auto consensus = CreateChainParams(*m_node.args, ChainType::MAIN)->GetConsensus();

    uint256 hash{1};
    const unsigned int nBits = UintToArith256(consensus.powLimit).GetCompact(true);

    BOOST_CHECK(!CheckProofOfWork(hash, nBits, consensus));
}

BOOST_AUTO_TEST_CASE(CheckProofOfWork_test_overflow_target)
{
    const auto consensus = CreateChainParams(*m_node.args, ChainType::MAIN)->GetConsensus();

    uint256 hash{1};
    const unsigned int nBits{~0x00800000U};

    BOOST_CHECK(!CheckProofOfWork(hash, nBits, consensus));
}

BOOST_AUTO_TEST_CASE(CheckProofOfWork_test_too_easy_target)
{
    const auto consensus = CreateChainParams(*m_node.args, ChainType::MAIN)->GetConsensus();

    arith_uint256 target = UintToArith256(consensus.powLimit);
    target *= 2;

    const unsigned int nBits = target.GetCompact();
    const uint256 hash{1};

    BOOST_CHECK(!CheckProofOfWork(hash, nBits, consensus));
}

BOOST_AUTO_TEST_CASE(CheckProofOfWork_test_bigger_hash_than_target)
{
    const auto consensus = CreateChainParams(*m_node.args, ChainType::MAIN)->GetConsensus();

    arith_uint256 target = UintToArith256(consensus.powLimit);
    const unsigned int nBits = target.GetCompact();

    target *= 2;
    const uint256 hash = ArithToUint256(target);

    BOOST_CHECK(!CheckProofOfWork(hash, nBits, consensus));
}

BOOST_AUTO_TEST_CASE(CheckProofOfWork_test_zero_target)
{
    const auto consensus = CreateChainParams(*m_node.args, ChainType::MAIN)->GetConsensus();

    const arith_uint256 zero{0};
    const unsigned int nBits = zero.GetCompact();
    const uint256 hash = ArithToUint256(zero);

    BOOST_CHECK(!CheckProofOfWork(hash, nBits, consensus));
}

BOOST_AUTO_TEST_CASE(GetBlockProofEquivalentTime_test)
{
    const auto chainParams = CreateChainParams(*m_node.args, ChainType::MAIN);
    const auto& consensus = chainParams->GetConsensus();

    std::vector<CBlockIndex> blocks(10000);

    const int64_t start_time = chainParams->GenesisBlock().GetBlockTime() + consensus.nPowTargetSpacing;

    for (int i = 0; i < 10000; ++i) {
        blocks[i].pprev = i ? &blocks[i - 1] : nullptr;
        blocks[i].nHeight = i;
        blocks[i].nTime = start_time + i * consensus.nPowTargetSpacing;

        // Easy regtest-style target used only for equivalent-time arithmetic.
        blocks[i].nBits = 0x207fffff;

        blocks[i].nChainWork = i ? blocks[i - 1].nChainWork + GetBlockProof(blocks[i - 1]) : arith_uint256{0};
    }

    for (int j = 0; j < 1000; ++j) {
        CBlockIndex* p1 = &blocks[m_rng.randrange(10000)];
        CBlockIndex* p2 = &blocks[m_rng.randrange(10000)];
        CBlockIndex* p3 = &blocks[m_rng.randrange(10000)];

        const int64_t tdiff = GetBlockProofEquivalentTime(*p1, *p2, *p3, consensus);
        BOOST_CHECK_EQUAL(tdiff, p1->GetBlockTime() - p2->GetBlockTime());
    }
}

void sanity_check_chainparams(const ArgsManager& args, ChainType chain_type)
{
    const auto chainParams = CreateChainParams(args, chain_type);
    const auto& consensus = chainParams->GetConsensus();

    // Genesis hash must match chainparams consensus.
    BOOST_CHECK_EQUAL(consensus.hashGenesisBlock, chainParams->GenesisBlock().GetHash());

    // Target spacing must be sane.
    BOOST_CHECK_GT(consensus.nPowTargetSpacing, 0);

    // Target timespan must be sane and divisible by spacing.
    BOOST_CHECK_GT(consensus.nPowTargetTimespan, 0);
    BOOST_CHECK_EQUAL(consensus.nPowTargetTimespan % consensus.nPowTargetSpacing, 0);

    // powLimit must be nonzero and representable.
    BOOST_CHECK(UintToArith256(consensus.powLimit) > 0);

    // Genesis nBits must be positive, non-overflowing, and no easier than powLimit.
    arith_uint256 genesis_target;
    bool neg{false};
    bool over{false};

    genesis_target.SetCompact(chainParams->GenesisBlock().nBits, &neg, &over);

    BOOST_CHECK(!neg);
    BOOST_CHECK(!over);
    BOOST_CHECK(genesis_target > 0);
    BOOST_CHECK(UintToArith256(consensus.powLimit) >= genesis_target);
}

BOOST_AUTO_TEST_CASE(ChainParams_MAIN_sanity)
{
    sanity_check_chainparams(*m_node.args, ChainType::MAIN);
}

BOOST_AUTO_TEST_CASE(ChainParams_TESTNET5_sanity)
{
    sanity_check_chainparams(*m_node.args, ChainType::TESTNET5);
}

BOOST_AUTO_TEST_CASE(ChainParams_REGTEST_sanity)
{
    sanity_check_chainparams(*m_node.args, ChainType::REGTEST);
}

BOOST_AUTO_TEST_CASE(ChainParams_SIGNET_sanity)
{
    sanity_check_chainparams(*m_node.args, ChainType::SIGNET);
}

BOOST_AUTO_TEST_CASE(asert_arithmetic)
{
    const auto params =
        CreateChainParams(*m_node.args, ChainType::MAIN)
            ->GetConsensus();

    const arith_uint256 limit = UintToArith256(params.powLimit);
    const arith_uint256 ref = arith_uint256{1} << 200;

    // Exactly on schedule.
    BOOST_CHECK(CalculateASERT(ref, 60, 0, limit) == ref);
    BOOST_CHECK(CalculateASERT(ref, 660, 10, limit) == ref);

    // One half-life late: target doubles.
    BOOST_CHECK(CalculateASERT(ref, 360, 0, limit) == ref * 2);

    // One half-life early: target halves.
    BOOST_CHECK(CalculateASERT(ref, -240, 0, limit) == ref / 2);

    // Fractional exponent: half of one half-life late.
    const arith_uint256 fractional = arith_uint256{92674} << 184;

    BOOST_CHECK(CalculateASERT(ref, 210, 0, limit) == fractional);

    // Maximum and minimum target enforcement.
    BOOST_CHECK(CalculateASERT(ref, 100000, 0, limit) == limit);
    BOOST_CHECK(CalculateASERT(ref, -100000, 0, limit) == arith_uint256{1});
}

BOOST_AUTO_TEST_CASE(asert_activation_boundary)
{
    auto params =
        CreateChainParams(*m_node.args, ChainType::MAIN)
            ->GetConsensus();

    auto legacy_params = params;

    params.nASERTActivationHeight = 40;
    legacy_params.nASERTActivationHeight = 0;

    constexpr uint32_t bits = 0x1c00ffff;

    std::vector<CBlockIndex> blocks(42);

    for (int i = 0; i < 42; ++i) {
        blocks[i].nHeight = i;
        blocks[i].nTime = 1700000000 + i * 60;
        blocks[i].nBits = bits;
        blocks[i].pprev = i ? &blocks[i - 1] : nullptr;
        blocks[i].BuildSkip();
    }

    // All blocks before activation retain DGW behavior.
    for (int height = 1; height < 40; ++height) {
        BOOST_CHECK_EQUAL(
            GetNextWorkRequired(&blocks[height - 1], nullptr, params),
            GetNextWorkRequired(&blocks[height - 1], nullptr, legacy_params)
        );
    }

    // Block 40 is the first ASERT block.
    BOOST_CHECK_EQUAL(
        GetNextWorkRequired(&blocks[39], nullptr, params),
        bits
    );

    // Block 40 arrives one half-life behind schedule.
    blocks[40].nTime += 300;

    arith_uint256 target;
    target.SetCompact(bits);
    target *= 2;

    BOOST_CHECK_EQUAL(
        GetNextWorkRequired(&blocks[40], nullptr, params),
        target.GetCompact()
    );

    // Returning to 60-second spacing preserves the adjustment.
    blocks[41].nTime = blocks[40].nTime + 60;

    BOOST_CHECK_EQUAL(
        GetNextWorkRequired(&blocks[41], nullptr, params),
        target.GetCompact()
    );
}

BOOST_AUTO_TEST_CASE(asert_randomx_full_range)
{
    const arith_uint256 limit =
        UintToArith256(uint256{
            "ffffffffffffffffffffffffffffffff"
            "ffffffffffffffffffffffffffffffff"
        });

    arith_uint256 ref;
    ref.SetCompact(0x2100ffff);

    // Verify the compact encoding of RandomX difficulty 1.
    BOOST_CHECK_EQUAL(limit.GetCompact(), 0x2100ffffU);

    // On schedule.
    BOOST_CHECK(CalculateASERT(ref, 60, 0, limit) == ref);

    // One half-life early.
    BOOST_CHECK(CalculateASERT(ref, -240, 0, limit) == ref / 2);

    // One half-life late: cap at maximum target.
    BOOST_CHECK(CalculateASERT(ref, 360, 0, limit) == limit);

    // Fractional exponent with a full-width target.
    const arith_uint256 large_ref = arith_uint256{1} << 255;
    const arith_uint256 expected = arith_uint256{92674} << 239;

    BOOST_CHECK(
        CalculateASERT(large_ref, 210, 0, limit) == expected
    );

    // Extreme adjustment boundaries.
    BOOST_CHECK(
        CalculateASERT(ref, 100000, 0, limit) == limit
    );

    BOOST_CHECK(
        CalculateASERT(ref, -100000, 0, limit) == arith_uint256{1}
    );
}

BOOST_AUTO_TEST_CASE(randomx_asert_fork_boundary)
{
    auto params =
        CreateChainParams(*m_node.args, ChainType::MAIN)
            ->GetConsensus();

    params.nASERTActivationHeight = 40;
    params.nRandomXActivationHeight = 40;

    auto legacy_params = params;

    legacy_params.nASERTActivationHeight = 0;
    legacy_params.nRandomXActivationHeight = 0;

    std::vector<CBlockIndex> blocks(46);

    for (int i = 0; i < 46; ++i) {
        blocks[i].nHeight = i;
        blocks[i].nTime = 1700000000 + i * 60;
        blocks[i].nBits = 0x1c00ffff;
        blocks[i].pprev = i ? &blocks[i - 1] : nullptr;
        blocks[i].BuildSkip();
    }

    // Historical consensus remains unchanged.
    for (int height = 1; height < 40; ++height) {
        BOOST_CHECK_EQUAL(
            GetNextWorkRequired(
                &blocks[height - 1], nullptr, params),
            GetNextWorkRequired(
                &blocks[height - 1], nullptr, legacy_params)
        );
    }

    // First RandomX block must reset to difficulty 1.
    BOOST_CHECK_EQUAL(
        GetNextWorkRequired(&blocks[39], nullptr, params),
        0x2100ffffU
    );

    blocks[40].nBits = 0x2100ffff;

    // On schedule, the second RandomX block retains the target.
    BOOST_CHECK_EQUAL(
        GetNextWorkRequired(&blocks[40], nullptr, params),
        0x2100ffffU
    );

    // Simulate six RandomX blocks arriving ten seconds apart.
    for (int i = 40; i < 46; ++i) {
        blocks[i].nTime = blocks[39].nTime + (i - 39) * 10;
    }

    arith_uint256 expected;
    expected.SetCompact(0x2100ffff);
    expected /= 2;

    // Exactly one half-life behind the difficulty schedule.
    BOOST_CHECK_EQUAL(
        GetNextWorkRequired(&blocks[45], nullptr, params),
        expected.GetCompact()
    );
}

BOOST_AUTO_TEST_CASE(randomx_seed_schedule)
{
    BOOST_CHECK_EQUAL(GetRandomXSeedHeight(0), 0);
    BOOST_CHECK_EQUAL(GetRandomXSeedHeight(15), 0);
    BOOST_CHECK_EQUAL(GetRandomXSeedHeight(2111), 0);
    BOOST_CHECK_EQUAL(GetRandomXSeedHeight(2112), 2048);

    // Mainnet activation.
    BOOST_CHECK_EQUAL(
        GetRandomXSeedHeight(230400),
        229376
    );

    // First seed rotation after mainnet activation.
    BOOST_CHECK_EQUAL(
        GetRandomXSeedHeight(231487),
        229376
    );

    BOOST_CHECK_EQUAL(
        GetRandomXSeedHeight(231488),
        231424
    );
}

BOOST_AUTO_TEST_CASE(randomx_pow_algorithm_exclusivity)
{
    auto params =
        CreateChainParams(*m_node.args, ChainType::MAIN)
            ->GetConsensus();

    params.nRandomXActivationHeight = 40;

    // Test-only configuration allowing inexpensive verification
    // of both algorithms against the same numerical target.
    params.powLimit = params.randomxPowLimit;

    CBlockHeader header;

    header.nVersion = 1;
    header.nTime = 1700000000;
    header.nBits = 0x207fffff;

    const uint256 seed{3};

    const auto target = DeriveTarget(
        header.nBits,
        params.randomxPowLimit
    );

    BOOST_REQUIRE(target.has_value());

    bool foundShaOnly = false;
    bool foundRandomXOnly = false;

    for (uint32_t nonce = 0; nonce < 256; ++nonce) {
        header.nNonce = nonce;

        const bool shaValid =
            UintToArith256(header.GetHash()) <= *target;

        const bool randomxValid =
            UintToArith256(
                GetRandomXPoWHash(header, seed)
            ) <= *target;

        BOOST_CHECK_EQUAL(
            CheckProofOfWorkAtHeight(header, 39, seed, params),
            shaValid
        );

        BOOST_CHECK_EQUAL(
            CheckProofOfWorkAtHeight(header, 40, seed, params),
            randomxValid
        );

        if (shaValid && !randomxValid) {
            foundShaOnly = true;
        }

        if (randomxValid && !shaValid) {
            foundRandomXOnly = true;
        }

        if (foundShaOnly && foundRandomXOnly) {
            break;
        }
    }

    BOOST_CHECK(foundShaOnly);
    BOOST_CHECK(foundRandomXOnly);
}

BOOST_AUTO_TEST_CASE(randomx_seed_history_rotation)
{
    constexpr int epoch = RANDOMX_SEED_EPOCH;
    constexpr int lag = RANDOMX_SEED_LAG;
    std::vector<CBlockIndex> blocks(2 * epoch + 1);
    std::vector<uint256> hashes(blocks.size());
    for (size_t i = 0; i < blocks.size(); ++i) {
        hashes[i] = ArithToUint256(arith_uint256{i + 1});
        blocks[i].nHeight = static_cast<int>(i);
        blocks[i].phashBlock = &hashes[i];
        blocks[i].pprev = i ? &blocks[i - 1] : nullptr;
        blocks[i].BuildSkip();
    }

    RandomXSeedHistory history;
    history.Reset(&blocks[epoch - 1]);
    BOOST_REQUIRE(history.GetSeed(epoch).has_value());
    BOOST_CHECK(*history.GetSeed(epoch) == hashes[0]);
    history.Append(epoch, hashes[epoch]);
    BOOST_REQUIRE(history.GetSeed(epoch + lag - 1).has_value());
    BOOST_CHECK(*history.GetSeed(epoch + lag - 1) == hashes[0]);
    BOOST_REQUIRE(history.GetSeed(epoch + lag).has_value());
    BOOST_CHECK(*history.GetSeed(epoch + lag) == hashes[epoch]);
    history.Append(2 * epoch, hashes[2 * epoch]);
    BOOST_REQUIRE(history.GetSeed(2 * epoch + lag - 1).has_value());
    BOOST_CHECK(*history.GetSeed(2 * epoch + lag - 1) == hashes[epoch]);
    BOOST_REQUIRE(history.GetSeed(2 * epoch + lag).has_value());
    BOOST_CHECK(*history.GetSeed(2 * epoch + lag) == hashes[2 * epoch]);

    history.Reset(&blocks[2 * epoch]);
    BOOST_REQUIRE(history.GetSeed(2 * epoch + lag - 1).has_value());
    BOOST_CHECK(*history.GetSeed(2 * epoch + lag - 1) == hashes[epoch]);
    BOOST_REQUIRE(history.GetSeed(2 * epoch + lag).has_value());
    BOOST_CHECK(*history.GetSeed(2 * epoch + lag) == hashes[2 * epoch]);
}

BOOST_AUTO_TEST_SUITE_END()
