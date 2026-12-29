/*
 * esp32-nut
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Contains code and data derived from Network UPS Tools (https://networkupstools.org/),
 * GPL-2.0-or-later, modified for esp32-nut in 2026.
 *
 * drivers/nutdrv_qx.c:
 *   Copyright (C) 2013 Daniele Pezzini <hyouko@gmail.com>
 *                 2016 Eaton
 *   Based on:
 *    usbhid-ups.c - Copyright (C)
 *      2003-2012 Arnaud Quette <arnaud.quette@gmail.com>
 *      2005      John Stamp <kinsayder@hotmail.com>
 *      2005-2006 Peter Selinger <selinger@users.sourceforge.net>
 *      2007-2009 Arjen de Korte <adkorte-guest@alioth.debian.org>
 *    blazer.c - Copyright (C)
 *      2008-2009 Arjen de Korte <adkorte-guest@alioth.debian.org>
 *      2012      Arnaud Quette <ArnaudQuette@Eaton.com>
 *    blazer_ser.c - Copyright (C)
 *      2008      Arjen de Korte <adkorte-guest@alioth.debian.org>
 *    blazer_usb.c - Copyright (C)
 *      2003-2009 Arjen de Korte <adkorte-guest@alioth.debian.org>
 *      2011-2012 Arnaud Quette <arnaud.quette@free.fr>
 *    Masterguard additions
 *      2020-2021 Edgar Fuß, Mathematisches Institut der Universität Bonn <ef@math.uni-bonn.de>
 *    Armac (Richcomm-variant) additions
 *      2021      Tomasz Fortuna <bla@thera.be>
 *
 * drivers/belkin-hid.c (belkin_usb_device_table):
 *   Copyright (C) 2003 - 2008 Arnaud Quette <arnaud.quette@free.fr>
 *                 2005 Peter Selinger <selinger@users.sourceforge.net>
 *                 2011, 2014 Charles Lepple <clepple+nut@gmail.com>
 *                 2024 James R. Parks <jrjparks@zathera.com>
 *                 2024 - 2026 Jim Klimov <jimklimov+nut@gmail.com>
 */

#include "DriverRegistry.h"
#include "GenericDriver.h"
#include "APCDriver.h"
#include "BelkinDriver.h"
#include "CyberPowerDriver.h"
#include "EatonDriver.h"
#include "EcoFlowDriver.h"
#include "LegrandDriver.h"
#include "LiebertDriver.h"
#include "OpenUPSDriver.h"
#include "PowercomDriver.h"
#include <string.h>

