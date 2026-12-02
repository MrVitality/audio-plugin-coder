#include "LoopInfo.h"

namespace mania
{
int keyShiftFor (const LoopInfo& loop, LoopType laneType, KeySettings ks)
{
    if (! ks.enabled || ! loop.key.isValid())
        return 0;

    if (laneType == LoopType::Bass || laneType == LoopType::Lead)
    {
        const int d = keyDistance (loop.key, ks.root, ks.minor);
        return std::abs (d) <= 1 ? d : 0;
    }

    if (laneType == LoopType::Perc && loop.isTunedPerc())
    {
        // Lean the loop's root onto the target root or its fifth, whichever is closer (mode ignored).
        const KeyInfo asTargetMode { loop.key.pitchClass, ks.minor };
        const int toRoot  = keyDistance (asTargetMode, ks.root, ks.minor);
        const int toFifth = keyDistance (asTargetMode, (ks.root + 7) % 12, ks.minor);
        const int d = std::abs (toRoot) <= std::abs (toFifth) ? toRoot : toFifth;
        return std::abs (d) <= 2 ? d : 0;
    }

    return 0;   // KICK, HATS, CLAP, TOPS, VOCAL, untuned PERC: never retuned
}

std::vector<int> spinCandidates (const std::vector<LoopInfo>& pool, LoopType laneType, KeySettings ks)
{
    std::vector<int> all, inKey;
    for (int i = 0; i < (int) pool.size(); ++i)
    {
        const auto& l = pool[(size_t) i];
        if (l.type != laneType)
            continue;
        all.push_back (i);
        if (l.key.isValid() && std::abs (keyDistance (l.key, ks.root, ks.minor)) <= 1)
            inKey.push_back (i);
    }

    if (ks.enabled && (laneType == LoopType::Bass || laneType == LoopType::Lead) && ! inKey.empty())
        return inKey;
    return all;
}
}
