#include "tablet_spec.h"
#include <algorithm>
#include <cstdint>
#include <cstring>


static __forceinline uint16_t ReadLE16(const uint8_t* p) noexcept {
    uint16_t val;
    std::memcpy(&val, p, sizeof(val));
    return val;
}

static __forceinline uint32_t ReadLE32(const uint8_t* p) noexcept {
    uint32_t val;
    std::memcpy(&val, p, sizeof(val));
    return val;
}

static __forceinline uint32_t ReadLE_N(const uint8_t* p, int bits) noexcept {
    if (bits <= 8)  return p[0] & ((1u << bits) - 1);
    if (bits <= 16) {
        uint32_t v = p[0] | (p[1] << 8);
        return bits == 16 ? v : (v & ((1u << bits) - 1));
    }
    uint32_t v = p[0] | (p[1] << 8) | (p[2] << 16);
    return bits >= 24 ? v : (v & ((1u << bits) - 1));
}

static __forceinline uint32_t ReadCoord(const uint8_t* p, int bits) noexcept {
    if (bits == 16) [[likely]] {
        return ReadLE16(p);
    }
    return ReadLE_N(p, bits);
}

DecodeReason DecodeSample(const uint8_t* report, int reportSize, const RuntimeTabletSpec& spec, PenSample& out) noexcept {
    if (!report || reportSize < 4) return DecodeReason::ShortReport;

    if (spec.is_mouse_mode) {
        int btnByte = 0;
        int xByte = 1;
        int yByte = 3;
        if (spec.report_id != 0) {
            if (report[0] != spec.report_id) return DecodeReason::WrongReportId;
            btnByte = 1;
            xByte = 2;
            yByte = 4;
        }
        if (spec.x_offset > 0 && spec.y_offset > 0) {
            xByte = spec.x_offset;
            yByte = spec.y_offset;
        }
        if (reportSize < (std::max)(xByte + 2, yByte + 2)) return DecodeReason::ShortReport;

        uint8_t btns = report[btnByte];
        bool is_pressed = (btns & 0x01) != 0;
        bool barrel = (btns & 0x02) != 0;
        int raw_x = ReadLE16(&report[xByte]);
        int raw_y = ReadLE16(&report[yByte]);

        out.raw_x = raw_x;
        out.raw_y = raw_y;
        out.pressure = is_pressed ? 2047 : 0;
        out.flags = (is_pressed ? 1 : 0) | 2 | (barrel ? 4 : 0);
        return DecodeReason::Ok;
    }

    auto IsZeroSpan = [](const uint8_t* p, int start, int end) noexcept {
        for (int i = start; i < end; ++i) if (p[i] != 0) return false;
        return true;
    };

    if (VendorID::IsXPPenFamily(spec.vid) || VendorID::IsVeikk(spec.vid) || VendorID::IsWacom(spec.vid)) {
        bool isLift = false;
        if (reportSize > 1) {
            if (report[1] == 0xC0 && (!VendorID::IsWacom(spec.vid) || IsZeroSpan(report, 2, (std::min)(reportSize, 9)))) {
                isLift = true;
            } else if (report[1] == 0x80 && IsZeroSpan(report, 2, (std::min)(reportSize, 9))) {
                isLift = true;
            }
        }
        if (VendorID::IsWacom(spec.vid) && reportSize > 0 && (report[0] == 0xC0 || report[0] == 0x80)) {
            if (report[0] == 0x80 || IsZeroSpan(report, 1, (std::min)(reportSize, 9))) {
                isLift = true;
            }
        }
        if (isLift) return DecodeReason::LiftSignature;
    }

    int raw_x = 0, raw_y = 0;
    bool is_pressed = false;
    bool in_range = true;
    bool barrel = false;
    uint16_t pressure = 0;
    
    if (VendorID::IsWacom(spec.vid)) {
        bool valid = false;
        if (reportSize > 0) {
            if (report[0] == spec.report_id) { valid = true; } 
            else if ((spec.report_id == 0x02 || spec.report_id == 0x10) && (report[0] == 0x10 || report[0] == 0x1E || report[0] == 0xC2 || report[0] == 0x82)) { valid = true; }
        }
        if (!valid) return DecodeReason::WrongReportId;
        // Bamboo/One family (CTL-470/471/480/671/...): the high nibble of byte 1
        // is 0xF for every valid pen frame (0xF0 hover, 0xF1 tip, 0xF2 side
        // button, 0xF3 tip+side). Rejecting 0xE0/0xF0 as control packets here
        // drops the entire in-range stream on those tablets.
        const bool bambooStatusNibble = (spec.report_id == 0x02 && spec.coord_bits == 16 &&
                                         spec.y_offset == 4 && spec.report_len <= 12);
        if (!bambooStatusNibble && reportSize > 1 &&
            ((report[1] & 0xF0) == 0xF0 || (report[1] & 0xF0) == 0xE0)) {
            return DecodeReason::ControlPacket;
        }
        const int xo = spec.x_offset;
        const int yo = spec.y_offset;
        const int min_len = (std::max)(xo + 2, yo + 2);
        if (reportSize < min_len) return DecodeReason::ShortReport;

        // Wacom Intuos / One: Bit 6 (0x40) is tool in proximity. Bit 0 (0x01) is tip.
        // Status reports with (report[1] == 0x80) without bit 6/tip/barrel/pressure are lift packets.
        const bool bit6 = (report[1] & 0x40) != 0;
        const bool rawTip = (report[1] & 0x01) != 0;
        const bool barrelBtn = (report[1] & 0x06) != 0;

        uint16_t peekPress = 0;
        const int eff_yo = (yo == 4 && (spec.coord_bits == 24 || (report[0] == 0x10 && reportSize >= 18))) ? 5 : yo;
        const bool is24bit = (spec.coord_bits == 24) || (xo == 2 && eff_yo == 5 && reportSize >= 10);
        if (is24bit) {
            if (reportSize >= 10) peekPress = ReadLE16(&report[8]) & 0x3FFF;
        } else if (xo == 2 && eff_yo == 4 && spec.coord_bits == 16) {
            if (reportSize >= 8) peekPress = ReadLE16(&report[6]) & 0x1FFF;
        } else {
            const int press_offset = (eff_yo >= 5) ? (eff_yo + 3) : 6;
            if (reportSize >= press_offset + 2) peekPress = ReadLE16(&report[press_offset]) & 0x1FFF;
        }

        const bool inRangeOrActive = bit6 || rawTip || barrelBtn || (peekPress > 0);
        if (inRangeOrActive) {
            if (is24bit) {
                raw_x = ReadLE_N(&report[2], 24);
                raw_y = ReadLE_N(&report[5], 24);
                pressure = peekPress;
            } else if (xo == 2 && eff_yo == 4 && spec.coord_bits == 16) [[likely]] {
                uint32_t xy = ReadLE32(&report[2]);
                raw_x = static_cast<int>(xy & 0xFFFF);
                raw_y = static_cast<int>(xy >> 16);
                pressure = peekPress;
            } else {
                const int coordBits = (eff_yo - xo <= 2) ? 16 : spec.coord_bits;
                raw_x = ReadCoord(&report[xo], coordBits);
                raw_y = ReadCoord(&report[eff_yo], coordBits);
                pressure = peekPress;
            }
            is_pressed = rawTip;
            barrel = barrelBtn;
            in_range = true;
        } else {
            return DecodeReason::LiftSignature;
        }
    }
    else if (VendorID::IsVeikk(spec.vid) || (reportSize >= 3 && (report[1] == 0x41 || report[1] == 0x42 || report[1] == 0x43))) {
        if (reportSize >= 3 && (report[1] == 0x42 || report[1] == 0x43)) {
            return DecodeReason::ControlPacket;
        }
        if (reportSize >= 3 && report[1] == 0x41 && (report[2] & 0xF0) != 0xA0) {
            return DecodeReason::LiftSignature;
        }
        if (reportSize >= 7 && report[1] == 0x41 && (report[2] & 0xF0) == 0xA0) {
            raw_x = ReadLE16(&report[3]);
            raw_y = ReadLE16(&report[5]);
            is_pressed = (report[2] & 0x01) != 0;
            barrel = (report[2] & 0x06) != 0;
            if (reportSize >= 9) {
                pressure = ReadLE16(&report[7]);
            }
        }
    }
    else if (VendorID::IsHuionFamily(spec.vid) && (report[0] == spec.report_id || report[0] == 0x08 || report[0] == 0x07 || report[0] == 0x09 || report[0] == 0x0A || report[0] == 0x0E)) {
        if (reportSize >= 2 && ((report[1] & 0xF0) == 0xE0 || (report[1] & 0xF0) == 0xF0)) {
            return DecodeReason::ControlPacket;
        }
        if (reportSize >= 6) {
            raw_x = ReadLE16(&report[2]);
            raw_y = ReadLE16(&report[4]);
            const bool canHaveHighY = (spec.max_y == 0 || spec.max_y > 0xFFFF);
            if (spec.coord_bits > 16) {
                if ((spec.coord_bits >= 24 && reportSize >= 10) || (reportSize >= 10 && report[9] != 0 && canHaveHighY)) {
                    raw_x |= (static_cast<int>(report[8] & 0x03) << 16);
                    if (canHaveHighY) {
                        raw_y |= (static_cast<int>(report[9] & 0x03) << 16);
                    }
                } else if (reportSize >= 9) {
                    if (report[8] & 0x01) raw_x |= (1 << 16);
                    if ((report[8] & 0x02) && canHaveHighY) raw_y |= (1 << 16);
                    if (spec.coord_bits >= 18) {
                        if (report[8] & 0x04) raw_x |= (1 << 17);
                        if ((report[8] & 0x08) && canHaveHighY) raw_y |= (1 << 17);
                    }
                }
            }
            is_pressed = (report[1] & 0x01) != 0;
            barrel = (report[1] & 0x06) != 0;
            if (reportSize >= 8) pressure = ReadLE16(&report[6]);
            if ((report[1] & 0x80) == 0 || report[1] == 0xC0 ||
                (report[1] == 0x80 && raw_x == 0 && raw_y == 0 && pressure == 0)) {
                in_range = false;
                is_pressed = false;
                raw_x = 0;
                raw_y = 0;
            }
        }
    }
    else if (VendorID::IsXPPenFamily(spec.vid)) {
        if (spec.report_id != 0 && report[0] != spec.report_id) return DecodeReason::WrongReportId;
        if (reportSize > 1 && ((report[1] & 0x10) != 0 || (report[1] & 0xF0) == 0xF0)) return DecodeReason::ControlPacket;
        if (reportSize >= 6) {
            const bool canHaveHighY = (spec.max_y == 0 || spec.max_y > 0xFFFF);
            if (spec.y_offset == 5 && reportSize >= 10) {
                raw_x = ReadLE_N(&report[2], 24);
                raw_y = ReadLE_N(&report[5], 24);
                pressure = ReadLE16(&report[8]);
            } else {
                raw_x = ReadLE16(&report[2]);
                raw_y = ReadLE16(&report[4]);
                if (spec.coord_bits > 16 && reportSize >= 10) {
                    raw_x |= (static_cast<int>(report[8] & 0x03) << 16);
                    if (canHaveHighY) {
                        raw_y |= (static_cast<int>(report[9] & 0x03) << 16);
                    }
                }
                if (reportSize >= 8) pressure = ReadLE16(&report[6]);
            }
            is_pressed = (report[1] & 0x01) != 0;
            barrel = (report[1] & 0x06) != 0;
            if ((report[1] & 0xE0) == 0 && raw_x == 0 && raw_y == 0 && pressure == 0) {
                in_range = false;
            }
        }
    }
    else {
        const int xo = spec.x_offset;
        const int yo = spec.y_offset;
        const int min_len = (std::max)(xo + 2, yo + 2);
        if (spec.report_id == 0 || report[0] == spec.report_id || report[0] == 0x10) {
            if (reportSize >= min_len) {
                raw_x = ReadCoord(&report[xo], spec.coord_bits);
                raw_y = ReadCoord(&report[yo], spec.coord_bits);
                if (reportSize >= 8) pressure = ReadLE16(&report[6]);
                is_pressed = (report[1] & 0x01) != 0;
                barrel = (report[1] & 0x06) != 0;
                in_range = ((report[1] & 0xE0) != 0) || (raw_x != 0) || (raw_y != 0) || (pressure != 0) || is_pressed || barrel;
            }
        } else {
            if (xo >= 1 && yo >= 1 && reportSize >= (std::max)(xo + 1, yo + 1)) {
                raw_x = ReadLE16(&report[xo - 1]);
                raw_y = ReadLE16(&report[yo - 1]);
                is_pressed = (report[0] & 0x01) != 0;
                barrel = (report[0] & 0x06) != 0;
            } else {
                return DecodeReason::WrongReportId;
            }
        }
    }

    const bool raw_hw_tip = (VendorID::IsWacom(spec.vid) ? in_range : is_pressed) && (pressure > 0);
    const uint16_t thresh = spec.tip_pressure_threshold > 0 ? spec.tip_pressure_threshold : 1;
    is_pressed = raw_hw_tip && (pressure >= thresh);

    if (raw_x == 0 && raw_y == 0 && !raw_hw_tip && !in_range) {
        return DecodeReason::ZeroFrame;
    }

    const int max_x_lim = spec.max_x > 0 ? spec.max_x : ((1 << spec.coord_bits) - 1);
    const int max_y_lim = spec.max_y > 0 ? spec.max_y : ((1 << spec.coord_bits) - 1);
    out.raw_x = std::clamp(raw_x, 0, max_x_lim);
    out.raw_y = std::clamp(raw_y, 0, max_y_lim);
    out.pressure = pressure;
    out.flags = (is_pressed ? 1 : 0) | (in_range ? 2 : 0) | (barrel ? 4 : 0) | (raw_hw_tip ? 8 : 0);
    return DecodeReason::Ok;
}
