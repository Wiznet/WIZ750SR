#include <string.h>
#include <stdbool.h>

#include "socket.h"
#include "W7500x_wztoe.h"
#include "mbrtu.h"
#include "mbcrc.h"
#include "mbascii.h"
#include "mb.h"
#include "common.h"
#include "ConfigData.h"

#define MB_TCP_BUF_SIZE     ( 256 + 7 ) /* Must hold a complete Modbus TCP frame. */

/* ----------------------- Defines ------------------------------------------*/

/* ----------------------- MBAP Header --------------------------------------*/
/*

    <------------------------ MODBUS TCP/IP ADU(1) ------------------------->
                <----------- MODBUS PDU (1') ---------------->
    +-----------+---------------+------------------------------------------+
    | TID | PID | Length | UID  |Code | Data                               |
    +-----------+---------------+------------------------------------------+
    |     |     |        |      |
    (2)   (3)   (4)      (5)    (6)

    (2)  ... MB_TCP_TID          = 0 (Transaction Identifier - 2 Byte)
    (3)  ... MB_TCP_PID          = 2 (Protocol Identifier - 2 Byte)
    (4)  ... MB_TCP_LEN          = 4 (Number of bytes - 2 Byte)
    (5)  ... MB_TCP_UID          = 6 (Unit Identifier - 1 Byte)
    (6)  ... MB_TCP_FUNC         = 7 (Modbus Function Code)

    (1)  ... Modbus TCP/IP Application Data Unit
    (1') ... Modbus Protocol Data Unit
*/
#define MB_TCP_TID1         0
#define MB_TCP_TID2         1
#define MB_TCP_PID          2
#define MB_TCP_LEN          4
#define MB_TCP_UID          6
#define MB_TCP_FUNC         7

#define MB_UDP_CRC16_SIZE   2

#define MB_TCP_PROTOCOL_ID  0   /* 0 = Modbus Protocol */

uint8_t mbTCPtid1, mbTCPtid2;
static uint8_t    aucTCPBuf[MB_TCP_BUF_SIZE];

volatile uint8_t* pucRTUBufferCur;
volatile uint16_t usRTUBufferPos;

extern volatile uint8_t* pucASCIIBufferCur;
extern volatile uint16_t usASCIIBufferPos;

static uint16_t mb_get16(const uint8_t *p)
{
    return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}

static uint16_t mb_rx_used;

void mbTCPReset(void)
{
    mb_rx_used = 0;
    mbRTURetryCancel();
}

static bool mbTCPGet(uint8_t sock, uint8_t **frame, uint16_t *frame_len)
{
    struct __network_info *net = get_DevConfig_pointer()->network_info;
    uint16_t target, available, remaining, datagram_remaining;
    uint8_t peerip[4];
    uint16_t peerport;
    int32_t received;
    uint8_t step;

    if(net->working_mode == UDP_MODE)
    {
        mbTCPReset();
        if(getSn_RX_RSR(sock) == 0) return false;
        received = recvfrom(sock, aucTCPBuf, sizeof(aucTCPBuf), peerip, &peerport);
        if(received <= 0 || received > sizeof(aucTCPBuf)) return false;
        if(getsockopt(sock, SO_REMAINSIZE, &datagram_remaining) != SOCK_OK)
        {
            close(sock);
            return false;
        }
        if(datagram_remaining != 0)
        {
            /* v1.5.x RC2: read and drop the rest of an oversized datagram. Closing the
             * socket here made proc_SEG_udp() clear the UART receive buffer and reopen
             * the socket for every such datagram. Close only if the rest cannot be read. */
            while(datagram_remaining != 0)
            {
                if(recvfrom(sock, aucTCPBuf, sizeof(aucTCPBuf), peerip, &peerport) <= 0 ||
                   getsockopt(sock, SO_REMAINSIZE, &datagram_remaining) != SOCK_OK)
                {
                    close(sock);
                    return false;
                }
            }
            return false;
        }
        if(received < 8 || received > 260 ||
           mb_get16(aucTCPBuf + MB_TCP_LEN) + 6 != received ||
           mb_get16(aucTCPBuf + MB_TCP_PID) != MB_TCP_PROTOCOL_ID) return false;
        memcpy(net->remote_ip, peerip, sizeof(peerip));
        net->remote_port = peerport;
        *frame = aucTCPBuf;
        *frame_len = (uint16_t)received;
        return true;
    }

    /* Keep one bounded frame in the existing buffer. Leave following frames in the socket. */
    for(step = 0; step < 2; step++)
    {
        target = 6;
        if(mb_rx_used >= 6)
        {
            target = mb_get16(aucTCPBuf + MB_TCP_LEN);
            if(target < 2 || target > 254 ||
               mb_get16(aucTCPBuf + MB_TCP_PID) != MB_TCP_PROTOCOL_ID)
            {
                mbTCPReset();
                close(sock);
                return false;
            }
            target += 6;
        }
        available = getSn_RX_RSR(sock);
        remaining = target - mb_rx_used;
        if(available == 0) return false;
        if(available > remaining) available = remaining;
        mbRTURetryCancel(); // the last request in this buffer is overwritten
        received = recv(sock, aucTCPBuf + mb_rx_used, available);
        if(received <= 0)
        {
            if(received < 0) mbTCPReset();
            return false;
        }
        if(received > available) { mbTCPReset(); close(sock); return false; }
        mb_rx_used += (uint16_t)received;
        if(mb_rx_used >= 8 && mb_rx_used == target)
        {
            *frame = aucTCPBuf;
            *frame_len = mb_rx_used;
            mb_rx_used = 0;
            return true;
        }
    }
    return false;
}

