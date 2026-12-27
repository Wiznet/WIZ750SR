#ifndef _MB_H_
#define _MB_H_

#define MODBUS_NONE        0
#define MODBUS_RTU         1
#define MODBUS_ASCII       2

/*  Modbus RTU retransmission: when the serial line returns a damaged frame, the last request is
    sent again, at most MB_RTU_RETRY_MAX times. Each retransmission must start within
    MB_RTU_RETRY_WINDOW_MS after the request (or its last retransmission) was sent. Nothing is
    sent again when there is no response at all. */
#define MB_RTU_RETRY_MAX        3
#define MB_RTU_RETRY_WINDOW_MS  1000

void mbRTURetryCancel(void);
void mbTCPtoRTU(uint8_t sock);
void mbRTUtoTCP(uint8_t sock);
void mbASCIItoTCP(uint8_t sock);
void mbTCPtoASCII(uint8_t sock);
#endif

