#pragma once
#pragma warning(disable: 4324)
#include <string>
#include <vector>
#include <cstdint>

enum class InitStepType {
    SetFeature,
    SetOutputReport,
    WriteFile
};

namespace VendorID {
    constexpr uint16_t Wacom = 0x056A;
    constexpr uint16_t Wacom2 = 0x0531;
    constexpr uint16_t XPPen = 0x28BD;
    constexpr uint16_t UCLogic = 0x5543;
    constexpr uint16_t Huion = 0x256C;
    constexpr uint16_t Veikk1 = 0x2FEB;
    constexpr uint16_t Veikk2 = 0x2F88;
    constexpr uint16_t Artisul = 0x2610;
    constexpr uint16_t Winbest = 0x0416;
    constexpr uint16_t Ugee = 0x2724;
    constexpr uint16_t Xencelabs = 0x34A4;
    constexpr uint16_t Waltop = 0x172F;
    constexpr uint16_t Hanvon = 0x0B57;
    constexpr uint16_t Genius = 0x0458;

    constexpr bool IsWacom(uint16_t vid) noexcept {
        return vid == Wacom || vid == Wacom2;
    }
    constexpr bool IsXPPenFamily(uint16_t vid) noexcept {
        return vid == XPPen || vid == UCLogic || vid == Ugee || vid == Xencelabs;
    }
    constexpr bool IsHuionFamily(uint16_t vid) noexcept {
        return vid == Huion;
    }
    constexpr bool IsVeikk(uint16_t vid) noexcept {
        return vid == Veikk1 || vid == Veikk2;
    }
    constexpr bool IsKnownTabletVendor(uint16_t vid) noexcept {
        return vid == XPPen || vid == UCLogic || vid == Huion ||
            vid == Veikk1 || vid == Veikk2 || vid == Wacom || vid == Wacom2 ||
            vid == Artisul || vid == Winbest || vid == Ugee ||
            vid == Xencelabs || vid == Waltop || vid == Hanvon || vid == Genius;
    }
}


struct InitStep {
    InitStepType type;
    std::vector<uint8_t> data;
};

struct RuntimeTabletSpec {
    char name[64] = "Wacom One CTL-472";
    uint16_t vid = 0x056A;
    uint16_t pid = 0x037A;
    int32_t max_x = 15200;
    int32_t max_y = 9500;
    double phys_w = 152.0;
    double phys_h = 95.0;
    int32_t report_len = 10;
    int32_t report_id = 0x02;
    int32_t x_offset = 2;
    int32_t y_offset = 4;
    int32_t coord_bits = 16;
    uint16_t tip_pressure_threshold = 0;
    bool is_mouse_mode = false;
};

struct TabletSpec {
    std::string name = "Wacom One CTL-472";
    uint16_t vid = 0x056A;
    uint16_t pid = 0x037A;
    int32_t max_x = 15200;
    int32_t max_y = 9500;
    double phys_w = 152.0;
    double phys_h = 95.0;
    int32_t report_len = 10;
    int32_t report_id = 0x02;
    int32_t x_offset = 2;
    int32_t y_offset = 4;
    bool is_mouse_mode = false;
    std::vector<InitStep> init_steps;
    int32_t coord_bits = 16;
    uint16_t tip_pressure_threshold = 0;

    RuntimeTabletSpec ToRuntimeSpec() const noexcept {
        RuntimeTabletSpec r{};
        size_t n = (std::min)(name.size(), sizeof(r.name) - 1);
        std::memcpy(r.name, name.data(), n);
        r.name[n] = '\0';
        r.vid = vid;
        r.pid = pid;
        r.max_x = max_x;
        r.max_y = max_y;
        r.phys_w = phys_w;
        r.phys_h = phys_h;
        r.report_len = report_len;
        r.report_id = report_id;
        r.x_offset = x_offset;
        r.y_offset = y_offset;
        r.coord_bits = coord_bits;
        r.tip_pressure_threshold = tip_pressure_threshold;
        r.is_mouse_mode = is_mouse_mode;
        return r;
    }
};

struct PenSample {
    uint64_t qpc = 0;
    int32_t raw_x = 0;
    int32_t raw_y = 0;
    uint16_t pressure = 0;
    uint8_t flags = 0;
    uint8_t endpoint = 0;
};

enum class DecodeReason {
    Ok,
    WrongReportId,
    ShortReport,
    ControlPacket,
    LiftSignature,
    ZeroFrame
};

inline const char* DecodeReasonToString(DecodeReason r) noexcept {
    switch (r) {
        case DecodeReason::Ok: return "Ok";
        case DecodeReason::WrongReportId: return "WrongReportId";
        case DecodeReason::ShortReport: return "ShortReport";
        case DecodeReason::ControlPacket: return "ControlPacket";
        case DecodeReason::LiftSignature: return "LiftSignature";
        case DecodeReason::ZeroFrame: return "ZeroFrame";
        default: return "Unknown";
    }
}

struct alignas(64) TransformConfig {
    alignas(16) double mx[2] = { 0.0, 0.0 }; // knx * vscale
    alignas(16) double my[2] = { 0.0, 0.0 }; // kny * vscale
    alignas(16) double mc[2] = { 0.5, 0.5 }; // knc * vscale + vshift

    alignas(16) double knx[2] = { 0.0, 0.0 }; // Normalized scale for raw_x -> [0, 1]
    alignas(16) double kny[2] = { 0.0, 0.0 }; // Normalized scale for raw_y -> [0, 1]
    alignas(16) double knc[2] = { 0.0, 0.0 }; // Normalized constant offset

    alignas(16) double vscale[2] = { 65535.0, 65535.0 }; // Screen scale vector [X, Y]
    alignas(16) double vshift[2] = { 0.5, 0.5 };         // Screen shift vector [X, Y]

    double width_mm = 152.0;
    double height_mm = 95.0;
    double cx = 76.0;
    double cy = 47.5;
    double rotation_deg = 0.0;
    int monitor_idx = 0;

    double extrapolation_tau = 2.5;
    double extrapolation_mm = 2.5;
    int filter_percent = 25;
    int motion_filter_percent = 40;
    int spin_percent = 100;
    bool clip_area = false;
    bool extrapolation = false;
    bool unlock_limits = false;
};

DecodeReason DecodeSample(const uint8_t* report, int reportSize, const RuntimeTabletSpec& spec, PenSample& out) noexcept;

inline DecodeReason DecodeSample(const uint8_t* report, int reportSize, const TabletSpec& spec, PenSample& out) noexcept {
    return DecodeSample(report, reportSize, spec.ToRuntimeSpec(), out);
}

// Over 160 tablet models supported natively with zero heap overhead and zero file pollution
struct BuiltinTabletDef {
    uint16_t vid;
    uint16_t pid;
    int max_x;
    int max_y;
    double phys_w;
    double phys_h;
    int report_len;
    uint8_t report_id;
    uint8_t x_offset;
    uint8_t y_offset;
    const char* name;
    const char* init_output;
    const char* init_feature;
};

