import imvf
import time

CAMERA_INDEX = 1
SAVE_DIR = "/mmcblk0p0"


def save_frame(name, frame):
    path = "%s/cam%d_%s_%dx%d.raw" % (
        SAVE_DIR, CAMERA_INDEX, name, frame.width(), frame.height()
    )
    with open(path, "wb") as f:
        written = f.write(frame)
        f.flush()
    if written != frame.size():
        raise OSError("incomplete frame write")
    print("saved:", path, written, "bytes")


cam = None
raw = None
rotated = None
output = None

print("MicroPython IMVF image processing demo started")
try:
    cam = imvf.Camera(CAMERA_INDEX)
    cam.start()
    time.sleep_ms(100)
    print("camera info:", cam.info())
    for i in range(2):
        raw = cam.read()
        raw.release()
        raw = None
    raw = cam.read()
    # Frame owns its copy, so capture resources can be released before processing.
    cam.close()
    cam = None
    save_frame("raw", raw)

    output = imvf.scaler(raw, 320, 240)
    save_frame("scaled", output)
    output.release()
    output = None

    rotated = imvf.i2d(raw, 90)
    save_frame("i2d90", rotated)
    raw.release()
    raw = None

    output = imvf.scaler(rotated, 240, 320)
    save_frame("i2d90_scaled", output)
finally:
    for frame in (output, rotated, raw):
        if frame is not None:
            frame.release()
    if cam is not None:
        cam.close()

print("MicroPython IMVF image processing demo finished")
