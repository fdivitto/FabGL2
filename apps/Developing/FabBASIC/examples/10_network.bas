' Network
' Connects to WiFi, reads a web page and downloads a file to the SD card.
' wifi uses the network configured in the IDE (F7), or wifi "name", "password".

print "Connecting..."
wifi
print "Connected, IP address "; ipaddress
print

url = "https://www.fabglib.org/"
print "GET "; url
page = httpget(url, 8192)
print "HTTP status "; httpstatus; ", "; len(page); " bytes"

' the title of the page
a = instr(page, "<title>")
b = instr(page, "</title>")
if a > 0 and b > a then
  color brightyellow
  print "Title: "; mid(page, a + 7, b - a - 7)
  color brightwhite
end if
print

print "Downloading a file..."
if download("https://www.fabglib.org/downloads/fabgl_logo.png", "fabgl_logo.png") then
  open "fabgl_logo.png" for input as #1
  print "Saved fabgl_logo.png, "; lof(1); " bytes"
  close #1
else
  print "Download failed"
end if
