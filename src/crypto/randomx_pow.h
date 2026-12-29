#ifndef KVANTA5_CRYPTO_RANDOMX_POW_H
#define KVANTA5_CRYPTO_RANDOMX_POW_H

#include <uint256.h>

class CBlockHeader;

uint256 GetRandomXPoWHash(
    const CBlockHeader& header,
    const uint256& seed
);

#endif // KVANTA5_CRYPTO_RANDOMX_POW_H
