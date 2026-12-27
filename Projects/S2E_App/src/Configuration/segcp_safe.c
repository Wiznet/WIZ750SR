/*
 * segcp_safe.c
 *
 * Bounded SEGCP helpers shared by S2E_App and S2E_Boot (v1.5.0).
 * See segcp_safe.h.
 */

#include <string.h>
#include "W7500x_wztoe.h"   /* getSn_RX_RSR() is a register macro */
#include "socket.h"
#include "segcp_safe.h"

uint8_t segcp_parse(const uint8_t *msg, size_t msg_len, uint8_t * const *cmdtab,
                    uint8_t *cmdnum, uint8_t *param, size_t param_size)
{
    uint8_t * const *pcmd;
    const uint8_t *end;
    size_t i;
    size_t n;

    if(param == NULL || param_size == 0 || cmdnum == NULL) return SEGCP_PARSE_UNKNOWN;
    param[0] = 0;
    if(msg == NULL || cmdtab == NULL || msg_len < SEGCP_CMD_LEN) return SEGCP_PARSE_UNKNOWN;

    for(pcmd = cmdtab; *pcmd != 0; pcmd++)
    {
        if(memcmp(msg, *pcmd, SEGCP_CMD_LEN) == 0) break;
    }
    if(*pcmd == 0) return SEGCP_PARSE_UNKNOWN;
    *cmdnum = (uint8_t)(pcmd - cmdtab);

    if(memcmp(msg, "MA", SEGCP_CMD_LEN) == 0)
    {
        /* "MA" + 6 raw MAC bytes + "\r\n" */
        if(msg_len < 10 || param_size < 6) return SEGCP_PARSE_BADFORMAT;
        if(msg[8] != '\r' || msg[9] != '\n') return SEGCP_PARSE_BADFORMAT;
        memcpy(param, &msg[2], 6);
    }
    else if(memcmp(msg, "PW", SEGCP_CMD_LEN) == 0)
    {
        /* "PW" + password + "\r\n" */
        for(i = 0; (2 + i) < msg_len && msg[2 + i] != '\r'; i++)
        {
            if(i + 1 >= param_size) return SEGCP_PARSE_TOOLONG;  /* keep room for NUL */
            if(msg[2 + i] == 0) return SEGCP_PARSE_BADFORMAT;    /* NUL would break strlen() offsets */
            param[i] = msg[2 + i];
        }
        if((2 + i + 1) >= msg_len || msg[2 + i] != '\r' || msg[2 + i + 1] != '\n')
        {
            param[0] = 0;
            return SEGCP_PARSE_BADFORMAT;
        }
        param[i] = 0;
    }
    else
    {
        /* Other commands: the caller hands over one strtok() token */
        end = (const uint8_t *)memchr(&msg[2], 0, msg_len - 2);
        n = (end != NULL) ? (size_t)(end - &msg[2]) : (msg_len - 2);
        if(n >= param_size) return SEGCP_PARSE_TOOLONG;
        memcpy(param, &msg[2], n);
        param[n] = 0;
    }

    return SEGCP_PARSE_OK;
}


uint16_t segcp_recv_udp_raw(uint8_t sn, uint8_t *buf, uint16_t buf_size, uint8_t *ip, uint16_t *port)
{
    int32_t  r;
    uint16_t remain = 0;
    uint8_t  dump[32];
    uint8_t  oversize = 0;

    if(buf == NULL || buf_size == 0) return 0;

    r = recvfrom(sn, buf, buf_size, ip, port);
    if(r <= 0 || r > buf_size) return 0;

    /* Datagram bigger than the buffer: read the rest and drop the whole datagram.
     * Without this, recvfrom() returns the rest as if it were a new request. */
    if(getsockopt(sn, SO_REMAINSIZE, &remain) != SOCK_OK) return 0;
    while(remain > 0)
    {
        oversize = 1;
        if(recvfrom(sn, dump, sizeof(dump), ip, port) <= 0) return 0;
        if(getsockopt(sn, SO_REMAINSIZE, &remain) != SOCK_OK) return 0;
    }
    if(oversize) return 0;

    return (uint16_t)r;
}


uint16_t segcp_recv_udp(uint8_t sn, uint8_t *buf, uint16_t buf_size, uint8_t *ip, uint16_t *port)
{
    uint16_t n;
    if(buf == NULL || buf_size < 2) return 0;
    n = segcp_recv_udp_raw(sn, buf, (uint16_t)(buf_size - 1), ip, port);
    buf[n] = 0;
    return n;
}

uint16_t segcp_recv_tcp(uint8_t sn, uint8_t *buf, uint16_t buf_size)
{
    int32_t  r;
    uint16_t len;

    if(buf == NULL || buf_size < 2) return 0;

    len = getSn_RX_RSR(sn);
    if(len == 0) return 0;

    if(len > (uint16_t)(buf_size - 1))
    {
        /* A request that does not fit: drain it and close the connection */
        while(getSn_RX_RSR(sn) > 0)
        {
            if(recv(sn, buf, (uint16_t)(buf_size - 1)) <= 0) break;
        }
        buf[0] = 0;
        disconnect(sn);
        return 0;
    }

    r = recv(sn, buf, len);
    if(r <= 0 || r > len) return 0;

    buf[r] = 0;
    return (uint16_t)r;
}
