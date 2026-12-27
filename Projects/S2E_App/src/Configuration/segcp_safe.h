/*
 * segcp_safe.h
 *
 * Bounded SEGCP helpers shared by S2E_App and S2E_Boot (v1.5.0).
 * Both projects compile this file from S2E_App/src/Configuration.
 *
 * Every function here takes the real input length and the destination size.
 * None of them depends on the per-project command enum.
 */

#ifndef __SEGCP_SAFE_H__
#define __SEGCP_SAFE_H__

#include <stdint.h>
#include <stddef.h>

/* segcp_parse() results */
#define SEGCP_PARSE_OK          0
#define SEGCP_PARSE_UNKNOWN     1   /* not a command in the table, or too short */
#define SEGCP_PARSE_BADFORMAT   2   /* MA / PW framing is wrong */
#define SEGCP_PARSE_TOOLONG     3   /* parameter does not fit in param[] */

#define SEGCP_CMD_LEN           2

/* Room that one reply item may need: "XX" + longest value (64) + "\r\n" + NUL */
#define SEGCP_REP_ITEM_MAX      72

/* Privilege bits are defined in segcp.h (SET 0x80, WRITE 0x08).
 * Management and set commands need WRITE, which only a request
 * addressed to this device's MAC (or the local UART) gets. */
#define SEGCP_CAN_WRITE()       ((gSEGCPPRIVILEGE & SEGCP_PRIVILEGE_WRITE) != 0)

/*
 * Parse one command token.
 *   msg, msg_len   : token bytes; msg_len is the number of valid bytes
 *   cmdtab         : NULL-terminated table of 2-char command strings
 *   cmdnum         : out, index in cmdtab (valid when result != UNKNOWN)
 *   param          : out, NUL-terminated parameter (6 raw bytes for MA)
 *   param_size     : size of param[]
 */
uint8_t segcp_parse(const uint8_t *msg, size_t msg_len, uint8_t * const *cmdtab,
                    uint8_t *cmdnum, uint8_t *param, size_t param_size);

/*
 * Receive one SEGCP request into buf[buf_size].
 * Returns the request length (1 .. buf_size-1, buf[len] == 0),
 * or 0 when there is nothing to process (no data, error, or oversized request
 * that was drained and dropped).
 */
uint16_t segcp_recv_udp_raw(uint8_t sn, uint8_t *buf, uint16_t buf_size, uint8_t *ip, uint16_t *port);
uint16_t segcp_recv_udp(uint8_t sn, uint8_t *buf, uint16_t buf_size, uint8_t *ip, uint16_t *port);
uint16_t segcp_recv_tcp(uint8_t sn, uint8_t *buf, uint16_t buf_size);

#endif /* __SEGCP_SAFE_H__ */
