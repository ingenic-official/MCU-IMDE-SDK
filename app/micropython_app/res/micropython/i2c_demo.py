import i2c
import time

BUS = 2
ADDR = 0x5d

print("MicroPython I2C demo started")
print("scan bus", BUS)

devices = i2c.scan(BUS)
print("devices:", [hex(addr) for addr in devices])

if ADDR in devices:
    print("device found:", hex(ADDR))

    data = i2c.read_reg(BUS, ADDR, 0x00, 1)
    print("reg[0x00] =", hex(data[0]))

    # Change register address and value according to the real device datasheet.
    # i2c.write_reg(BUS, ADDR, 0x01, bytes([0x80]))
else:
    print("device not found:", hex(ADDR))

while True:
    time.sleep_ms(1000)
