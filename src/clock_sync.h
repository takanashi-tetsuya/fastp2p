#ifndef FASTP2P_CLOCK_SYNC_H
#define FASTP2P_CLOCK_SYNC_H
#include <stdint.h>

/* Gateway clock offset estimate. Each heartbeat gives one sample: offset = local midpoint of
 * the round trip minus the gateway time, with an error of up to half the round trip. The
 * filter keeps the most recent samples and reports the offset of the one with the shortest
 * round trip (NTP's minimum-delay rule), which is the least skewed by an asymmetric path. */
#define FP_CLOCK_SAMPLES 8
#define FP_CLOCK_SAMPLE_TTL_NS (600ull * 1000000000ull)
/* A sample this far from the current estimate means the local clock was stepped. */
#define FP_CLOCK_STEP_NS (1000ull * 1000000ull)

typedef struct {
    int64_t offset[FP_CLOCK_SAMPLES];
    uint64_t rtt[FP_CLOCK_SAMPLES];
    uint64_t at[FP_CLOCK_SAMPLES];
    unsigned count, next;
    int64_t best;
    uint64_t best_rtt;
} fp_clock_filter;

void fp_clock_filter_reset(fp_clock_filter *f);
/* Adds a sample taken at monotonic time now; returns the offset to use. */
int64_t fp_clock_filter_add(fp_clock_filter *f, int64_t offset, uint64_t rtt, uint64_t now);

#endif
