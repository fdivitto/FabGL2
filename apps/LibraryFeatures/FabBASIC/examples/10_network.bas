' Network
' Connects to WiFi, reads a web page and downloads a file to the SD card.
' WIFI uses the network configured in the IDE (F7), or WIFI "name", "password".

PRINT "Connecting..."
WIFI
PRINT "Connected, IP address "; IPADDRESS
PRINT

url = "https://www.fabglib.org/"
PRINT "GET "; url
page = HTTPGET(url, 8192)
PRINT "HTTP status "; HTTPSTATUS; ", "; LEN(page); " bytes"

' the title of the page
a = INSTR(page, "<title>")
b = INSTR(page, "</title>")
IF a > 0 AND b > a THEN
  COLOR BRIGHTYELLOW
  PRINT "Title: "; MID(page, a + 7, b - a - 7)
  COLOR BRIGHTWHITE
END IF
PRINT

PRINT "Downloading a file..."
IF DOWNLOAD("https://www.fabglib.org/downloads/fabgl_logo.png", "fabgl_logo.png") THEN
  OPEN "fabgl_logo.png" FOR INPUT AS #1
  PRINT "Saved fabgl_logo.png, "; LOF(1); " bytes"
  CLOSE #1
ELSE
  PRINT "Download failed"
END IF
