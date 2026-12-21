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
PRODUCT_SOONG_NAMESPACES += $(PLATFORM_PATH)

$(call inherit-product, $(SRC_TARGET_DIR)/product/full_base.mk)
$(call inherit-product, vendor/brcm/rpi-common/rpi-common-vendor.mk)

PRODUCT_CHARACTERISTICS := tablet,nosdcard

# Overlays
DEVICE_PACKAGE_OVERLAYS += $(PLATFORM_PATH)/overlay

# Audio
# audio.primary.rpi plays on HDMI or the headphone jack (audio.pcm.card and
# audio.pcm.device in system.prop); USB sound cards use audio.usb.default.
PRODUCT_PACKAGES += \
    android.hardware.audio@2.0-service \
    android.hardware.audio@5.0-impl \
    android.hardware.audio.effect@5.0-impl \
    audio.primary.rpi \
    audio.r_submix.default \
    audio.usb.default

PRODUCT_COPY_FILES += \
    $(PLATFORM_PATH)/audio/audio_policy_configuration.xml:$(TARGET_COPY_OUT_VENDOR)/etc/audio_policy_configuration.xml \
    $(PLATFORM_PATH)/audio/primary_audio_policy_configuration.xml:$(TARGET_COPY_OUT_VENDOR)/etc/primary_audio_policy_configuration.xml \
    frameworks/av/services/audiopolicy/config/a2dp_audio_policy_configuration.xml:$(TARGET_COPY_OUT_VENDOR)/etc/a2dp_audio_policy_configuration.xml \
    frameworks/av/services/audiopolicy/config/r_submix_audio_policy_configuration.xml:$(TARGET_COPY_OUT_VENDOR)/etc/r_submix_audio_policy_configuration.xml \
    frameworks/av/services/audiopolicy/config/usb_audio_policy_configuration.xml:$(TARGET_COPY_OUT_VENDOR)/etc/usb_audio_policy_configuration.xml \
    frameworks/av/services/audiopolicy/config/audio_policy_volumes.xml:$(TARGET_COPY_OUT_VENDOR)/etc/audio_policy_volumes.xml \
    frameworks/av/services/audiopolicy/config/default_volume_tables.xml:$(TARGET_COPY_OUT_VENDOR)/etc/default_volume_tables.xml \
    frameworks/av/services/audiopolicy/config/surround_sound_configuration_5_0.xml:$(TARGET_COPY_OUT_VENDOR)/etc/surround_sound_configuration_5_0.xml

# Media
# Codec list for the OMX store (see media/media_codecs.xml)
PRODUCT_COPY_FILES += \
    $(PLATFORM_PATH)/media/media_codecs.xml:$(TARGET_COPY_OUT_VENDOR)/etc/media_codecs.xml

# Camera
# USB (UVC) webcams through the AOSP external camera provider. Without
# /vendor/etc/external_camera_config.xml it keeps its defaults: 640x480 up
# to 30 fps, 1280x720 up to 7.5 and 1920x1080 up to 5, which suits the CPU.
PRODUCT_PACKAGES += \
    android.hardware.camera.provider@2.4-external-service \
    android.hardware.camera.provider@2.4-impl

PRODUCT_COPY_FILES += \
    frameworks/native/data/etc/android.hardware.camera.external.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/android.hardware.camera.external.xml

# Keymaster
# Software implementation; keystore aborts when no keymaster HAL exists.
PRODUCT_PACKAGES += \
    android.hardware.keymaster@3.0-impl \
    android.hardware.keymaster@3.0-service

# Permissions
# The Go profile (go_handheld_core_hardware.xml) leaves out app widgets, which
# Trebuchet needs; Ethernet and USB host start EthernetService and UsbHostManager.
PRODUCT_COPY_FILES += \
    frameworks/native/data/etc/android.software.app_widgets.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/android.software.app_widgets.xml \
    frameworks/native/data/etc/android.hardware.ethernet.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/android.hardware.ethernet.xml \
    frameworks/native/data/etc/android.hardware.usb.host.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/android.hardware.usb.host.xml \
    $(PLATFORM_PATH)/permissions/rpi_unavailable_features.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/rpi_unavailable_features.xml

# Wi-Fi
# No vendor Wi-Fi HAL: Android 10 then uses wlan0 (wifi.interface) directly,
# with brcmfmac and wpa_supplicant over HIDL. The hotspot runs hostapd on the
# same wlan0, so the Wi-Fi client stops while it is on.
PRODUCT_PACKAGES += \
    hostapd \
    wpa_supplicant

PRODUCT_COPY_FILES += \
    frameworks/native/data/etc/android.hardware.wifi.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/android.hardware.wifi.xml \
    $(PLATFORM_PATH)/wifi/wpa_supplicant.conf:$(TARGET_COPY_OUT_VENDOR)/etc/wifi/wpa_supplicant.conf \
    $(PLATFORM_PATH)/wifi/wpa_supplicant_overlay.conf:$(TARGET_COPY_OUT_VENDOR)/etc/wifi/wpa_supplicant_overlay.conf

# Keep the TV in landscape when an app asks for portrait (see the file)
PRODUCT_COPY_FILES += \
    $(PLATFORM_PATH)/display/display_settings.xml:$(TARGET_COPY_OUT_VENDOR)/etc/display_settings.xml

# Keyboard function keys as Android buttons (see the file)
PRODUCT_COPY_FILES += \
    $(PLATFORM_PATH)/keylayout/Generic.kl:$(TARGET_COPY_OUT_VENDOR)/usr/keylayout/Generic.kl

# Hotspot clients: best effort instead of the priority that upstream
# DSCP marks would give their downloads (see the script).
PRODUCT_COPY_FILES += \
    $(PLATFORM_PATH)/wifi/oem-iptables-init.sh:$(TARGET_COPY_OUT_SYSTEM)/bin/oem-iptables-init.sh

# SSH server for debuggable builds, off until it is switched on in
# Developer options
ifneq ($(TARGET_BUILD_VARIANT),user)
PRODUCT_COPY_FILES += \
    $(PLATFORM_PATH)/ssh/sshd.rc:$(TARGET_COPY_OUT_SYSTEM)/etc/init/sshd.rc
endif

# init.d, as LineageOS had it up to 16.0: scripts in /system/etc/init.d,
# and /data/local/userinit.sh through 90userinit, run as root at boot.
# Debuggable builds only, like su
ifneq ($(TARGET_BUILD_VARIANT),user)
PRODUCT_COPY_FILES += \
    $(PLATFORM_PATH)/initd/sysinit:$(TARGET_COPY_OUT_SYSTEM)/bin/sysinit \
    $(PLATFORM_PATH)/initd/sysinit.rc:$(TARGET_COPY_OUT_SYSTEM)/etc/init/sysinit.rc \
    $(PLATFORM_PATH)/initd/00banner:$(TARGET_COPY_OUT_SYSTEM)/etc/init.d/00banner \
    $(PLATFORM_PATH)/initd/90userinit:$(TARGET_COPY_OUT_SYSTEM)/etc/init.d/90userinit
endif

# Root access from Developer options: Lineage's su with its daemon, for
# debuggable builds
ifneq ($(TARGET_BUILD_VARIANT),user)
PRODUCT_PACKAGES += \
    lineage-su
endif
