/*
  Created by Fabrizio Di Vittorio (fdivitto2013@gmail.com) - <http://www.fabgl.com>
  Copyright (c) 2019-2026 Fabrizio Di Vittorio.
  All rights reserved.


* Please contact fdivitto2013@gmail.com if you need a commercial license.


* This library and related software is available under GPL v3.

  FabGL is free software: you can redistribute it and/or modify
  it under the terms of the GNU General Public License as published by
  the Free Software Foundation, either version 3 of the License, or
  (at your option) any later version.

  FabGL is distributed in the hope that it will be useful,
  but WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
  GNU General Public License for more details.

  You should have received a copy of the GNU General Public License
  along with FabGL.  If not, see <http://www.gnu.org/licenses/>.
 */
 
 
#include "fabglconf.h"
#if FABGL_HAS_SERIALPORT   // see fabglconf.h

#if CONFIG_IDF_TARGET_ESP32
#include "esp32/rom/uart.h"
#include "driver/uart.h"
#include "soc/uart_reg.h"
#include "soc/uart_struct.h"
#include "soc/io_mux_reg.h"
#include "soc/gpio_sig_map.h"
#include "soc/dport_reg.h"
#include "soc/rtc.h"
#include "esp_intr_alloc.h"
#else
#include "driver/uart.h"
#include "hal/uart_ll.h"
#include "hal/uart_periph.h"
#include "esp_intr_alloc.h"
#endif

#include "serialport.h"

#if FABGL_HAS_USB_SERIALPORT
#include "driver/usb_serial_jtag.h"
#include "hal/usb_serial_jtag_ll.h"
#endif