namespace {

const uint16_t PHOENIXTEC_VENDORID = 0x06DA;

bool contains(const char* s, const char* what) {
    return s && strstr(s, what) != nullptr;
}

// Phoenixtec 06da:ffff is shared by three subdrivers, tried in the order of usbhid-ups
// subdriver_list: mge-hid.c, idowell-hid.c, liebert-hid.c (US-097)
IUPSDriver* createPhoenixtec(const char* mfr, const char* product) {
    // mge_claim(): AEG PROTECT NAS
    if (contains(mfr, "AEG") || contains(product, "AEG")) return new EatonDriver();
    // idowell_is_goldenmate(): GoldenMate LiFePO4 packs; idowell-hid.c is not ported
    if (contains(mfr, "BMS") || contains(product, "Smart-Battery")) return new GenericDriver();
    // liebert-hid.c is the default sink of the VID
    return new LiebertDriver();
}

struct DriverEntry {
    uint16_t vid;
    uint16_t pid; // DriverRegistry::ANY_PID for every product of the vendor
    IUPSDriver* (*create)();
};

template <typename T>
IUPSDriver* make() { return new T(); }

const DriverEntry DRIVERS[] = {
    { 0x051D, DriverRegistry::ANY_PID, make<APCDriver> },        // APC
    { 0x0764, DriverRegistry::ANY_PID, make<CyberPowerDriver> }, // CyberPower
    { 0x0463, DriverRegistry::ANY_PID, make<EatonDriver> },      // Eaton / MGE
    { 0x3746, DriverRegistry::ANY_PID, make<EcoFlowDriver> },    // EcoFlow
    { 0x0D9F, DriverRegistry::ANY_PID, make<PowercomDriver> },   // Powercom
    // legrand_usb_device_table: other Legrand products stay generic (upstream rejects them
    // unless the productid option is given)
    { 0x1CB0, 0x0038, make<LegrandDriver> },                     // Legrand Keor PDU
    { 0x1CB0, 0x0032, make<LegrandDriver> },                     // Legrand Keor SP
    { 0x04D8, 0xD004, make<OpenUPSDriver> },                     // OpenUPS
    { 0x04D8, 0xD005, make<OpenUPSDriver> },                     // OpenUPS2 / WalleCube
    // belkin_usb_device_table (belkin-hid.c:49-84): the other Belkin and Liebert products stay
    // generic (upstream rejects them unless the productid option is given), 10af:1000 is
    // vertiv-hid.c, not ported
    { 0x050D, 0x0980, make<BelkinDriver> },                      // Belkin F6C800-UNV
    { 0x050D, 0x0900, make<BelkinDriver> },                      // Belkin F6C900-UNV
    { 0x050D, 0x0910, make<BelkinDriver> },                      // Belkin F6C100-UNV
    { 0x050D, 0x0912, make<BelkinDriver> },                      // Belkin F6C120-UNV
    { 0x050D, 0x0551, make<BelkinDriver> },                      // Belkin F6C550-AVR
    { 0x050D, 0x0750, make<BelkinDriver> },                      // Belkin F6C1250-TW-RK
    { 0x050D, 0x0751, make<BelkinDriver> },                      // Belkin F6C1500-TW-RK
    { 0x050D, 0x0375, make<BelkinDriver> },                      // Belkin F6H375-USB
    { 0x050D, 0x0F51, make<BelkinDriver> },                      // Belkin Regulator PRO-USB
    { 0x050D, 0x1100, make<BelkinDriver> },                      // Belkin F6C1100-UNV, F6C1200-UNV
    { 0x10AF, 0x0000, make<BelkinDriver> },                      // Liebert GXT4
    { 0x10AF, 0x0001, make<BelkinDriver> },                      // Liebert PowerSure PSA
    { 0x10AF, 0x0002, make<BelkinDriver> },                      // Liebert PowerSure PST / PSI5, Vertiv Edge
    { 0x10AF, 0x0004, make<BelkinDriver> },                      // Liebert PowerSure PSI 1440
    { 0x10AF, 0x0008, make<BelkinDriver> },                      // Liebert GXT3
};

// Explicit HID rows, shared by create() and match(): Phoenixtec 06da:ffff, then DRIVERS[].
// *entry stays nullptr for the Phoenixtec case.
bool findExplicitHid(uint16_t vid, uint16_t pid, const DriverEntry** entry) {
    *entry = nullptr;
    // liebert_usb_device_table: other Phoenixtec products stay generic, as upstream
    // rejects them unless the productid option is given
    if (vid == PHOENIXTEC_VENDORID && pid == 0xFFFF) return true;
    for (const auto& d : DRIVERS) {
        if (d.vid == vid && (d.pid == DriverRegistry::ANY_PID || d.pid == pid)) {
            *entry = &d;
            return true;
        }
    }
    return false;
}

// Row of qx_usb_id[] (nut_repo/drivers/nutdrv_qx.c:2704-2727). The handler of NUT becomes
// the name of its USB subdriver in usbsubdriver[] (nutdrv_qx.c:3376-3390).
struct QxUsbId {
    uint16_t vid;
    uint16_t pid;
    const char* vendor;  // iManufacturer, nullptr = any
    const char* product; // iProduct, nullptr = any
    const char* transport;
};

// Copy of qx_usb_id[] in the order of NUT, with the comment of each row. The QinHeng
// 1a86:7523 row is left out: its handler is NULL (no USB subdriver in NUT, and CH340/341
// chips of non-UPS devices use the same VID:PID). Open it through SERIAL_ROWS below
// and let the existing serial protocol probe identify the UPS.
// The snr row stays although krauler, with NULL strings, comes first and hides it: so it
// is in NUT too.
const QxUsbId QX_USB_ID[] = {
    { 0x05B8, 0x0000, nullptr, nullptr, "cypress" },    // Agiler UPS
    { 0xFFFF, 0x0000, nullptr, nullptr, "ablerex" },    // Ablerex 625L USB (Note: earlier best-fit was "krauler_subdriver" before PR #1135)
    { 0x1CB0, 0x0035, nullptr, nullptr, "krauler" },    // Legrand Daker DK / DK Plus
    { 0x0665, 0x5161, nullptr, nullptr, "cypress" },    // Belkin F6C1200-UNV/Voltronic Power UPSes
    { 0x06DA, 0x0002, "Phoenixtec Power", "USB Cable (V2.00)", "phoenixtec" }, // Masterguard A Series
    { 0x06DA, 0x0002, nullptr, nullptr, "cypress" },    // Online Yunto YQ450
    { 0x06DA, 0x0003, nullptr, nullptr, "ippon" },      // Mustek Powermust
    { 0x06DA, 0x0004, nullptr, nullptr, "cypress" },    // Phoenixtec Innova 3/1 T
    { 0x06DA, 0x0005, nullptr, nullptr, "cypress" },    // Phoenixtec Innova RT
    { 0x06DA, 0x0201, nullptr, nullptr, "cypress" },    // Phoenixtec Innova T
    { 0x06DA, 0x0601, nullptr, nullptr, "phoenix" },    // Online Zinto A
    { 0x0F03, 0x0001, nullptr, nullptr, "cypress" },    // Unitek Alpha 1200Sx
    { 0x14F0, 0x00C9, nullptr, nullptr, "phoenix" },    // GE EP series
    // (1a86:7523 QinHeng CH340, handler NULL in NUT: not copied, see above)
    { 0x0483, 0x0035, nullptr, nullptr, "sgs" },        // TS Shara UPSes; vendor ID 0x0483 is from ST Microelectronics - with product IDs delegated to different OEMs
    { 0x0590, 0x00B7, nullptr, nullptr, "omron" },      // OMRON BN150T
    { 0x0001, 0x0000, "MEC", "MEC0003", "fabula" },     // Fideltronik/MEC LUPUS 500 USB
    { 0x0001, 0x0000, nullptr, "MEC0003", "hunnox" },   // Hunnox HNX 850, reported to also help support Powercool and some other devices; closely related to fabula with tweaks
    { 0x0001, 0x0000, "ATCL FOR UPS", "ATCL FOR UPS", "fuji" }, // Fuji UPSes
    { 0x0001, 0x0000, nullptr, nullptr, "krauler" },    // Krauler UP-M500VA
    { 0x0001, 0x0000, nullptr, "MEC0003", "snr" },      // SNR-UPS-LID-XXXX UPSes
    { 0x0925, 0x1234, nullptr, nullptr, "armac" },      // Armac UPS and maybe other richcomm-like or using old PowerManagerII software
};

// strcasecmp() without the platform header: ASCII only, as the USB strings after toAscii()
bool equalsIgnoreCase(const char* a, const char* b) {
    for (; *a && *b; a++, b++) {
        char ca = (*a >= 'A' && *a <= 'Z') ? (char)(*a - 'A' + 'a') : *a;
        char cb = (*b >= 'A' && *b <= 'Z') ? (char)(*b - 'A' + 'a') : *b;
        if (ca != cb) return false;
    }
    return *a == *b;
}

// String test of qx_is_usb_device_supported() (nutdrv_qx.c:2755-2765): a nullptr in the
// row matches anything; otherwise a missing device string does not match.
bool qxStringMatches(const char* row, const char* device) {
    if (!row) return true;
    if (!device || !*device) return false;
    return equalsIgnoreCase(row, device);
}

} // namespace

