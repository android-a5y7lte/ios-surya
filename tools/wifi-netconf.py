#!/usr/bin/env python3
"""Write /fw/wlan/net.conf on the phone for the wlanprobe=7 join (patches 0204/0205).

Run on the PC while iOS is up with USB networking. Asks for the network name and
passphrase, derives the WPA2 PMK here and sends only the name and the PMK over ssh.
The passphrase is not stored, printed or passed on a command line.
"""
import getpass
import hashlib
import subprocess
import sys

ssid = input("Network name (exact): ").encode()
if not 0 < len(ssid) <= 32:
    sys.exit("The name must be 1 to 32 bytes.")
passphrase = getpass.getpass("Passphrase (not shown): ").encode()
if not 8 <= len(passphrase) <= 63:
    sys.exit("A WPA2 passphrase is 8 to 63 characters.")
pmk = hashlib.pbkdf2_hmac("sha1", passphrase, ssid, 4096, 32)
# The driver refuses a file under 70 bytes, so short names are padded with newlines.
conf = (ssid + b"\n" + pmk.hex().encode() + b"\n").ljust(70, b"\n")
remote = ("umask 077 && cat > /fw/wlan/net.conf.new && "
          "mv /fw/wlan/net.conf.new /fw/wlan/net.conf && echo NETCONF-OK")
sys.exit(subprocess.run(["ssh", "root@192.168.7.2", remote], input=conf).returncode)
