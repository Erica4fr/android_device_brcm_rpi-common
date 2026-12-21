#!/system/bin/sh
#
# netd runs this script at startup, right after it (re)creates the oem_*
# chains (system/netd/server/oem_iptables_hook.cpp), so the rules below
# are added once per netd start.
#
# Traffic forwarded to Wi-Fi hotspot clients goes out best effort (802.1d
# priority 3). Otherwise DSCP marks set upstream pick its Wi-Fi access
# category: for IPv4, ip_forward() turns the TOS byte into skb->priority
# (AF41, tos 0x88, becomes TC_PRIO_BULK = 2), and brcmfmac keeps any
# priority from 1 to 7, so the download lands in the background queue.
#
# --ctdir REPLY matches the replies of connections the clients opened,
# which is what reaches them through the hotspot. Connections opened on
# the device itself keep their priority.

for ipt in iptables ip6tables; do
	$ipt -w -t mangle -A oem_mangle_post -o wlan+ -m conntrack --ctdir REPLY \
		-j CLASSIFY --set-class 0:3 || exit 1
done