DriverRegistry::Match DriverRegistry::match(uint16_t vid, uint16_t pid, const char* mfr, const char* product) {
    const DriverEntry* entry;
    if (findExplicitHid(vid, pid, &entry)) return { Family::HID, true, nullptr };
    // A device that only GenericDriver would take today, with UPS pages but the VID/PID
    // of a Q* row (#91), now goes to the Q* path: the correction of ADR 0013, not a
    // regression. NUT gives it to nutdrv_qx as well.
    for (const auto& q : QX_USB_ID) {
        if (q.vid != vid || q.pid != pid) continue;
        if (!qxStringMatches(q.vendor, mfr) || !qxStringMatches(q.product, product)) continue;
        return { Family::QX, false, q.transport };
    }
    return { Family::HID, false, nullptr };
}

bool DriverRegistry::qxNeedsStrings(uint16_t vid, uint16_t pid) {
    const DriverEntry* entry;
    if (findExplicitHid(vid, pid, &entry)) return false; // match() never reaches the Q* rows
    for (const auto& q : QX_USB_ID) {
        if (q.vid == vid && q.pid == pid && (q.vendor || q.product)) return true;
    }
    return false;
}

bool DriverRegistry::hasUpsPages(const std::vector<HIDUsageDef>& usages) {
    for (const auto& u : usages) {
        if ((u.usage & 0xFFFF0000) == HID_PAGE_UPS || (u.usage & 0xFFFF0000) == HID_PAGE_BATTERY) {
            return true;
        }
    }
    return false;
}

