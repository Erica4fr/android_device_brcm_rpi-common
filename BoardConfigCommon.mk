#
# Copyright (C) 2020 The LineageOS Project
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#      http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.
#

PLATFORM_PATH := device/brcm/rpi-common

# Platform
TARGET_NO_BOOTLOADER := true
TARGET_NO_RECOVERY := true

TARGET_BOARD_PLATFORM := rpi

# Binder
TARGET_USES_64_BIT_BINDER := true

# Manifest
DEVICE_MANIFEST_FILE := $(PLATFORM_PATH)/manifest.xml

# Partition sizes
BOARD_FLASH_BLOCK_SIZE := 4096
BOARD_SYSTEMIMAGE_PARTITION_SIZE := 1610612736 # 1536M
BOARD_USERDATAIMAGE_PARTITION_SIZE := 134217728 # 128M
BOARD_VENDORIMAGE_PARTITION_SIZE := 268435456 # 256M
BOARD_VENDORIMAGE_FILE_SYSTEM_TYPE := ext4
BOARD_USES_VENDORIMAGE := true
TARGET_COPY_OUT_VENDOR := vendor
TARGET_USERIMAGES_SPARSE_EXT_DISABLED := true
TARGET_USERIMAGES_USE_EXT4 := true

# Root
# Mount point for the boot partition, which the android-sdcard and
# android-usb overlays mount in first stage init
BOARD_ROOT_EXTRA_FOLDERS := boot

# SELinux
BOARD_SEPOLICY_DIRS += $(PLATFORM_PATH)/sepolicy

# VNDK
# Full VNDK. Same-process HALs (the graphics mapper and gralloc) that the
# media.swcodec APEX loads need their dependencies in /system/lib/vndk-sp-29,
# which a VNDK-lite build doesn't install; without them video can't play.
BOARD_VNDK_VERSION := current

# Properties
TARGET_SYSTEM_PROP += $(PLATFORM_PATH)/system.prop

# File modes the system image needs beyond AOSP's (see the file)
TARGET_FS_CONFIG_GEN += $(PLATFORM_PATH)/config.fs

# Audio
# Android 10 dropped the legacy audio_policy.conf format
USE_XML_AUDIO_POLICY_CONF := 1

# Wi-Fi
# brcmfmac (nl80211) without a vendor Wi-Fi HAL or driver command library
BOARD_HOSTAPD_DRIVER := NL80211
BOARD_WPA_SUPPLICANT_DRIVER := NL80211
WPA_SUPPLICANT_VERSION := VER_0_8_X
