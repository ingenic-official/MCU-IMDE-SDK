"""IMDE banner data — enlarged DOS Rebel wordmark."""
import base64

LOGO_B64 = (
    "IOKWiOKWiOKWiOKWiOKWiCDilojilojilojilojilojiloggICDilojilojilojilojilojilogg"
    "4paI4paI4paI4paI4paI4paI4paI4paI4paI4paIICAg4paI4paI4paI4paI4paI4paI4paI4paI"
    "4paI4paICuKWkeKWkeKWiOKWiOKWiCDilpHilpHilojilojilojilojilojilogg4paI4paI4paI"
    "4paI4paI4paIIOKWkeKWkeKWiOKWiOKWiOKWkeKWkeKWkeKWkeKWiOKWiOKWiCDilpHilpHiloji"
    "lojilojilpHilpHilpHilpHilpHilogKIOKWkeKWiOKWiOKWiCAg4paR4paI4paI4paI4paR4paI"
    "4paI4paI4paI4paI4paR4paI4paI4paIICDilpHilojilojiloggICDilpHilpHilojilojilogg"
    "4paR4paI4paI4paIICDilogg4paRIAog4paR4paI4paI4paIICDilpHilojilojilojilpHilpHi"
    "lojilojilogg4paR4paI4paI4paIICDilpHilojilojiloggICAg4paR4paI4paI4paIIOKWkeKW"
    "iOKWiOKWiOKWiOKWiOKWiCAgIAog4paR4paI4paI4paIICDilpHilojilojilogg4paR4paR4paR"
    "ICDilpHilojilojiloggIOKWkeKWiOKWiOKWiCAgICDilpHilojilojilogg4paR4paI4paI4paI"
    "4paR4paR4paIICAgCiDilpHilojilojiloggIOKWkeKWiOKWiOKWiCAgICAgIOKWkeKWiOKWiOKW"
    "iCAg4paR4paI4paI4paIICAgIOKWiOKWiOKWiCAg4paR4paI4paI4paIIOKWkSAgIOKWiAog4paI"
    "4paI4paI4paI4paIIOKWiOKWiOKWiOKWiOKWiCAgICAg4paI4paI4paI4paI4paIIOKWiOKWiOKW"
    "iOKWiOKWiOKWiOKWiOKWiOKWiOKWiCAgIOKWiOKWiOKWiOKWiOKWiOKWiOKWiOKWiOKWiOKWiAri"
    "lpHilpHilpHilpHilpEg4paR4paR4paR4paR4paRICAgICDilpHilpHilpHilpHilpEg4paR4paR"
    "4paR4paR4paR4paR4paR4paR4paR4paRICAg4paR4paR4paR4paR4paR4paR4paR4paR4paR4paR"
    "IA=="
)


def get_logo() -> str:
    return base64.b64decode(LOGO_B64).decode("utf-8").rstrip("\n")
