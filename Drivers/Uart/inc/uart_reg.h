/*

------------------
@<FreeMyCode>
FreeMyCode version : 1.0 RC alpha
    Author : bebenlebricolo
    License :
        name : GPLv3
        url : https://www.gnu.org/licenses/quick-guide-gplv3.html
    Date : 12/02/2021
    Project : AvrAsyncCore
    Description : The Avr Async Core provides a complete Hardware Abstraction Layer (HAL), in pure C, supporting cooperative multitasking patterns.
<FreeMyCode>@
------------------

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program.  If not, see <https://www.gnu.org/licenses/>.
*/

/**
 * @brief UART/USART register-level definitions for ATmega328PB (datasheet §24).
 * @details Only generic bit positions are defined here (instance-agnostic), as the driver
 * accesses registers through the pointers packed in uart_handle_t.
 * On real hardware builds, <avr/io.h> provides the actual register addresses (UCSR0A, UDR1...)
 * which are wired into the static handles by the application config.c.
*/
#ifndef UART_REG_HEADER
#define UART_REG_HEADER

#include <stdint.h>

/* Expose this API to C++ code without name mangling */
#ifdef __cplusplus
extern "C"
{
#endif /* __cplusplus */

#ifndef UNIT_TESTING
    #include <avr/io.h>
#endif

/* ############################################################################################
   ########################## UCSRnA register bit mapping (datasheet §24) #####################
   ############################################################################################ */
#define RXC_BIT   7     /**< USART Receive Complete flag                          */
#define TXC_BIT   6     /**< USART Transmit Complete flag                         */
#define UDRE_BIT  5     /**< USART Data Register Empty flag                       */
#define FE_BIT    4     /**< Frame Error flag                                     */
#define DOR_BIT   3     /**< Data OverRun flag                                    */
#define UPE_BIT   2     /**< USART Parity Error flag                              */
#define U2X_BIT   1     /**< Double transmission speed (asynchronous mode only)   */
#define MPCM_BIT  0     /**< Multi-Processor Communication Mode                   */

/* UCSRnA register bit masks */
#define RXC_MSK   (1U << RXC_BIT)
#define TXC_MSK   (1U << TXC_BIT)
#define UDRE_MSK  (1U << UDRE_BIT)
#define FE_MSK    (1U << FE_BIT)
#define DOR_MSK   (1U << DOR_BIT)
#define UPE_MSK   (1U << UPE_BIT)
#define U2X_MSK   (1U << U2X_BIT)
#define MPCM_MSK  (1U << MPCM_BIT)

/* ############################################################################################
   ########################## UCSRnB register bit mapping (datasheet §24) #####################
   ############################################################################################ */
#define TXB8_BIT    0   /**< Transmit Data Bit 8 (9-bit frames)                   */
#define RXB8_BIT    1   /**< Receive Data Bit 8 (9-bit frames)                    */
#define UCSZ2_BIT   2   /**< Character Size bit 2 (combined with UCSRnC.UCSZn1:0) */
#define TXEN_BIT    3   /**< Transmitter Enable                                   */
#define RXEN_BIT    4   /**< Receiver Enable                                      */
#define UDRIE_BIT   5   /**< USART Data Register Empty Interrupt Enable           */
#define TXCIE_BIT   6   /**< USART Transmit Complete Interrupt Enable             */
#define RXCIE_BIT   7   /**< USART Receive Complete Interrupt Enable              */

/* UCSRnB register bit masks */
#define TXB8_MSK    (1U << TXB8_BIT)
#define RXB8_MSK    (1U << RXB8_BIT)
#define UCSZ2_MSK   (1U << UCSZ2_BIT)
#define TXEN_MSK    (1U << TXEN_BIT)
#define RXEN_MSK    (1U << RXEN_BIT)
#define UDRIE_MSK   (1U << UDRIE_BIT)
#define TXCIE_MSK   (1U << TXCIE_BIT)
#define RXCIE_MSK   (1U << RXCIE_BIT)

/* ############################################################################################
   ########################## UCSRnC register bit mapping (datasheet §24) #####################
   ############################################################################################ */
#define UCPOL_BIT   0   /**< Clock Polarity (synchronous mode only)               */
#define UCSZ0_BIT   1   /**< Character Size bit 0                                 */
#define UCSZ1_BIT   2   /**< Character Size bit 1                                 */
#define USBS_BIT    3   /**< Stop Bit Select (0 = 1 stop bit, 1 = 2 stop bits)   */
#define UPM0_BIT    4   /**< Parity Mode bit 0                                    */
#define UPM1_BIT    5   /**< Parity Mode bit 1                                    */
#define UMSEL0_BIT  6   /**< USART Mode Select bit 0                              */
#define UMSEL1_BIT  7   /**< USART Mode Select bit 1                              */

/* UCSRnC register bit masks */
#define UCPOL_MSK   (1U << UCPOL_BIT)
#define UCSZ_MSK    ((1U << UCSZ1_BIT) | (1U << UCSZ0_BIT))
#define USBS_MSK    (1U << USBS_BIT)
#define UPM_MSK     ((1U << UPM1_BIT) | (1U << UPM0_BIT))
#define UMSEL_MSK   ((1U << UMSEL1_BIT) | (1U << UMSEL0_BIT))

/* UBRRn is a 12-bit register (UBRRnH holds the 4 MSBs), valid range is 0..4095 */
#define UART_UBRR_MAX 4095U

/**
 * @brief packs all necessary register pointers to interact with one USART peripheral (USART0 or USART1)
*/
typedef struct
{
    volatile uint8_t * UCSRA;   /**< USART Control and Status Register A   */
    volatile uint8_t * UCSRB;   /**< USART Control and Status Register B   */
    volatile uint8_t * UCSRC;   /**< USART Control and Status Register C   */
    volatile uint8_t * UBRRH;   /**< USART Baud Rate Register, high part  */
    volatile uint8_t * UBRRL;   /**< USART Baud Rate Register, low part   */
    volatile uint8_t * UDR;     /**< USART Data Register (in/out)         */
} uart_handle_t;

/* Expose this API to C++ code without name mangling */
#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* UART_REG_HEADER */
