#ifndef DDR_POST528_HANDOFF_H
#define DDR_POST528_HANDOFF_H
#include <stdint.h>
#include <stddef.h>
#define POST528_PARAM_SIZE 320U
#define POST528_ATAG_SIZE 780U
/* Serialization only. Caller provides actual recovered payloads; no DDR I/O. */
uint32_t post528_tag_hash(const uint8_t *data, size_t n);
int post528_param_pack(uint8_t *out, size_t cap, const uint8_t table[304], uint32_t type,
                       const uint8_t reserved[8]);
/* Payloads exclude headers and hash: 36,180,132,52,292 bytes respectively. */
int post528_atag_pack(uint8_t *out, size_t cap, const uint8_t *const payload[5]);
#endif
