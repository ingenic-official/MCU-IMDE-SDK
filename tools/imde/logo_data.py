"""IMDE logo data — embedded as base64 to avoid external files."""
import base64

LOGO_B64 = (
    "ICDilojilojilojilojilojilojilojilojilojiloggIOKWiOKWiOKVl+KWiOKWiOKWiOKVlyAg"
    "IOKWiOKWiOKWiOKVl+KWiOKWiOKWiOKWiOKWiOKWiOKVlyDilojilojilojilojilojilojilojilZcKICDilojilojilojilojilojilojilojilojilojilogg"
    "IOKWiOKWiOKVkeKWiOKWiOKWiOKWiOKVlyDilojilojilojilojilZHilojilojilZTilZDilZDilojilojilZfilojilojilZTilZDilZDilZDilZDilZ0KICAgICAg"
    "ICDilojilojilojiloggIOKWiOKWiOKVkeKWiOKWiOKVlOKWiOKWiOKWiOKWiOKVlOKWiOKWiOKVkeKWiOKWiOKVkSAg4paI4paI4pWR4paI4paI4paI4paI4paI4pWX"
    "CiAg4paI4paI4paI4paIICDilojilojilojiloggIOKWiOKWiOKVkeKWiOKWiOKVkeKVmuKWiOKWiOKVlOKVneKWiOKWiOKVkeKWiOKWiOKVkSAg"
    "4paI4paI4pWR4paI4paI4pWU4pWQ4pWQ4pWdCiAg4paI4paI4paI4paIICDilojilojilojiloggIOKWiOKWiOKVkeKWiOKWiOKVkSDilZrilZDilZ0g"
    "4paI4paI4pWR4paI4paI4paI4paI4paI4paI4pWU4pWd4paI4paI4paI4paI4paI4paI4paI4pWXCiAgICAgICAgICAgICAg"
    "4pWa4pWQ4pWd4pWa4pWQ4pWdICAgICDilZrilZDilZ3ilZrilZDilZDilZDilZDilZDilZ0g4pWa4pWQ4pWQ4pWQ4pWQ4pWQ4pWQ4pWd"
    "CiAgICAgICAgICBJbmdlbmljIE1DVSBEZXYgRW52aXJvbm1lbnQK"
)


def get_logo() -> str:
    return base64.b64decode(LOGO_B64).decode("utf-8").rstrip("\n")
