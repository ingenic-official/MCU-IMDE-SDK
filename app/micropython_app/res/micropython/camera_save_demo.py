import imvf
import time

CAMERA_INDEX = 1
DROP_FRAMES = 2
SAVE_DIR = "/mmcblk0p0"

print("MicroPython camera save demo started")
print("camera index:", CAMERA_INDEX)
print("save dir:", SAVE_DIR)

cam = imvf.Camera(CAMERA_INDEX)
frame = None

try:
    cam.start()
    time.sleep_ms(100)

    info = cam.info()
    print("camera info:", info)

    for i in range(DROP_FRAMES):
        frame = cam.read()
        print("drop frame:", i, "sequence:", frame.sequence())
        frame.release()
        frame = None

    frame = cam.read()
    path = "%s/cam%d_%dx%d_fmt%d_seq%d.raw" % (
        SAVE_DIR,
        CAMERA_INDEX,
        frame.width(),
        frame.height(),
        frame.format(),
        frame.sequence(),
    )

    print("saving:", path)

    with open(path, "wb") as f:
        written = f.write(frame)
        f.flush()

    print("saved:", written, "bytes")

    frame.release()
    frame = None

except Exception as exc:
    print("camera save demo failed:", exc)

finally:
    if frame is not None:
        frame.release()

    try:
        cam.stop()
    except Exception as exc:
        print("camera stop failed:", exc)

    try:
        cam.close()
    except Exception as exc:
        print("camera close failed:", exc)

print("MicroPython camera save demo finished")
