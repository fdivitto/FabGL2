' Hardware I/O
' Draws the voltage of an analog input, fades a LED with PWM, reads a button
' and lists the I2C devices. Set the pins of YOUR board below (-1 = not used):
' never use pins taken by the video, the keyboard, the SD card or the audio.

if chipmodel = "ESP32" then
  ADC_PIN = 36          ' analog input (ADC1, free on the TTGO VGA32)
else
  ADC_PIN = -1          ' ESP32-S3: ADC1 is on GPIO 1..10
end if
LED_PIN    = -1         ' a LED with a resistor to GND
BUTTON_PIN = -1         ' a button to GND (internal pull-up)
I2C_SDA    = -1         ' I2C bus: both pins needed
I2C_SCL    = -1

cls
color brightyellow
print "Hardware I/O - {chipmodel} {cpufreq} MHz - ESC quits"
color brightwhite

if I2C_SDA >= 0 and I2C_SCL >= 0 then
  i2cbegin I2C_SDA, I2C_SCL
  devices = i2cscan
  if len(devices) = 0 then
    print "I2C: no device found"
  else
    print "I2C devices:";
    foreach d in devices
      print " &H"; hex(d, 2);
    next
    print
  end if
else
  print "I2C: set I2C_SDA and I2C_SCL to scan the bus"
end if
if BUTTON_PIN >= 0 then pinmode BUTTON_PIN, "INPUT_PULLUP"

' voltage graph: 0..3300 mV
top    = 60
bottom = height - 24
rect 0, top - 1, width - 1, bottom + 1, gray
x     = 1
lastY = bottom
duty  = 0
delta = 5
mv    = 0

do
  if ADC_PIN >= 0 then
    mv = adcvoltage(ADC_PIN)
    y = bottom - clamp(mv, 0, 3300) * (bottom - top) \ 3300
    line x, top, x, bottom, black
    line x + 1, top, x + 1, bottom, brightred    ' cursor
    line x - 1, lastY, x, y, brightgreen
    lastY = y
    x += 1
    if x >= width - 2 then
      line x, top, x, bottom, black
      x = 1
    end if
  end if

  if LED_PIN >= 0 then
    duty += delta
    if duty >= 100 or duty <= 0 then delta = -delta
    pwm LED_PIN, 1000, duty
  end if

  locate rows, 1
  color brightcyan
  status = ""
  if ADC_PIN >= 0 then status &= "GPIO {ADC_PIN}: {mv} mV   "
  if LED_PIN >= 0 then status &= "LED: {duty}%   "
  if BUTTON_PIN >= 0 then
    if pinread(BUTTON_PIN) = 0 then status &= "Button: pressed" else status &= "Button: released"
  end if
  if status = "" then status = "Set the pins at the top of the program"
  print left(status & space(columns), columns - 1);
  delay 20
loop until inkey = "ESC"
