/*
 * SPDX-FileCopyrightText: 2026 Avery Levitt
 *
 * SPDX-License-Identifier: MIT
 */

/**
 * @file uac2_desc.c
 * @brief USB Audio Class 2.0 descriptor parser
 */

#include <string.h>
#include "usb/uac2_desc.h"
#include "usb/usb_helpers.h"
#include "esp_log.h"

static const char *TAG = "uac2-desc";

// ── Terminal type strings ───────────────────────────────────────────

const char *uac2_terminal_type_str(uint16_t terminal_type)
{
    switch (terminal_type) {
    case 0x0100: return "USB Undefined";
    case 0x0101: return "USB Streaming";
    case 0x01FF: return "USB Vendor";
    case 0x0200: return "Input Undefined";
    case 0x0201: return "Microphone";
    case 0x0202: return "Desktop Microphone";
    case 0x0203: return "Personal Microphone";
    case 0x0204: return "Omni Microphone";
    case 0x0205: return "Microphone Array";
    case 0x0206: return "Proc Microphone Array";
    case 0x0300: return "Output Undefined";
    case 0x0301: return "Speaker";
    case 0x0302: return "Headphones";
    case 0x0303: return "Head Mounted Display";
    case 0x0304: return "Desktop Speaker";
    case 0x0305: return "Room Speaker";
    case 0x0306: return "Comm Speaker";
    case 0x0307: return "LFE Speaker";
    default:     return "Unknown";
    }
}

static const char *clock_type_str(uint8_t attr)
{
    switch (attr & 0x03) {
    case 0: return "External";
    case 1: return "Internal Fixed";
    case 2: return "Internal Variable";
    case 3: return "Internal Programmable";
    default: return "Unknown";
    }
}

// ── Helpers for reading unaligned little-endian values ───────────────

