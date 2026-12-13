#!/bin/bash
# Phone side, run by launchd at boot (job com.surya.netboot, installed by
# tools/surya-netboot-install.py): default route over the USB link and the
# DNS servers published to configd (suryanet). Retries for up to 5 minutes,
# because configd and the USB link come up at different times. Log: /var/root/netboot.log
exec >>/var/root/netboot.log 2>&1
echo "$(date) surya-netboot start"
named=
for i in $(seq 1 60); do
	# wifid waits for configd's InterfaceNamer, which does not run here, to say IOKit is quiet. Needs no USB link.
	[ -n "$named" ] || { /var/root/bin/sweet-ifnamer && named=1; }
	/var/root/bin/route -n add default 192.168.7.1 >/dev/null 2>&1
	if /var/root/bin/route -n get default 2>/dev/null | grep -q 192.168.7.1 &&
	   /var/root/bin/suryanet >/dev/null 2>&1 && [ -n "$named" ]; then
		echo "$(date) route + DNS set (try $i)"
		break
	fi
	sleep 5
done
# Stay running: publish en0 to configd whenever the Wi-Fi driver has a lease (sunfish's sweet-wlan).
exec /var/root/bin/sweet-wlan --monitor
