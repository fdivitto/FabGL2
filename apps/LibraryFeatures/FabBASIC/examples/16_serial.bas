' Serial Terminal
' Sends what you type on a UART and shows what arrives.
' Set the pins of YOUR board below. Without another device, connect
' TX to RX with a wire: every line you send comes back.

PORT    = 1             ' UART 1 or 2 (0 is the console)
BAUD    = 115200
TX_PIN  = -1            ' free GPIO numbers of your board
RX_PIN  = -1

CLS
COLOR BRIGHTYELLOW
PRINT "Serial Terminal - UART {PORT}, {BAUD} baud - ESC quits"
IF TX_PIN < 0 OR RX_PIN < 0 THEN
  COLOR BRIGHTRED
  PRINT "Set TX_PIN and RX_PIN at the top of the program."
  END
END IF
UARTBEGIN PORT, BAUD, TX_PIN, RX_PIN, "8N1"
COLOR BRIGHTWHITE
PRINT "Type a line and press ENTER."
PRINT

msg = ""
DO
  ' received data, shown in green
  s = UARTREAD(PORT)
  IF s <> "" THEN
    COLOR BRIGHTGREEN
    PRINT s;
    COLOR BRIGHTWHITE
  END IF
  ' keys: a line is sent with ENTER
  k = INKEY
  SELECT CASE k
    CASE "ESC"
      EXIT DO
    CASE "ENTER"
      PRINT
      UARTPRINT PORT, msg
      msg = ""
    CASE "BACKSPACE"
      IF LEN(msg) > 0 THEN
        msg = LEFT(msg, LEN(msg) - 1)
        IF POS > 1 THEN             ' erases the last character
          LOCATE CSRLIN, POS - 1
          PRINT " ";
          LOCATE CSRLIN, POS - 1
        END IF
      END IF
    CASE ELSE
      IF LEN(k) = 1 THEN
        msg &= k
        PRINT k;
      END IF
  END SELECT
  DELAY 10
LOOP
UARTEND PORT
