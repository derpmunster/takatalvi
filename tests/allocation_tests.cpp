#include "AllocationCounter.h"
#include "Play.h"
#include "Test.h"

using namespace tkt;

TEST ("allocation", "the counter notices an allocation")
{
    int seen = 0;
    {
        const AllocationCounter counter;
        auto* p = new std::vector<int> (100);
        seen = counter.count();
        delete p;
        CHECK (counter.count() > seen);
    }
    CHECK (seen >= 2);
}

TEST ("allocation", "the engine never allocates on the audio thread")
{
    for (const auto mode : { Engine::Mode::Instrument, Engine::Mode::Effect })
    {
        const auto e = createEngine (mode);
        e->prepare (48000, 256);
        std::vector<float> l (1000), r (1000);
        Rng rng (5);
        int total = 0;
        {
            const AllocationCounter counter;
            for (int block = 0; block < 5000; ++block)
            {
                const int n = static_cast<int> (rng.uniform() * 1000); // also 0, and more than prepared
                playRandomly (*e, rng, n);
                e->process (l.data(), r.data(), n, {});
                if (block % 1000 == 999) e->reset (static_cast<std::uint64_t> (block));
            }
            total = counter.count();
        }
        CHECK_NEAR ("allocations in 5000 blocks", total, 0, 0);
        CHECK (e->droppedEvents() == 0);
    }
}
