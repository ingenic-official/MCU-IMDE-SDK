import gpio
import time

LED = "PB07"
PERIOD_MS = 2000

print("MicroPython PB07 led runner started")
print("led:", gpio.name(LED), gpio.pin(LED))

# EVB pinmux reserves PB07 as BOOT_SEL1; take it over after boot.
gpio.release(LED)
gpio.request(LED, "mp-pb07-led")
gpio.output(LED, 0)

value = 0
count = 0

try:
    while True:
        value = 1 - value
        gpio.set_func(LED, gpio.OUTPUT1 if value else gpio.OUTPUT0)
        count += 1
        print("PB07 blink", count, "output", value, "read", gpio.value(LED))
        time.sleep_ms(PERIOD_MS)
except Exception as exc:
    gpio.set_func(LED, gpio.OUTPUT0)
    gpio.release(LED)
    print("PB07 led runner stopped:", exc)
