// Copyright (c) 2009-2026 The Bitcoin Core developers
// Copyright (c) 2014-2026 The Dash Core / Darkcoin developers
// Copyright (c) 2020 The Bitcoin Cash Node developers
// Copyright (c) 2026 The Kvanta5 Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.
//
// Historical difficulty retargeting is based on Dark Gravity Wave v3,
// originally authored by Evan Duffield for Dash/Darkcoin, and adapted for
// Kvanta5 using modern Bitcoin Core arithmetic, consensus parameters,
// MedianTimePast-based timing, a 24-block lookback, and a ±4x adjustment bound.
//
// ASERT difficulty retargeting uses the Bitcoin Cash Node aserti3 integer
// approximation with a 300-second half-life and 60-second target spacing.
//
// ASERT is disabled when nASERTActivationHeight is zero.
// Historical DGW consensus remains unchanged before activation.

#include <pow.h>
#include <crypto/randomx_pow.h>


#include <arith_uint256.h>
#include <chain.h>
#include <primitives/block.h>
#include <uint256.h>

#include <assert.h>
#include <boost/multiprecision/cpp_int.hpp>
#include <cstdint>

static constexpr int64_t nPastBlocks = 24;

static constexpr int64_t ASERT_HALF_LIFE = 300;
static constexpr int64_t ASERT_TARGET_SPACING = 60;

static inline uint32_t PowLimitBits(const Consensus::Params& params)
{
    return UintToArith256(params.powLimit).GetCompact();
}

static inline int64_t BlockTimeForDA(const CBlockIndex* pindex)
{
    return pindex->GetMedianTimePast();
}

static inline bool IsASERTEnabled(
    int64_t height,
    const Consensus::Params& params)
{
    return params.nASERTActivationHeight > 0 &&
           height >= params.nASERTActivationHeight;
}

bool IsRandomXEnabled(
    int64_t height,
    const Consensus::Params& params)
{
    return params.nRandomXActivationHeight > 0 &&
           height >= params.nRandomXActivationHeight;
}

const uint256& GetPowLimitForHeight(
    int64_t height,
    const Consensus::Params& params)
{
    return IsRandomXEnabled(height, params)
        ? params.randomxPowLimit
        : params.powLimit;
}

std::optional<int> GetASERTAnchorHeight(
    int64_t height,
    const Consensus::Params& params)
{
    if (params.fPowNoRetargeting) {
        return std::nullopt;
    }

    if (IsRandomXEnabled(height, params)) {
        return params.nRandomXActivationHeight;
    }

    if (IsASERTEnabled(height, params)) {
        return params.nASERTActivationHeight - 1;
    }

    return std::nullopt;
}

static unsigned int Kvanta5DarkGravityWave(
    const CBlockIndex* pindexLast,
    const Consensus::Params& params)
{
    assert(pindexLast != nullptr);

    const arith_uint256 bnPowLimit = UintToArith256(params.powLimit);

    if (params.fPowNoRetargeting) {
        return pindexLast->nBits;
    }

    if (pindexLast->nHeight < nPastBlocks) {
        return bnPowLimit.GetCompact();
    }

    const CBlockIndex* pindex = pindexLast;

    arith_uint256 bnPastTargetAvg;
    arith_uint256 bnTarget;
    bool fNegative = false;
    bool fOverflow = false;

    int64_t nActualTimespan = 0;
    int64_t nBlockCount = 0;
    int64_t nLastBlockTime = 0;

    while (pindex != nullptr && nBlockCount < nPastBlocks) {
        bnTarget.SetCompact(pindex->nBits, &fNegative, &fOverflow);

        if (fNegative || fOverflow || bnTarget == 0) {
            return bnPowLimit.GetCompact();
        }

        ++nBlockCount;

        if (nBlockCount == 1) {
            bnPastTargetAvg = bnTarget;
        } else {
            bnPastTargetAvg =
                ((bnPastTargetAvg * (nBlockCount - 1)) + bnTarget)
                / nBlockCount;
        }

        const int64_t nThisBlockTime = BlockTimeForDA(pindex);

        if (nLastBlockTime > 0) {
            int64_t nDiff = nLastBlockTime - nThisBlockTime;

            if (nDiff < 0) {
                nDiff = 0;
            }

            nActualTimespan += nDiff;
        }

        nLastBlockTime = nThisBlockTime;
        pindex = pindex->pprev;
    }

    if (nBlockCount < nPastBlocks) {
        return bnPowLimit.GetCompact();
    }

    const int64_t nTargetTimespan =
        nPastBlocks * params.nPowTargetSpacing;

    if (nActualTimespan < nTargetTimespan / 4) {
        nActualTimespan = nTargetTimespan / 4;
    }

    if (nActualTimespan > nTargetTimespan * 4) {
        nActualTimespan = nTargetTimespan * 4;
    }

    arith_uint256 bnNew = bnPastTargetAvg;
    bnNew *= nActualTimespan;
    bnNew /= nTargetTimespan;

    if (bnNew == 0 || bnNew > bnPowLimit) {
        bnNew = bnPowLimit;
    }

    return bnNew.GetCompact();
}

