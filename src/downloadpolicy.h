#pragma once
namespace dt {
// With protection enabled, only a completed verdict is actionable.
// States 3/4 still require the existing confirmation before opening.
inline bool hasOpenableScanVerdict(bool protection, int state)
{
    return !protection || (state >= 2 && state <= 4);
}
}
