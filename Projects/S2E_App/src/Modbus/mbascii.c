#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>

#include "mbascii.h"
#include "mbtcp.h"
#include "common.h"
#include "mbserial.h"

volatile uint8_t mb_state_ascii_finish;

#define MB_SER_PDU_SIZE_MIN     3       /*!< Minimum size of a Modbus ASCII frame. */
#define MB_SER_PDU_SIZE_MAX     DATA_BUF_SIZE - 7     /*!< Maximum size of a Modbus ASCII frame. */
#define MB_SER_PDU_SIZE_LRC     1       /*!< Size of LRC field in PDU. */
#define MB_SER_PDU_ADDR_OFF     0       /*!< Offset of slave address in Ser-PDU. */
#define MB_SER_PDU_PDU_OFF      1       /*!< Offset of Modbus-PDU in Ser-PDU. */

/*  v1.5.x RC2: address + PDU (253) + LRC. A longer serial frame cannot become a
    Modbus TCP frame (260 bytes), so it is dropped while it is received.
*/
#define MB_ASCII_BIN_SIZE_MAX   255
#define MB_ASCII_CHAR_SIZE_MAX  ( 2 * MB_ASCII_BIN_SIZE_MAX )

typedef enum {
    STATE_RX_IDLE,              /*!< Receiver is in idle state. */
    STATE_RX_RCV,               /*!< Frame is beeing received. */
    STATE_RX_END,
    STATE_RX_ERROR              /*!< If the frame is invalid. */
} eMBRcvState;

volatile uint8_t* pucASCIIBufferCur;
volatile uint16_t usASCIIBufferPos;

extern volatile uint8_t *pucTCPBufferCur;
extern volatile uint16_t usTCPBufferPos;

extern uint8_t g_send_buf[DATA_BUF_SIZE];
volatile uint8_t *ucASCIIBuf = g_send_buf + 7;

static eMBRcvState eRcvState;

uint8_t prvucMBCHAR2BIN(uint8_t ucCharacter) {
    if ((ucCharacter >= '0') && (ucCharacter <= '9')) {
        return (uint8_t)(ucCharacter - '0');
    } else if ((ucCharacter >= 'A') && (ucCharacter <= 'F')) {
        return (uint8_t)(ucCharacter - 'A' + 0x0A);
    } else {
        return 0xFF;
    }
}


uint8_t prvucMBBIN2CHAR(uint8_t ucByte) {
    if (ucByte <= 0x09) {
        return (uint8_t)('0' + ucByte);
    } else if ((ucByte >= 0x0A) && (ucByte <= 0x0F)) {
        return (uint8_t)(ucByte - 0x0A + 'A');
    } else {
        /* Programming error. */
        //        assert( 0 );
    }
    return '0';
}


uint8_t prvucMBLRC(uint8_t * pucFrame, uint16_t usLen) {
    uint8_t           ucLRC = 0;  /* LRC char initialized */

    while (usLen--) {
        ucLRC += *pucFrame++;   /* Add buffer byte without carry */
    }

    /* Return twos complement */
    ucLRC = (uint8_t)(-((int8_t) ucLRC));

    return ucLRC;
}

static bool mbASCIIPackage(uint8_t * pucRcvAddress, uint8_t ** pucFrame, uint16_t * pusLength) {
    /*  v1.5.x RC2: convert in place in the serial receive buffer (ucASCIIBuf, inside
        g_send_buf), as the RTU path does. The bytes used to be written through
        pucASCIIBufferCur, which points into the 263-byte Modbus TCP buffer at the
        place where the last TCP request ended (and nowhere before the first
        request), without a length check.
    */
    uint8_t *frame = (uint8_t *) ucASCIIBuf;
    uint16_t chars = usASCIIBufferPos;
    uint16_t length = (uint16_t)(chars / 2);
    uint16_t count;
    uint8_t high, low;

    if ((chars & 1) || (length < MB_SER_PDU_SIZE_MIN) || (length > MB_ASCII_BIN_SIZE_MAX)) {
        return false;
    }
    for (count = 0; count < length; count++) {
        high = prvucMBCHAR2BIN(frame[2 * count]);
        low = prvucMBCHAR2BIN(frame[2 * count + 1]);
        if ((high > 0x0F) || (low > 0x0F)) {
            return false;
        }
        /* The write index never passes the read index. */
        frame[count] = (uint8_t)((high << 4) | low);
    }
    if (prvucMBLRC(frame, length) == 0) {
        *pucRcvAddress = frame[MB_SER_PDU_ADDR_OFF];
        *pusLength = (uint16_t)(length - MB_SER_PDU_PDU_OFF - MB_SER_PDU_SIZE_LRC);
        *pucFrame = &frame[MB_SER_PDU_PDU_OFF];

        return true;
    }

    return false;
}


bool MBascii2tcpFrame(void) {
    uint8_t pucRcvAddress;
    uint16_t pusLength;
    uint8_t* ppucFrame;

    if (mbASCIIPackage(&pucRcvAddress, &ppucFrame, &pusLength) != false) {

        pucTCPBufferCur = ppucFrame - 7;

        pucTCPBufferCur[0] = mbTCPtid1;
        pucTCPBufferCur[1] = mbTCPtid2;


        pucTCPBufferCur[2] = 0;
        pucTCPBufferCur[3] = 0;

        pucTCPBufferCur[4] = (pusLength + 1) >> 8U;
        pucTCPBufferCur[5] = (pusLength + 1) & 0xFF;

        pucTCPBufferCur[6] = pucRcvAddress;

        usTCPBufferPos = pusLength + 7;
        return true;
    }
    return false;
}

void ASCII_Uart_RX(void) {
    uint8_t ucByte = 0;

    while (1) {
        /* Always read the character. */
        if (UART_read(&ucByte, 1) <= 0) {
            return;
        }

        switch (eRcvState) {
        case STATE_RX_IDLE:
            usASCIIBufferPos = 0;
            if (ucByte == MB_ASCII_START) {
                eRcvState = STATE_RX_RCV;
            }
            break;
        case STATE_RX_RCV:
            /*  v1.5.x RC2: a start character always begins a new frame, and the
                frame is limited to what a Modbus TCP frame can carry.
            */
            if (ucByte == MB_ASCII_START) {
                usASCIIBufferPos = 0;
            } else if (ucByte == MB_ASCII_DEFAULT_CR) {
                eRcvState = STATE_RX_END;
            } else if (usASCIIBufferPos < MB_ASCII_CHAR_SIZE_MAX) {
                ucASCIIBuf[usASCIIBufferPos++] = ucByte;
            } else {
                eRcvState = STATE_RX_ERROR;
            }
            break;
        case STATE_RX_END:
            if (ucByte == MB_ASCII_DEFAULT_LF) {
                mb_state_ascii_finish = true;
                eRcvState = STATE_RX_IDLE;
                return;
            } else if (ucByte == MB_ASCII_START) {
                usASCIIBufferPos = 0;
                eRcvState = STATE_RX_RCV;
            }
            break;
        case STATE_RX_ERROR:
            /* v1.5.x RC2: leave the error state at the next frame start (it was never left). */
            if (ucByte == MB_ASCII_START) {
                usASCIIBufferPos = 0;
                eRcvState = STATE_RX_RCV;
            }
            break;
        default:
            break;
        }
    }
}