static const BuiltinTabletDef s_builtinTablets[] = {
    { 0x256C, 0x006D, 33020, 20320, 165.10, 101.60, 12, 0x08, 2, 4, "Gaomon S620", nullptr, nullptr },
    { 0x256C, 0x006E, 20480, 12790, 101.60, 56.60, 8, 0x07, 2, 4, "Huion H420", nullptr, nullptr },
    { 0x256C, 0x006D, 24384, 15240, 121.92, 76.20, 12, 0x08, 2, 4, "Huion H430P", nullptr, nullptr },
    { 0x256C, 0x006D, 32000, 20000, 160.00, 100.00, 12, 0x08, 2, 4, "Huion H640P", nullptr, nullptr },
    { 0x256C, 0x006D, 32000, 20000, 160.00, 101.60, 12, 0x08, 2, 4, "Huion HS64", nullptr, nullptr },
    { 0x056A, 0x03F5, 75536, 47210, 159.60, 99.75, 18, 0x10, 2, 5, "Wacom Intuos Pro S (2025)", nullptr, nullptr },
    { 0x056A, 0x03F6, 89600, 59200, 224.00, 148.00, 18, 0x10, 2, 5, "Wacom Intuos Pro M (2025)", nullptr, nullptr },
    { 0x056A, 0x03F7, 124400, 86400, 311.00, 216.00, 18, 0x10, 2, 5, "Wacom Intuos Pro L (2025)", nullptr, nullptr },
    { 0x056A, 0x03CE, 15200, 9500, 152.00, 95.00, 10, 0x02, 2, 4, "Wacom One S (Gen 2)", nullptr, "0x02 0x02" },
    { 0x056A, 0x03CF, 21600, 13500, 216.00, 135.00, 10, 0x02, 2, 4, "Wacom One M (Gen 2)", nullptr, "0x02 0x02" },
    { 0x056A, 0x03D0, 15200, 9500, 152.00, 95.00, 10, 0x02, 2, 4, "Wacom One S (Gen 2)", nullptr, "0x02 0x02" },
    { 0x056A, 0x03D1, 21600, 13500, 216.00, 135.00, 10, 0x02, 2, 4, "Wacom One M (Gen 2)", nullptr, "0x02 0x02" },
    { 0x256C, 0x006D, 50800, 31750, 254.00, 158.75, 12, 0x08, 2, 4, "Gaomon M106K Pro", nullptr, nullptr },
    { 0x256C, 0x006E, 40000, 25000, 200.00, 125.00, 12, 0x08, 2, 4, "Gaomon M106K", nullptr, nullptr },
    { 0x256C, 0x0064, 50800, 31750, 254.00, 158.75, 12, 0x08, 2, 4, "Gaomon 1060 Pro", nullptr, nullptr },
    { 0x256C, 0x006F, 50800, 31750, 254.00, 158.75, 12, 0x08, 2, 4, "Gaomon M106K Pro", nullptr, nullptr },
    { 0x256C, 0x006D, 32000, 24000, 160.00, 120.00, 8, 0x08, 2, 4, "Gaomon S56K", nullptr, nullptr },
    { 0x256C, 0x006E, 32000, 24000, 160.00, 120.00, 8, 0x08, 2, 4, "Gaomon S56K", nullptr, nullptr },
    { 0x256C, 0x006E, 32000, 24000, 160.00, 120.00, 16, 0x08, 2, 4, "Gaomon S56K", nullptr, nullptr },
    { 0x256C, 0x0061, 69088, 43180, 345.44, 215.90, 12, 0x08, 2, 4, "Huion G930L", nullptr, nullptr },
    { 0x256C, 0x0068, 53340, 33340, 266.70, 166.70, 12, 0x08, 2, 4, "Huion H1061P", nullptr, nullptr },
    { 0x256C, 0x0066, 32000, 20000, 160.00, 100.00, 12, 0x08, 2, 4, "Huion H641P", nullptr, nullptr },
    { 0x256C, 0x0067, 44200, 27600, 221.00, 138.00, 12, 0x08, 2, 4, "Huion H951P", nullptr, nullptr },
    { 0x256C, 0x006D, 50800, 31750, 254.00, 158.75, 12, 0x08, 2, 4, "Huion HS610 (L610)", nullptr, nullptr },
    { 0x256C, 0x006E, 50800, 31750, 254.00, 158.75, 12, 0x08, 2, 4, "Huion HS610 (L610)", nullptr, nullptr },
    { 0x256C, 0x2008, 58760, 33040, 293.80, 165.20, 14, 0x08, 2, 4, "Huion Kamvas 13 (Gen 3)", nullptr, nullptr },
    { 0x256C, 0x006B, 81792, 46006, 408.96, 230.03, 14, 0x08, 2, 4, "Huion Kamvas Pro 19 (4K)", nullptr, nullptr },
    { 0x256C, 0x0060, 53340, 33340, 266.70, 166.70, 12, 0x08, 2, 4, "Huion Q630M", nullptr, nullptr },
    { 0x256C, 0x006E, 55200, 34498, 350.52, 219.06, 64, 0x08, 2, 4, "Huion WH1409 V2 (Variant 2)", nullptr, nullptr },
    { 0x2FEB, 0x0006, 50800, 30480, 254.00, 152.40, 9, 0x02, 3, 5, "VEIKK A15 Pro", "0x09 0x01 0x04", nullptr },
    { 0x2FEB, 0x0006, 50800, 30480, 254.00, 152.40, 13, 0x02, 3, 5, "VEIKK A15 Pro", "0x09 0x01 0x04", nullptr },
    { 0x2FEB, 0x0004, 50800, 30480, 254.00, 152.40, 9, 0x02, 3, 5, "VEIKK A15", "0x09 0x01 0x04", nullptr },
    { 0x2FEB, 0x0004, 50800, 31750, 254.00, 152.40, 13, 0x02, 3, 5, "VEIKK A15 V2", "0x09 0x01 0x04", nullptr },
    { 0x2FEB, 0x0002, 50800, 31750, 254.00, 158.75, 13, 0x02, 3, 5, "VEIKK A30 V2", "0x09 0x01 0x04", nullptr },
    { 0x2FEB, 0x0002, 50800, 30480, 254.00, 152.40, 9, 0x02, 3, 5, "VEIKK A30", "0x09 0x01 0x04", nullptr },
    { 0x2FEB, 0x0003, 50800, 30480, 254.00, 152.40, 13, 0x02, 3, 5, "VEIKK A50 (Variant 2)", "0x09 0x01 0x04", nullptr },
    { 0x2FEB, 0x0003, 50800, 30480, 254.00, 152.40, 9, 0x02, 3, 5, "VEIKK A50", "0x09 0x01 0x04", nullptr },
    { 0x2FEB, 0x0003, 50800, 30480, 254.00, 152.40, 8, 0x02, 3, 5, "VEIKK A50", "0x09 0x01 0x04", nullptr },
    { 0x2FEB, 0x0001, 30480, 20320, 152.40, 101.60, 13, 0x02, 3, 5, "VEIKK S640 V2", "0x09 0x01 0x04", nullptr },
    { 0x2FEB, 0x0001, 30480, 20320, 152.40, 101.60, 9, 0x02, 3, 5, "VEIKK S640", "0x09 0x01 0x04", nullptr },
    { 0x2FEB, 0x0008, 50800, 31750, 254.00, 158.75, 13, 0x02, 3, 5, "VEIKK VK1060", "0x09 0x01 0x04", nullptr },
    { 0x2FEB, 0x0007, 50800, 31750, 254.00, 158.75, 13, 0x02, 3, 5, "VEIKK VK1060PRO", "0x09 0x01 0x04", nullptr },
    { 0x2FEB, 0x0009, 50800, 31750, 101.60, 76.20, 13, 0x02, 3, 5, "VEIKK VK430", "0x09 0x01 0x04", nullptr },
    { 0x2FEB, 0x000B, 50800, 31750, 254.00, 158.75, 13, 0x02, 3, 5, "VEIKK Voila (VO1060)", "0x09 0x01 0x04", nullptr },
    { 0x2FEB, 0x0005, 30480, 20320, 152.40, 101.60, 13, 0x02, 3, 5, "VEIKK VK640", "0x09 0x01 0x04", nullptr },
    { 0x056A, 0x0017, 14760, 9225, 147.60, 92.25, 9, 0x02, 2, 4, "Wacom CTE-450", nullptr, "0x02 0x02" },
    { 0x0531, 0x0100, 15200, 9500, 152.00, 95.00, 192, 0x02, 2, 4, "Wacom CTC-4110WL", nullptr, nullptr },
    { 0x0531, 0x0102, 21600, 13500, 216.00, 135.00, 192, 0x02, 2, 4, "Wacom CTC-6110WL", nullptr, nullptr },
    { 0x0531, 0x0103, 21600, 13500, 216.00, 135.00, 19, 0x02, 2, 4, "Wacom CTC-6110WL", nullptr, nullptr },
    { 0x056A, 0x0013, 10208, 7424, 127.60, 92.80, 8, 0x02, 2, 4, "Wacom CTE-430", nullptr, "0x02 0x02" },
    { 0x056A, 0x0013, 10208, 7424, 127.60, 92.80, 9, 0x02, 2, 4, "Wacom CTE-430", nullptr, "0x02 0x02" },
    { 0x056A, 0x0015, 10208, 7424, 127.60, 92.80, 9, 0x02, 2, 4, "Wacom CTE-440", nullptr, "0x02 0x02" },
    { 0x056A, 0x0015, 10208, 7424, 127.60, 92.80, 8, 0x02, 2, 4, "Wacom CTE-440", nullptr, "0x02 0x02" },
    { 0x056A, 0x0015, 10208, 7424, 127.60, 92.80, 10, 0x02, 2, 4, "Wacom CTE-440", nullptr, "0x02 0x02" },
    { 0x056A, 0x006A, 15200, 9500, 152.00, 95.00, 8, 0x02, 2, 4, "Wacom CTE-460", nullptr, "0x02 0x02" },
    { 0x056A, 0x006A, 15200, 9500, 152.00, 95.00, 9, 0x02, 2, 4, "Wacom CTE-460", nullptr, "0x02 0x02" },
    { 0x056A, 0x0014, 16704, 12064, 208.80, 150.80, 8, 0x02, 2, 4, "Wacom CTE-630", nullptr, "0x02 0x02" },
    { 0x056A, 0x0014, 16704, 12064, 208.80, 150.80, 9, 0x02, 2, 4, "Wacom CTE-630", nullptr, "0x02 0x02" },
    { 0x056A, 0x0018, 21648, 13530, 216.48, 135.30, 9, 0x02, 2, 4, "Wacom CTE-650", nullptr, "0x02 0x02" },
    { 0x056A, 0x006B, 21648, 13500, 216.48, 135.00, 8, 0x02, 2, 4, "Wacom CTE-660", nullptr, "0x02 0x02" },
    { 0x056A, 0x0016, 16704, 12064, 208.80, 150.80, 8, 0x02, 2, 4, "Wacom CTE-640", nullptr, "0x02 0x02" },
    { 0x056A, 0x0016, 16704, 12064, 208.80, 150.80, 9, 0x02, 2, 4, "Wacom CTE-640", nullptr, "0x02 0x02" },
    { 0x056A, 0x0319, 10690, 6680, 107.00, 67.00, 32, 0x02, 2, 4, "Wacom CTH-300", nullptr, "0x02 0x02" },
    { 0x056A, 0x0069, 5104, 3712, 127.60, 92.80, 8, 0x02, 2, 4, "Wacom CTF-430", nullptr, "0x02 0x02" },
    { 0x056A, 0x00D6, 14720, 9200, 147.20, 92.00, 9, 0x02, 2, 4, "Wacom CTH-460", nullptr, "0x02 0x02" },
    { 0x056A, 0x00D6, 14720, 9200, 147.20, 92.00, 11, 0x02, 2, 4, "Wacom CTH-460", nullptr, "0x02 0x02" },
    { 0x056A, 0x00D1, 14720, 9200, 147.20, 92.00, 20, 0x02, 2, 4, "Wacom CTH-460", nullptr, "0x02 0x02" },
    { 0x056A, 0x00D2, 14720, 9200, 147.20, 92.00, 9, 0x02, 2, 4, "Wacom CTH-461", nullptr, "0x02 0x02" },
    { 0x056A, 0x00D2, 14720, 9200, 147.20, 92.00, 11, 0x02, 2, 4, "Wacom CTH-461", nullptr, "0x02 0x02" },
    { 0x056A, 0x00D7, 14720, 9200, 147.20, 92.00, 9, 0x02, 2, 4, "Wacom CTH-461", nullptr, "0x02 0x02" },
    { 0x056A, 0x00DA, 14720, 9200, 147.20, 92.00, 9, 0x02, 2, 4, "Wacom CTH-461", nullptr, "0x02 0x02" },
    { 0x056A, 0x0318, 10690, 6680, 107.00, 67.00, 64, 0x02, 2, 4, "Wacom CTH-301", nullptr, "0x02 0x02" },
    { 0x056A, 0x00DE, 14720, 9200, 147.20, 92.00, 10, 0x02, 2, 4, "Wacom CTH-470", nullptr, "0x02 0x02" },
    { 0x056A, 0x00DE, 14720, 9200, 147.20, 92.00, 11, 0x02, 2, 4, "Wacom CTH-470", nullptr, "0x02 0x02" },
    { 0x056A, 0x0302, 15200, 9500, 152.00, 95.00, 10, 0x02, 2, 4, "Wacom CTH-480", nullptr, "0x02 0x02" },
    { 0x056A, 0x0302, 15200, 9500, 152.00, 95.00, 11, 0x02, 2, 4, "Wacom CTH-480", nullptr, "0x02 0x02" },
    { 0x056A, 0x033C, 15200, 9500, 152.00, 95.00, 10, 0x02, 2, 4, "Wacom CTH-490", nullptr, "0x02 0x02" },
    { 0x056A, 0x033C, 15200, 9500, 152.00, 95.00, 11, 0x02, 2, 4, "Wacom CTH-490", nullptr, "0x02 0x02" },
    { 0x056A, 0x00DF, 21648, 13700, 216.48, 137.00, 10, 0x02, 2, 4, "Wacom CTH-670", nullptr, "0x02 0x02" },
    { 0x056A, 0x00DF, 21648, 13700, 216.48, 137.00, 11, 0x02, 2, 4, "Wacom CTH-670", nullptr, "0x02 0x02" },
    { 0x056A, 0x00D3, 21648, 13700, 216.48, 137.00, 9, 0x02, 2, 4, "Wacom CTH-661", nullptr, "0x02 0x02" },
    { 0x056A, 0x00D3, 21648, 13700, 216.48, 137.00, 10, 0x02, 2, 4, "Wacom CTH-661", nullptr, "0x02 0x02" },
    { 0x056A, 0x00DB, 21648, 13700, 216.48, 137.00, 9, 0x02, 2, 4, "Wacom CTH-661", nullptr, "0x02 0x02" },
    { 0x056A, 0x00D8, 21648, 13700, 216.48, 137.00, 9, 0x02, 2, 4, "Wacom CTH-661", nullptr, "0x02 0x02" },
    { 0x056A, 0x0303, 21600, 13500, 216.00, 135.00, 10, 0x02, 2, 4, "Wacom CTH-680", nullptr, "0x02 0x02" },
    { 0x056A, 0x0303, 21600, 13500, 216.00, 135.00, 11, 0x02, 2, 4, "Wacom CTH-680", nullptr, "0x02 0x02" },
    { 0x056A, 0x033E, 21600, 13500, 216.00, 135.00, 10, 0x02, 2, 4, "Wacom CTH-690", nullptr, "0x02 0x02" },
    { 0x056A, 0x033E, 21600, 13500, 216.00, 135.00, 11, 0x02, 2, 4, "Wacom CTH-690", nullptr, "0x02 0x02" },
    { 0x056A, 0x0374, 15200, 9500, 152.00, 95.00, 192, 0x10, 2, 5, "Wacom CTL-4100", nullptr, "0x02 0x02" },
    { 0x056A, 0x0374, 15200, 9500, 152.00, 95.00, 193, 0x10, 2, 5, "Wacom CTL-4100", nullptr, "0x02 0x02" },
    { 0x056A, 0x0376, 15200, 9500, 152.00, 95.00, 64, 0x10, 2, 5, "Wacom CTL-4100WL", nullptr, "0x02 0x02" },
    { 0x056A, 0x0376, 15200, 9500, 152.00, 95.00, 192, 0x10, 2, 5, "Wacom CTL-4100WL", nullptr, "0x02 0x02" },
    { 0x056A, 0x0376, 15200, 9500, 152.00, 95.00, 193, 0x10, 2, 5, "Wacom CTL-4100WL", nullptr, "0x02 0x02" },
    { 0x056A, 0x0377, 15200, 9500, 152.00, 95.00, 361, 0x10, 2, 5, "Wacom CTL-4100WL", nullptr, "0x02 0x02" },
    { 0x056A, 0x0377, 15200, 9500, 152.00, 95.00, 193, 0x10, 2, 5, "Wacom CTL-4100WL", nullptr, "0x02 0x02" },
    { 0x056A, 0x03C5, 15200, 9500, 152.00, 95.00, 192, 0x10, 2, 5, "Wacom CTL-4100WL", nullptr, "0x02 0x02" },
    { 0x056A, 0x03C5, 15200, 9500, 152.00, 95.00, 193, 0x10, 2, 5, "Wacom CTL-4100WL", nullptr, "0x02 0x02" },
    { 0x056A, 0x00D4, 14720, 9200, 147.20, 92.00, 9, 0x02, 2, 4, "Wacom CTL-460", nullptr, "0x02 0x02" },
    { 0x056A, 0x00D4, 14720, 9200, 147.20, 92.00, 11, 0x02, 2, 4, "Wacom CTL-460", nullptr, "0x02 0x02" },
    { 0x056A, 0x0300, 15200, 9500, 152.00, 95.00, 10, 0x02, 2, 4, "Wacom CTL-471", nullptr, "0x02 0x02" },
    { 0x056A, 0x0300, 15200, 9500, 152.00, 95.00, 11, 0x02, 2, 4, "Wacom CTL-471", nullptr, "0x02 0x02" },
    { 0x056A, 0x00DD, 14720, 9200, 147.20, 92.00, 10, 0x02, 2, 4, "Wacom CTL-470", nullptr, "0x02 0x02" },
    { 0x056A, 0x00DD, 14720, 9200, 147.20, 92.00, 11, 0x02, 2, 4, "Wacom CTL-470", nullptr, "0x02 0x02" },
    { 0x056A, 0x0375, 21600, 13500, 216.00, 135.00, 192, 0x10, 2, 5, "Wacom CTL-6100", nullptr, "0x02 0x02" },
    { 0x056A, 0x030E, 15200, 9500, 152.00, 95.00, 10, 0x02, 2, 4, "Wacom CTL-480", nullptr, "0x02 0x02" },
    { 0x056A, 0x030E, 15200, 9500, 152.00, 95.00, 11, 0x02, 2, 4, "Wacom CTL-480", nullptr, "0x02 0x02" },
    { 0x056A, 0x037A, 15200, 9500, 152.00, 95.00, 10, 0x02, 2, 4, "Wacom CTL-472", nullptr, "0x02 0x02" },
    { 0x056A, 0x037A, 15200, 9500, 152.00, 95.00, 11, 0x02, 2, 4, "Wacom CTL-472", nullptr, "0x02 0x02" },
    { 0x056A, 0x033B, 15200, 9500, 152.00, 95.00, 10, 0x02, 2, 4, "Wacom CTL-490", nullptr, "0x02 0x02" },
    { 0x056A, 0x033B, 15200, 9500, 152.00, 95.00, 11, 0x02, 2, 4, "Wacom CTL-490", nullptr, "0x02 0x02" },
    { 0x056A, 0x0378, 21600, 13500, 216.00, 135.00, 192, 0x10, 2, 5, "Wacom CTL-6100WL", nullptr, "0x02 0x02" },
    { 0x056A, 0x03C7, 21600, 13500, 216.00, 135.00, 192, 0x10, 2, 5, "Wacom CTL-6100WL", nullptr, "0x02 0x02" },
    { 0x056A, 0x0301, 21648, 13530, 216.48, 135.30, 10, 0x02, 2, 4, "Wacom CTL-671", nullptr, "0x02 0x02" },
    { 0x056A, 0x037B, 21600, 13500, 216.00, 135.00, 10, 0x02, 2, 4, "Wacom CTL-672", nullptr, "0x02 0x02" },
    { 0x056A, 0x037B, 21600, 13500, 216.00, 135.00, 11, 0x02, 2, 4, "Wacom CTL-672", nullptr, "0x02 0x02" },
    { 0x056A, 0x0323, 21600, 13500, 216.00, 135.00, 10, 0x02, 2, 4, "Wacom CTL-680", nullptr, "0x02 0x02" },
    { 0x056A, 0x0323, 21600, 13500, 216.00, 135.00, 11, 0x02, 2, 4, "Wacom CTL-680", nullptr, "0x02 0x02" },
    { 0x056A, 0x03A6, 29434, 16556, 294.34, 165.56, 192, 0x02, 2, 4, "Wacom DTC-133", nullptr, "0x02 0x02" },
    { 0x056A, 0x03A6, 29434, 16556, 294.34, 165.56, 193, 0x02, 2, 4, "Wacom DTC-133", nullptr, "0x02 0x02" },
    { 0x056A, 0x033D, 21600, 13500, 216.00, 135.00, 10, 0x02, 2, 4, "Wacom CTL-690", nullptr, "0x02 0x02" },
    { 0x056A, 0x033D, 21600, 13500, 216.00, 135.00, 11, 0x02, 2, 4, "Wacom CTL-690", nullptr, "0x02 0x02" },
    { 0x056A, 0x034F, 59552, 33848, 297.76, 169.24, 192, 0x02, 2, 4, "Wacom DTH-1320", nullptr, "0x02 0x02" },
    { 0x056A, 0x03C0, 120032, 67868, 600.16, 339.34, 192, 0x02, 2, 4, "Wacom Cintiq Pro 27 (DTH-271)", nullptr, "0x02 0x02" },
    { 0x056A, 0x03F0, 59552, 33848, 297.76, 169.24, 192, 0x02, 2, 4, "Wacom Movink 13 (DTH-135)", nullptr, "0x02 0x02" },
    { 0x056A, 0x0304, 59800, 34200, 299.00, 171.00, 10, 0x02, 2, 4, "Wacom Cintiq 13HD (DTK-1300)", nullptr, "0x02 0x02" },
    { 0x056A, 0x0390, 69632, 39518, 348.16, 197.59, 192, 0x02, 2, 4, "Wacom Cintiq 16 (DTK1660)", nullptr, "0x02 0x02" },
    { 0x056A, 0x03AE, 69632, 39518, 348.16, 197.59, 192, 0x02, 2, 4, "Wacom Cintiq 16 (DTK1660)", nullptr, "0x02 0x02" },
    { 0x056A, 0x00F9, 95040, 54260, 479.00, 271.00, 5, 0x02, 2, 4, "Wacom Cintiq 22HD (DTK-2200)", nullptr, "0x02 0x02" },
    { 0x056A, 0x00FA, 95040, 54260, 479.00, 271.00, 10, 0x02, 2, 4, "Wacom Cintiq 22HD (DTK-2200)", nullptr, "0x02 0x02" },
    { 0x056A, 0x0011, 10208, 7424, 127.60, 92.80, 8, 0x02, 2, 4, "Wacom ET-0405A-U", nullptr, "0x02 0x02" },
    { 0x056A, 0x0011, 10208, 7424, 127.60, 92.80, 9, 0x02, 2, 4, "Wacom ET-0405A-U", nullptr, "0x02 0x02" },
    { 0x056A, 0x00C6, 52220, 32640, 261.10, 163.20, 10, 0x02, 2, 4, "Wacom Cintiq 12WX (DTZ-1200W)", nullptr, "0x02 0x02" },
    { 0x056A, 0x0010, 10208, 7424, 127.60, 92.80, 8, 0x02, 2, 4, "Wacom ET-0405-U", nullptr, "0x02 0x02" },
    { 0x056A, 0x0010, 10208, 7424, 127.60, 92.80, 9, 0x02, 2, 4, "Wacom ET-0405-U", nullptr, "0x02 0x02" },
    { 0x056A, 0x0060, 5104, 3712, 127.60, 92.80, 8, 0x02, 2, 4, "Wacom FT-0405-U", nullptr, "0x02 0x02" },
    { 0x056A, 0x0060, 5104, 3712, 127.60, 92.80, 9, 0x02, 2, 4, "Wacom FT-0405-U", nullptr, "0x02 0x02" },
    { 0x056A, 0x0020, 25400, 21200, 127.00, 106.00, 10, 0x02, 2, 4, "Wacom GD-0405-U", nullptr, "0x02 0x02" },
    { 0x056A, 0x0020, 25400, 21200, 127.00, 106.00, 11, 0x02, 2, 4, "Wacom GD-0405-U", nullptr, "0x02 0x02" },
    { 0x056A, 0x0021, 40640, 32480, 203.20, 162.40, 10, 0x02, 2, 4, "Wacom GD-0608-U", nullptr, "0x02 0x02" },
    { 0x056A, 0x0021, 40640, 32480, 203.20, 162.40, 11, 0x02, 2, 4, "Wacom GD-0608-U", nullptr, "0x02 0x02" },
    { 0x056A, 0x0022, 60960, 48120, 304.80, 240.60, 10, 0x02, 2, 4, "Wacom GD-0912-U", nullptr, "0x02 0x02" },
    { 0x056A, 0x0022, 60960, 48120, 304.80, 240.60, 11, 0x02, 2, 4, "Wacom GD-0912-U", nullptr, "0x02 0x02" },
    { 0x056A, 0x0023, 60960, 63360, 304.80, 316.80, 10, 0x02, 2, 4, "Wacom GD-1212-U", nullptr, "0x02 0x02" },
    { 0x056A, 0x0023, 60960, 63360, 304.80, 316.80, 11, 0x02, 2, 4, "Wacom GD-1212-U", nullptr, "0x02 0x02" },
    { 0x056A, 0x0024, 91440, 63360, 457.20, 316.80, 10, 0x02, 2, 4, "Wacom GD-1218-U", nullptr, "0x02 0x02" },
    { 0x056A, 0x0024, 91440, 63360, 457.20, 316.80, 11, 0x02, 2, 4, "Wacom GD-1218-U", nullptr, "0x02 0x02" },
    { 0x056A, 0x0065, 14760, 9225, 147.60, 92.25, 5, 0x02, 2, 4, "Wacom MTE-450", nullptr, "0x02 0x02" },
    { 0x056A, 0x0065, 14760, 9225, 147.60, 92.25, 9, 0x02, 2, 4, "Wacom MTE-450", nullptr, "0x02 0x02" },
    { 0x056A, 0x0314, 31496, 19685, 157.48, 98.42, 10, 0x02, 2, 4, "Wacom PTH-451", nullptr, "0x02 0x02" },
    { 0x056A, 0x0314, 31496, 19685, 157.48, 98.42, 11, 0x02, 2, 4, "Wacom PTH-451", nullptr, "0x02 0x02" },
    { 0x056A, 0x0392, 31920, 19950, 159.60, 99.75, 192, 0x02, 2, 4, "Wacom PTH-460", nullptr, "0x02 0x02" },
    { 0x056A, 0x0392, 31920, 19950, 159.60, 99.75, 193, 0x02, 2, 4, "Wacom PTH-460", nullptr, "0x02 0x02" },
    { 0x056A, 0x03DC, 31920, 19950, 159.60, 99.75, 192, 0x02, 2, 4, "Wacom PTH-460", nullptr, "0x02 0x02" },
    { 0x056A, 0x0027, 44704, 27940, 223.52, 139.70, 10, 0x02, 2, 4, "Wacom PTH-650", nullptr, "0x02 0x02" },
    { 0x056A, 0x0027, 44704, 27940, 223.52, 139.70, 11, 0x02, 2, 4, "Wacom PTH-650", nullptr, "0x02 0x02" },
    { 0x056A, 0x0357, 44800, 29600, 224.00, 148.00, 192, 0x02, 2, 4, "Wacom PTH-660", nullptr, "0x02 0x02" },
    { 0x056A, 0x0360, 44800, 29600, 224.00, 148.00, 361, 0x02, 2, 4, "Wacom PTH-660", nullptr, "0x02 0x02" },
    { 0x056A, 0x0317, 65024, 40640, 325.12, 203.20, 10, 0x02, 2, 4, "Wacom PTH-851", nullptr, "0x02 0x02" },
    { 0x056A, 0x0358, 62200, 43200, 311.00, 216.00, 192, 0x02, 2, 4, "Wacom PTH-860", nullptr, "0x02 0x02" },
    { 0x056A, 0x0358, 62200, 43200, 311.00, 216.00, 193, 0x02, 2, 4, "Wacom PTH-860", nullptr, "0x02 0x02" },
    { 0x056A, 0x0317, 65024, 40640, 325.12, 203.20, 11, 0x02, 2, 4, "Wacom PTH-851", nullptr, "0x02 0x02" },
    { 0x056A, 0x00BB, 97536, 60960, 487.68, 304.80, 10, 0x02, 2, 4, "Wacom PTK-1240", nullptr, "0x02 0x02" },
    { 0x056A, 0x0315, 44704, 27940, 223.52, 139.70, 10, 0x02, 2, 4, "Wacom PTH-651", nullptr, "0x02 0x02" },
    { 0x056A, 0x0315, 44704, 27940, 223.52, 139.70, 11, 0x02, 2, 4, "Wacom PTH-651", nullptr, "0x02 0x02" },
    { 0x056A, 0x00BB, 97536, 60960, 487.68, 304.80, 11, 0x02, 2, 4, "Wacom PTK-1240", nullptr, "0x02 0x02" },
    { 0x056A, 0x0026, 31496, 19685, 157.48, 98.42, 10, 0x02, 2, 4, "Wacom PTH-450", nullptr, "0x02 0x02" },
    { 0x056A, 0x0026, 31496, 19685, 157.48, 98.42, 11, 0x02, 2, 4, "Wacom PTH-450", nullptr, "0x02 0x02" },
    { 0x056A, 0x0028, 65024, 40640, 325.12, 203.20, 10, 0x02, 2, 4, "Wacom PTH-850", nullptr, "0x02 0x02" },
    { 0x056A, 0x0028, 65024, 40640, 325.12, 203.20, 11, 0x02, 2, 4, "Wacom PTH-850", nullptr, "0x02 0x02" },
    { 0x056A, 0x0029, 31496, 19685, 157.48, 98.42, 10, 0x02, 2, 4, "Wacom PTK-450", nullptr, "0x02 0x02" },
    { 0x056A, 0x0029, 31496, 19685, 157.48, 98.42, 11, 0x02, 2, 4, "Wacom PTK-450", nullptr, "0x02 0x02" },
    { 0x056A, 0x00B8, 31496, 19685, 157.48, 98.42, 10, 0x02, 2, 4, "Wacom PTK-440", nullptr, "0x02 0x02" },
    { 0x056A, 0x00B8, 31496, 19685, 157.48, 98.42, 11, 0x02, 2, 4, "Wacom PTK-440", nullptr, "0x02 0x02" },
    { 0x056A, 0x00BC, 40640, 25400, 203.20, 127.00, 10, 0x02, 2, 4, "Wacom PTK-540WL", nullptr, "0x02 0x02" },
    { 0x056A, 0x00BC, 40640, 25400, 203.20, 127.00, 11, 0x02, 2, 4, "Wacom PTK-540WL", nullptr, "0x02 0x02" },
    { 0x056A, 0x002A, 44704, 27940, 223.52, 139.70, 10, 0x02, 2, 4, "Wacom PTK-650", nullptr, "0x02 0x02" },
    { 0x056A, 0x002A, 44704, 27940, 223.52, 139.70, 11, 0x02, 2, 4, "Wacom PTK-650", nullptr, "0x02 0x02" },
    { 0x056A, 0x00B9, 44704, 27940, 223.52, 139.70, 10, 0x02, 2, 4, "Wacom PTK-640", nullptr, "0x02 0x02" },
    { 0x056A, 0x00B9, 44704, 27940, 223.52, 139.70, 11, 0x02, 2, 4, "Wacom PTK-640", nullptr, "0x02 0x02" },
    { 0x056A, 0x0003, 20480, 15360, 204.80, 153.60, 8, 0x02, 2, 4, "Wacom PTU-600U", nullptr, "0x02 0x02" },
    { 0x056A, 0x00BA, 65024, 40640, 325.12, 203.20, 10, 0x02, 2, 4, "Wacom PTK-840", nullptr, "0x02 0x02" },
    { 0x056A, 0x00BA, 65024, 40640, 325.12, 203.20, 11, 0x02, 2, 4, "Wacom PTK-840", nullptr, "0x02 0x02" },
    { 0x056A, 0x00B4, 97536, 60960, 487.68, 304.80, 10, 0x02, 2, 4, "Wacom PTZ-1231W", nullptr, "0x02 0x02" },
    { 0x056A, 0x00B4, 97536, 60960, 487.68, 304.80, 11, 0x02, 2, 4, "Wacom PTZ-1231W", nullptr, "0x02 0x02" },
    { 0x056A, 0x00B0, 25400, 20320, 127.00, 101.60, 10, 0x02, 2, 4, "Wacom PTZ-430", nullptr, "0x02 0x02" },
    { 0x056A, 0x00B3, 60960, 60960, 304.80, 304.80, 10, 0x02, 2, 4, "Wacom PTZ-1230", nullptr, "0x02 0x02" },
    { 0x056A, 0x00B0, 25400, 20320, 127.00, 101.60, 11, 0x02, 2, 4, "Wacom PTZ-430", nullptr, "0x02 0x02" },
    { 0x056A, 0x00B3, 60960, 60960, 304.80, 304.80, 11, 0x02, 2, 4, "Wacom PTZ-1230", nullptr, "0x02 0x02" },
    { 0x056A, 0x00B1, 40640, 30480, 203.20, 152.40, 10, 0x02, 2, 4, "Wacom PTZ-630", nullptr, "0x02 0x02" },
    { 0x056A, 0x00B1, 40640, 30480, 203.20, 152.40, 11, 0x02, 2, 4, "Wacom PTZ-630", nullptr, "0x02 0x02" },
    { 0x056A, 0x00B7, 31496, 19685, 157.48, 98.42, 10, 0x02, 2, 4, "Wacom PTZ-431W", nullptr, "0x02 0x02" },
    { 0x056A, 0x00B7, 31496, 19685, 157.48, 98.42, 11, 0x02, 2, 4, "Wacom PTZ-431W", nullptr, "0x02 0x02" },
    { 0x056A, 0x00B5, 54204, 31750, 271.02, 158.75, 10, 0x02, 2, 4, "Wacom PTZ-631W", nullptr, "0x02 0x02" },
    { 0x056A, 0x00B5, 54204, 31750, 271.02, 158.75, 11, 0x02, 2, 4, "Wacom PTZ-631W", nullptr, "0x02 0x02" },
    { 0x056A, 0x00B2, 60960, 45720, 304.80, 228.60, 10, 0x02, 2, 4, "Wacom PTZ-930", nullptr, "0x02 0x02" },
    { 0x056A, 0x00B2, 60960, 45720, 304.80, 228.60, 11, 0x02, 2, 4, "Wacom PTZ-930", nullptr, "0x02 0x02" },
    { 0x056A, 0x0042, 40640, 32480, 203.20, 162.40, 10, 0x02, 2, 4, "Wacom XD-0608-U", nullptr, "0x02 0x02" },
    { 0x056A, 0x0042, 40640, 32480, 203.20, 162.40, 11, 0x02, 2, 4, "Wacom XD-0608-U", nullptr, "0x02 0x02" },
    { 0x056A, 0x0044, 60960, 63360, 304.80, 316.80, 10, 0x02, 2, 4, "Wacom XD-1212-U", nullptr, "0x02 0x02" },
    { 0x056A, 0x0044, 60960, 63360, 304.80, 316.80, 11, 0x02, 2, 4, "Wacom XD-1212-U", nullptr, "0x02 0x02" },
    { 0x056A, 0x0043, 60960, 48120, 304.80, 240.60, 10, 0x02, 2, 4, "Wacom XD-0912-U", nullptr, "0x02 0x02" },
    { 0x056A, 0x0043, 60960, 48120, 304.80, 240.60, 11, 0x02, 2, 4, "Wacom XD-0912-U", nullptr, "0x02 0x02" },
    { 0x056A, 0x0041, 25400, 21200, 127.00, 106.00, 10, 0x02, 2, 4, "Wacom XD-0405-U", nullptr, "0x02 0x02" },
    { 0x056A, 0x0041, 25400, 21200, 127.00, 106.00, 11, 0x02, 2, 4, "Wacom XD-0405-U", nullptr, "0x02 0x02" },
    { 0x056A, 0x0045, 91440, 63360, 457.20, 316.80, 10, 0x02, 2, 4, "Wacom XD-1218-U", nullptr, "0x02 0x02" },
    { 0x056A, 0x0045, 91440, 63360, 457.20, 316.80, 11, 0x02, 2, 4, "Wacom XD-1218-U", nullptr, "0x02 0x02" },
    { 0x28BD, 0x094D, 44902, 25339, 224.51, 126.69, 12, 0x02, 2, 4, "XP-Pen Artist 10 (2nd Gen)", "0x02 0xB0 0x04", nullptr },
    { 0x5543, 0x004A, 21696, 13560, 216.96, 135.60, 8, 0x02, 2, 4, "XP-Pen Artist 10S", "0x02 0xB0 0x04", nullptr },
    { 0x28BD, 0x080A, 25632, 14418, 256.32, 144.18, 10, 0x02, 2, 4, "XP-Pen Artist 12", "0x02 0xB0 0x04", nullptr },
    { 0x28BD, 0x094A, 52638, 29616, 263.19, 148.08, 12, 0x02, 2, 4, "XP-Pen Artist 12 (2nd Gen)", "0x02 0xB0 0x04", nullptr },
    { 0x28BD, 0x092B, 29362, 16510, 293.62, 165.10, 12, 0x02, 2, 4, "XP-Pen Artist 13.3 Pro", "0x02 0xB0 0x04", nullptr },
    { 0x28BD, 0x091F, 25634, 14415, 256.34, 144.15, 12, 0x02, 2, 4, "XP-Pen Artist 12 Pro", "0x02 0xB0 0x04", nullptr },
    { 0x28BD, 0x094E, 58760, 33040, 293.76, 165.24, 12, 0x02, 2, 4, "XP-Pen Artist 13 (2nd Gen)", "0x02 0xB0 0x04", nullptr },
    { 0x28BD, 0x000B, 29376, 16524, 293.76, 165.24, 8, 0x02, 2, 4, "XP-Pen Artist 13.3", "0x02 0xB0 0x02", nullptr },
    { 0x28BD, 0x000C, 34419, 19461, 344.19, 194.61, 8, 0x02, 2, 4, "XP-Pen Artist 15.6", "0x02 0xB0 0x02", nullptr },
    { 0x28BD, 0x091A, 34419, 19461, 344.19, 194.61, 10, 0x02, 2, 4, "XP-Pen Artist 15.6", "0x02 0xB0 0x04", nullptr },
    { 0x28BD, 0x090D, 34416, 19359, 344.16, 193.59, 10, 0x02, 2, 4, "XP-Pen Artist 15.6 Pro", "0x02 0xB0 0x04", nullptr },
    { 0x28BD, 0x094C, 68198, 38362, 340.99, 191.81, 12, 0x02, 2, 4, "XP-Pen Artist 16 (2nd Gen)", "0x02 0xB0 0x04", nullptr },
    { 0x28BD, 0x094B, 68214, 38359, 341.07, 191.79, 12, 0x02, 2, 4, "XP-Pen Artist 16 Pro", "0x02 0xB0 0x04", nullptr },
    { 0x5543, 0x004D, 34416, 19359, 344.16, 193.59, 8, 0x02, 2, 4, "XP-Pen Artist 16", "0x02 0xB0 0x04", nullptr },
    { 0x28BD, 0x092F, 47664, 26778, 476.64, 267.78, 10, 0x02, 2, 4, "XP-Pen Artist 22 (2nd Gen)", "0x02 0xB0 0x04", nullptr },
    { 0x5543, 0x0047, 38161, 21458, 476.64, 268.11, 8, 0x02, 2, 4, "XP-Pen Artist 22HD", "0x02 0xB0 0x04", nullptr },
    { 0x28BD, 0x092D, 105370, 59270, 526.85, 296.35, 12, 0x02, 2, 4, "XP-Pen Artist 24 Pro", "0x02 0xB0 0x04", nullptr },
    { 0x28BD, 0x095B, 68920, 43078, 344.68, 215.42, 14, 0x02, 2, 4, "XP-Pen Artist Pro 16 (Gen2)", "0x02 0xB0 0x04", nullptr },
    { 0x28BD, 0x0932, 50901, 31861, 254.50, 159.31, 12, 0x02, 2, 4, "XP-Pen CT1060", "0x02 0xB0 0x04", nullptr },
    { 0x28BD, 0x092E, 69123, 38877, 345.62, 194.38, 12, 0x02, 2, 4, "XP-Pen Artist Pro 16TP", "0x02 0xB0 0x04", nullptr },
    { 0x28BD, 0x0930, 24384, 15240, 121.92, 76.20, 12, 0x02, 2, 4, "XP-Pen CT430", "0x02 0xB0 0x04", nullptr },
    { 0x28BD, 0x0931, 32000, 20320, 160.00, 101.60, 12, 0x02, 2, 4, "XP-Pen CT640", "0x02 0xB0 0x04", nullptr },
    { 0x28BD, 0x0905, 50800, 31750, 254.00, 158.75, 12, 0x02, 2, 4, "XP-Pen Deco 01 V2 (Variant 2)", "0x02 0xB0 0x04", nullptr },
    { 0x28BD, 0x0902, 25400, 15875, 254.00, 158.75, 10, 0x02, 2, 4, "XP-Pen Deco 01 V2", "0x02 0xB0 0x04", nullptr },
    { 0x28BD, 0x0803, 22352, 13970, 254.00, 142.88, 10, 0x02, 2, 4, "XP-Pen Deco 02", "0x02 0xB0 0x02", nullptr },
    { 0x28BD, 0x0096, 50800, 28575, 254.00, 142.88, 8, 0x02, 2, 4, "XP-Pen Deco 03", "0x02 0xB0 0x02", nullptr },
    { 0x28BD, 0x0042, 25400, 15875, 254.00, 158.75, 8, 0x02, 2, 4, "XP-Pen Deco 01", "0x02 0xB0 0x02", nullptr },
    { 0x28BD, 0x0935, 50800, 30480, 254.00, 152.40, 10, 0x02, 2, 4, "XP-Pen Deco L", "0x02 0xB0 0x04", nullptr },
    { 0x28BD, 0x0936, 40640, 25400, 203.20, 127.00, 12, 0x02, 2, 4, "XP-Pen Deco M", "0x02 0xB0 0x04", nullptr },
    { 0x28BD, 0x0943, 55798, 34798, 278.99, 173.99, 14, 0x02, 2, 4, "XP-Pen Deco Pro LW Gen2", "0x02 0xB0 0x04", nullptr },
    { 0x28BD, 0x0904, 55798, 31399, 278.99, 157.00, 10, 0x02, 2, 4, "XP-Pen Deco Pro Medium", "0x02 0xB0 0x04", nullptr },
    { 0x28BD, 0x0944, 76200, 45801, 381.00, 229.00, 14, 0x02, 2, 4, "XP-Pen Deco Pro XLW Gen2", "0x02 0xB0 0x04", nullptr },
    { 0x28BD, 0x0933, 46024, 25908, 230.12, 129.54, 12, 0x02, 2, 4, "XP-Pen Deco Pro SW", "0x02 0xB0 0x04", nullptr },
    { 0x28BD, 0x0929, 20320, 15240, 101.60, 76.20, 12, 0x02, 2, 4, "XP-Pen Deco mini4", "0x02 0xB0 0x04", nullptr },
    { 0x28BD, 0x0909, 46024, 25908, 230.12, 129.54, 10, 0x02, 2, 4, "XP-Pen Deco Pro Small", "0x02 0xB0 0x04", nullptr },
    { 0x28BD, 0x092C, 68783, 38709, 343.92, 193.54, 12, 0x02, 2, 4, "XP-Pen Innovator 16", "0x02 0xB1 0x04", nullptr },
    { 0x28BD, 0x0928, 35560, 22219, 177.80, 111.09, 12, 0x02, 2, 4, "XP-Pen Deco mini7", "0x02 0xB0 0x04", nullptr },
    { 0x28BD, 0x0094, 32000, 20000, 160.00, 100.00, 8, 0x02, 2, 4, "XP-Pen Star G640", "0x02 0xB0 0x02", nullptr },
    { 0x28BD, 0x0914, 32000, 20000, 160.00, 100.00, 14, 0x02, 2, 4, "XP-Pen Star G640", "0x02 0xB0 0x04", nullptr },
    { 0x28BD, 0x0077, 50800, 30480, 254.00, 152.40, 8, 0x02, 2, 4, "XP-Pen Star 03 Pro", "0x02 0xB0 0x02", nullptr },
    { 0x28BD, 0x0907, 50800, 30480, 254.00, 152.40, 10, 0x02, 2, 4, "XP-Pen Star 03", "0x02 0xB0 0x04", nullptr },
    { 0x28BD, 0x0907, 50800, 30480, 254.00, 152.40, 12, 0x02, 2, 4, "XP-Pen Star 03", "0x02 0xB0 0x04", nullptr },
    { 0x28BD, 0x0071, 40640, 25400, 203.20, 127.00, 8, 0x02, 2, 4, "XP-Pen Star 05 V3", "0x02 0xB0 0x02", nullptr },
    { 0x28BD, 0x0078, 50800, 30480, 254.00, 152.40, 8, 0x02, 2, 4, "XP-Pen Star 06", "0x02 0xB0 0x02", nullptr },
    { 0x28BD, 0x0062, 50800, 30480, 254.00, 152.40, 8, 0x02, 2, 4, "XP-Pen Star 06C", "0x02 0xB0 0x02", nullptr },
    { 0x28BD, 0x0075, 45720, 29210, 101.60, 76.20, 8, 0x02, 2, 4, "XP-Pen Star G430", "0x02 0xB0 0x02", nullptr },
    { 0x28BD, 0x0075, 45720, 29210, 101.60, 76.20, 16, 0x02, 2, 4, "XP-Pen Star G430", "0x02 0xB0 0x04", nullptr },
    { 0x28BD, 0x0075, 20320, 15240, 101.60, 76.20, 8, 0x02, 2, 4, "XP-Pen Star G430S", "0x02 0xB0 0x02", nullptr },
    { 0x28BD, 0x0075, 20320, 15240, 101.60, 76.20, 16, 0x02, 2, 4, "XP-Pen Star G430S", "0x02 0xB0 0x04", nullptr },
    { 0x28BD, 0x0913, 20320, 15240, 101.60, 76.20, 14, 0x02, 2, 4, "XP-Pen Star G430S", "0x02 0xB0 0x04", nullptr },
    { 0x28BD, 0x0913, 10160, 7620, 101.60, 76.20, 12, 0x02, 2, 4, "XP-Pen Star G430S V2", "0x02 0xB0 0x04", nullptr },
    { 0x28BD, 0x0914, 15999, 9999, 160.00, 100.00, 12, 0x02, 2, 4, "XP-Pen Star G640 (Variant 2)", "0x02 0xB0 0x04", nullptr },
    { 0x28BD, 0x0061, 54720, 29210, 136.80, 73.03, 8, 0x02, 2, 4, "XP-Pen Star G540 Pro", "0x02 0xB0 0x02", nullptr },
    { 0x28BD, 0x0906, 32999, 20599, 165.00, 103.00, 10, 0x02, 2, 4, "XP-Pen Star G640S", "0x02 0xB0 0x04", nullptr },
    { 0x28BD, 0x0906, 32999, 20599, 165.00, 103.00, 12, 0x02, 2, 4, "XP-Pen Star G640S", "0x02 0xB0 0x04", nullptr },
    { 0x28BD, 0x0920, 22352, 13970, 223.52, 139.70, 10, 0x02, 2, 4, "XP-Pen Star G960", "0x02 0xB0 0x04", nullptr },
    { 0x28BD, 0x0917, 22860, 15240, 228.80, 152.60, 12, 0x02, 2, 4, "XP-Pen Star G960S", "0x02 0xB0 0x04", nullptr },
    { 0x28BD, 0x0918, 22860, 15240, 228.60, 152.40, 12, 0x02, 2, 4, "XP-Pen Star G960S Plus", "0x02 0xB0 0x04", nullptr },
    { 0x28BD, 0x0937, 34998, 19686, 157.50, 88.60, 12, 0x02, 2, 4, "Xencelabs Pen Tablet Small", "0x02 0xB0 0x04", nullptr },
    { 0x34A4, 0x0937, 34998, 19686, 157.50, 88.60, 12, 0x02, 2, 4, "Xencelabs Pen Tablet Small", "0x02 0xB0 0x04", nullptr },
    { 0x28BD, 0x0934, 58330, 32810, 262.50, 147.60, 12, 0x02, 2, 4, "Xencelabs Pen Tablet Medium", "0x02 0xB0 0x04", nullptr },
    { 0x34A4, 0x0934, 58330, 32810, 262.50, 147.60, 12, 0x02, 2, 4, "Xencelabs Pen Tablet Medium", "0x02 0xB0 0x04", nullptr },
    { 0x256C, 0x006E, 42400, 26500, 106.00, 66.00, 12, 0x08, 2, 4, "Huion H420X", nullptr, nullptr },
    { 0x256C, 0x006E, 64000, 40000, 203.20, 127.00, 12, 0x08, 2, 4, "Huion H580X", nullptr, nullptr },
    { 0x256C, 0x006D, 48768, 30480, 121.92, 76.20, 12, 0x08, 2, 4, "Huion RTE-100", nullptr, nullptr },
    { 0x256C, 0x006D, 64000, 40000, 160.00, 100.00, 12, 0x08, 2, 4, "Huion RTS-300", nullptr, nullptr },
    { 0x256C, 0x006D, 50800, 31750, 127.00, 79.38, 12, 0x08, 2, 4, "Gaomon S630", nullptr, nullptr },
};

static const size_t s_builtinTabletsCount = sizeof(s_builtinTablets) / sizeof(s_builtinTablets[0]);

