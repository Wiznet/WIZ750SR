#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>

#include "mb.h"
#include "mbtcp.h"
#include "mbrtu.h"
#include "mbascii.h"
#include "mbserial.h"

#include "uartHandler.h"
#include "socket.h"
#include "W7500x_wztoe.h"
#include "common.h"
#include "ConfigData.h"
#include "timerHandler.h"
#include "seg.h"

extern volatile uint8_t* pucASCIIBufferCur;
extern volatile uint16_t usASCIIBufferPos;

extern uint32_t baud_table[];

/*  The last RTU request. The frame stays in the receive buffer of mbtcp.c, so mbtcp.c cancels the
    retransmission before it writes that buffer again. */
static uint8_t *retry_frame;
static uint16_t retry_len;
static uint8_t retry_left;          // retransmissions still allowed, 0: none
static uint32_t retry_sent_ms;      // when the request or its last retransmission was sent
static uint8_t retry_gap;           // the last frame on the line is a retransmission

void mbRTURetryCancel(void) {
    retry_left = 0;
}

static void mbRTUSend(uint8_t *frame, uint16_t len) {
    while (len--) {
        UART_write(frame++, 1);
    }
    retry_sent_ms = millis();
}

/* A request that follows a retransmission is separated from it by the silent interval (t3.5). */
static void mbRTUFrameGap(void) {
    uint32_t baud = baud_table[get_DevConfig_pointer()->serial_info[0].baud_rate];
    uint32_t gap_ms = (35UL * 11UL * 100UL) / baud + 3;

    while ((millis() - retry_sent_ms) < gap_ms);
}

/* Called for a serial frame that is not a valid Modbus RTU frame. */
static void mbRTURetransmit(uint8_t sock) {
    if (retry_left == 0) {
        return;
    }
    /* A newer request is waiting, or the damaged frame came too late to belong to this one. */
    if ((getSn_RX_RSR(sock) != 0) || ((millis() - retry_sent_ms) >= MB_RTU_RETRY_WINDOW_MS)) {
        mbRTURetryCancel();
        return;
    }
    retry_left--;
    mbRTUSend(retry_frame, retry_len);
    retry_gap = 1;
}

void mbTCPtoRTU(uint8_t sock) {
    if (MBtcp2rtuFrame(sock) != false) {
        if (retry_gap) {
            mbRTUFrameGap();
            retry_gap = 0;
        }
        retry_frame = (uint8_t *)pucRTUBufferCur;
        retry_len = usRTUBufferPos;
        mbRTUSend(retry_frame, retry_len);
        usRTUBufferPos = 0;
        /* No device answers a request to unit 0 (broadcast), so it is never sent again. */
        retry_left = (retry_frame[MB_SER_PDU_ADDR_OFF] != 0) ? MB_RTU_RETRY_MAX : 0;
    }
}

void mbRTUtoTCP(uint8_t sock) {
    struct __network_info *net = (struct __network_info *)get_DevConfig_pointer()->network_info;

    if (MBrtu2tcpFrame() == false) {
        mbRTURetransmit(sock);
    } else {
        mbRTURetryCancel(); // answered
        switch (get_device_status()) {
        case ST_UDP :
            sendto(sock, (uint8_t*)pucTCPBufferCur, usTCPBufferPos, net->remote_ip, net->remote_port);
            break;
        case ST_CONNECT:
            send(sock, (uint8_t*)pucTCPBufferCur, usTCPBufferPos);
            break;
        default:
            break;
        }
    }
}

void mbTCPtoASCII(uint8_t sock) {
    uint8_t ucByte;

    if (MBtcp2asciiFrame(sock) != false) {
        ucByte = MB_ASCII_START;
        UART_write(&ucByte, 1);

        while (usASCIIBufferPos) {
            ucByte = prvucMBBIN2CHAR((uint8_t) * pucASCIIBufferCur >> 4);
            UART_write(&ucByte, 1);

            ucByte = prvucMBBIN2CHAR((uint8_t) * pucASCIIBufferCur & 0x0F);
            UART_write(&ucByte, 1);

            pucASCIIBufferCur++;
            usASCIIBufferPos--;
        }
        ucByte = MB_ASCII_DEFAULT_CR;
        UART_write(&ucByte, 1);
        ucByte = MB_ASCII_DEFAULT_LF;
        UART_write(&ucByte, 1);
    }
}

void mbASCIItoTCP(uint8_t sock) {
    struct __network_info *net = (struct __network_info *)get_DevConfig_pointer()->network_info;

    if (MBascii2tcpFrame() != false) {
        switch (getSn_SR(sock)) {
        case SOCK_UDP :
            sendto(sock, (uint8_t*)pucTCPBufferCur, usTCPBufferPos, net->remote_ip, net->remote_port);
            break;
        case SOCK_ESTABLISHED:
        case SOCK_CLOSE_WAIT:
            send(sock, (uint8_t*)pucTCPBufferCur, usTCPBufferPos);
            break;
        default:
            break;
        }
    }
}
