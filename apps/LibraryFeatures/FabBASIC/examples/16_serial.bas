' Serial Terminal
' Sends what you type on a UART and shows what arrives.
' Set the pins of YOUR board below. Without another device, connect
' TX to RX with a wire: every line you send comes back.

PORT    = 1             ' UART 1 or 2 (0 is the console)
BAUD    = 115200
TX_PIN  = -1            ' free GPIO numbers of your board
RX_PIN  = -1

cls
color brightyellow
print "Serial Terminal - UART {PORT}, {BAUD} baud - ESC quits"
if TX_PIN < 0 or RX_PIN < 0 then
  color brightred
  print "Set TX_PIN and RX_PIN at the top of the program."
  end
end if
uartbegin PORT, BAUD, TX_PIN, RX_PIN, "8N1"
color brightwhite
print "Type a line and press ENTER."
print

msg = ""
do
  ' received data, shown in green
  s = uartread(PORT)
  if s <> "" then
    color brightgreen
    print s;
    color brightwhite
  end if
  ' keys: a line is sent with ENTER
  k = inkey
  select case k
    case "ESC"
      exit do
    case "ENTER"
      print
      uartprint PORT, msg
      msg = ""
    case "BACKSPACE"
      if len(msg) > 0 then
        msg = left(msg, len(msg) - 1)
        if pos > 1 then             ' erases the last character
          locate csrlin, pos - 1
          print " ";
          locate csrlin, pos - 1
        end if
      end if
    case else
      if len(k) = 1 then
        msg &= k
        print k;
      end if
  end select
  delay 10
loop
uartend PORT
