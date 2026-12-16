' Web Server
' A web page served by the board: its form writes messages on the screen.
' Set the WiFi network in Tools, Options, run the program and open the address
' shown on the screen with a browser on the same network. ESC stops it.

colorNames  = ["White", "Red", "Green", "Yellow", "Cyan"]
colorValues = [BRIGHTWHITE, BRIGHTRED, BRIGHTGREEN, BRIGHTYELLOW, BRIGHTCYAN]
visits   = 0
messages = 0

PRINT "Connecting..."
WIFI
WEBSTART 80
CLS
COLOR BRIGHTYELLOW
PRINT "FabBASIC web server"
COLOR BRIGHTWHITE
PRINT "Open http://{IPADDRESS}/ with a browser, ESC stops the server"
PRINT

DO
  IF WEBREQUEST(100) THEN
    visits += 1
    SELECT CASE WEBPATH
      CASE "/"
        IF WEBPARAM("sent") = "1" THEN
          WEBRESPOND Page("Message sent to the screen.")
        ELSE
          WEBRESPOND Page("Write a message and choose its color.")
        END IF
      CASE "/send"
        ' the form uses POST: WEBPARAM reads the fields of the form too
        msg = TRIM(WEBPARAM("msg"))
        IF msg <> "" THEN
          COLOR colorValues(CLAMP(VAL(WEBPARAM("color")), 0, 4))
          PRINT "{TIME} {WEBCLIENT}: {msg}"
          COLOR BRIGHTWHITE
          messages += 1
        END IF
        ' back to the page (reloading it doesn't send the form again)
        WEBREDIRECT "/?sent=1"
      CASE "/status"
        WEBRESPOND "{{""visits"": {visits}, ""messages"": {messages}, ""time"": ""{TIME}""}}", 200, "application/json"
      ' other paths (e.g. /favicon.ico) are not answered: the server sends "404 Not Found"
    END SELECT
  END IF
LOOP UNTIL INKEY = "ESC"

WEBSTOP
PRINT "Server stopped"


' the HTML page: {{ and }} are the braces of the CSS
FUNCTION Page(note AS STRING) AS STRING
  LOCAL options AS STRING = ""
  FOR i = 0 TO UBOUND(colorNames)
    options &= "<option value='{i}'>{colorNames(i)}</option>"
  NEXT
  RETURN "<!DOCTYPE html><html><head><meta charset='utf-8'>" & _
         "<meta name='viewport' content='width=device-width, initial-scale=1'><title>FabBASIC</title>" & _
         "<style>body {{ font-family: sans-serif; margin: 2em }} input, select, button {{ font-size: 1em }}</style>" & _
         "</head><body><h1>FabBASIC web server</h1><p>{note}</p>" & _
         "<form method='post' action='/send'><input name='msg' placeholder='Message' autofocus> " & _
         "<select name='color'>{options}</select> <button>Send</button></form>" & _
         "<p>Visits: {visits}, messages: {messages}. <a href='/status'>Status (JSON)</a></p></body></html>"
END FUNCTION
