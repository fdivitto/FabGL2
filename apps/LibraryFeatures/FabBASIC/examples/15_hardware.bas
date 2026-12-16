' Hardware I/O
' Draws the voltage of an analog input, fades a LED with PWM, reads a button
' and lists the I2C devices. Set the pins of YOUR board below (-1 = not used):
' never use pins taken by the video, the keyboard, the SD card or the audio.

IF CHIPMODEL = "ESP32" THEN
  ADC_PIN = 36          ' analog input (ADC1, free on the TTGO VGA32)
ELSE
  ADC_PIN = -1          ' ESP32-S3: ADC1 is on GPIO 1..10
END IF
LED_PIN    = -1         ' a LED with a resistor to GND
BUTTON_PIN = -1         ' a button to GND (internal pull-up)
I2C_SDA    = -1         ' I2C bus: both pins needed
I2C_SCL    = -1

CLS
COLOR BRIGHTYELLOW
PRINT "Hardware I/O - {CHIPMODEL} {CPUFREQ} MHz - ESC quits"
COLOR BRIGHTWHITE

IF I2C_SDA >= 0 AND I2C_SCL >= 0 THEN
  I2CBEGIN I2C_SDA, I2C_SCL
  devices = I2CSCAN
  IF LEN(devices) = 0 THEN
    PRINT "I2C: no device found"
  ELSE
    PRINT "I2C devices:";
    FOREACH d IN devices
      PRINT " &H"; HEX(d, 2);
    NEXT
    PRINT
  END IF
ELSE
  PRINT "I2C: set I2C_SDA and I2C_SCL to scan the bus"
END IF
IF BUTTON_PIN >= 0 THEN PINMODE BUTTON_PIN, "INPUT_PULLUP"

' voltage graph: 0..3300 mV
top    = 60
bottom = HEIGHT - 24
RECT 0, top - 1, WIDTH - 1, bottom + 1, GRAY
x     = 1
lastY = bottom
duty  = 0
delta = 5
mv    = 0

DO
  IF ADC_PIN >= 0 THEN
    mv = ADCVOLTAGE(ADC_PIN)
    y = bottom - CLAMP(mv, 0, 3300) * (bottom - top) \ 3300
    LINE x, top, x, bottom, BLACK
    LINE x + 1, top, x + 1, bottom, BRIGHTRED    ' cursor
    LINE x - 1, lastY, x, y, BRIGHTGREEN
    lastY = y
    x += 1
    IF x >= WIDTH - 2 THEN
      LINE x, top, x, bottom, BLACK
      x = 1
    END IF
  END IF

  IF LED_PIN >= 0 THEN
    duty += delta
    IF duty >= 100 OR duty <= 0 THEN delta = -delta
    PWM LED_PIN, 1000, duty
  END IF

  LOCATE ROWS, 1
  COLOR BRIGHTCYAN
  status = ""
  IF ADC_PIN >= 0 THEN status &= "GPIO {ADC_PIN}: {mv} mV   "
  IF LED_PIN >= 0 THEN status &= "LED: {duty}%   "
  IF BUTTON_PIN >= 0 THEN
    IF PINREAD(BUTTON_PIN) = 0 THEN status &= "Button: pressed" ELSE status &= "Button: released"
  END IF
  IF status = "" THEN status = "Set the pins at the top of the program"
  PRINT LEFT(status & SPACE(COLUMNS), COLUMNS - 1);
  DELAY 20
LOOP UNTIL INKEY = "ESC"
