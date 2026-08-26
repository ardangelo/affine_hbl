#include "division.hpp"

#ifdef DIVISION_BENCHMARK
#include "system/System.hpp"

extern Sys sys;

extern "C" {
EWRAM_DATA DivisionBenchmarkResult divisionBenchmarkResults[32]{};
EWRAM_DATA uint16_t divisionBenchmarkResultCount = 0;
EWRAM_DATA uint16_t divisionBenchmarkCompleted = 0;
}

namespace {
uint32_t timerCycles() {
    uint16_t highBefore;
    uint16_t low;
    uint16_t highAfter;
    do {
        highBefore = sys.timer1Data.read();
        low = sys.timer0Data.read();
        highAfter = sys.timer1Data.read();
    } while (highBefore != highAfter);
    return uint32_t(highBefore) << 16 | low;
}

void publish(uint32_t caseId, uint32_t iterations,
             uint32_t totalCycles, uint32_t emptyCycles,
             uint32_t checksum) {
    auto& result = divisionBenchmarkResults[divisionBenchmarkResultCount++];
    result = {caseId, iterations, totalCycles, emptyCycles, checksum};
}
uint64_t magnitude64(int64_t value) {
    return value < 0 ? uint64_t(-(value + 1)) + 1u : uint64_t(value);
}
unsigned bitLength64(uint64_t value) {
    unsigned bits = 0;
    if (value >> 32) { value >>= 32; bits += 32; }
    if (value >> 16) { value >>= 16; bits += 16; }
    if (value >> 8) { value >>= 8; bits += 8; }
    if (value >> 4) { value >>= 4; bits += 4; }
    if (value >> 2) { value >>= 2; bits += 2; }
    if (value >> 1) ++bits;
    return bits + unsigned(value != 0);
}
__attribute__((noinline))
int32_t portableNormalizedRatio(
        int64_t numerator, int64_t denominator) {
    if (denominator == 0)
        return numerator == 0 ? 0 : numerator < 0 ? INT32_MIN : INT32_MAX;
    const uint64_t n = magnitude64(numerator);
    const uint64_t d = magnitude64(denominator);
    const unsigned bits = bitLength64(n > d ? n : d);
    if (bits > 30) {
        const unsigned shift = bits - 30;
        const uint64_t shiftedN = n >> shift;
        const uint64_t shiftedD = d >> shift;
        numerator = numerator < 0 ? -int64_t(shiftedN) : int64_t(shiftedN);
        denominator = denominator < 0 ? -int64_t(shiftedD) : int64_t(shiftedD);
    }
    return fixedRatioQ16(int32_t(numerator), int32_t(denominator));
}
}

void runDivisionBenchmark() {
    sys.timer0Control.writeRaw(0);
    sys.timer1Control.writeRaw(0);
    sys.timer0Data.writeRaw(0);
    sys.timer1Data.writeRaw(0);
    sys.timer1Control.writeRaw(0x84);
    sys.timer0Control.writeRaw(0x80);
    constexpr uint32_t Iterations = 2048;
    constexpr int32_t numerators[] = {
        1, 65535, 65536, 123456789, INT32_MAX,
        -1, -65536, INT32_MIN
    };
    constexpr int32_t denominators[] = {
        3, 65536, 65537, 7654321, 1073741824,
        7, -65537, INT32_MAX
    };
    divisionBenchmarkResultCount = 0;
    divisionBenchmarkCompleted = 0;
    for (uint32_t caseId = 0; caseId < 8; ++caseId) {
        volatile uint32_t checksum = caseId;
        const uint32_t start = timerCycles();
        for (uint32_t iteration = 0; iteration < Iterations; ++iteration) {
            checksum ^= uint32_t(fixedRatioQ16(
                numerators[caseId] + int32_t(iteration & 7u),
                denominators[caseId]));
            asm volatile("" : "+r"(checksum) : "r"(iteration));
        }
        const uint32_t total = timerCycles() - start;
        const uint32_t emptyStart = timerCycles();
        for (uint32_t iteration = 0; iteration < Iterations; ++iteration) {
            uint32_t result = uint32_t(
                numerators[caseId] + int32_t(iteration & 7u));
            asm volatile("" : "+r"(result) : "r"(denominators[caseId]));
            checksum ^= result;
            asm volatile("" : "+r"(checksum) : "r"(iteration));
        }
        const uint32_t empty = timerCycles() - emptyStart;
        publish(caseId, Iterations, total, empty, checksum);
    }
    constexpr int64_t wideNumerators[] = {
        (int64_t(1) << 45) + 12345,
        (int64_t(1) << 61) - 17,
        -((int64_t(1) << 47) + 76543),
        -((int64_t(1) << 62) - 33)
    };
    constexpr int64_t wideDenominators[] = {
        (int64_t(1) << 42) + 77,
        (int64_t(1) << 58) + 99,
        (int64_t(1) << 44) - 51,
        -((int64_t(1) << 59) + 121)
    };
    for (uint32_t implementation = 0; implementation < 2; ++implementation) {
        for (uint32_t caseIndex = 0; caseIndex < 4; ++caseIndex) {
            volatile uint32_t checksum = caseIndex;
            const uint32_t start = timerCycles();
            for (uint32_t iteration = 0; iteration < Iterations; ++iteration) {
                const int64_t numerator =
                    wideNumerators[caseIndex] + int64_t(iteration & 7u);
                const int32_t result = implementation == 0
                    ? normalizedRatioQ16(numerator, wideDenominators[caseIndex])
                    : portableNormalizedRatio(numerator, wideDenominators[caseIndex]);
                checksum ^= uint32_t(result);
                asm volatile("" : "+r"(checksum) : "r"(iteration));
            }
            const uint32_t total = timerCycles() - start;
            const uint32_t emptyStart = timerCycles();
            for (uint32_t iteration = 0; iteration < Iterations; ++iteration) {
                uint32_t result = uint32_t(
                    wideNumerators[caseIndex] + int64_t(iteration & 7u));
                asm volatile("" : "+r"(result) : "r"(wideDenominators[caseIndex]));
                checksum ^= result;
                asm volatile("" : "+r"(checksum) : "r"(iteration));
            }
            const uint32_t empty = timerCycles() - emptyStart;
            publish((implementation == 0 ? 0x80u : 0x90u) + caseIndex,
                    Iterations, total, empty, checksum);
        }
    }
    for (uint32_t span = 1; span <= 16; ++span) {
        volatile uint32_t checksum = span;
        const uint32_t start = timerCycles();
        for (uint32_t iteration = 0; iteration < Iterations; ++iteration) {
            checksum ^= divideSpan16(
                0xfedcba98u - iteration * 7919u,
                uint16_t(span));
            asm volatile("" : "+r"(checksum) : "r"(iteration));
        }
        const uint32_t total = timerCycles() - start;
        const uint32_t emptyStart = timerCycles();
        for (uint32_t iteration = 0; iteration < Iterations; ++iteration) {
            uint32_t result =
                0xfedcba98u - iteration * 7919u;
            asm volatile("" : "+r"(result) : "r"(span));
            checksum ^= result;
            asm volatile("" : "+r"(checksum) : "r"(iteration));
        }
        const uint32_t empty = timerCycles() - emptyStart;
        publish(0x100u + span, Iterations, total, empty, checksum);
    }
    divisionBenchmarkCompleted = 1;
}
#else
void runDivisionBenchmark() {}
#endif
