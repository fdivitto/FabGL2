' Web Server
' A web page served by the board: its form writes messages on the screen.
' Set the WiFi network in Tools, Options, run the program and open the address
' shown on the screen with a browser on the same network. ESC stops it.

colorNames  = ["White", "Red", "Green", "Yellow", "Cyan"]
colorValues = [brightwhite, brightred, brightgreen, brightyellow, brightcyan]
visits   = 0
messages = 0

print "Connecting..."
wifi
webstart 80
cls
color brightyellow
print "FabBASIC web server"
color brightwhite
print "Open http://{ipaddress}/ with a browser, ESC stops the server"
print

do
  if webrequest(100) then
    visits += 1
    select case webpath
      case "/"
        if webparam("sent") = "1" then
          webrespond Page("Message sent to the screen.")
        else
          webrespond Page("Write a message and choose its color.")
        end if
      case "/send"
        ' the form uses POST: webparam reads the fields of the form too
        msg = trim(webparam("msg"))
        if msg <> "" then
          color colorValues[clamp(val(webparam("color")), 0, 4)]
          print "{time} {webclient}: {msg}"
          color brightwhite
          messages += 1
        end if
        ' back to the page (reloading it doesn't send the form again)
        webredirect "/?sent=1"
      case "/status"
        webrespond "{{""visits"": {visits}, ""messages"": {messages}, ""time"": ""{time}""}}", 200, "application/json"
      ' other paths (e.g. /favicon.ico) are not answered: the server sends "404 Not Found"
    end select
  end if
loop until inkey = "ESC"

webstop
print "Server stopped"


' the HTML page: {{ and }} are the braces of the CSS
function Page(note as string) as string
  local options as string = ""
  for i = 0 to ubound(colorNames)
    options &= "<option value='{i}'>{colorNames[i]}</option>"
  next
  return "<!DOCTYPE html><html><head><meta charset='utf-8'>" & _
         "<meta name='viewport' content='width=device-width, initial-scale=1'><title>FabBASIC</title>" & _
         "<style>body {{ font-family: sans-serif; margin: 2em }} input, select, button {{ font-size: 1em }}</style>" & _
         "</head><body><h1>FabBASIC web server</h1><p>{note}</p>" & _
         "<form method='post' action='/send'><input name='msg' placeholder='Message' autofocus> " & _
         "<select name='color'>{options}</select> <button>Send</button></form>" & _
         "<p>Visits: {visits}, messages: {messages}. <a href='/status'>Status (JSON)</a></p></body></html>"
end function
