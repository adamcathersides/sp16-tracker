#include <mbedtls/ctr_drbg.h>
#include <mbedtls/ecp.h>
#include <mbedtls/entropy.h>
#include <mbedtls/pk.h>
#include <stdio.h>
#include <time.h>
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }
int main(void)
{
    mbedtls_entropy_context e; mbedtls_ctr_drbg_context d; mbedtls_pk_context pk;
    mbedtls_entropy_init(&e); mbedtls_ctr_drbg_init(&d); mbedtls_pk_init(&pk);
    double t0 = now();
    unsigned char buf[32];
    int r = mbedtls_entropy_func(&e, buf, sizeof buf);
    double t1 = now();
    printf("entropy_func: %d in %.3f s\n", r, t1 - t0);
    r = mbedtls_ctr_drbg_seed(&d, mbedtls_entropy_func, &e, (const unsigned char*)"x", 1);
    double t2 = now();
    printf("ctr_drbg_seed: %d in %.3f s\n", r, t2 - t1);
    mbedtls_pk_setup(&pk, mbedtls_pk_info_from_type(MBEDTLS_PK_ECKEY));
    r = mbedtls_ecp_gen_key(MBEDTLS_ECP_DP_SECP256R1, mbedtls_pk_ec(pk), mbedtls_ctr_drbg_random, &d);
    double t3 = now();
    printf("ecp_gen_key P-256: %d in %.3f s\n", r, t3 - t2);
    return 0;
}