namespace fabgl {



SerialPort::SerialPort()
  : m_initialized(false),
    m_rxPin(GPIO_UNUSED),
    m_txPin(GPIO_UNUSED),
    m_rtsPin(GPIO_UNUSED),
    m_ctsPin(GPIO_UNUSED),
    m_dtrPin(GPIO_UNUSED),
    m_dsrPin(GPIO_UNUSED),
    m_dcdPin(GPIO_UNUSED),
    m_riPin(GPIO_UNUSED),
    m_RTSStatus(true),
    m_DTRStatus(true),
    m_flowControl(FlowControl::None),
    m_sentXOFF(false),
    m_recvXOFF(false),
    m_callbackArgs(nullptr),
    m_rxReadyCallback(nullptr),
    m_rxCallback(nullptr),
    m_lineStatusCallback(nullptr),
    m_parityError(false),
    m_framingError(false),
    m_overflowError(false),
    m_breakDetected(false)
    #if FABGL_HAS_USB_SERIALPORT
    , m_USB(false)
    #endif
{
}


// the interrupt handler suspends the reception while the application, on the other core, may be resuming it
static portMUX_TYPE s_flowControlMux = portMUX_INITIALIZER_UNLOCKED;


void SerialPort::setCallbacks(void * args, RXReadyCallback rxReadyCallback, RXCallback rxCallback, LineStatusCallback lineStatusCallback)
{
  m_callbackArgs       = args;
  m_rxReadyCallback    = rxReadyCallback;
  m_rxCallback         = rxCallback;
  m_lineStatusCallback = lineStatusCallback;
}


void SerialPort::setRTSStatus(bool value)
{
  if (m_rtsPin != GPIO_UNUSED) {
    m_RTSStatus = value;
    gpio_set_level(m_rtsPin, !value); // low = asserted
  }
}


void SerialPort::setDTRStatus(bool value)
{
  if (m_dtrPin != GPIO_UNUSED) {
    m_DTRStatus = value;
    gpio_set_level(m_dtrPin, !value); // low = asserted
  }
}


void SerialPort::setSignals(int rxPin, int txPin, int rtsPin, int ctsPin, int dtrPin, int dsrPin, int dcdPin, int riPin)
{
  // RX (in)
  m_rxPin = int2gpio(rxPin);
  if (m_rxPin != GPIO_UNUSED)
    configureGPIO(m_rxPin, GPIO_MODE_INPUT);
  
  // TX (out)
  m_txPin = int2gpio(txPin);
  if (m_txPin != GPIO_UNUSED)
    configureGPIO(m_txPin, GPIO_MODE_OUTPUT);

  // RTS (out)
  m_rtsPin = int2gpio(rtsPin);
  if (m_rtsPin != GPIO_UNUSED) {
    configureGPIO(m_rtsPin, GPIO_MODE_OUTPUT);
    setRTSStatus(true); // assert RTS
  }

  // DTR (out)
  m_dtrPin = int2gpio(dtrPin);
  if (m_dtrPin != GPIO_UNUSED) {
    configureGPIO(m_dtrPin, GPIO_MODE_OUTPUT);
    setDTRStatus(true); // assert DTR
  }

  // CTS (in)
  m_ctsPin = int2gpio(ctsPin);
  if (m_ctsPin != GPIO_UNUSED) {
    configureGPIO(m_ctsPin, GPIO_MODE_INPUT);
  }

  // DSR (in)
  m_dsrPin = int2gpio(dsrPin);
  if (m_dsrPin != GPIO_UNUSED) {
    configureGPIO(m_dsrPin, GPIO_MODE_INPUT);
  }

  // DCD (in)
  m_dcdPin = int2gpio(dcdPin);
  if (m_dcdPin != GPIO_UNUSED) {
    configureGPIO(m_dcdPin, GPIO_MODE_INPUT);
  }

  // RI (in)
  m_riPin = int2gpio(riPin);
  if (m_riPin != GPIO_UNUSED) {
    configureGPIO(m_riPin, GPIO_MODE_INPUT);
  }
}


// check if TX is enabled looking for XOFF received or reading CTS
bool SerialPort::readyToSend()
{
  //Serial.printf("readyToSend m_recvXOFF=%d\n", m_recvXOFF);
  if ((m_flowControl == FlowControl::Software || m_flowControl == FlowControl::Hardsoft) && m_recvXOFF)
    return false; // TX disabled (received XOFF)
  if ((m_flowControl == FlowControl::Hardware || m_flowControl == FlowControl::Hardsoft) && CTSStatus() == false)
    return false; // TX disabled (CTS=high, not active)
  return true;  // TX enabled
}



#if CONFIG_IDF_TARGET_ESP32


////////////////////////////////////////////////////////////////////////////////////////////////
// ESP32: UART registers


static const int URXD_IN_IDX[]    = { U0RXD_IN_IDX, U1RXD_IN_IDX, U2RXD_IN_IDX };
static const int UTXD_OUT_IDX[]   = { U0TXD_OUT_IDX, U1TXD_OUT_IDX, U2TXD_OUT_IDX };
static const int INTR_SRC[]       = { ETS_UART0_INTR_SOURCE, ETS_UART1_INTR_SOURCE, ETS_UART2_INTR_SOURCE };
static const uint32_t UART_BASE[] = { DR_REG_UART_BASE, DR_REG_UART1_BASE, DR_REG_UART2_BASE };


// returns number of bytes received (in the UART rx fifo buffer)
int SerialPort::uartGetRXFIFOCount()
{
  return m_dev->status.rxfifo_cnt | ((int)(m_dev->mem_cnt_status.rx_cnt) << 8);
}


// flushes TX buffer of UART
void SerialPort::uartFlushTXFIFO()
{
  while (m_dev->status.txfifo_cnt || m_dev->status.st_utx_out)
    ;
}


// flushes RX buffer of UART
void SerialPort::uartFlushRXFIFO()
{
  while (uartGetRXFIFOCount() != 0 || m_dev->mem_rx_status.wr_addr != m_dev->mem_rx_status.rd_addr)
    m_dev->fifo.rw_byte;
}


// uart = 0, 1, 2
void SerialPort::setup(int uartIndex, uint32_t baud, int dataLength, char parity, float stopBits, FlowControl flowControl, bool inverted)
{
  if (!m_initialized) {
    // uart not configured, configure now

    m_idx = uartIndex;
    m_dev = (volatile uart_dev_t *) UART_BASE[m_idx];

    // release the ESP-IDF UART driver, if installed on this port
    if (uart_is_driver_installed((uart_port_t) m_idx))
      uart_driver_delete((uart_port_t) m_idx);
    
    switch (m_idx) {
      case 0:
        DPORT_SET_PERI_REG_MASK(DPORT_PERIP_CLK_EN_REG, DPORT_UART_CLK_EN);
        DPORT_CLEAR_PERI_REG_MASK(DPORT_PERIP_RST_EN_REG, DPORT_UART_RST);
        break;
      case 1:
        DPORT_SET_PERI_REG_MASK(DPORT_PERIP_CLK_EN_REG, DPORT_UART1_CLK_EN);
        DPORT_CLEAR_PERI_REG_MASK(DPORT_PERIP_RST_EN_REG, DPORT_UART1_RST);
        break;
      case 2:
        DPORT_SET_PERI_REG_MASK(DPORT_PERIP_CLK_EN_REG, DPORT_UART2_CLK_EN);
        DPORT_CLEAR_PERI_REG_MASK(DPORT_PERIP_RST_EN_REG, DPORT_UART2_RST);
        break;
    }
    
    // flush
    uartFlushTXFIFO();
    uartFlushRXFIFO();

    // setup RX interrupt
    WRITE_PERI_REG(UART_CONF1_REG(m_idx), (1 << UART_RXFIFO_FULL_THRHD_S) |      // an interrupt for each character received
                                          (2 << UART_RX_TOUT_THRHD_S)     |      // actually not used
                                          (0 << UART_RX_TOUT_EN_S));             // timeout not enabled
    WRITE_PERI_REG(UART_INT_ENA_REG(m_idx), (1 << UART_RXFIFO_FULL_INT_ENA_S) |  // interrupt on FIFO full (1 character - see rxfifo_full_thrhd)
                                            (1 << UART_FRM_ERR_INT_ENA_S)     |  // interrupt on frame error
                                            (0 << UART_RXFIFO_TOUT_INT_ENA_S) |  // no interrupt on rx timeout (see rx_tout_en and rx_tout_thrhd)
                                            (1 << UART_PARITY_ERR_INT_ENA_S)  |  // interrupt on rx parity error
                                            (1 << UART_RXFIFO_OVF_INT_ENA_S)  |  // interrupt on rx overflow
                                            (1 << UART_BRK_DET_INT_ENA_S));        // interrupt on Break
    WRITE_PERI_REG(UART_INT_CLR_REG(m_idx), 0xffffffff);
    esp_intr_alloc_pinnedToCore(INTR_SRC[m_idx], 0, uart_isr, this, nullptr, CoreUsage::quietCore());

    // setup FIFOs size
    WRITE_PERI_REG(UART_MEM_CONF_REG(m_idx), (3 << UART_RX_SIZE_S) |    // RX: 3 * 128 = 384 bytes (this is the max for UART2)
                                             (1 << UART_TX_SIZE_S));    // TX: 1 * 128 = 128 bytes
  }

  m_flowControl = flowControl;
  
  m_inverted    = inverted;

  // baud rate
  setBaud(baud);

  // frame
  setFrame(dataLength, parity, stopBits);

  // TX/RX Pin logic
  if (m_rxPin != GPIO_UNUSED)
    esp_rom_gpio_connect_in_signal(m_rxPin, URXD_IN_IDX[m_idx], m_inverted);
  else
    esp_rom_gpio_connect_in_signal(GPIO_MATRIX_CONST_ONE_INPUT, URXD_IN_IDX[m_idx], false);   // idle line
  if (m_txPin != GPIO_UNUSED)
    esp_rom_gpio_connect_out_signal(m_txPin, UTXD_OUT_IDX[m_idx], m_inverted, false);

  // Flow Control
  WRITE_PERI_REG(UART_FLOW_CONF_REG(m_idx), 0);
  
  m_initialized = true;

  // APB Change callback (TODO?)
  //addApbChangeCallback(this, uart_on_apb_change);
}


void SerialPort::setBaud(int value)
{
  uint32_t clk_div = (getApbFrequency() << 4) / value;
  WRITE_PERI_REG(UART_CLKDIV_REG(m_idx), ((clk_div >> 4)  << UART_CLKDIV_S) |
                                         ((clk_div & 0xf) << UART_CLKDIV_FRAG_S));
}


void SerialPort::setFrame(int dataLength, char parity, float stopBits)
{
  uint32_t config0 = (1 << UART_TICK_REF_ALWAYS_ON_S) | ((dataLength - 5) << UART_BIT_NUM_S);
  if (parity == 'E')
    config0 |= (1 << UART_PARITY_EN_S);
  else if (parity == 'O')
    config0 |= (1 << UART_PARITY_EN_S) | (1 << UART_PARITY_S);
  if (stopBits == 1.0)
    config0 |= 1 << UART_STOP_BIT_NUM_S;
  else if (stopBits == 1.5)
    config0 |= 2 << UART_STOP_BIT_NUM_S;
  else if (stopBits >= 2.0) {
    config0 |= 1 << UART_STOP_BIT_NUM_S;
    SET_PERI_REG_BITS(UART_RS485_CONF_REG(m_idx), UART_DL1_EN_V, 1, UART_DL1_EN_S); // additional 1 stop bit
    if (stopBits >= 3.0)
      SET_PERI_REG_BITS(UART_RS485_CONF_REG(m_idx), UART_DL0_EN_V, 1, UART_DL1_EN_S); // additional 1 stop bit
  }
  WRITE_PERI_REG(UART_CONF0_REG(m_idx), config0);
}


// enable/disable RX sending XON/XOFF and/or setting RTS
void SerialPort::flowControl(bool enableRX)
{
  // room for XON, before disabling the interrupts
  if (enableRX && m_sentXOFF && (m_flowControl == FlowControl::Software || m_flowControl == FlowControl::Hardsoft))
    while (m_dev->status.txfifo_cnt == 0x7F)
      ;

  portENTER_CRITICAL_SAFE(&s_flowControlMux);
  bool isrEnabled = m_dev->int_ena.rxfifo_full;
  CLEAR_PERI_REG_MASK(UART_INT_ENA_REG(m_idx), UART_RXFIFO_FULL_INT_ENA_M);
  
  if (enableRX) {
    // resume RX
    if (m_sentXOFF) {
      if (m_flowControl == FlowControl::Software || m_flowControl == FlowControl::Hardsoft)
        send(ASCII_XON);
      if (m_flowControl == FlowControl::Hardware || m_flowControl == FlowControl::Hardsoft)
        setRTSStatus(true);            // assert RTS
      isrEnabled = true;
      m_sentXOFF = false;
    }
  } else {
    // suspend RX
    if (!m_sentXOFF) {
      if (m_flowControl == FlowControl::Software || m_flowControl == FlowControl::Hardsoft)
        send(ASCII_XOFF);
      if (m_flowControl == FlowControl::Hardware || m_flowControl == FlowControl::Hardsoft)
        setRTSStatus(false);           // disable RTS
      // note: here we don't disable FIFO interrupts. These are disabled in ISR when input queue is full
      m_sentXOFF = true;
    }
  }
  
  if (isrEnabled)
    SET_PERI_REG_MASK(UART_INT_ENA_REG(m_idx), UART_RXFIFO_FULL_INT_ENA_M); // enable RX FIFO full interrupt
  portEXIT_CRITICAL_SAFE(&s_flowControlMux);
}


void SerialPort::send(uint8_t value)
{
  while (m_dev->status.txfifo_cnt == 0x7F)
    ;
  WRITE_PERI_REG(UART_FIFO_AHB_REG(m_idx), value);
}


void SerialPort::sendBreak(bool value)
{
  constexpr int MATRIX_DETACH_OUT_SIG = 0x100;

  while (m_dev->status.txfifo_cnt == 0x7F)
    ;
  if (value) {
    esp_rom_gpio_connect_out_signal(m_txPin, MATRIX_DETACH_OUT_SIG, m_inverted, false);
    configureGPIO(m_txPin, GPIO_MODE_OUTPUT);
    gpio_set_level(m_txPin, 0);
  } else {
    esp_rom_gpio_connect_out_signal(m_txPin, UTXD_OUT_IDX[m_idx], m_inverted, false);
  }
}


void IRAM_ATTR SerialPort::uart_isr(void * arg)
{
  auto ser = (SerialPort*) arg;
  auto dev = ser->m_dev;
  auto idx = ser->m_idx;

  // look for overflow or RX errors
  if (dev->int_st.rxfifo_ovf || dev->int_st.frm_err || dev->int_st.parity_err) {
    // save (or) error states
    ser->m_parityError   |= dev->int_st.parity_err;
    ser->m_framingError  |= dev->int_st.frm_err;
    ser->m_overflowError |= dev->int_st.rxfifo_ovf;
    if (ser->m_lineStatusCallback)
      ser->m_lineStatusCallback(ser->m_callbackArgs, ser->m_parityError, ser->m_framingError, ser->m_overflowError, ser->m_breakDetected, true);
    // reset RX-FIFO, because hardware bug rxfifo_rst cannot be used, so just flush
    ser->uartFlushRXFIFO();
    // clear interrupt flags
    SET_PERI_REG_MASK(UART_INT_CLR_REG(idx), UART_RXFIFO_OVF_INT_CLR_M | UART_FRM_ERR_INT_CLR_M | UART_PARITY_ERR_INT_CLR_M);
    return;
  }
  
  // Break detection
  if (dev->int_st.brk_det) {
    // save (or) break state
    ser->m_breakDetected |= dev->int_st.brk_det;
    if (ser->m_lineStatusCallback)
      ser->m_lineStatusCallback(ser->m_callbackArgs, ser->m_parityError, ser->m_framingError, ser->m_overflowError, ser->m_breakDetected, true);
    // clear interrupt flags
    SET_PERI_REG_MASK(UART_INT_CLR_REG(idx), UART_BRK_DET_INT_CLR_M);
    return;
  }

  // flow control?
  if (ser->m_flowControl != FlowControl::None) {
    // send XOFF/XON or set RTS looking at RX FIFO occupation
    int count = ser->uartGetRXFIFOCount();
    if (count > FABGLIB_TERMINAL_FLOWCONTROL_RXFIFO_MAX_THRESHOLD)
      ser->flowControl(false); // suspend RX
    else if (count < FABGLIB_TERMINAL_FLOWCONTROL_RXFIFO_MIN_THRESHOLD)
      ser->flowControl(true);  // resume RX
  }

  // main receive loop
  while (ser->uartGetRXFIFOCount() != 0 || dev->mem_rx_status.wr_addr != dev->mem_rx_status.rd_addr) {
    // look for enough room in input queue
    if (ser->m_flowControl != FlowControl::None) {
      portENTER_CRITICAL_ISR(&s_flowControlMux);
      bool ready = ser->m_rxReadyCallback(ser->m_callbackArgs, true);
      if (!ready) {
        ser->flowControl(false);  // suspend RX
        // block further interrupts, the flag stays set: the interrupt comes back as soon as flowControl(true) enables it
        CLEAR_PERI_REG_MASK(UART_INT_ENA_REG(idx), UART_RXFIFO_FULL_INT_ENA_M);
      }
      portEXIT_CRITICAL_ISR(&s_flowControlMux);
      if (!ready)
        return;
    }
    // get char
    uint8_t r = READ_PERI_REG(UART_FIFO_REG(idx));
    // XON/XOFF?
    if ((r == ASCII_XOFF || r == ASCII_XON) && (ser->m_flowControl == FlowControl::Software || ser->m_flowControl == FlowControl::Hardsoft)) {
      ser->m_recvXOFF = (r == ASCII_XOFF);
    } else {
      // add to input queue
      ser->m_rxCallback(ser->m_callbackArgs, r, true);
    }
  }

  // clear interrupt flag
  SET_PERI_REG_MASK(UART_INT_CLR_REG(idx), UART_RXFIFO_FULL_INT_CLR_M);
}


#else  // CONFIG_IDF_TARGET_ESP32


////////////////////////////////////////////////////////////////////////////////////////////////
// ESP32-S3: configuration through the ESP-IDF UART driver functions that don't need the driver installed, own interrupt handler


// interrupts of the received characters: FIFO threshold, or a pause of the line
constexpr uint32_t RXINTR = UART_INTR_RXFIFO_FULL | UART_INTR_RXFIFO_TOUT;

// characters in the RX FIFO that raise an interrupt
constexpr int RXFIFO_THRESHOLD = 16;

// characters in the RX FIFO (128 bytes) that suspend and resume the other side (flow control)
constexpr int RXFIFO_SUSPEND = 80;
constexpr int RXFIFO_RESUME  = 20;


int SerialPort::uartGetRXFIFOCount()
{
  return uart_ll_get_rxfifo_len((uart_dev_t *) m_dev);
}


void SerialPort::uartFlushRXFIFO()
{
  uart_ll_rxfifo_rst((uart_dev_t *) m_dev);
}


void SerialPort::setup(int uartIndex, uint32_t baud, int dataLength, char parity, float stopBits, FlowControl flowControl, bool inverted)
{
  #if FABGL_HAS_USB_SERIALPORT
  if (m_USB)
    return;
  #endif

  auto port = (uart_port_t) uartIndex;

  if (!m_initialized) {
    m_idx = uartIndex;
    m_dev = UART_LL_GET_HW(m_idx);

    // release the ESP-IDF UART driver, if installed on this port
    if (uart_is_driver_installed(port))
      uart_driver_delete(port);

    // enables the UART and selects its clock
    uart_config_t config = { };
    config.baud_rate  = baud;
    config.data_bits  = UART_DATA_8_BITS;
    config.parity     = UART_PARITY_DISABLE;
    config.stop_bits  = UART_STOP_BITS_1;
    config.flow_ctrl  = UART_HW_FLOWCTRL_DISABLE;
    config.source_clk = UART_SCLK_XTAL;
    ESP_ERROR_CHECK( uart_param_config(port, &config) );

    // setup RX interrupt
    auto dev = (uart_dev_t *) m_dev;
    uart_ll_disable_intr_mask(dev, UART_LL_INTR_MASK);
    uart_ll_rxfifo_rst(dev);
    uart_ll_set_rxfifo_full_thr(dev, RXFIFO_THRESHOLD);
    uart_ll_set_rx_tout(dev, 20);           // about two characters
    uart_ll_clr_intsts_mask(dev, UART_LL_INTR_MASK);
    esp_intr_alloc_pinnedToCore(uart_periph_signal[m_idx].irq, 0, uart_isr, this, nullptr, CoreUsage::quietCore());
    uart_ll_ena_intr_mask(dev, RXINTR | UART_INTR_FRAM_ERR | UART_INTR_PARITY_ERR | UART_INTR_RXFIFO_OVF | UART_INTR_BRK_DET);
  }

  m_flowControl = flowControl;
  m_inverted    = inverted;

  // always: setSignals() disconnects the pins from the UART
  uart_set_pin(port, m_txPin != GPIO_UNUSED ? m_txPin : UART_PIN_NO_CHANGE, m_rxPin != GPIO_UNUSED ? m_rxPin : UART_PIN_NO_CHANGE,
               UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
  if (m_rxPin == GPIO_UNUSED)
    esp_rom_gpio_connect_in_signal(GPIO_MATRIX_CONST_ONE_INPUT, UART_PERIPH_SIGNAL(m_idx, SOC_UART_PERIPH_SIGNAL_RX), m_inverted);   // idle line

  if (m_rtsPin != GPIO_UNUSED) {
    if (m_flowControl == FlowControl::Hardware || m_flowControl == FlowControl::Hardsoft) {
      // RTS driven by the UART: the FIFO is too short to wait for the interrupt handler at high baud rates. The handler
      // stops reading the FIFO when the application is not ready, then the UART releases RTS
      uart_set_pin(port, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE, m_rtsPin, UART_PIN_NO_CHANGE);
      uart_set_hw_flow_ctrl(port, UART_HW_FLOWCTRL_RTS, RXFIFO_SUSPEND);
    } else {
      uart_set_hw_flow_ctrl(port, UART_HW_FLOWCTRL_DISABLE, 0);
      configureGPIO(m_rtsPin, GPIO_MODE_OUTPUT);
      setRTSStatus(m_RTSStatus);
    }
  }

  uart_set_line_inverse(port, m_inverted ? UART_SIGNAL_RXD_INV | UART_SIGNAL_TXD_INV : 0);

  setBaud(baud);
  setFrame(dataLength, parity, stopBits);

  m_initialized = true;
}


void SerialPort::setBaud(int value)
{
  #if FABGL_HAS_USB_SERIALPORT
  if (m_USB)
    return;
  #endif
  uart_set_baudrate((uart_port_t) m_idx, value);
}


void SerialPort::setFrame(int dataLength, char parity, float stopBits)
{
  #if FABGL_HAS_USB_SERIALPORT
  if (m_USB)
    return;
  #endif
  auto port = (uart_port_t) m_idx;
  uart_set_word_length(port, (uart_word_length_t) (UART_DATA_5_BITS + iclamp(dataLength, 5, 8) - 5));
  uart_set_parity(port, parity == 'E' ? UART_PARITY_EVEN : (parity == 'O' ? UART_PARITY_ODD : UART_PARITY_DISABLE));
  uart_set_stop_bits(port, stopBits >= 2.0f ? UART_STOP_BITS_2 : (stopBits > 1.0f ? UART_STOP_BITS_1_5 : UART_STOP_BITS_1));
}


// enable/disable RX sending XON/XOFF and/or setting RTS
void SerialPort::flowControl(bool enableRX)
{
  #if FABGL_HAS_USB_SERIALPORT
  if (m_USB)
    return;
  #endif
  auto dev = (uart_dev_t *) m_dev;

  // room for XON, before disabling the interrupts
  if (enableRX && m_sentXOFF && (m_flowControl == FlowControl::Software || m_flowControl == FlowControl::Hardsoft))
    while (uart_ll_get_txfifo_len(dev) == 0)
      ;

  portENTER_CRITICAL_SAFE(&s_flowControlMux);
  bool isrEnabled = uart_ll_get_intr_ena_status(dev) & UART_INTR_RXFIFO_FULL;
  uart_ll_disable_intr_mask(dev, RXINTR);

  if (enableRX) {
    // resume RX
    if (m_sentXOFF) {
      if (m_flowControl == FlowControl::Software || m_flowControl == FlowControl::Hardsoft)
        send(ASCII_XON);
      if (m_flowControl == FlowControl::Hardware || m_flowControl == FlowControl::Hardsoft)
        setRTSStatus(true);            // assert RTS
      isrEnabled = true;
      m_sentXOFF = false;
    }
  } else {
    // suspend RX
    if (!m_sentXOFF) {
      if (m_flowControl == FlowControl::Software || m_flowControl == FlowControl::Hardsoft)
        send(ASCII_XOFF);
      if (m_flowControl == FlowControl::Hardware || m_flowControl == FlowControl::Hardsoft)
        setRTSStatus(false);           // disable RTS
      m_sentXOFF = true;
    }
  }

  if (isrEnabled)
    uart_ll_ena_intr_mask(dev, RXINTR);
  portEXIT_CRITICAL_SAFE(&s_flowControlMux);
}


void SerialPort::send(uint8_t value)
{
  #if FABGL_HAS_USB_SERIALPORT
  if (m_USB) {
    // no computer, or no program reading the port: discard
    if (usb_serial_jtag_is_connected())
      usb_serial_jtag_write_bytes(&value, 1, pdMS_TO_TICKS(20));
    return;
  }
  #endif
  auto dev = (uart_dev_t *) m_dev;
  while (uart_ll_get_txfifo_len(dev) == 0)
    ;
  uart_ll_write_txfifo(dev, &value, 1);
}


void SerialPort::sendBreak(bool value)
{
  #if FABGL_HAS_USB_SERIALPORT
  if (m_USB)
    return;
  #endif
  // TX held low = idle line with the opposite polarity
  auto dev = (uart_dev_t *) m_dev;
  while (!uart_ll_is_tx_idle(dev))
    ;
  uint32_t mask = m_inverted ? UART_SIGNAL_RXD_INV | UART_SIGNAL_TXD_INV : 0;
  uart_set_line_inverse((uart_port_t) m_idx, value ? mask ^ UART_SIGNAL_TXD_INV : mask);
}


void IRAM_ATTR SerialPort::uart_isr(void * arg)
{
  auto ser = (SerialPort*) arg;
  auto dev = (uart_dev_t *) ser->m_dev;

  uint32_t status = uart_ll_get_intsts_mask(dev);
  uart_ll_clr_intsts_mask(dev, status);

  // look for overflow, RX errors or break
  constexpr uint32_t ERRORS = UART_INTR_RXFIFO_OVF | UART_INTR_FRAM_ERR | UART_INTR_PARITY_ERR;
  if (status & (ERRORS | UART_INTR_BRK_DET)) {
    // save (or) states
    ser->m_parityError   |= (status & UART_INTR_PARITY_ERR) != 0;
    ser->m_framingError  |= (status & UART_INTR_FRAM_ERR) != 0;
    ser->m_overflowError |= (status & UART_INTR_RXFIFO_OVF) != 0;
    ser->m_breakDetected |= (status & UART_INTR_BRK_DET) != 0;
    if (ser->m_lineStatusCallback)
      ser->m_lineStatusCallback(ser->m_callbackArgs, ser->m_parityError, ser->m_framingError, ser->m_overflowError, ser->m_breakDetected, true);
    if (status & ERRORS)
      ser->uartFlushRXFIFO();
  }

  // flow control?
  if (ser->m_flowControl != FlowControl::None) {
    // send XOFF/XON or set RTS looking at RX FIFO occupation
    int count = ser->uartGetRXFIFOCount();
    if (count > RXFIFO_SUSPEND)
      ser->flowControl(false); // suspend RX
    else if (count < RXFIFO_RESUME)
      ser->flowControl(true);  // resume RX
  }

  // main receive loop
  while (ser->uartGetRXFIFOCount() != 0) {
    // look for enough room in input queue
    if (ser->m_flowControl != FlowControl::None) {
      portENTER_CRITICAL_ISR(&s_flowControlMux);
      bool ready = ser->m_rxReadyCallback(ser->m_callbackArgs, true);
      if (!ready) {
        ser->flowControl(false);  // suspend RX
        // block further interrupts. When they are enabled again one is needed even for a single character left in the FIFO
        uart_ll_disable_intr_mask(dev, RXINTR);
        uart_ll_set_rxfifo_full_thr(dev, 1);
      }
      portEXIT_CRITICAL_ISR(&s_flowControlMux);
      if (!ready)
        return;
    }
    // get char
    uint8_t r;
    uart_ll_read_rxfifo(dev, &r, 1);
    // XON/XOFF?
    if ((r == ASCII_XOFF || r == ASCII_XON) && (ser->m_flowControl == FlowControl::Software || ser->m_flowControl == FlowControl::Hardsoft)) {
      ser->m_recvXOFF = (r == ASCII_XOFF);
    } else {
      // add to input queue
      ser->m_rxCallback(ser->m_callbackArgs, r, true);
    }
  }
  if (ser->m_flowControl != FlowControl::None)
    uart_ll_set_rxfifo_full_thr(dev, RXFIFO_THRESHOLD);
}


#if FABGL_HAS_USB_SERIALPORT


bool SerialPort::setupUSB()
{
  if (!m_initialized) {
    if (!usb_serial_jtag_is_driver_installed()) {
      usb_serial_jtag_driver_config_t config = { };
      config.rx_buffer_size = 128;
      config.tx_buffer_size = 1024;
      if (usb_serial_jtag_driver_install(&config) != ESP_OK)
        return false;
    }
    // USBTask() reads the FIFO: the interrupt handler of the ESP-IDF driver discards the data when its buffer is full
    usb_serial_jtag_ll_disable_intr_mask(USB_SERIAL_JTAG_INTR_SERIAL_OUT_RECV_PKT);
    m_USB         = true;
    m_flowControl = FlowControl::None;
    if (xTaskCreatePinnedToCore(USBTask, "SerialUSB", 2560, this, 5, nullptr, CoreUsage::quietCore()) != pdPASS)
      return false;
    m_initialized = true;
  }
  return m_USB;
}


void SerialPort::USBTask(void * arg)
{
  auto ser = (SerialPort*) arg;
  uint8_t buffer[64];
  while (true) {
    int count = usb_serial_jtag_ll_rxfifo_data_available() ? usb_serial_jtag_ll_read_rxfifo(buffer, sizeof(buffer)) : 0;
    if (count == 0) {
      vTaskDelay(1);
      continue;
    }
    for (int i = 0; i < count; ++i) {
      // no data is lost: until the FIFO is read again the computer can't send another packet
      while (!ser->m_rxReadyCallback(ser->m_callbackArgs, false))
        vTaskDelay(1);
      ser->m_rxCallback(ser->m_callbackArgs, buffer[i], false);
    }
  }
}


#endif  // FABGL_HAS_USB_SERIALPORT


#endif  // CONFIG_IDF_TARGET_ESP32



////////////////////////////////////////////////////////////////////////////////////////////////
// SerialPortTerminalConnector


SerialPortTerminalConnector::SerialPortTerminalConnector()
  : m_terminal(nullptr),
    m_serialPort(nullptr),
    m_serialPortRXEnabled(true)
{
}


SerialPortTerminalConnector::SerialPortTerminalConnector(SerialPort * serialPort, Terminal * terminal)
  : SerialPortTerminalConnector()
{
  connect(serialPort, terminal);
}


void SerialPortTerminalConnector::connect(SerialPort * serialPort, Terminal * terminal)
{
  m_serialPort = serialPort;
  m_serialPort->setCallbacks(this, rxReadyCallback, rxCallback);
  
  m_terminal = terminal;
  m_terminal->connectKeyboard();
  
  m_terminal->onReceive = [&](uint8_t c) {
    // resume RX?
    if (!m_serialPort->readyToReceive() && m_terminal->availableForWrite())
      m_serialPort->flowControl(true);
  };
  
  m_terminal->onReadyToSend = [&](bool * readyToSend) {
    // suspend/resume TX?
    if (*readyToSend)
      *readyToSend = m_serialPort->readyToSend();
  };
  
  m_terminal->onSend = [&](uint8_t c) {
    m_serialPort->send(c);
  };
}


void SerialPortTerminalConnector::rxCallback(void * args, uint8_t value, bool fromISR)
{
  auto obj = (SerialPortTerminalConnector *) args;
  if (obj->m_serialPortRXEnabled)
    obj->m_terminal->write(value, fromISR);
}


bool SerialPortTerminalConnector::rxReadyCallback(void * args, bool fromISR)
{
  auto obj = (SerialPortTerminalConnector *) args;
  return obj->m_terminal->availableForWrite(fromISR) > 0;
}


} // end of namespace


#endif  // FABGL_HAS_SERIALPORT