/**
 * Absolute Scheduled Exponentially Rising Targets (ASERT).
 *
 * Reference target:
 *     Last block preceding ASERT activation.
 *
 * Reference timestamp:
 *     Timestamp of the reference block's parent.
 *
 * Target spacing:
 *     60 seconds.
 *
 * Half-life:
 *     300 seconds.
 *
 * All calculations use deterministic integer arithmetic.
 */
arith_uint256 CalculateASERT(
    const arith_uint256& refTarget,
    const int64_t nTimeDiff,
    const int64_t nHeightDiff,
    const arith_uint256& bnPowLimit)
{
    assert(refTarget > 0);
    assert(refTarget <= bnPowLimit);
    assert(nHeightDiff >= 0);

    static_assert(ASERT_HALF_LIFE > 0);
    static_assert(ASERT_TARGET_SPACING > 0);
    static_assert(
        (int64_t(-1) >> 1) == int64_t(-1),
        "ASERT requires arithmetic right shifts"
    );

    // Fixed-point exponent with 16 fractional bits.
    const int64_t exponent =
        ((nTimeDiff -
          ASERT_TARGET_SPACING * (nHeightDiff + 1)) * 65536)
        / ASERT_HALF_LIFE;

    int64_t shifts = exponent >> 16;
    const uint16_t frac = static_cast<uint16_t>(exponent);

    assert(exponent == (shifts * 65536) + frac);

    // Bitcoin Cash Node integer approximation of 2^x.
    const uint32_t factor = 65536 + ((
        195766423245049ULL * frac
        + 971821376ULL * frac * frac
        + 5127ULL * frac * frac * frac
        + (1ULL << 47)
    ) >> 48);

    // Use a 512-bit intermediate to support the full
    // 256-bit RandomX target range without overflow.
    using boost::multiprecision::uint512_t;

    const auto widen = [](const arith_uint256& value) {
        uint512_t wide{0};

        for (int i = 3; i >= 0; --i) {
            wide <<= 64;
            wide |= (value >> (i * 64)).GetLow64();
        }

        return wide;
    };

    const uint512_t wideLimit = widen(bnPowLimit);

    uint512_t nextTarget = widen(refTarget) * factor;

    // Account for the fixed-point scaling factor.
    shifts -= 16;

    if (shifts <= 0) {
        if (shifts <= -512) {
            return arith_uint256{1};
        }

        nextTarget >>= static_cast<unsigned int>(-shifts);

    } else {
        // Prevent overflow and enforce the PoW limit
        // before performing the left shift.
        if (shifts >= 256 ||
            nextTarget >
                (wideLimit >> static_cast<unsigned int>(shifts))) {
            return bnPowLimit;
        }

        nextTarget <<= static_cast<unsigned int>(shifts);
    }

    // Consensus target bounds.
    if (nextTarget == 0) {
        return arith_uint256{1};
    }

    if (nextTarget >= wideLimit) {
        return bnPowLimit;
    }

    // Convert the bounded result back to arith_uint256.
    arith_uint256 result{0};

    for (int i = 0; i < 4; ++i) {
        const uint64_t word =
            static_cast<uint64_t>(
                nextTarget & uint512_t{UINT64_MAX}
            );

        result |= arith_uint256{word} << (i * 64);

        nextTarget >>= 64;
    }

    return result;
}

/**
 * Calculate the ASERT difficulty for the next block using
 * the fixed activation anchor on the current chain.
 */
