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

# Downloads to hotspot clients, which Android 10 always puts on
# 192.168.43.0/24, are shaped to 34 Mbit/s, just under what the link
# carries. The firmware then never builds a queue of its own and the
# queue sits in fq_codel, which keeps it short: with a download running,
# the ping to the device stays around 10-20 ms instead of about 30.
# Everything else on wlan0 goes through a class with no limit.
if tc qdisc replace dev wlan0 root handle 1: htb default 20; then
	tc class add dev wlan0 parent 1: classid 1:10 htb rate 34mbit ceil 34mbit
	tc class add dev wlan0 parent 1: classid 1:20 htb rate 1000mbit
	tc qdisc add dev wlan0 parent 1:10 fq_codel
	tc qdisc add dev wlan0 parent 1:20 fq_codel
	tc filter add dev wlan0 parent 1: protocol ip u32 \
		match ip dst 192.168.43.0/24 flowid 1:10
fi
