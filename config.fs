# Scripts in /system/etc/init.d have to be executable for sysinit to run
# them. LineageOS gave them this mode in its system/core up to 16.0.
[system/etc/init.d/*]
mode: 0755
user: AID_ROOT
group: AID_SHELL
caps: 0
