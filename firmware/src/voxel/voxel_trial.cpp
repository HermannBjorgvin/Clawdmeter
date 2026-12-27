#include "voxel_trial.h"

bool VoxelTrial::start(const Keep& k, bool on, bool marked) {
    keep = k;
    trying = true;
    there = marked;
    if (!marked) return on;
    // The setting first: if the power goes between the two, the mark is still there.
    if (!on || keep.setting(false)) rests();
    return false;
}

bool VoxelTrial::begins(void) {
    if (trying && !there) there = keep.mark(true);
    return !trying || there;
}

void VoxelTrial::picture(uint32_t ms) {
    if (!trying) return;
    lasted += ms < 1000 ? ms : 1000;       // a gap is no pictures
    if (lasted < TRIAL_MS) return;
    rests();
    trying = there;                        // it wouldn't go: try again
}

bool VoxelTrial::rests(void) {
    if (!there) return false;
    there = !keep.mark(false);
    return true;
}
