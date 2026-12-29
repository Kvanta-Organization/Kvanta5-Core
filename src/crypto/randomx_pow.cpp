#include <crypto/randomx_pow.h>

#include <primitives/block.h>
#include <streams.h>

#include <randomx.h>

#include <memory>
#include <mutex>
#include <stdexcept>

namespace {

class RandomXLightContext
{
private:
    std::mutex m_mutex;

    std::unique_ptr<
        randomx_cache,
        decltype(&randomx_release_cache)
    > m_cache{nullptr, randomx_release_cache};

    std::unique_ptr<
        randomx_vm,
        decltype(&randomx_destroy_vm)
    > m_vm{nullptr, randomx_destroy_vm};

    uint256 m_seed{};

    void Initialize(const uint256& seed)
    {
        if (m_vm && m_seed == seed) {
            return;
        }

        // Destroy the old VM before reinitializing its cache.
        m_vm.reset();

        const randomx_flags recommended =
            randomx_get_flags();

        if (!m_cache) {
            const randomx_flags cacheFlags =
                recommended & RANDOMX_FLAG_ARGON2;

            m_cache.reset(
                randomx_alloc_cache(cacheFlags)
            );

            // Portable fallback.
            if (!m_cache) {
                m_cache.reset(
                    randomx_alloc_cache(RANDOMX_FLAG_DEFAULT)
                );
            }

            if (!m_cache) {
                throw std::runtime_error(
                    "RandomX cache allocation failed"
                );
            }
        }

        // Use the raw serialized 32-byte seed.
        randomx_init_cache(
            m_cache.get(),
            seed.data(),
            seed.size()
        );

        randomx_flags vmFlags =
            RANDOMX_FLAG_V2 |
            (recommended &
                (RANDOMX_FLAG_HARD_AES | RANDOMX_FLAG_JIT));

        // Use secure JIT memory permissions where available.
        if (vmFlags & RANDOMX_FLAG_JIT) {
            vmFlags |= RANDOMX_FLAG_SECURE;
        }

        m_vm.reset(
            randomx_create_vm(
                vmFlags,
                m_cache.get(),
                nullptr
            )
        );

        // Portable interpreter fallback.
        // RandomX v2 remains mandatory.
        if (!m_vm) {
            m_vm.reset(
                randomx_create_vm(
                    RANDOMX_FLAG_V2,
                    m_cache.get(),
                    nullptr
                )
            );
        }

        if (!m_vm) {
            throw std::runtime_error(
                "RandomX v2 VM initialization failed"
            );
        }

        m_seed = seed;
    }

public:
    uint256 Hash(
        const CBlockHeader& header,
        const uint256& seed)
    {
        std::lock_guard<std::mutex> lock(m_mutex);

        Initialize(seed);

        DataStream serialized;
        serialized << header;

        if (serialized.size() != 80) {
            throw std::logic_error(
                "Invalid RandomX block header size"
            );
        }

        uint256 result;

        randomx_calculate_hash(
            m_vm.get(),
            serialized.data(),
            serialized.size(),
            result.data()
        );

        return result;
    }
};

} // namespace

uint256 GetRandomXPoWHash(
    const CBlockHeader& header,
    const uint256& seed)
{
    static RandomXLightContext context;

    return context.Hash(header, seed);
}
