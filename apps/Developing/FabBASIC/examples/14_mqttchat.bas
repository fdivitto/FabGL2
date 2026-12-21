' MQTT Chat
' A chat through a public MQTT broker: every board (or PC) running this
' example gets the messages of the others. Set the WiFi network in Tools,
' Options, run the program, choose a name, write and press ENTER. ESC quits.

const BROKER = "test.mosquitto.org"
const CHAT   = "fabbasic/chat"      ' topic of the messages

input "Your name: ", nick
if nick = "" then nick = "guest"
print "Connecting to {BROKER}..."
wifi
mqttwill CHAT, "* {nick} left"      ' the broker sends it if we disappear
mqttconnect BROKER
mqttsubscribe CHAT

msgRows = rows - 2                  ' rows for the messages
width   = columns - 1
dim history[msgRows - 1] as string
dim colors[msgRows - 1]
typed = ""

cls
locate rows - 1, 1
color gray
print left("{CHAT} on {BROKER} - ESC quits" & string(width, "-"), width);
mqttpublish CHAT, "* {nick} joined"
DrawInput

do
  if mqttreceive(20) then AddMessage mqttmessage
  k = inkey
  select case k
    case "ESC"
      exit do
    case "ENTER"
      if typed <> "" then
        mqttpublish CHAT, "{nick}: {typed}"
        typed = ""
        DrawInput
      end if
    case "BACKSPACE"
      if len(typed) > 0 then
        typed = left(typed, len(typed) - 1)
        DrawInput
      end if
    case else
      if k = "SPACE" then k = " "
      if len(k) = 1 and len(typed) < width - 2 then
        typed = typed & k
        DrawInput
      end if
  end select
loop

mqttpublish CHAT, "* {nick} left"
mqttdisconnect
cls


' scrolls the messages up and shows the new one at the bottom
sub AddMessage(text as string)
  for i = 0 to msgRows - 2
    history[i] = history[i + 1]
    colors[i]  = colors[i + 1]
  next
  history[msgRows - 1] = left(text, width)
  if left(text, 1) = "*" then
    colors[msgRows - 1] = brightcyan
  elseif left(text, len(nick) + 1) = nick & ":" then
    colors[msgRows - 1] = brightyellow
  else
    colors[msgRows - 1] = brightwhite
  end if
  for i = 0 to msgRows - 1
    locate i + 1, 1
    color colors[i]
    print history[i]; space(width - len(history[i]));
  next
  DrawInput
end sub

' the line being written, on the last row
sub DrawInput
  locate rows, 1
  color brightgreen
  print "> "; typed; "_"; space(width - len(typed) - 3);
end sub