static unsigned int Kvanta5ASERT(
    const CBlockIndex* pindexLast,
    const Consensus::Params& params)
{
    assert(pindexLast != nullptr);

    const int64_t nextHeight =
        static_cast<int64_t>(pindexLast->nHeight) + 1;

    const auto anchorHeight =
        GetASERTAnchorHeight(nextHeight, params);

    assert(anchorHeight.has_value());
    assert(*anchorHeight <= pindexLast->nHeight);

    const CBlockIndex* pindexAnchor =
        pindexLast->GetAncestor(*anchorHeight);

    assert(pindexAnchor != nullptr);

    const uint256& powLimit =
        GetPowLimitForHeight(nextHeight, params);

    const arith_uint256 bnPowLimit =
        UintToArith256(powLimit);

    const int64_t nAnchorTime =
        pindexAnchor->pprev != nullptr
            ? pindexAnchor->pprev->GetBlockTime()
            : pindexAnchor->GetBlockTime();

    const auto refTarget =
        DeriveTarget(pindexAnchor->nBits, powLimit);

    assert(refTarget.has_value());

    const int64_t nTimeDiff =
        pindexLast->GetBlockTime() - nAnchorTime;

    const int64_t nHeightDiff =
        static_cast<int64_t>(pindexLast->nHeight) -
        pindexAnchor->nHeight;

    return CalculateASERT(
        *refTarget,
        nTimeDiff,
        nHeightDiff,
        bnPowLimit
    ).GetCompact();
}

unsigned int CalculateNextWorkRequired(
    const CBlockIndex* pindexLast,
    int64_t nFirstBlockTime,
    const Consensus::Params& params)
{
    (void)nFirstBlockTime;

    assert(pindexLast != nullptr);

    return GetNextWorkRequired(
        pindexLast,
        nullptr,
        params
    );
}

unsigned int GetNextWorkRequired(
    const CBlockIndex* pindexLast,
    const CBlockHeader* pblock,
    const Consensus::Params& params)
{
    (void)pblock;

    // Genesis retains its historical PoW limit.
    if (pindexLast == nullptr) {
        return PowLimitBits(params);
    }

    const int64_t nextHeight =
        static_cast<int64_t>(pindexLast->nHeight) + 1;

    // First RandomX block: deterministic difficulty reset.
    if (IsRandomXEnabled(nextHeight, params) &&
        nextHeight == params.nRandomXActivationHeight) {

        assert(DeriveTarget(
            params.nRandomXInitialBits,
            params.randomxPowLimit
        ).has_value());

        return params.nRandomXInitialBits;
    }

    if (params.fPowNoRetargeting) {
        return pindexLast->nBits;
    }

    if (GetASERTAnchorHeight(nextHeight, params).has_value()) {
        return Kvanta5ASERT(pindexLast, params);
    }

    return Kvanta5DarkGravityWave(pindexLast, params);
}

std::optional<arith_uint256> DeriveTarget(
    unsigned int nBits,
    const uint256 pow_limit)
{
    bool fNegative = false;
    bool fOverflow = false;

    arith_uint256 bnTarget;
    bnTarget.SetCompact(nBits, &fNegative, &fOverflow);

    if (fNegative || bnTarget == 0 || fOverflow ||
        bnTarget > UintToArith256(pow_limit)) {
        return {};
    }

    return bnTarget;
}

bool CheckProofOfWork(
    uint256 hash,
    unsigned int nBits,
    const Consensus::Params& params)
{
    bool fNegative = false;
    bool fOverflow = false;

    arith_uint256 bnTarget;
    bnTarget.SetCompact(nBits, &fNegative, &fOverflow);

    if (fNegative || bnTarget == 0 || fOverflow ||
        bnTarget > UintToArith256(params.powLimit)) {
        return false;
    }

    if (UintToArith256(hash) > bnTarget) {
        return false;
    }

    return true;
}

bool CheckProofOfWorkImpl(
    uint256 hash,
    unsigned int nBits,
    const Consensus::Params& params)
{
    return CheckProofOfWork(hash, nBits, params);
}

bool PermittedDifficultyTransition(
    const Consensus::Params& params,
    int64_t height,
    uint32_t old_nbits,
    uint32_t new_nbits)
{
    const bool randomxFork =
        IsRandomXEnabled(height, params) &&
        height == params.nRandomXActivationHeight;

    if (params.fPowNoRetargeting && !randomxFork) {
        return true;
    }

    const auto old_target = DeriveTarget(
        old_nbits,
        GetPowLimitForHeight(height - 1, params)
    );

    const auto new_target = DeriveTarget(
        new_nbits,
        GetPowLimitForHeight(height, params)
    );

    if (!old_target.has_value() ||
        !new_target.has_value()) {
        return false;
    }

    // Require the exact configured target at activation.
    if (randomxFork) {
        return new_nbits == params.nRandomXInitialBits;
    }

    // Exact ASERT validation requires the full anchor.
    if (GetASERTAnchorHeight(height, params).has_value()) {
        return true;
    }

    // Historical DGW transition rules remain unchanged.
    if (height <= nPastBlocks) {
        return new_nbits == PowLimitBits(params);
    }

    if (*new_target > *old_target * 4) {
        return false;
    }

    if (*new_target < *old_target / 4) {
        return false;
    }

    return true;
}

