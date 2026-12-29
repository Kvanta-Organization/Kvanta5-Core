// Copyright (c) 2009-2026 The Bitcoin Core developers
// Copyright (c) 2014-2026 The Dash Core / Darkcoin developers
// Copyright (c) 2026 The Kvanta5 Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.
//
// Difficulty retargeting in this file is based on Dark Gravity Wave v3,
// originally authored by Evan Duffield for Dash/Darkcoin, and adapted for
// Kvanta5 using modern Bitcoin Core arithmetic, consensus parameters,
// MedianTimePast-based timing, a 24-block lookback, and a ±4x adjustment bound.

#ifndef KVANTA5_POW_H
#define KVANTA5_POW_H

#include <consensus/params.h>

#include <stdint.h>
#include <optional>
#include <uint256.h>

class CBlockHeader;
class CBlockIndex;
class uint256;
class arith_uint256;

/**
 * Convert nBits value to target.
 *
 * @param[in] nBits     compact representation of the target
 * @param[in] pow_limit PoW limit (consensus parameter)
 *
 * @return              the proof-of-work target or nullopt if the nBits value
 *                      is invalid (due to overflow or exceeding pow_limit)
 */
std::optional<arith_uint256> DeriveTarget(unsigned int nBits, const uint256 pow_limit);

unsigned int GetNextWorkRequired(const CBlockIndex* pindexLast, const CBlockHeader *pblock, const Consensus::Params&);
unsigned int CalculateNextWorkRequired(const CBlockIndex* pindexLast, int64_t nFirstBlockTime, const Consensus::Params&);

/** Check a historical SHA256d hash against the legacy target limit. For headers with ancestry use CheckBlockProofOfWork. */
bool CheckProofOfWork(uint256 hash, unsigned int nBits, const Consensus::Params&);
bool CheckProofOfWorkImpl(uint256 hash, unsigned int nBits, const Consensus::Params&);

/**
 * Return false if the proof-of-work requirement specified by new_nbits at a
 * given height is not possible, given the proof-of-work on the prior block as
 * specified by old_nbits.
 *
 * This function only checks that the new value is within a factor of 4 of the
 * old value for blocks at the difficulty adjustment interval, and otherwise
 * requires the values to be the same.
 *
 * Always returns true on networks where min difficulty blocks are allowed,
 * such as regtest/testnet.
 */
bool PermittedDifficultyTransition(const Consensus::Params& params, int64_t height, uint32_t old_nbits, uint32_t new_nbits);

arith_uint256 CalculateASERT(
    const arith_uint256& refTarget,
    int64_t nTimeDiff,
    int64_t nHeightDiff,
    const arith_uint256& bnPowLimit
);

bool IsRandomXEnabled(
    int64_t height,
    const Consensus::Params& params
);

const uint256& GetPowLimitForHeight(
    int64_t height,
    const Consensus::Params& params
);

std::optional<int> GetASERTAnchorHeight(
    int64_t height,
    const Consensus::Params& params
);

inline constexpr int RANDOMX_SEED_EPOCH{2048};
inline constexpr int RANDOMX_SEED_LAG{64};

int GetRandomXSeedHeight(int height);

uint256 GetRandomXSeed(
    const CBlockIndex* pindexPrev
);

/**
 * Bounded RandomX seed history for header chains that have
 * not yet been inserted into the global block index.
 */
class RandomXSeedHistory
{
private:
    struct SeedBlock
    {
        int height{-1};
        uint256 hash{};
    };

    SeedBlock m_previous;
    SeedBlock m_latest;

public:
    void Reset(const CBlockIndex* chain_start);

    void Append(
        int height,
        const uint256& block_hash
    );

    std::optional<uint256> GetSeed(int height) const;
};

bool CheckProofOfWorkAtHeight(
    const CBlockHeader& header,
    int64_t height,
    const uint256& seed,
    const Consensus::Params& params
);

bool CheckBlockProofOfWork(
    const CBlockHeader& header,
    const CBlockIndex* pindexPrev,
    const Consensus::Params& params
);

#endif // KVANTA5_POW_H
