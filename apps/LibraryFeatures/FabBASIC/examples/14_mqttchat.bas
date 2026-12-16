' MQTT Chat
' A chat through a public MQTT broker: every board (or PC) running this
' example gets the messages of the others. Set the WiFi network in Tools,
' Options, run the program, choose a name, write and press ENTER. ESC quits.

CONST BROKER = "test.mosquitto.org"
CONST CHAT   = "fabbasic/chat"      ' topic of the messages

INPUT "Your name: ", nick
IF nick = "" THEN nick = "guest"
PRINT "Connecting to {BROKER}..."
WIFI
MQTTWILL CHAT, "* {nick} left"      ' the broker sends it if we disappear
MQTTCONNECT BROKER
MQTTSUBSCRIBE CHAT

msgRows = ROWS - 2                  ' rows for the messages
width   = COLUMNS - 1
DIM history(msgRows - 1) AS STRING
DIM colors(msgRows - 1)
typed = ""

CLS
LOCATE ROWS - 1, 1
COLOR GRAY
PRINT LEFT("{CHAT} on {BROKER} - ESC quits" & STRING(width, "-"), width);
MQTTPUBLISH CHAT, "* {nick} joined"
DrawInput

DO
  IF MQTTRECEIVE(20) THEN AddMessage MQTTMESSAGE
  k = INKEY
  SELECT CASE k
    CASE "ESC"
      EXIT DO
    CASE "ENTER"
      IF typed <> "" THEN
        MQTTPUBLISH CHAT, "{nick}: {typed}"
        typed = ""
        DrawInput
      END IF
    CASE "BACKSPACE"
      IF LEN(typed) > 0 THEN
        typed = LEFT(typed, LEN(typed) - 1)
        DrawInput
      END IF
    CASE ELSE
      IF k = "SPACE" THEN k = " "
      IF LEN(k) = 1 AND LEN(typed) < width - 2 THEN
        typed = typed & k
        DrawInput
      END IF
  END SELECT
LOOP

MQTTPUBLISH CHAT, "* {nick} left"
MQTTDISCONNECT
CLS


' scrolls the messages up and shows the new one at the bottom
SUB AddMessage(text AS STRING)
  FOR i = 0 TO msgRows - 2
    history(i) = history(i + 1)
    colors(i)  = colors(i + 1)
  NEXT
  history(msgRows - 1) = LEFT(text, width)
  IF LEFT(text, 1) = "*" THEN
    colors(msgRows - 1) = BRIGHTCYAN
  ELSEIF LEFT(text, LEN(nick) + 1) = nick & ":" THEN
    colors(msgRows - 1) = BRIGHTYELLOW
  ELSE
    colors(msgRows - 1) = BRIGHTWHITE
  END IF
  FOR i = 0 TO msgRows - 1
    LOCATE i + 1, 1
    COLOR colors(i)
    PRINT history(i); SPACE(width - LEN(history(i)));
  NEXT
  DrawInput
END SUB

' the line being written, on the last row
SUB DrawInput
  LOCATE ROWS, 1
  COLOR BRIGHTGREEN
  PRINT "> "; typed; "_"; SPACE(width - LEN(typed) - 3);
END SUB