int GetRandomXSeedHeight(int height)
{
    if (height < RANDOMX_SEED_LAG) {
        return 0;
    }

    return (
        (height - RANDOMX_SEED_LAG) /
        RANDOMX_SEED_EPOCH
    ) * RANDOMX_SEED_EPOCH;
}

uint256 GetRandomXSeed(
    const CBlockIndex* pindexPrev)
{
    assert(pindexPrev != nullptr);

    const int nextHeight = pindexPrev->nHeight + 1;

    const int seedHeight =
        GetRandomXSeedHeight(nextHeight);

    const CBlockIndex* seedIndex =
        pindexPrev->GetAncestor(seedHeight);

    assert(seedIndex != nullptr);

    return seedIndex->GetBlockHash();
}

void RandomXSeedHistory::Reset(
    const CBlockIndex* chain_start
)
{
    m_previous = SeedBlock{};
    m_latest = SeedBlock{};

    if (chain_start == nullptr) {
        return;
    }

    const int latestHeight =
        chain_start->nHeight -
        (chain_start->nHeight % RANDOMX_SEED_EPOCH);

    const CBlockIndex* latest =
        chain_start->GetAncestor(latestHeight);

    if (latest != nullptr) {
        m_latest.height = latest->nHeight;
        m_latest.hash = latest->GetBlockHash();
    }

    const int previousHeight =
        latestHeight - RANDOMX_SEED_EPOCH;

    if (previousHeight >= 0) {
        const CBlockIndex* previous =
            chain_start->GetAncestor(previousHeight);

        if (previous != nullptr) {
            m_previous.height = previous->nHeight;
            m_previous.hash = previous->GetBlockHash();
        }
    }
}

void RandomXSeedHistory::Append(
    int height,
    const uint256& block_hash
)
{
    if (
        height < 0 ||
        height % RANDOMX_SEED_EPOCH != 0
    ) {
        return;
    }

    assert(height > m_latest.height);

    m_previous = m_latest;

    m_latest.height = height;
    m_latest.hash = block_hash;
}

std::optional<uint256> RandomXSeedHistory::GetSeed(
    int height
) const
{
    if (height < 0) {
        return std::nullopt;
    }

    const int seedHeight =
        GetRandomXSeedHeight(height);

    if (m_latest.height == seedHeight) {
        return m_latest.hash;
    }

    if (m_previous.height == seedHeight) {
        return m_previous.hash;
    }

    return std::nullopt;
}

bool CheckProofOfWorkAtHeight(
    const CBlockHeader& header,
    int64_t height,
    const uint256& seed,
    const Consensus::Params& params)
{
    const auto target = DeriveTarget(
        header.nBits,
        GetPowLimitForHeight(height, params)
    );

    // Reject invalid targets before performing expensive hashing.
    if (!target.has_value()) {
        return false;
    }

    const uint256 powHash =
        IsRandomXEnabled(height, params)
            ? GetRandomXPoWHash(header, seed)
            : header.GetHash();

    return UintToArith256(powHash) <= *target;
}

bool CheckBlockProofOfWork(
    const CBlockHeader& header,
    const CBlockIndex* pindexPrev,
    const Consensus::Params& params)
{
    // Only the configured genesis block may lack a predecessor.
    if (pindexPrev == nullptr) {
        if (!header.hashPrevBlock.IsNull() ||
            header.GetHash() != params.hashGenesisBlock) {
            return false;
        }

        return CheckProofOfWorkAtHeight(
            header,
            0,
            uint256{},
            params
        );
    }

    // Ensure the supplied chain context belongs to this header.
    if (header.hashPrevBlock != pindexPrev->GetBlockHash()) {
        return false;
    }

    const int64_t height =
        static_cast<int64_t>(pindexPrev->nHeight) + 1;

    const uint256 seed =
        IsRandomXEnabled(height, params)
            ? GetRandomXSeed(pindexPrev)
            : uint256{};

    return CheckProofOfWorkAtHeight(
        header,
        height,
        seed,
        params
    );
}
