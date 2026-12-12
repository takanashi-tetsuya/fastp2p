#include "clock_sync.h"
#include <string.h>

void fp_clock_filter_reset(fp_clock_filter *f) {
    memset(f, 0, sizeof(*f));
}

static uint64_t distance(int64_t a, int64_t b) {
    return a >= b ? (uint64_t)a - (uint64_t)b : (uint64_t)b - (uint64_t)a;
}

int64_t fp_clock_filter_add(fp_clock_filter *f, int64_t offset, uint64_t rtt, uint64_t now) {
    if (f->count && distance(offset, f->best) > FP_CLOCK_STEP_NS + f->best_rtt + rtt)
        fp_clock_filter_reset(f);
    f->offset[f->next] = offset;
    f->rtt[f->next] = rtt;
    f->at[f->next] = now;
    f->next = (f->next + 1u) % FP_CLOCK_SAMPLES;
    if (f->count < FP_CLOCK_SAMPLES)
        ++f->count;
    int chosen = -1;
    for (unsigned i = 0; i < f->count; ++i) {
        if (now >= f->at[i] && now - f->at[i] > FP_CLOCK_SAMPLE_TTL_NS)
            continue;
        if (chosen < 0 || f->rtt[i] < f->rtt[chosen])
            chosen = (int)i;
    }
    /* The sample just added is never older than the TTL, so one is always chosen. */
    f->best = f->offset[chosen];
    f->best_rtt = f->rtt[chosen];
    return f->best;
}