static bool mbTCPPackage(uint8_t sock, uint8_t* pucRcvAddress, uint8_t** ppucFrame, int32_t * pusLength) {
    uint8_t		*pucMBTCPFrame;
    uint16_t	usLength;
    uint16_t	usPID;

    if (mbTCPGet(sock, &pucMBTCPFrame, &usLength) != false) {
        if(usLength < 8) return false;
        usPID = pucMBTCPFrame[MB_TCP_PID] << 8U;
        usPID |= pucMBTCPFrame[MB_TCP_PID + 1];

        if (usPID == MB_TCP_PROTOCOL_ID) {
            /*  Modbus TCP does not use any addresses. Fake the source address such
                that the processing part deals with this frame.
            */
            *pucRcvAddress = pucMBTCPFrame[MB_TCP_UID];
            mbTCPtid1 = pucMBTCPFrame[MB_TCP_TID1];
            mbTCPtid2 = pucMBTCPFrame[MB_TCP_TID2];

            *ppucFrame = &pucMBTCPFrame[MB_TCP_FUNC];
						if(usLength < MB_TCP_FUNC)
						{
							return false;
						}
            *pusLength = usLength - MB_TCP_FUNC;

            return true;
        }
    }
    return false;
}

bool MBtcp2rtuFrame(uint8_t sock) {
    uint8_t pucRcvAddress;
    int32_t pusLength;
    uint8_t* ppucFrame;
    uint16_t usCRC16;

    if (mbTCPPackage(sock, &pucRcvAddress, &ppucFrame, &pusLength) != false) {
        pucRTUBufferCur = ppucFrame - 1;
        pucRTUBufferCur[MB_SER_PDU_ADDR_OFF] = (uint8_t)pucRcvAddress;
        usRTUBufferPos = (uint16_t)pusLength + MB_RTU_ADDR_SIZE;
        usCRC16 = usMBCRC16((uint8_t *) pucRTUBufferCur, usRTUBufferPos);
        pucRTUBufferCur[usRTUBufferPos++] = (uint8_t)(usCRC16 & 0xFF);
        pucRTUBufferCur[usRTUBufferPos++] = (uint8_t)(usCRC16 >> 8);
        return true;
    }

    return false;
}

bool MBtcp2asciiFrame(uint8_t sock) {
    uint8_t pucRcvAddress;
    int32_t pusLength;
    uint8_t* ppucFrame;
    uint8_t usLRC;

    if (mbTCPPackage(sock, &pucRcvAddress, &ppucFrame, &pusLength) != false) {
        pucASCIIBufferCur = ppucFrame - 1;
        pucASCIIBufferCur[MB_SER_PDU_ADDR_OFF] = pucRcvAddress;

        usASCIIBufferPos = (uint16_t)pusLength + MB_RTU_ADDR_SIZE;

        usLRC = prvucMBLRC((uint8_t *) pucASCIIBufferCur, usASCIIBufferPos);
        pucASCIIBufferCur[usASCIIBufferPos++] = usLRC;

        return true;
    }
    return false;
}