namespace {

// Serial bridges by USB ID (ADR 0014). The IDs come from the device tables of the Linux USB
// serial drivers (data only, no code: those drivers are GPL-2.0-only)
struct SerialRow {
    uint16_t vid;
    uint16_t pid;
    const char* adapter;
    const char* chip;
};

const SerialRow SERIAL_ROWS[] = {
    { 0x1A86, 0x7523, "ch340", "CH340" },         // WCH USB-UART, e.g. IPPON Back Basic
    { 0x04E2, 0x1410, "xr21v141x", "XR21V141x" },  // MaxLinear/Exar XR21V1410 (APC SRV2KI-E)
};

const uint8_t USB_CLASS_COMM = 0x02;
const uint8_t USB_CLASS_HID = 0x03;
const uint8_t USB_CLASS_HUB = 0x09;
const uint8_t USB_CLASS_CDC_DATA = 0x0A;
const uint8_t CDC_SUBCLASS_ACM = 0x02;

const UsbSerialInterface* findComm(const UsbSerialDeviceInfo& info) {
    for (uint8_t i = 0; i < info.interface_count; i++) {
        const UsbSerialInterface& it = info.interfaces[i];
        if (it.cls == USB_CLASS_COMM && it.subclass == CDC_SUBCLASS_ACM) return &it;
    }
    return nullptr;
}

// A Data interface with bulk IN and OUT (any alternate setting)
bool hasCdcData(const UsbSerialDeviceInfo& info) {
    for (uint8_t i = 0; i < info.interface_count; i++) {
        const UsbSerialInterface& it = info.interfaces[i];
        if (it.cls == USB_CLASS_CDC_DATA && it.hasBulkInOut()) return true;
    }
    return false;
}

// Any interface with bulk IN and OUT: what usb_host_cdc_acm opens for a bridge that is not
// CDC compliant
const UsbSerialInterface* findBulk(const UsbSerialDeviceInfo& info) {
    for (uint8_t i = 0; i < info.interface_count; i++) {
        if (info.interfaces[i].hasBulkInOut()) return &info.interfaces[i];
    }
    return nullptr;
}

DriverRegistry::SerialMatch serialClaim(const char* adapter, const char* chip, uint8_t iface) {
    return { DriverRegistry::SerialClaim::CLAIM, adapter, chip, iface, nullptr };
}

DriverRegistry::SerialMatch serialUnsupported(const char* chip, const char* reason) {
    return { DriverRegistry::SerialClaim::UNSUPPORTED, nullptr, chip, 0, reason };
}

} // namespace

DriverRegistry::SerialMatch DriverRegistry::matchSerial(const UsbSerialDeviceInfo& info) {
    if (info.hasClass(USB_CLASS_HID)) return { SerialClaim::HID_DEVICE, nullptr, nullptr, 0, nullptr };
    if (info.device_class == USB_CLASS_HUB || info.hasClass(USB_CLASS_HUB)) {
        return { SerialClaim::HUB, nullptr, nullptr, 0, nullptr };
    }
    const UsbSerialInterface* comm = findComm(info);
    const bool cdc = comm && hasCdcData(info);
    for (const auto& r : SERIAL_ROWS) {
        if (r.vid != info.vid || r.pid != info.pid) continue;
        if (cdc) return serialClaim(r.adapter, r.chip, comm->number);
        // Not CDC compliant: usb_host_cdc_acm falls back to the interface with two bulk
        // endpoints, so that one is opened
        if (const UsbSerialInterface* bulk = findBulk(info)) return serialClaim(r.adapter, r.chip, bulk->number);
        return serialUnsupported(r.chip, "no interface with bulk IN and OUT");
    }
    if (cdc) return serialClaim("cdc-acm", "CDC-ACM", comm->number);
    if (comm) return serialUnsupported(nullptr, "CDC-ACM interface without a data interface");
    return serialUnsupported(nullptr, "no serial row and not CDC-ACM");
}

IUPSDriver* DriverRegistry::create(uint16_t vid, uint16_t pid, const char* mfr, const char* product) {
    const DriverEntry* entry;
    if (findExplicitHid(vid, pid, &entry)) {
        return entry ? entry->create() : createPhoenixtec(mfr, product);
    }
    return new GenericDriver();
}