static inline uint16_t read_u16(const uint8_t *p)
{
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static inline uint32_t read_u32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

// ── AC descriptor parsing ───────────────────────────────────────────

static void parse_ac_header(const uint8_t *desc, uac2_device_info_t *info)
{
    if (desc[0] < 9) return;  // UAC2 AC header minimum
    info->bcdADC = read_u16(&desc[3]);
    info->category = desc[5];

    if (info->bcdADC >= 0x0200) {
        info->is_uac2 = true;
    }
}

static void parse_clock_source(const uint8_t *desc, uac2_device_info_t *info)
{
    if (desc[0] < 8) return;  // UAC2 Clock Source minimum
    if (info->num_clock_sources >= UAC2_MAX_CLOCK_SOURCES) return;
    uac2_clock_source_t *cs = &info->clock_sources[info->num_clock_sources++];
    cs->clock_id = desc[3];
    cs->attributes = desc[4];
    cs->controls = desc[5];
    cs->assoc_terminal = desc[6];
}

static void parse_clock_selector(const uint8_t *desc, uac2_device_info_t *info)
{
    if (desc[0] < 7) return;  // minimum: 7 + bNrInPins
    if (info->num_clock_selectors >= UAC2_MAX_CLOCK_SELECTORS) return;
    uac2_clock_selector_t *cx = &info->clock_selectors[info->num_clock_selectors++];
    cx->clock_id = desc[3];
    cx->nr_pins = desc[4] < 4 ? desc[4] : 4;
    for (int i = 0; i < cx->nr_pins; i++) {
        if (5 + i >= desc[0]) break;  // bounds check against bLength
        cx->source_ids[i] = desc[5 + i];
    }
}

static void parse_clock_multiplier(const uint8_t *desc, uac2_device_info_t *info)
{
    if (desc[0] < 7) return;  // UAC2 Clock Multiplier minimum
    if (info->num_clock_multipliers >= UAC2_MAX_CLOCK_MULTIPLIERS) return;
    uac2_clock_multiplier_t *cm = &info->clock_multipliers[info->num_clock_multipliers++];
    cm->clock_id = desc[3];
    cm->source_id = desc[4];
    cm->controls = desc[5];
}

static void parse_input_terminal(const uint8_t *desc, uac2_device_info_t *info)
{
    if (desc[0] < 17) return;  // UAC2 Input Terminal minimum
    if (info->num_terminals >= UAC2_MAX_TERMINALS) return;
    uac2_terminal_t *t = &info->terminals[info->num_terminals++];
    t->is_input = true;
    t->terminal_id = desc[3];
    t->terminal_type = read_u16(&desc[4]);
    t->clock_source_id = desc[7];
    t->nr_channels = desc[8];
    t->source_id = 0;
}

static void parse_output_terminal(const uint8_t *desc, uac2_device_info_t *info)
{
    if (desc[0] < 12) return;  // UAC2 Output Terminal minimum
    if (info->num_terminals >= UAC2_MAX_TERMINALS) return;
    uac2_terminal_t *t = &info->terminals[info->num_terminals++];
    t->is_input = false;
    t->terminal_id = desc[3];
    t->terminal_type = read_u16(&desc[4]);
    t->source_id = desc[7];
    t->clock_source_id = desc[8];
    t->nr_channels = 0;
}

static void parse_feature_unit(const uint8_t *desc, uac2_device_info_t *info)
{
    if (desc[0] < 10) return;  // minimum: header(6) + 1 bmaControls(4)
    if (info->num_feature_units >= UAC2_MAX_FEATURE_UNITS) return;
    uac2_feature_unit_t *fu = &info->feature_units[info->num_feature_units++];
    memset(fu, 0, sizeof(*fu));
    fu->unit_id = desc[3];
    fu->source_id = desc[4];
    uint8_t bLength = desc[0];
    int controls_bytes = bLength - 6;
    if (controls_bytes < 4) {
        fu->nr_channels = 0;
        return;
    }
    int num_entries = controls_bytes / 4;  // entry 0=master, 1..N=channels

    // Keep the parsed controls within the 32-bit channel maps:
    // bit 0 = master, bits 1..31 = channels 1..31.
    if (num_entries > 32) num_entries = 32;
    fu->nr_channels = (num_entries > 1) ? (uint8_t)(num_entries - 1) : 0;

    // Parse bmaControls: each entry is 4 bytes (UAC2), bits 0-1=mute, bits 2-3=volume.
    // Each pair is 01 read-only or 11 host programmable; like Linux, the high
    // bit alone decides whether the control can be set.
    for (int i = 0; i < num_entries && (5 + i * 4 + 3) < bLength; i++) {
        uint32_t ctrl = read_u32(&desc[5 + i * 4]);
        bool mute = (ctrl & 0x03) != 0;
        bool volume = (ctrl & 0x0C) != 0;
        if (i == 0) {
            fu->has_mute = mute;
            fu->has_volume = volume;
        }
        if (mute)   fu->mute_ch_map |= (1u << i);
        if (volume) fu->volume_ch_map |= (1u << i);
        if (ctrl & 0x02) fu->mute_wr_ch_map |= (1u << i);
        if (ctrl & 0x08) fu->volume_wr_ch_map |= (1u << i);
    }
}

static void parse_ac_entity(const uint8_t *desc, uac2_device_info_t *info)
{
    if (desc[0] < 3) return;  // Need at least bLength + bDescriptorType + bDescriptorSubtype
    uint8_t subtype = desc[2];

    switch (subtype) {
    case UAC2_AC_HEADER:
        parse_ac_header(desc, info);
        break;
    case UAC2_AC_CLOCK_SOURCE:
        parse_clock_source(desc, info);
        break;
    case UAC2_AC_CLOCK_SELECTOR:
        parse_clock_selector(desc, info);
        break;
    case UAC2_AC_CLOCK_MULTIPLIER:
        parse_clock_multiplier(desc, info);
        break;
    case UAC2_AC_INPUT_TERMINAL:
        parse_input_terminal(desc, info);
        break;
    case UAC2_AC_OUTPUT_TERMINAL:
        parse_output_terminal(desc, info);
        break;
    case UAC2_AC_FEATURE_UNIT:
        parse_feature_unit(desc, info);
        break;
    default:
        ESP_LOGD(TAG, "Skipping AC subtype 0x%02X", subtype);
        break;
    }
}

// ── AS descriptor parsing ───────────────────────────────────────────

/** Sets *formats to bmFormats, unless the descriptor is too short to hold it. */
static void parse_as_general(const uint8_t *desc, uac2_as_iface_t *as, uint32_t *formats)
{
    if (desc[0] < 16) return;  // UAC2 AS General minimum
    as->terminal_link = desc[3];
    as->format_type = desc[5];
    as->nr_channels = desc[10];
    *formats = read_u32(&desc[6]);
}

static void parse_format_type_i(const uint8_t *desc, uac2_as_iface_t *as)
{
    if (desc[0] < 6) return;  // Format Type I minimum
    as->sub_slot_size = desc[4];
    as->bit_resolution = desc[5];
}

// ── Main parser ─────────────────────────────────────────────────────

/**
 * Drop the AS alt setting just parsed if it can't be streamed:
 * - It declared more endpoints than were present. usb_host_interface_claim()
 *   looks up each declared endpoint with ESP-IDF's descriptor walker, which
 *   never advances past a zero-length descriptor, so claiming such an alt
 *   setting on a malformed configuration can hang.
 * - Its format isn't Type I PCM in 1-4 byte subslots (IEEE float, DSD raw
 *   data, unsigned PCM8, other format types, a bad bSubslotSize).
 *   Applications write signed integer PCM in sub_slot_size-byte slots, and
 *   packet sizes come from sub_slot_size. As in Linux, a bmFormats of 0
 *   counts as PCM, and the format type is the FORMAT_TYPE descriptor's
 *   (sub_slot_size stays 0 without a Type I one); AS_GENERAL's bFormatType
 *   isn't checked.
 */
static void drop_unusable_as_alt(uac2_device_info_t *info, const uac2_as_iface_t *as,
                                 int found, int declared, uint32_t formats)
{
    if (!as) {
        return;
    }
    if (found < declared) {
        ESP_LOGW(TAG, "AS iface %d alt %d declares %d endpoints but only %d present, ignoring it",
                 as->interface_num, as->alt_setting, declared, found);
    } else if ((formats != 0 && !(formats & UAC2_FORMAT_PCM)) ||
               as->sub_slot_size < 1 || as->sub_slot_size > 4) {
        ESP_LOGW(TAG, "AS iface %d alt %d is not PCM in 1-4 byte subslots "
                 "(bmFormats 0x%08" PRIX32 ", subslot %d), ignoring it",
                 as->interface_num, as->alt_setting, formats, as->sub_slot_size);
    } else {
        return;
    }
    // as is always the most recently appended entry
    info->num_as_ifaces--;
}

static bool ep_matches(const usb_ep_desc_t *ep, uint8_t attributes, uint16_t max_packet_size,
                       uint8_t interval)
{
    return ep->bmAttributes == attributes &&
           ep->wMaxPacketSize == max_packet_size &&
           ep->bInterval == interval;
}

/**
 * Keep only AS alt settings whose descriptors are the ones
 * usb_host_interface_claim() will use. ESP-IDF takes the first interface
 * descriptor matching interface/alt (and does not check bInterfaceNumber
 * while scanning for the alt), then the first bNumEndpoints endpoint
 * descriptors after it, walking past the next interface descriptor if
 * needed. A malformed configuration (duplicate alts, misordered interfaces,
 * missing or extra endpoints) can therefore make it claim endpoints other
 * than the ones parsed here and validated at stream start.
 *
 * Requires the walk's malformed-descriptor rejection first: ESP-IDF's helpers
 * loop on bLength < 2 and read past short or overrunning descriptors.
 */
static void drop_as_alts_unlike_claim(const uint8_t *config_desc, uac2_device_info_t *info,
                                      int *as_offset)
{
    const usb_config_desc_t *cfg = (const usb_config_desc_t *)config_desc;
    int kept = 0;
    for (int i = 0; i < info->num_as_ifaces; i++) {
        const uac2_as_iface_t *as = &info->as_ifaces[i];
        int intf_offset = 0;
        const usb_intf_desc_t *intf = usb_parse_interface_descriptor(cfg, as->interface_num,
                                                                     as->alt_setting, &intf_offset);
        bool match = intf && intf_offset == as_offset[i];
        bool saw_data = as->ep_addr == 0;
        bool saw_fb = as->fb_ep_addr == 0;
        for (int e = 0; match && e < intf->bNumEndpoints; e++) {
            int ep_offset = intf_offset;
            const usb_ep_desc_t *ep = usb_parse_endpoint_descriptor_by_index(intf, e, cfg->wTotalLength,
                                                                             &ep_offset);
            if (!ep) {
                match = false;
            } else if (ep->bEndpointAddress == as->ep_addr && !saw_data) {
                match = ep_matches(ep, as->ep_attributes, as->ep_max_packet_size, as->ep_interval);
                saw_data = true;
            } else if (ep->bEndpointAddress == as->fb_ep_addr && !saw_fb) {
                match = (ep->bmAttributes & 0x03) == 0x01 &&
                        ep->wMaxPacketSize == as->fb_ep_max_packet_size &&
                        ep->bInterval == as->fb_ep_interval;
                saw_fb = true;
            }
        }
        if (match && saw_data && saw_fb) {
            info->as_ifaces[kept] = *as;
            as_offset[kept] = as_offset[i];
            kept++;
        } else {
            ESP_LOGW(TAG, "AS iface %d alt %d does not match the descriptors ESP-IDF would claim, ignoring it",
                     as->interface_num, as->alt_setting);
        }
    }
    info->num_as_ifaces = kept;
}

bool uac2_parse_config_descriptor(const uint8_t *config_desc, uint16_t total_length,
                                  uac2_device_info_t *info)
{
    memset(info, 0, sizeof(*info));

    // State tracking as we walk descriptors
    uint8_t current_iface_class = 0;
    uint8_t current_iface_subclass = 0;
    uint8_t current_iface_protocol = 0;
    uint8_t current_iface_num = 0;
    // The UAC2 function's AudioControl interface is the first with protocol
    // 0x20. A device can follow it with a UAC1 (protocol 0) AC interface,
    // typically for USB-MIDI; its header and units must not replace the
    // UAC2 ones, or class requests would address the MIDI interface.
    bool ac_found = false;
    bool in_uac2_ac = false;
    // Streaming interfaces belong to the function whose interface association
    // (IAD) holds that AC interface, as Linux scopes UAC2 functions. Without
    // an IAD, those after a second UAC2 AC interface are its own and skipped.
    uint8_t iad_first = 0;
    uint8_t iad_count = 0;
    bool iad_audio = false;
    bool func_scoped = false;
    uint8_t func_first = 0;
    uint8_t func_count = 0;
    bool other_function = false;
    uint8_t current_alt_setting = 0;
    uint8_t current_num_endpoints = 0;

    // Current AS interface being built (when in an AudioStreaming alternate)
    uac2_as_iface_t *current_as = NULL;
    int ep_count_in_current_as = 0;
    uint32_t current_formats = 0;   // its AS General bmFormats
    // As in Linux, only an alt's first AS_GENERAL and first FORMAT_TYPE
    // descriptor count, whatever their length
    bool current_general_seen = false;
    bool current_format_seen = false;
    // Config offset of each AS entry's interface descriptor
    int as_offset[UAC2_MAX_AS_INTERFACES] = {0};

    int offset = 0;
    while (offset < total_length) {
        uint8_t len = config_desc[offset];
        uint8_t type = offset + 1 < total_length ? config_desc[offset + 1] : 0;
        // ESP-IDF's descriptor walk, which usb_host_interface_claim() uses,
        // never advances past bLength < 2, follows a descriptor that overruns
        // wTotalLength, and reads the full fixed-size fields of any INTERFACE
        // or ENDPOINT descriptor whatever its bLength. No interface of such a
        // configuration is safe to claim.
        if (len < 2 || offset + len > total_length ||
            (type == 0x04 && len < 9) || (type == 0x05 && len < 7)) {
            ESP_LOGE(TAG, "Malformed descriptor at offset %d (type 0x%02X, bLength=%d, total=%d), "
                     "rejecting configuration", offset, type, len, total_length);
            memset(info, 0, sizeof(*info));
            return false;
        }

        const uint8_t *desc = &config_desc[offset];

        if (type == 0x0B && len >= 8) { // INTERFACE ASSOCIATION descriptor
            iad_first = desc[2];
            iad_count = desc[3];
            iad_audio = desc[4] == UAC2_CLASS_AUDIO;
        } else if (type == 0x04) { // INTERFACE descriptor
            drop_unusable_as_alt(info, current_as, ep_count_in_current_as, current_num_endpoints,
                                 current_formats);
            current_iface_num = desc[2];
            current_alt_setting = desc[3];
            current_num_endpoints = desc[4];
            current_iface_class = desc[5];
            current_iface_subclass = desc[6];
            current_iface_protocol = desc[7];

            // Start tracking a new AS interface if it has endpoints
            current_as = NULL;
            ep_count_in_current_as = 0;
            current_formats = 0;
            current_general_seen = false;
            current_format_seen = false;

            in_uac2_ac = false;
            if (current_iface_class == UAC2_CLASS_AUDIO &&
                current_iface_subclass == UAC2_SUBCLASS_AUDIOCONTROL &&
                current_iface_protocol == UAC2_PROTOCOL_VERSION_02_00) {
                if (!ac_found) {
                    ac_found = true;
                    info->ac_iface_num = current_iface_num;
                    in_uac2_ac = true;
                    if (iad_audio && current_iface_num >= iad_first &&
                        current_iface_num - iad_first < iad_count) {
                        func_scoped = true;
                        func_first = iad_first;
                        func_count = iad_count;
                    }
                } else if (current_iface_num != info->ac_iface_num) {
                    ESP_LOGW(TAG, "Second UAC2 audio function (AC interface %d) not supported, "
                             "using AC interface %d", current_iface_num, info->ac_iface_num);
                    other_function = true;
                } else {
                    in_uac2_ac = true;   // another alt setting of the same AC interface
                }
            }

            // Streaming interfaces of other protocols (UAC1) use different
            // descriptor layouts; Espressif's usb_host_uac drives those
            bool in_function = func_scoped ?
                (current_iface_num >= func_first && current_iface_num - func_first < func_count) :
                !other_function;
            if (current_iface_class == UAC2_CLASS_AUDIO &&
                current_iface_subclass == UAC2_SUBCLASS_AUDIOSTREAMING &&
                current_iface_protocol == UAC2_PROTOCOL_VERSION_02_00 &&
                in_function && current_num_endpoints > 0) {
                // This is an active AS alt setting
                if (info->num_as_ifaces < UAC2_MAX_AS_INTERFACES) {
                    as_offset[info->num_as_ifaces] = offset;
                    current_as = &info->as_ifaces[info->num_as_ifaces++];
                    memset(current_as, 0, sizeof(*current_as));
                    current_as->interface_num = current_iface_num;
                    current_as->alt_setting = current_alt_setting;
                } else {
                    ESP_LOGW(TAG, "AS interface limit reached (%d), skipping iface %d alt %d",
                             UAC2_MAX_AS_INTERFACES, current_iface_num, current_alt_setting);
                }
            }
        } else if (type == UAC2_CS_INTERFACE && len >= 3) { // Class-specific INTERFACE
            if (current_iface_class == UAC2_CLASS_AUDIO) {
                if (current_iface_subclass == UAC2_SUBCLASS_AUDIOCONTROL) {
                    if (in_uac2_ac) parse_ac_entity(desc, info);
                } else if (current_iface_subclass == UAC2_SUBCLASS_AUDIOSTREAMING && current_as) {
                    uint8_t subtype = desc[2];
                    if (subtype == UAC2_AS_GENERAL && !current_general_seen) {
                        current_general_seen = true;
                        parse_as_general(desc, current_as, &current_formats);
                    } else if (subtype == UAC2_AS_FORMAT_TYPE && !current_format_seen) {
                        current_format_seen = true;
                        if (len >= 4 && desc[3] == UAC2_FORMAT_TYPE_I) {
                            parse_format_type_i(desc, current_as);
                        }
                    }
                }
            }
        } else if (type == 0x05) { // ENDPOINT descriptor
            // Only the first bNumEndpoints belong to the alt, as for ESP-IDF
            if (current_as && ep_count_in_current_as < current_num_endpoints) {
                uint8_t ep_addr = desc[2];
                uint8_t ep_attr = desc[3];
                uint16_t max_pkt = read_u16(&desc[4]);
                uint8_t interval = desc[6];

                uint8_t ep_type = ep_attr & 0x03;
                uint8_t ep_usage = (ep_attr >> 4) & 0x03;

                if (ep_type == 0x01) { // Isochronous
                    if (ep_usage == 0x01) {
                        // Feedback endpoint
                        current_as->fb_ep_addr = ep_addr;
                        current_as->fb_ep_max_packet_size = max_pkt;
                        current_as->fb_ep_interval = interval;
                    } else {
                        // Data endpoint
                        current_as->ep_addr = ep_addr;
                        current_as->ep_attributes = ep_attr;
                        current_as->ep_max_packet_size = max_pkt;
                        current_as->ep_interval = interval;
                    }
                }
                ep_count_in_current_as++;
            }
        } else if (type == UAC2_CS_ENDPOINT) { // Class-specific ENDPOINT
            // CS endpoint general — nothing critical to extract for now
        }

        offset += len;
    }
    drop_unusable_as_alt(info, current_as, ep_count_in_current_as, current_num_endpoints,
                         current_formats);
    drop_as_alts_unlike_claim(config_desc, info, as_offset);

    return info->is_uac2;
}

// ── Logging ─────────────────────────────────────────────────────────

void uac2_log_device_info(const uac2_device_info_t *info)
{
    ESP_LOGI(TAG, "=== UAC2 Device Info ===");
    ESP_LOGI(TAG, "UAC version: %d.%02d  Category: 0x%02X (%s)",
             info->bcdADC >> 8, info->bcdADC & 0xFF,
             info->category,
             info->category == UAC2_CATEGORY_IO_BOX ? "I/O Box" : "Other");

    // Clock sources
    ESP_LOGI(TAG, "--- Clock Topology ---");
    for (int i = 0; i < info->num_clock_sources; i++) {
        const uac2_clock_source_t *cs = &info->clock_sources[i];
        ESP_LOGI(TAG, "  Clock Source ID=%d: %s, controls=0x%02X",
                 cs->clock_id, clock_type_str(cs->attributes), cs->controls);
    }
    for (int i = 0; i < info->num_clock_selectors; i++) {
        const uac2_clock_selector_t *cx = &info->clock_selectors[i];
        ESP_LOGI(TAG, "  Clock Selector ID=%d: %d input(s)", cx->clock_id, cx->nr_pins);
        for (int j = 0; j < cx->nr_pins; j++) {
            ESP_LOGI(TAG, "    Input %d: Clock ID=%d", j, cx->source_ids[j]);
        }
    }
    for (int i = 0; i < info->num_clock_multipliers; i++) {
        const uac2_clock_multiplier_t *cm = &info->clock_multipliers[i];
        ESP_LOGI(TAG, "  Clock Multiplier ID=%d: source=%d, controls=0x%02X",
                 cm->clock_id, cm->source_id, cm->controls);
    }

    // Terminals
    ESP_LOGI(TAG, "--- Terminals ---");
    for (int i = 0; i < info->num_terminals; i++) {
        const uac2_terminal_t *t = &info->terminals[i];
        if (t->is_input) {
            ESP_LOGI(TAG, "  Input Terminal ID=%d: %s (0x%04X), %dch, clock=%d",
                     t->terminal_id, uac2_terminal_type_str(t->terminal_type),
                     t->terminal_type, t->nr_channels, t->clock_source_id);
        } else {
            ESP_LOGI(TAG, "  Output Terminal ID=%d: %s (0x%04X), src=%d, clock=%d",
                     t->terminal_id, uac2_terminal_type_str(t->terminal_type),
                     t->terminal_type, t->source_id, t->clock_source_id);
        }
    }

    // Feature units
    ESP_LOGI(TAG, "--- Feature Units ---");
    for (int i = 0; i < info->num_feature_units; i++) {
        const uac2_feature_unit_t *fu = &info->feature_units[i];
        ESP_LOGI(TAG, "  Feature Unit ID=%d: src=%d, %dch, mute=%s, volume=%s",
                 fu->unit_id, fu->source_id, fu->nr_channels,
                 fu->has_mute ? "yes" : "no", fu->has_volume ? "yes" : "no");
        if (fu->mute_ch_map || fu->volume_ch_map) {
            ESP_LOGI(TAG, "    mute_ch_map=0x%08" PRIX32 " volume_ch_map=0x%08" PRIX32
                     " (settable: 0x%08" PRIX32 " 0x%08" PRIX32 ")",
                     fu->mute_ch_map, fu->volume_ch_map, fu->mute_wr_ch_map, fu->volume_wr_ch_map);
        }
    }

    // Audio streaming interfaces
    ESP_LOGI(TAG, "--- Audio Streaming ---");
    for (int i = 0; i < info->num_as_ifaces; i++) {
        const uac2_as_iface_t *as = &info->as_ifaces[i];
        const char *dir = (as->ep_addr & 0x80) ? "IN (capture)" : "OUT (playback)";
        ESP_LOGI(TAG, "  Interface %d Alt %d: %s",
                 as->interface_num, as->alt_setting, dir);
        ESP_LOGI(TAG, "    Terminal link=%d, %dch, %d-bit/%d-byte",
                 as->terminal_link, as->nr_channels,
                 as->bit_resolution, as->sub_slot_size);
        ESP_LOGI(TAG, "    EP 0x%02X: %s, MaxPkt=%d, Interval=%d",
                 as->ep_addr,
                 ((as->ep_attributes >> 2) & 0x03) == 0x01 ? "Async" :
                 ((as->ep_attributes >> 2) & 0x03) == 0x02 ? "Adaptive" :
                 ((as->ep_attributes >> 2) & 0x03) == 0x03 ? "Sync" : "None",
                 as->ep_max_packet_size, as->ep_interval);
        if (as->fb_ep_addr) {
            ESP_LOGI(TAG, "    Feedback EP 0x%02X: MaxPkt=%d, Interval=%d",
                     as->fb_ep_addr, as->fb_ep_max_packet_size, as->fb_ep_interval);
        }
    }

    // Signal chain summary
    ESP_LOGI(TAG, "--- Signal Chains ---");
    for (int i = 0; i < info->num_terminals; i++) {
        const uac2_terminal_t *t = &info->terminals[i];
        if (!t->is_input) continue;
        if (t->terminal_type == UAC2_TERMINAL_USB_STREAMING) {
            // Playback: USB -> FU -> Speaker
            ESP_LOGI(TAG, "  Playback: IT%d(USB) ->", t->terminal_id);
            for (int j = 0; j < info->num_feature_units; j++) {
                if (info->feature_units[j].source_id == t->terminal_id) {
                    ESP_LOGI(TAG, "    FU%d ->", info->feature_units[j].unit_id);
                    for (int k = 0; k < info->num_terminals; k++) {
                        if (!info->terminals[k].is_input &&
                            info->terminals[k].source_id == info->feature_units[j].unit_id) {
                            ESP_LOGI(TAG, "    OT%d(%s)",
                                     info->terminals[k].terminal_id,
                                     uac2_terminal_type_str(info->terminals[k].terminal_type));
                        }
                    }
                }
            }
        } else {
            // Capture: Mic -> FU -> USB
            ESP_LOGI(TAG, "  Capture: IT%d(%s) ->",
                     t->terminal_id, uac2_terminal_type_str(t->terminal_type));
            for (int j = 0; j < info->num_feature_units; j++) {
                if (info->feature_units[j].source_id == t->terminal_id) {
                    ESP_LOGI(TAG, "    FU%d ->", info->feature_units[j].unit_id);
                    for (int k = 0; k < info->num_terminals; k++) {
                        if (!info->terminals[k].is_input &&
                            info->terminals[k].source_id == info->feature_units[j].unit_id) {
                            ESP_LOGI(TAG, "    OT%d(%s)",
                                     info->terminals[k].terminal_id,
                                     uac2_terminal_type_str(info->terminals[k].terminal_type));
                        }
                    }
                }
            }
        }
    }
}
