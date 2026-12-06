#include "srsran/phy/fec/crc.h"
#include "srsran/phy/fec/polar/polar_chanalloc.h"
#include "srsran/phy/fec/polar/polar_code.h"
#include "srsran/phy/fec/polar/polar_encoder.h"
#include "srsran/phy/fec/polar/polar_rm.h"
#include "srsran/phy/utils/debug.h"
#include <inttypes.h>
#include <stdarg.h>

bool is_handler_registered(void) { return false; }
void srsran_phy_log_print(phy_logger_level_t level, const char* format, ...)
{
    if (level != LOG_LEVEL_ERROR_S) return;
    va_list args;
    va_start(args, format);
    vfprintf(stderr, format, args);
    va_end(args);
    fputc('\n', stderr);
}

int main(void)
{
    enum { A = 64, K = 75, N = 128, E = 144 };
    srsran_polar_code_t code = {0};
    srsran_polar_encoder_t encoder = {0};
    srsran_polar_rm_t matcher = {0};
    srsran_crc_t crc = {0};
    if (srsran_polar_code_init(&code) || srsran_polar_code_get(&code, K, E, 10) ||
        code.N != N || code.nPC != 0 ||
        srsran_polar_encoder_init(&encoder, SRSRAN_POLAR_ENCODER_PIPELINED, code.n) ||
        srsran_polar_rm_tx_init(&matcher) || srsran_crc_init(&crc, 0xE21, K - A)) return 1;
    uint64_t payload;
    while (scanf("%" SCNx64, &payload) == 1) {
        uint8_t c[K], u[N], x[N], f[E];
        for (int i = 0; i < A; ++i) c[i] = (payload >> i) & 1;
        srsran_crc_attach(&crc, c, A);
        srsran_polar_chanalloc_tx(c, u, N, K, code.nPC, code.K_set, code.PC_set);
        if (srsran_polar_encoder_encode(&encoder, u, x, code.n) ||
            srsran_polar_rm_tx(&matcher, x, f, code.n, E, K, 1)) return 1;
        for (int i = 0; i < N; ++i) putchar('0' + x[i]);
        putchar(' ');
        for (int i = 0; i < E; ++i) putchar('0' + f[i]);
        putchar('\n');
    }
    srsran_polar_rm_tx_free(&matcher);
    srsran_polar_encoder_free(&encoder);
    srsran_polar_code_free(&code);
    return 0;
}
