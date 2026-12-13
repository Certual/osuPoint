#include "driver_pipeline.h"
#include "config_manager.h"
#include "platform.h"
#include "ui_view.h"
#include "log.h"
#include <fstream>

#pragma code_seg(".text$hot")

TabletSpec g_spec;
AtomicSpecStore g_specStore;
AtomicConfigStore g_cfgStore;
LatencyStats g_latencyStats;
JitterStats g_jitterStats;
WacomDiagnosticStats g_wacomStats;
LivePenTelemetry g_livePen{};

LARGE_INTEGER g_qpcFreq{ 0 };
double g_qpcToUs = 0.0;

alignas(64) std::atomic<uint64_t> g_reportsReceived{ 0 };
alignas(64) std::atomic<uint64_t> g_rawReportsReceived{ 0 };
alignas(64) std::atomic<uint64_t> g_reportsDeduped{ 0 };
alignas(64) std::atomic<uint32_t> g_reconnectCount{ 0 };
alignas(64) std::atomic<DWORD>    g_lastReadError{ 0 };
alignas(64) std::atomic<uint32_t> g_lastReportBytes{ 0 };
alignas(64) std::atomic<int>      g_numActiveEndpoints{ 0 };
alignas(64) std::atomic<uint64_t> g_epCount[4]{ 0 };
alignas(64) std::atomic<uint64_t> g_sendInputsSent{ 0 };
alignas(64) std::atomic<uint64_t> g_reportsCoalesced{ 0 };
alignas(64) std::atomic<uint64_t> g_reportsClipped{ 0 };
alignas(64) std::atomic<uint64_t> g_ringOverflows{ 0 };
alignas(64) std::atomic<uint32_t> g_ringMaxDepth{ 0 };
alignas(64) std::atomic<uint64_t> g_spinWakeHits{ 0 };
alignas(64) std::atomic<uint64_t> g_waitWakeTotal{ 0 };
alignas(64) std::atomic<uint32_t> g_intvMinUs{ 0 };
alignas(64) std::atomic<uint32_t> g_intvMaxUs{ 0 };
alignas(64) std::atomic<uint32_t> g_diagSpeedMmS10{ 0 };
alignas(64) std::atomic<uint32_t> g_diagAlpha1000{ 1000 };
alignas(64) std::atomic<uint32_t> g_diagLeadMm100{ 0 };

void ResetDebugTelemetry() noexcept {
    g_wacomStats.accepted.store(0, std::memory_order_relaxed);
    g_wacomStats.rejected.store(0, std::memory_order_relaxed);
    g_wacomStats.glitches.store(0, std::memory_order_relaxed);
    g_reportsReceived.store(0, std::memory_order_relaxed);
    g_rawReportsReceived.store(0, std::memory_order_relaxed);
    g_reportsDeduped.store(0, std::memory_order_relaxed);
    g_sendInputsSent.store(0, std::memory_order_relaxed);
    g_reportsCoalesced.store(0, std::memory_order_relaxed);
    g_reportsClipped.store(0, std::memory_order_relaxed);
    g_ringOverflows.store(0, std::memory_order_relaxed);
    g_ringMaxDepth.store(0, std::memory_order_relaxed);
    g_spinWakeHits.store(0, std::memory_order_relaxed);
    g_waitWakeTotal.store(0, std::memory_order_relaxed);
    g_intvMinUs.store(0, std::memory_order_relaxed);
    g_intvMaxUs.store(0, std::memory_order_relaxed);
    g_diagSpeedMmS10.store(0, std::memory_order_relaxed);
    g_diagAlpha1000.store(1000, std::memory_order_relaxed);
    g_diagLeadMm100.store(0, std::memory_order_relaxed);
    for (int i = 0; i < 4; ++i) g_epCount[i].store(0, std::memory_order_relaxed);
}

std::atomic<HANDLE> g_hDevice{ INVALID_HANDLE_VALUE };
std::atomic<bool> g_sharedModeFallback{ false };
HANDLE g_hDeviceChangeEvent = NULL;
HDEVNOTIFY g_hDevNotify = NULL;

std::jthread g_readerThread;
std::jthread g_dispatchThread;

std::atomic<bool> g_penClick{ true };
std::atomic<bool> g_barrelClick{ true };
std::string g_dumpReportsFile = "";
bool g_calibrate = false;
bool g_clipArea = false;
bool g_debugMode = false;

static SpscRing<RawPacket, 64> g_packetRing;
alignas(64) static std::atomic<uint32_t> g_dispatcherWaitFlag{ 0 };

static __forceinline void NotifyDispatcher() noexcept {
    std::atomic_thread_fence(std::memory_order_seq_cst);
    if (g_dispatcherWaitFlag.load(std::memory_order_relaxed) != 0) [[unlikely]] {
        g_dispatcherWaitFlag.store(0, std::memory_order_release);
        WakeByAddressSingle(&g_dispatcherWaitFlag);
    }
}

std::atomic<bool> g_removalPending{false};
char g_removedPath[260]{0};

void SetTransform(double w, double h, double cx, double cy, double rot_deg, int monitor_idx) noexcept {
    TransformConfig cfg;
    cfg.width_mm = w;
    cfg.height_mm = h;
    cfg.cx = cx;
    cfg.cy = cy;
    cfg.rotation_deg = rot_deg;
    cfg.monitor_idx = monitor_idx;
    cfg.clip_area = g_clipArea;

    const double inv_scale_x = g_spec.phys_w / static_cast<double>(g_spec.max_x);
    const double inv_scale_y = g_spec.phys_h / static_cast<double>(g_spec.max_y);

    const double rad = (-rot_deg) * (PI / 180.0);
    const double cos_val = std::cos(rad);
    const double sin_val = std::sin(rad);

    const double a = cos_val / w;
    const double b = -sin_val / w;
    const double c = sin_val / h;
    const double d = cos_val / h;

    RECT rcMon = GetTargetMonitorRect(monitor_idx);
    int mon_w = rcMon.right - rcMon.left;
    int mon_h = rcMon.bottom - rcMon.top;

    double eff_w = (g_disp_w > 0) ? static_cast<double>(g_disp_w) : static_cast<double>(mon_w);
    double eff_h = (g_disp_h > 0) ? static_cast<double>(g_disp_h) : static_cast<double>(mon_h);

    eff_w = (std::min)(static_cast<double>(mon_w), (std::max)(2.0, eff_w));
    eff_h = (std::min)(static_cast<double>(mon_h), (std::max)(2.0, eff_h));

    double off_x = (g_disp_x >= 0) ? static_cast<double>(g_disp_x) : (static_cast<double>(mon_w) - eff_w) * 0.5;
    double off_y = (g_disp_y >= 0) ? static_cast<double>(g_disp_y) : (static_cast<double>(mon_h) - eff_h) * 0.5;

    double target_l = static_cast<double>(rcMon.left) + off_x;
    double target_t = static_cast<double>(rcMon.top) + off_y;

    double x_virt = static_cast<double>(GetSystemMetrics(SM_XVIRTUALSCREEN));
    double y_virt = static_cast<double>(GetSystemMetrics(SM_YVIRTUALSCREEN));
    double w_virt = static_cast<double>(GetSystemMetrics(SM_CXVIRTUALSCREEN));
    double h_virt = static_cast<double>(GetSystemMetrics(SM_CYVIRTUALSCREEN));

    double denom_x = (w_virt > 1.0) ? (w_virt - 1.0) : 1.0;
    double denom_y = (h_virt > 1.0) ? (h_virt - 1.0) : 1.0;

    double scale_x = (eff_w - 1.0) * 65535.0 / denom_x;
    double shift_x = (target_l - x_virt) * 65535.0 / denom_x;

    double scale_y = (eff_h - 1.0) * 65535.0 / denom_y;
    double shift_y = (target_t - y_virt) * 65535.0 / denom_y;

    // Normalized mapping coefficients: raw -> [0, 1]
    cfg.knx[0] = inv_scale_x * a;
    cfg.kny[0] = inv_scale_y * b;
    cfg.knc[0] = 0.5 - (cx * a + cy * b);

    cfg.knx[1] = inv_scale_x * c;
    cfg.kny[1] = inv_scale_y * d;
    cfg.knc[1] = 0.5 - (cx * c + cy * d);

    // Screen scale and shift vectors
    cfg.vscale[0] = scale_x;
    cfg.vscale[1] = scale_y;
    cfg.vshift[0] = shift_x + 0.5;
    cfg.vshift[1] = shift_y + 0.5;

    cfg.mx[0] = cfg.knx[0] * cfg.vscale[0];
    cfg.mx[1] = cfg.knx[1] * cfg.vscale[1];
    cfg.my[0] = cfg.kny[0] * cfg.vscale[0];
    cfg.my[1] = cfg.kny[1] * cfg.vscale[1];
    cfg.mc[0] = cfg.knc[0] * cfg.vscale[0] + cfg.vshift[0];
    cfg.mc[1] = cfg.knc[1] * cfg.vscale[1] + cfg.vshift[1];

    cfg.extrapolation = (g_extrapolationMm > 0.0 || g_extrapolation);
    cfg.extrapolation_tau = g_extrapolationTau;
    cfg.extrapolation_mm = g_extrapolationMm;
    cfg.filter_percent = g_filterPercent;
    cfg.motion_filter_percent = g_motionFilterPercent;
    cfg.spin_percent = g_spinPercent;
    cfg.unlock_limits = g_unlockLimits;

    g_cfgStore.Store(cfg);
}

bool ProbeHardwareTabletCapabilities(HANDLE hDev, const HIDP_CAPS& caps, PHIDP_PREPARSED_DATA ppData, TabletSpec& inoutSpec) noexcept {
    bool updated = false;

    // Step A: Huion / Gaomon / XP-Pen / UC-Logic String Descriptor 200
    if (hDev != INVALID_HANDLE_VALUE && (VendorID::IsHuionFamily(inoutSpec.vid) || VendorID::IsXPPenFamily(inoutSpec.vid))) {
        wchar_t strDesc[256]{};
        if (HidD_GetIndexedString(hDev, 200, strDesc, sizeof(strDesc))) {
            const auto* b = reinterpret_cast<const uint8_t*>(strDesc);
            const int32_t hwMaxX = static_cast<int32_t>(b[0] | (b[1] << 8) | (b[2] << 16));
            const int32_t hwMaxY = static_cast<int32_t>(b[3] | (b[4] << 8) | (b[5] << 16));
            const uint32_t hwLpi = static_cast<uint32_t>(b[8] | (b[9] << 8));
            if (hwMaxX >= 2000 && hwMaxX <= 500000 && hwMaxY >= 2000 && hwMaxY <= 500000 &&
                hwLpi >= 500 && hwLpi <= 50000) {
                inoutSpec.max_x = hwMaxX;
                inoutSpec.max_y = hwMaxY;
                inoutSpec.phys_w = (static_cast<double>(hwMaxX) / static_cast<double>(hwLpi)) * 25.4;
                inoutSpec.phys_h = (static_cast<double>(hwMaxY) / static_cast<double>(hwLpi)) * 25.4;
                inoutSpec.coord_bits = (hwMaxX > 0x3FFFF || hwMaxY > 0x3FFFF) ? 24 :
                                       ((hwMaxX > 0x1FFFF || hwMaxY > 0x1FFFF) ? 18 :
                                       ((hwMaxX > 0xFFFF || hwMaxY > 0xFFFF) ? 17 : 16));
                updated = true;
            }
        }
    }

    // Step B: Standard HID Report Descriptor ValueCaps Fallback
    if (ppData != nullptr && caps.NumberInputValueCaps > 0) {
        HIDP_VALUE_CAPS valCaps[128]{};
        USHORT numCaps = (std::min)(caps.NumberInputValueCaps, static_cast<USHORT>(128));
        if (HidP_GetValueCaps(HidP_Input, valCaps, &numCaps, ppData) == HIDP_STATUS_SUCCESS) {
            for (USHORT i = 0; i < numCaps; ++i) {
                const auto& vc = valCaps[i];
                USHORT usage = vc.IsRange ? vc.Range.UsageMin : vc.NotRange.Usage;
                if (vc.UsagePage == 0x01 && usage == 0x30) {
                    if (vc.LogicalMax > 100 && (inoutSpec.max_x <= 0 || inoutSpec.max_x == 32767 || inoutSpec.max_x == 65535)) {
                        inoutSpec.max_x = vc.LogicalMax;
                        if (inoutSpec.report_id == 0) inoutSpec.report_id = static_cast<uint8_t>(vc.ReportID);
                        if (vc.BitSize > 0) inoutSpec.coord_bits = vc.BitSize;
                        if (vc.PhysicalMax > 0 && vc.Units != 0) {
                            int expVal = static_cast<int>(vc.UnitsExp & 0x0F);
                            if (expVal > 7) expVal -= 16;
                            double exp = std::pow(10.0, static_cast<double>(expVal));
                            double physVal = static_cast<double>(vc.PhysicalMax) * exp;
                            if ((vc.Units & 0x0F) == 1) {
                                inoutSpec.phys_w = physVal * 10.0;
                            } else if ((vc.Units & 0x0F) == 2) {
                                inoutSpec.phys_w = physVal * 25.4;
                            } else {
                                inoutSpec.phys_w = physVal * 10.0;
                            }
                        } else if (inoutSpec.phys_w <= 0.0) {
                            inoutSpec.phys_w = static_cast<double>(inoutSpec.max_x) / 100.0;
                        }
                        updated = true;
                    }
                } else if (vc.UsagePage == 0x01 && usage == 0x31) {
                    if (vc.LogicalMax > 100 && (inoutSpec.max_y <= 0 || inoutSpec.max_y == 32767 || inoutSpec.max_y == 65535)) {
                        inoutSpec.max_y = vc.LogicalMax;
                        if (vc.PhysicalMax > 0 && vc.Units != 0) {
                            int expVal = static_cast<int>(vc.UnitsExp & 0x0F);
                            if (expVal > 7) expVal -= 16;
                            double exp = std::pow(10.0, static_cast<double>(expVal));
                            double physVal = static_cast<double>(vc.PhysicalMax) * exp;
                            if ((vc.Units & 0x0F) == 1) {
                                inoutSpec.phys_h = physVal * 10.0;
                            } else if ((vc.Units & 0x0F) == 2) {
                                inoutSpec.phys_h = physVal * 25.4;
                            } else {
                                inoutSpec.phys_h = physVal * 10.0;
                            }
                        } else if (inoutSpec.phys_h <= 0.0) {
                            inoutSpec.phys_h = static_cast<double>(inoutSpec.max_y) / 100.0;
                        }
                        updated = true;
                    }
                }
            }
        }
    }
    return updated;
}

std::vector<std::string> DetectAndInitTablet(bool list_devices) {
    std::vector<std::string> resultPaths;
    InitAllTabletSpecs();
    const auto& allSpecs = g_cachedSpecs;

    struct DeviceCandidate {
        std::string path;
        uint16_t vid;
        uint16_t pid;
        std::string product;
        HIDP_CAPS caps;
        int mi_index;
        bool can_open;
    };

    std::vector<DeviceCandidate> candidates;
    GUID hidGuid;
    HidD_GetHidGuid(&hidGuid);
    HDEVINFO devInfo = SetupDiGetClassDevsW(&hidGuid, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (devInfo != INVALID_HANDLE_VALUE) {
        SP_DEVICE_INTERFACE_DATA devData{ sizeof(SP_DEVICE_INTERFACE_DATA) };
        for (DWORD i = 0; SetupDiEnumDeviceInterfaces(devInfo, nullptr, &hidGuid, i, &devData); ++i) {
            DWORD reqSize = 0;
            SetupDiGetDeviceInterfaceDetailW(devInfo, &devData, nullptr, 0, &reqSize, nullptr);
            if (reqSize == 0) continue;
            std::vector<BYTE> detailBuf(reqSize);
            auto detail = reinterpret_cast<PSP_DEVICE_INTERFACE_DETAIL_DATA_W>(detailBuf.data());
            detail->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);
            if (SetupDiGetDeviceInterfaceDetailW(devInfo, &devData, detail, reqSize, nullptr, nullptr)) {
                HANDLE h = CreateFileW(detail->DevicePath, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
                if (h != INVALID_HANDLE_VALUE) {
                    HIDD_ATTRIBUTES attr{ sizeof(HIDD_ATTRIBUTES) };
                    if (HidD_GetAttributes(h, &attr)) {
                        DeviceCandidate c;
                        c.path = Utf16ToUtf8(detail->DevicePath);
                        c.vid = attr.VendorID;
                        c.pid = attr.ProductID;
                        
                        wchar_t wProd[128] = {};
                        if (HidD_GetProductString(h, wProd, sizeof(wProd))) {
                            char mbs[128] = {};
                            WideCharToMultiByte(CP_UTF8, 0, wProd, -1, mbs, sizeof(mbs), nullptr, nullptr);
                            c.product = mbs;
                        }

                        PHIDP_PREPARSED_DATA ppData = nullptr;
                        if (HidD_GetPreparsedData(h, &ppData)) {
                            if (HidP_GetCaps(ppData, &c.caps) != HIDP_STATUS_SUCCESS) {
                                memset(&c.caps, 0, sizeof(c.caps));
                            }
                            HidD_FreePreparsedData(ppData);
                        } else {
                            memset(&c.caps, 0, sizeof(c.caps));
                        }
                        
                        c.mi_index = -1;
                        const wchar_t* mi_str = wcsstr(detail->DevicePath, L"&mi_");
                        if (!mi_str) mi_str = wcsstr(detail->DevicePath, L"&MI_");
                        if (mi_str) {
                            c.mi_index = _wtoi(mi_str + 4);
                        }

                        HANDLE hTestOpen = CreateFileW(detail->DevicePath, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
                        c.can_open = (hTestOpen != INVALID_HANDLE_VALUE);
                        if (g_debugMode) {
                            DWORD rdErr = c.can_open ? 0 : GetLastError();
                            ous_log(LogLevel::DEBUG, "DIAG", "cand mi=%d usage=%04X/%04X inLen=%d open0=OK openRD=%s(err %lu): %s",
                                    c.mi_index, c.caps.UsagePage, c.caps.Usage, c.caps.InputReportByteLength,
                                    c.can_open ? "OK" : "FAIL", rdErr, c.path.c_str());
                        }
                        if (hTestOpen != INVALID_HANDLE_VALUE) {
                            CloseHandle(hTestOpen);
                        }

                        candidates.push_back(c);
                    }
                    CloseHandle(h);
                }
            }
        }
        SetupDiDestroyDeviceInfoList(devInfo);
    }
    
    int bestTotal = -999999;
    TabletSpec bestSpec;
    std::string bestPath;
    
    auto nameMatchScore = [](const std::string& hidProd, const std::string& dbName) noexcept -> int {
        if (hidProd.empty() || dbName.empty()) return 0;
        auto isAlNum = [](char c) noexcept -> bool { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'); };
        auto toLow = [](char c) noexcept -> char { return (c >= 'A' && c <= 'Z') ? char(c + 32) : c; };

        char h[128] = {}, n[128] = {};
        for (size_t i = 0; i < hidProd.size() && i < 127; ++i) h[i] = toLow(hidProd[i]);
        for (size_t i = 0; i < dbName.size() && i < 127; ++i) n[i] = toLow(dbName[i]);

        int score = 0;
        char tok[64] = {};
        int  ti = 0;
        for (int i = 0; ; ++i) {
            bool delim = (n[i] == ' ' || n[i] == '-' || n[i] == '_' || n[i] == '\0');
            if (!delim && ti < 63) { tok[ti++] = n[i]; continue; }
            if (ti > 0) {
                tok[ti] = '\0';
                int tokLen = ti;
                for (int j = 0; h[j]; ++j) {
                    if (strncmp(&h[j], tok, tokLen) == 0) {
                        bool leftOk = (j == 0 || !isAlNum(h[j - 1]));
                        bool rightOk = !isAlNum(h[j + tokLen]);
                        if (leftOk && rightOk) {
                            score += 10 * tokLen;
                            break;
                        }
                    }
                }
                ti = 0;
            }
            if (n[i] == '\0') break;
        }
        return score;
    };

    for (const auto& c : candidates) {
        for (const auto& spec : allSpecs) {
            if (c.vid == spec.vid && c.pid == spec.pid) {
                int totalScore = 0;
                totalScore += nameMatchScore(c.product, spec.name);

                if (c.caps.UsagePage == 0x0D && c.caps.Usage == 0x02) totalScore += 1000;
                else if (c.caps.UsagePage == 0x0D && c.caps.Usage == 0x01) totalScore += 800;
                else if (c.caps.UsagePage == 0x0D) totalScore += 600;
                else if (c.caps.UsagePage >= 0xFF00) totalScore += 400;
                else if (c.caps.UsagePage == 0x01 && c.caps.Usage == 0x02) totalScore += 100;

                if (c.caps.InputReportByteLength == spec.report_len) totalScore += 500;
                else if (c.caps.InputReportByteLength > 0 && spec.report_len > 0) {
                    int diff = abs((int)c.caps.InputReportByteLength - spec.report_len);
                    totalScore += (std::max)(0, 200 - diff * 20);
                }

                if (c.caps.UsagePage >= 0xFF00 && c.caps.InputReportByteLength == spec.report_len) {
                    totalScore += 300;
                }

                if (c.mi_index == 0) totalScore += 50;
                else if (c.mi_index > 0) totalScore -= c.mi_index * 10;

                if (c.can_open) totalScore += 200;

                if (totalScore > bestTotal) {
                    bestTotal = totalScore;
                    bestSpec = spec;
                    bestPath = c.path;
                }
            }
        }
    }

    // Experimental (issue #6): an XP-Pen device stuck in a re-enumeration
    // loop sometimes only exposes its alternate vendor identity (PID 0xFFF1)
    // with an openable FF00 vendor interface, while the profile-matched
    // digitizer interface never accepts read access (err 2). If the profile
    // endpoint cannot be opened right now but such a vendor interface can,
    // fall back to it. Healthy setups never hit this: the profile endpoint
    // opens and the fallback never triggers.
    if (!bestPath.empty()) {
        HANDLE hPrimary = CreateFileW(Utf8ToUtf16(bestPath).c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        if (hPrimary != INVALID_HANDLE_VALUE) {
            CloseHandle(hPrimary);
        } else {
            for (const auto& c : candidates) {
                if (c.vid == VendorID::XPPen && c.pid == 0xFFF1 && c.can_open && c.caps.UsagePage >= 0xFF00) {
                    for (const auto& spec : allSpecs) {
                        if (spec.vid == VendorID::XPPen && spec.pid == 0x0930) {
                            bestSpec = spec;
                            break;
                        }
                    }
                    bestSpec.vid = c.vid;
                    bestSpec.pid = c.pid;
                    bestSpec.report_len = c.caps.InputReportByteLength;
                    bestSpec.name += " (vendor mode)";
                    bestPath = c.path;
                    bestTotal = 100;
                    if (g_debugMode) {
                        InitPinnedConsoleHeader();
                        ous_log(LogLevel::DEBUG, "DIAG", "primary endpoint not openable, falling back to XP-Pen vendor mode (PID 0xFFF1): %s", c.path.c_str());
                    }
                    break;
                }
            }
        }
    }

    if (bestPath.empty()) {
        for (const auto& c : candidates) {
            if (c.caps.UsagePage == 0x000D && (c.caps.Usage == 0x0002 || c.caps.Usage == 0x0001) && c.can_open) {
                HANDLE hProbe = CreateFileW(Utf8ToUtf16(c.path).c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
                if (hProbe == INVALID_HANDLE_VALUE) {
                    hProbe = CreateFileW(Utf8ToUtf16(c.path).c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
                }
                if (hProbe != INVALID_HANDLE_VALUE) {
                    PHIDP_PREPARSED_DATA ppData = nullptr;
                    if (HidD_GetPreparsedData(hProbe, &ppData)) {
                        TabletSpec genericSpec{};
                        genericSpec.vid = c.vid;
                        genericSpec.pid = c.pid;
                        genericSpec.name = c.product.empty() ? "Generic HID Digitizer" : c.product;
                        genericSpec.report_len = c.caps.InputReportByteLength;
                        genericSpec.report_id = 0;
                        genericSpec.x_offset = 2;
                        genericSpec.y_offset = 4;
                        genericSpec.coord_bits = 16;
                        genericSpec.max_x = 0;
                        genericSpec.max_y = 0;

                        ProbeHardwareTabletCapabilities(hProbe, c.caps, ppData, genericSpec);
                        if (genericSpec.max_x >= 1000 && genericSpec.max_y >= 1000) {
                            if (genericSpec.phys_w <= 0.0) genericSpec.phys_w = static_cast<double>(genericSpec.max_x) / 100.0;
                            if (genericSpec.phys_h <= 0.0) genericSpec.phys_h = static_cast<double>(genericSpec.max_y) / 100.0;
                            bestSpec = genericSpec;
                            bestPath = c.path;
                            bestTotal = 100;
                            HidD_FreePreparsedData(ppData);
                            CloseHandle(hProbe);
                            break;
                        }
                        HidD_FreePreparsedData(ppData);
                    }
                    CloseHandle(hProbe);
                }
            }
        }
    }

    if (list_devices) {
        if (!bestPath.empty()) {
            char buf[512];
            snprintf(buf, sizeof(buf), "Selected Tablet: %s (VID: 0x%04X, PID: 0x%04X, MatchScore: %d)\nPath: %s",
                bestSpec.name.c_str(), bestSpec.vid, bestSpec.pid, bestTotal, bestPath.c_str());
            printf("%s\n", buf);
        } else {
            printf("No matching devices found.\n");
        }
        return {};
    }

    if (!bestPath.empty()) {
        HANDLE hProbe = CreateFileW(Utf8ToUtf16(bestPath).c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        if (g_debugMode && hProbe == INVALID_HANDLE_VALUE) {
            ous_log(LogLevel::DEBUG, "DIAG", "probe openRD failed (err %lu): %s", GetLastError(), bestPath.c_str());
        }
        if (hProbe == INVALID_HANDLE_VALUE) {
            hProbe = CreateFileW(Utf8ToUtf16(bestPath).c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
            if (g_debugMode && hProbe != INVALID_HANDLE_VALUE) {
                ous_log(LogLevel::DEBUG, "DIAG", "probe open0 fallback succeeded (read access unavailable)");
            }
        }
        if (hProbe != INVALID_HANDLE_VALUE) {
            PHIDP_PREPARSED_DATA ppData = nullptr;
            if (HidD_GetPreparsedData(hProbe, &ppData)) {
                HIDP_CAPS caps{};
                if (HidP_GetCaps(ppData, &caps) == HIDP_STATUS_SUCCESS) {
                    ProbeHardwareTabletCapabilities(hProbe, caps, ppData, bestSpec);
                    for (const auto& spec : allSpecs) {
                        if (spec.vid == bestSpec.vid && spec.pid == bestSpec.pid) {
                            if (std::abs(spec.max_x - bestSpec.max_x) <= 50 &&
                                std::abs(spec.max_y - bestSpec.max_y) <= 50 &&
                                std::abs(spec.phys_w - bestSpec.phys_w) <= 2.5) {
                                bestSpec.name = spec.name;
                                break;
                            }
                        }
                    }
                }
                HidD_FreePreparsedData(ppData);
            }
            CloseHandle(hProbe);
        }

        uint16_t prevThreshold = g_spec.tip_pressure_threshold;
        g_spec = bestSpec;
        if (prevThreshold > 0 && g_spec.tip_pressure_threshold == 0) {
            g_spec.tip_pressure_threshold = prevThreshold;
        }
        g_specStore.Store(g_spec.ToRuntimeSpec());
        if (g_debugMode) {
            InitPinnedConsoleHeader();
            ous_log(LogLevel::DEBUG, "DEBUG", "Selected tablet: %s (VID: 0x%04X, PID: 0x%04X, Score: %d)",
                   g_spec.name.c_str(), g_spec.vid, g_spec.pid, bestTotal);
            ous_log(LogLevel::DEBUG, "DEBUG", "Physical area: (%.2f x %.2f mm), Max coords: (%d, %d), Bits: %d, ReportID: 0x%02X",
                   g_spec.phys_w, g_spec.phys_h, g_spec.max_x, g_spec.max_y, g_spec.coord_bits, g_spec.report_id);
            ous_log(LogLevel::DEBUG, "DEBUG", "Primary path: %s", bestPath.c_str());
        }
        resultPaths.push_back(bestPath);
        if (!VendorID::IsWacom(bestSpec.vid)) {
            for (const auto& c : candidates) {
                if (c.path != bestPath && c.vid == bestSpec.vid && c.pid == bestSpec.pid && c.can_open) {
                    if (c.caps.UsagePage >= 0xFF00 || c.caps.UsagePage == 0x0D) {
                        if (resultPaths.size() < 4) {
                            resultPaths.push_back(c.path);
                        }
                    }
                }
            }
        }
    }
    return resultPaths;
}

HANDLE OpenTabletHandle(const std::string& devPath, bool isPrimary) noexcept {
    const std::wstring wDevPath = Utf8ToUtf16(devPath);
    constexpr struct { DWORD access; DWORD share; bool shared; } modes[] = {
        { GENERIC_READ | GENERIC_WRITE, 0, false },
        { GENERIC_READ, 0, false },
        { GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, true },
        { GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, true },
    };

    HANDLE hDevice = INVALID_HANDLE_VALUE;
    bool fellBack = false;
    for (const auto& m : modes) {
        hDevice = CreateFileW(wDevPath.c_str(), m.access, m.share, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
        if (hDevice != INVALID_HANDLE_VALUE) {
            fellBack = m.shared;
            SetFileCompletionNotificationModes(hDevice, FILE_SKIP_SET_EVENT_ON_HANDLE);
            HidD_SetNumInputBuffers(hDevice, 8);
            break;
        }
    }
    if (isPrimary) {
        g_sharedModeFallback.store(fellBack, std::memory_order_relaxed);

        if (fellBack) {
            LogMessage("WARNING: Opened tablet in Shared Mode! Native driver conflict detected.");
            if (g_hwnd) {
                PostMessageA(g_hwnd, WM_USER + 11, 0, 0);
            } else {
                g_needsConflictWarning.store(true, std::memory_order_relaxed);
            }
        }
    }

    return hDevice;
}

// Re-resolve the symlink for the same HID interface (vid/pid/mi) after the
// device re-enumerated. The instance part ("#8&36825cc1&0&0000") is stable per
// port, but during a re-enumeration loop the symlink only resolves during
// brief live windows - the path captured before may already be stale (err 2),
// so a retry loop must pick up the freshly registered one.
static void RefreshDevicePath(std::string& ioPath) noexcept {
    const std::string key = ToLower(ioPath);
    const size_t vidPos = key.find("vid_");
    const size_t miPos = key.find("&mi_", vidPos);
    if (vidPos == std::string::npos || miPos == std::string::npos) return;
    const size_t miEnd = key.find('#', miPos);
    if (miEnd == std::string::npos) return;
    const std::string ifaceKey = key.substr(vidPos, miEnd - vidPos); // "vid_...&pid_...&mi_0X"

    GUID hidGuid;
    HidD_GetHidGuid(&hidGuid);
    HDEVINFO devInfo = SetupDiGetClassDevsW(&hidGuid, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (devInfo == INVALID_HANDLE_VALUE) return;
    SP_DEVICE_INTERFACE_DATA devData{ sizeof(SP_DEVICE_INTERFACE_DATA) };
    for (DWORD i = 0; SetupDiEnumDeviceInterfaces(devInfo, nullptr, &hidGuid, i, &devData); ++i) {
        DWORD reqSize = 0;
        SetupDiGetDeviceInterfaceDetailW(devInfo, &devData, nullptr, 0, &reqSize, nullptr);
        if (reqSize == 0) continue;
        std::vector<BYTE> detailBuf(reqSize);
        auto detail = reinterpret_cast<PSP_DEVICE_INTERFACE_DETAIL_DATA_W>(detailBuf.data());
        detail->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);
        if (!SetupDiGetDeviceInterfaceDetailW(devInfo, &devData, detail, reqSize, nullptr, nullptr)) continue;

        std::wstring wPath(detail->DevicePath);
        if (ToLower(Utf16ToUtf8(wPath)).find(ifaceKey) != std::string::npos) {
            ioPath = Utf16ToUtf8(wPath);
            break;
        }
    }
    SetupDiDestroyDeviceInfoList(devInfo);
}

void ReaderThread(std::stop_token stoken) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);

    if (g_affinityConfig.reader != 0) {
        SetThreadAffinityMask(GetCurrentThread(), g_affinityConfig.reader);
        SetThreadIdealProcessor(GetCurrentThread(), g_affinityConfig.readerCore);
    }

    DisablePowerThrottling();
    SetThreadExecutionState(ES_CONTINUOUS | ES_SYSTEM_REQUIRED);

    HANDLE hMmcss = nullptr;
    if (GetPriorityClass(GetCurrentProcess()) != REALTIME_PRIORITY_CLASS) {
        DWORD taskIndex = 0;
        hMmcss = AvSetMmThreadCharacteristicsA("Pro Audio", &taskIndex);
        if (hMmcss) {
            AvSetMmThreadPriority(hMmcss, AVRT_PRIORITY_CRITICAL);
        }
    }

    constexpr int MAX_ENDPOINTS = 4;
    constexpr int BUFFERS_PER_SLOT = 4;

    struct alignas(64) IoBuffer {
        OVERLAPPED ov{};
        alignas(64) BYTE buf[512]{};
        bool isPending = false;
    };

    struct alignas(64) EndpointSlot {
        HANDLE hDevice = INVALID_HANDLE_VALUE;
        int inputReportLen = 0;
        int outputReportLen = 0;
        int featureReportLen = 0;
        IoBuffer io[BUFFERS_PER_SLOT];
        int nextToRead = 0;
        std::string path;
    };

    EndpointSlot slots[MAX_ENDPOINTS];
    int numSlots = 0;
    int consecutiveErrors = 0;
    uint64_t rawReportsCount = 0;
    uint32_t localReaderCfgSeq = 0xFFFFFFFF;
    int cachedSpinPercent = 0;

    auto closeAllSlots = [&]() noexcept {
        for (int i = 0; i < numSlots; ++i) {
            for (int b = 0; b < BUFFERS_PER_SLOT; ++b) {
                if (slots[i].hDevice != INVALID_HANDLE_VALUE && slots[i].io[b].isPending) {
                    CancelIoEx(slots[i].hDevice, &slots[i].io[b].ov);
                }
                if (slots[i].io[b].ov.hEvent) {
                    CloseHandle(slots[i].io[b].ov.hEvent);
                    slots[i].io[b].ov.hEvent = nullptr;
                }
                slots[i].io[b].isPending = false;
            }
            if (slots[i].hDevice != INVALID_HANDLE_VALUE) {
                CloseHandle(slots[i].hDevice);
                slots[i].hDevice = INVALID_HANDLE_VALUE;
            }
            slots[i].nextToRead = 0;
        }
        numSlots = 0;
        consecutiveErrors = 0;
        g_hDevice.store(INVALID_HANDLE_VALUE, std::memory_order_release);
        g_numActiveEndpoints.store(0, std::memory_order_relaxed);

        RawPacket resetPkt{};
        resetPkt.len = 0;
        resetPkt.endpointIdx = static_cast<uint32_t>(-1);
        g_packetRing.TryPush(resetPkt);
        NotifyDispatcher();
    };

    auto sendTabletWakeHandshake = [&](HANDLE hDev, int outLen, int featLen, bool isPrimaryEp) noexcept {
        if (!hDev || hDev == INVALID_HANDLE_VALUE) return;

        wchar_t strDesc[256]{};
        HidD_GetIndexedString(hDev, 2, strDesc, sizeof(strDesc));
        if (VendorID::IsHuionFamily(g_spec.vid) || VendorID::IsXPPenFamily(g_spec.vid)) {
            HidD_GetIndexedString(hDev, 100, strDesc, sizeof(strDesc));
            HidD_GetIndexedString(hDev, 110, strDesc, sizeof(strDesc));
            std::memset(strDesc, 0, sizeof(strDesc));
            if (isPrimaryEp && HidD_GetIndexedString(hDev, 200, strDesc, sizeof(strDesc))) {
                const auto* b = reinterpret_cast<const uint8_t*>(strDesc);
                const int32_t hwMaxX = static_cast<int32_t>(b[0] | (b[1] << 8) | (b[2] << 16));
                const int32_t hwMaxY = static_cast<int32_t>(b[3] | (b[4] << 8) | (b[5] << 16));
                const uint32_t hwLpi = static_cast<uint32_t>(b[8] | (b[9] << 8));
                if (hwMaxX >= 2000 && hwMaxX <= 500000 && hwMaxY >= 2000 && hwMaxY <= 500000 &&
                    hwLpi >= 500 && hwLpi <= 50000) {
                    g_spec.max_x = hwMaxX;
                    g_spec.max_y = hwMaxY;
                    g_spec.phys_w = (static_cast<double>(hwMaxX) / static_cast<double>(hwLpi)) * 25.4;
                    g_spec.phys_h = (static_cast<double>(hwMaxY) / static_cast<double>(hwLpi)) * 25.4;
                    g_spec.coord_bits = (hwMaxX > 0x3FFFF || hwMaxY > 0x3FFFF) ? 24 :
                                        ((hwMaxX > 0x1FFFF || hwMaxY > 0x1FFFF) ? 18 :
                                        ((hwMaxX > 0xFFFF || hwMaxY > 0xFFFF) ? 17 : 16));
                    g_specStore.Store(g_spec.ToRuntimeSpec());
                }
            }
            HidD_GetIndexedString(hDev, 201, strDesc, sizeof(strDesc));
        }

        auto writeOverlapped = [&](const void* ptr, DWORD len) noexcept {
            OVERLAPPED ovW{};
            ovW.hEvent = CreateEventA(nullptr, TRUE, FALSE, nullptr);
            if (ovW.hEvent) {
                DWORD written = 0;
                if (!WriteFile(hDev, ptr, len, &written, &ovW)) {
                    if (GetLastError() == ERROR_IO_PENDING) {
                        GetOverlappedResult(hDev, &ovW, &written, TRUE);
                    }
                }
                CloseHandle(ovW.hEvent);
            }
        };

        auto setFeatureSafe = [&](const uint8_t* src, size_t srcLen) noexcept {
            if (srcLen == 0) return;
            if (HidD_SetFeature(hDev, const_cast<uint8_t*>(src), static_cast<ULONG>(srcLen))) {
                return;
            }
            if (featLen > static_cast<int>(srcLen) && featLen <= 512) {
                uint8_t padBuf[512]{};
                std::memcpy(padBuf, src, srcLen);
                HidD_SetFeature(hDev, padBuf, static_cast<ULONG>(featLen));
            }
        };

        for (const auto& step : g_spec.init_steps) {
            if (step.type == InitStepType::SetFeature) {
                setFeatureSafe(step.data.data(), step.data.size());
            } else if (step.type == InitStepType::SetOutputReport) {
                ULONG len = static_cast<ULONG>(step.data.size());
                uint8_t padBuf[512]{};
                const void* ptr = step.data.data();
                if (outLen > 0 && static_cast<ULONG>(outLen) > len && outLen <= 512) {
                    std::memcpy(padBuf, step.data.data(), len);
                    ptr = padBuf;
                    len = static_cast<ULONG>(outLen);
                }
                if (!HidD_SetOutputReport(hDev, const_cast<void*>(ptr), len)) {
                    writeOverlapped(ptr, len);
                }
                if (VendorID::IsXPPenFamily(g_spec.vid) && featLen > 0) {
                    setFeatureSafe(step.data.data(), step.data.size());
                }
            } else if (step.type == InitStepType::WriteFile) {
                writeOverlapped(step.data.data(), static_cast<DWORD>(step.data.size()));
            }
        }
    };

    while (!stoken.stop_requested()) {
        if (g_removalPending.load(std::memory_order_acquire)) {
            g_removalPending.store(false, std::memory_order_relaxed);
            closeAllSlots();
            WaitForSingleObject(g_hDeviceChangeEvent, 200);
            continue;
        }

        if (numSlots == 0) {
            std::vector<std::string> devPaths = DetectAndInitTablet();
            if (devPaths.empty()) {
                WaitForSingleObject(g_hDeviceChangeEvent, 500);
                continue;
            }

            std::string conf = GetConflictingDriverProcess();
            if (!conf.empty()) {
                LogMessage("Hint: Conflicting driver found: " + conf);
            }

            int opened = 0;
            for (size_t i = 0; i < devPaths.size() && opened < MAX_ENDPOINTS; ++i) {
                HANDLE hDev = INVALID_HANDLE_VALUE;
                DWORD lastErr = 0;
                // Devices whose vendor interface fails driver install (e.g.
                // XP-Pen Deco Fun XS) re-enumerate constantly: the symlink
                // vanishes between enumeration and open (err 2). The live
                // window may be as short as tens of ms, so spin fast (10ms)
                // and only re-run the expensive SetupDi re-enumeration every
                // ~500ms - a held handle stops the re-enumeration loop.
                for (int attempt = 0; attempt < 500 && !stoken.stop_requested(); ++attempt) {
                    hDev = OpenTabletHandle(devPaths[i], i == 0);
                    if (hDev != INVALID_HANDLE_VALUE) break;
                    lastErr = GetLastError();
                    if (g_debugMode && attempt == 0) {
                        ous_log(LogLevel::DEBUG, "DIAG", "endpoint %zu first open attempt failed (err %lu), starting retry loop", i, lastErr);
                    }
                    if (lastErr == ERROR_FILE_NOT_FOUND) {
                        if (attempt % 50 == 49) {
                            RefreshDevicePath(devPaths[i]);
                            Sleep(10);
                        } else {
                            Sleep(10);
                        }
                    } else {
                        Sleep(10);
                    }
                }
                if (hDev == INVALID_HANDLE_VALUE) {
                    if (g_debugMode) {
                        ous_log(LogLevel::DEBUG, "DEBUG", "Failed to open endpoint %zu (err %lu): %s", i, lastErr, devPaths[i].c_str());
                    }
                    continue;
                }

                slots[opened].hDevice = hDev;
                HidD_SetNumInputBuffers(hDev, 16);
                slots[opened].path = devPaths[i];
                slots[opened].inputReportLen = g_spec.report_len;
                slots[opened].outputReportLen = 0;
                slots[opened].featureReportLen = 0;

                PHIDP_PREPARSED_DATA ppData = nullptr;
                if (HidD_GetPreparsedData(hDev, &ppData)) {
                    HIDP_CAPS caps;
                    if (HidP_GetCaps(ppData, &caps) == HIDP_STATUS_SUCCESS) {
                        slots[opened].inputReportLen = caps.InputReportByteLength;
                        slots[opened].outputReportLen = caps.OutputReportByteLength;
                        slots[opened].featureReportLen = caps.FeatureReportByteLength;
                    }
                    HidD_FreePreparsedData(ppData);
                }

                bool eventsOk = true;
                for (int b = 0; b < BUFFERS_PER_SLOT; ++b) {
                    slots[opened].io[b].ov.hEvent = CreateEventA(nullptr, FALSE, FALSE, nullptr);
                    slots[opened].io[b].isPending = false;
                    if (!slots[opened].io[b].ov.hEvent) eventsOk = false;
                }

                if (!eventsOk) {
                    for (int b = 0; b < BUFFERS_PER_SLOT; ++b) {
                        if (slots[opened].io[b].ov.hEvent) {
                            CloseHandle(slots[opened].io[b].ov.hEvent);
                            slots[opened].io[b].ov.hEvent = nullptr;
                        }
                    }
                    CloseHandle(hDev);
                    continue;
                }

                slots[opened].nextToRead = 0;
                sendTabletWakeHandshake(hDev, slots[opened].outputReportLen, slots[opened].featureReportLen, opened == 0);
                HidD_FlushQueue(hDev);

                if (g_debugMode) {
                    printf("[DEBUG] Successfully opened endpoint %d: inLen=%d outLen=%d featLen=%d\n",
                           opened, slots[opened].inputReportLen, slots[opened].outputReportLen, slots[opened].featureReportLen);
                    fflush(stdout);
                }
                opened++;
            }

            if (opened == 0) {
                WaitForSingleObject(g_hDeviceChangeEvent, 500);
                continue;
            }

            numSlots = opened;
            g_hDevice.store(slots[0].hDevice, std::memory_order_release);
            g_numActiveEndpoints.store(numSlots, std::memory_order_relaxed);
            rawReportsCount = 0;
            g_rawReportsReceived.store(0, std::memory_order_relaxed);
            consecutiveErrors = 0;

            TransformConfig curCfg = g_cfgStore.Load();
            if (curCfg.width_mm > 0.0 && curCfg.height_mm > 0.0) {
                SetTransform(curCfg.width_mm, curCfg.height_mm, curCfg.cx, curCfg.cy, curCfg.rotation_deg, curCfg.monitor_idx);
            } else {
                SetDefaults();
            }
            if (g_hwnd) {
                PostMessageA(g_hwnd, WM_USER + 10, 0, 0);
            }
        }

        auto armIoBuffer = [&](int slotIdx, int bufIdx) noexcept -> bool {
            auto& io = slots[slotIdx].io[bufIdx];
            int bytesToRead = (std::min)(slots[slotIdx].inputReportLen, static_cast<int>(sizeof(io.buf)));
            if (io.ov.hEvent) {
                ResetEvent(io.ov.hEvent);
            }
            io.ov.Internal = 0x00000103L;
            io.ov.InternalHigh = 0;
            io.ov.Offset = 0;
            io.ov.OffsetHigh = 0;

            BOOL readOk = ReadFile(slots[slotIdx].hDevice, io.buf, bytesToRead, nullptr, &io.ov);
            if (readOk) {
                io.ov.Internal = 0;
                io.ov.InternalHigh = static_cast<ULONG_PTR>(bytesToRead);
                io.isPending = true;
                SetEvent(io.ov.hEvent);
                return true;
            } else {
                DWORD err = GetLastError();
                if (err == ERROR_IO_PENDING) {
                    io.isPending = true;
                    return true;
                } else if (err == ERROR_DEVICE_NOT_CONNECTED || err == ERROR_GEN_FAILURE) {
                    return false;
                } else {
                    g_lastReadError.store(err, std::memory_order_relaxed);
                    io.isPending = false;
                    return true;
                }
            }
        };

        for (int i = 0; i < numSlots; ++i) {
            if (slots[i].inputReportLen <= 0) continue;
            for (int b = 0; b < BUFFERS_PER_SLOT; ++b) {
                if (!slots[i].io[b].isPending) {
                    if (!armIoBuffer(i, b)) {
                        closeAllSlots();
                        g_reconnectCount.fetch_add(1, std::memory_order_relaxed);
                        WaitForSingleObject(g_hDeviceChangeEvent, 1000);
                        break;
                    }
                }
            }
            if (numSlots == 0) break;
        }

        if (numSlots == 0) continue;

        bool pushedAny = false;
        while (!stoken.stop_requested()) {
            bool anyCompletedThisPass = false;
            for (int i = 0; i < numSlots; ++i) {
                int b = slots[i].nextToRead;
                if (slots[i].io[b].isPending && HasOverlappedIoCompleted(&slots[i].io[b].ov)) {
                    DWORD transferred = 0;
                    if (slots[i].io[b].ov.Internal == 0 && slots[i].io[b].ov.InternalHigh > 0) {
                        transferred = static_cast<DWORD>(slots[i].io[b].ov.InternalHigh);
                    } else {
                        if (!GetOverlappedResult(slots[i].hDevice, &slots[i].io[b].ov, &transferred, FALSE)) {
                            DWORD err = GetLastError();
                            if (err != ERROR_IO_INCOMPLETE) {
                                g_lastReadError.store(err, std::memory_order_relaxed);
                                if (++consecutiveErrors >= 3) {
                                    closeAllSlots();
                                    g_reconnectCount.fetch_add(1, std::memory_order_relaxed);
                                    consecutiveErrors = 0;
                                    WaitForSingleObject(g_hDeviceChangeEvent, 1000);
                                    break;
                                } else {
                                    slots[i].io[b].isPending = false;
                                    if (!armIoBuffer(i, b)) {
                                        closeAllSlots();
                                        g_reconnectCount.fetch_add(1, std::memory_order_relaxed);
                                        break;
                                    }
                                    slots[i].nextToRead = (b + 1) % BUFFERS_PER_SLOT;
                                    anyCompletedThisPass = true;
                                    continue;
                                }
                            }
                            continue;
                        }
                    }

                    LARGE_INTEGER qpc;
                    QueryPerformanceCounter(&qpc);

                    if (transferred > 0) {
                        uint32_t reportBytes = (std::min)(transferred, static_cast<DWORD>(48));
                        bool pushed = g_packetRing.TryPush(slots[i].io[b].buf, reportBytes, static_cast<uint32_t>(i), static_cast<uint64_t>(qpc.QuadPart));
                        if (!pushed && g_debugMode) [[unlikely]] {
                            g_ringOverflows.fetch_add(1, std::memory_order_relaxed);
                        }
                        if (!pushedAny) {
                            pushedAny = true;
                            NotifyDispatcher();
                        }
                        rawReportsCount++;
                        if (g_debugMode) [[unlikely]] {
                            g_rawReportsReceived.store(rawReportsCount, std::memory_order_relaxed);
                            if (i >= 0 && i < 4) {
                                g_epCount[i].fetch_add(1, std::memory_order_relaxed);
                            }
                            if (reportBytes >= 4) {
                                uint32_t b4 = 0;
                                std::memcpy(&b4, slots[i].io[b].buf, sizeof(b4));
                                g_lastReportBytes.store(b4, std::memory_order_relaxed);
                            }
                        }
                    }

                    if (!armIoBuffer(i, b)) {
                        closeAllSlots();
                        g_reconnectCount.fetch_add(1, std::memory_order_relaxed);
                        WaitForSingleObject(g_hDeviceChangeEvent, 1000);
                        break;
                    }
                    slots[i].nextToRead = (b + 1) % BUFFERS_PER_SLOT;
                    consecutiveErrors = 0;
                    anyCompletedThisPass = true;
                }
            }
            if (numSlots == 0) break;
            if (!anyCompletedThisPass) break;
        }

        if (pushedAny) {
            NotifyDispatcher();
        }

        if (numSlots > 0 && !pushedAny && !stoken.stop_requested()) {
            HANDLE waitHandles[MAX_ENDPOINTS * BUFFERS_PER_SLOT + 1];
            int waitCount = 0;
            for (int i = 0; i < numSlots; ++i) {
                for (int b = 0; b < BUFFERS_PER_SLOT; ++b) {
                    if (slots[i].io[b].isPending && slots[i].io[b].ov.hEvent) {
                        waitHandles[waitCount++] = slots[i].io[b].ov.hEvent;
                    }
                }
            }
            waitHandles[waitCount] = g_hDeviceChangeEvent;

            if (waitCount > 0) {
                DWORD waitRes = WaitForMultipleObjects(waitCount + 1, waitHandles, FALSE, 200);
                if (waitRes == (WAIT_OBJECT_0 + waitCount)) {
                    closeAllSlots();
                    continue;
                }
            }
        }
    }

    closeAllSlots();

    if (hMmcss) {
        AvRevertMmThreadCharacteristics(hMmcss);
    }
}

void InputDispatchThread(std::stop_token stoken) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);

    if (g_affinityConfig.dispatcher != 0) {
        SetThreadAffinityMask(GetCurrentThread(), g_affinityConfig.dispatcher);
        SetThreadIdealProcessor(GetCurrentThread(), g_affinityConfig.dispatcherCore);
    }

    DisablePowerThrottling();
    SetThreadExecutionState(ES_CONTINUOUS | ES_SYSTEM_REQUIRED);

    HANDLE hMmcss = nullptr;
    if (GetPriorityClass(GetCurrentProcess()) != REALTIME_PRIORITY_CLASS) {
        DWORD taskIndex = 0;
        hMmcss = AvSetMmThreadCharacteristicsA("Pro Audio", &taskIndex);
        if (hMmcss) {
            AvSetMmThreadPriority(hMmcss, AVRT_PRIORITY_CRITICAL);
        }
    }

    uint64_t lastPackedDxy = 0xFFFFFFFFFFFFFFFFULL;
    int32_t lastRawX = -1;
    int32_t lastRawY = -1;
    bool lastPressed = false;
    bool lastRightPressed = false;
    int inProximityFrames = 0;
    uint32_t localSeq = 0xFFFFFFFF;
    TransformConfig localCfg{};
    FilterParams cachedFp{};
    double cachedUnitsPerMmX = 1.0;
    double cachedUnitsPerMmY = 1.0;
    // Plugin Manager stage (Reconstructor / Temporal Resampler)
    bool cachedPluginsActive = false;
    bool reconInit = false;
    double reconPrevX = 0.0, reconPrevY = 0.0;
    bool resInit = false;
    double resPrev2Sx = 0.0, resPrev2Sy = 0.0; // trajectory point at t=-1
    double resPrevSx = 0.0, resPrevSy = 0.0;   // trajectory point at t=0
    double resCurSx = 0.0, resCurSy = 0.0;     // trajectory point at t=1 (latest report)
    double resEmitSx = 0.0, resEmitSy = 0.0;   // hawku latency EMA state on the emitted stream
    double resRpsAvg = 0.0;                    // measured report rate, Hz
    uint64_t resCurQpc = 0;
    uint64_t resLastLogQpc = 0;
    bool resRevInit = false;
    double resRevPx = 0.0, resRevPy = 0.0;     // previous real position (Reverse EMA)
    uint64_t reconLastQpc = 0;
    RuntimeTabletSpec localSpec = g_specStore.Load();
    uint32_t localSpecSeq = g_specStore.GetSequence();
    PrevPacketData prevPacket{};
    AdaptiveFilterPipeline extrapolator;

    uint64_t localLastReportQpc = 0;
    uint64_t localMeasuredIntervalQpc = 0;
    bool lastInRange = false;
    INPUT mouseInput{};
    mouseInput.type = INPUT_MOUSE;

    const __m128d vZero = _mm_setzero_pd();
    const __m128d vOne = _mm_set1_pd(1.0);
    const __m128d vMaxVal = _mm_set1_pd(65535.0);

    __m128d vknx = _mm_setzero_pd();
    __m128d vkny = _mm_setzero_pd();
    __m128d vknc = _mm_setzero_pd();
    __m128d vvscale = _mm_set1_pd(65535.0);
    __m128d vvshift = _mm_set1_pd(0.5);
    __m128d vmx = _mm_setzero_pd();
    __m128d vmy = _mm_setzero_pd();
    __m128d vmc = _mm_setzero_pd();

    int rangeCounter = 0;
    bool activeTip = false;
    uint64_t lastInRangeQpc = 0;
    int activeEndpointIdx = -1;
    uint64_t activeEndpointQpc = 0;

    FILE* dumpReportsFp = nullptr;
    if (!g_dumpReportsFile.empty()) {
        dumpReportsFp = fopen(g_dumpReportsFile.c_str(), "ab");
    }
    uint64_t last_reject_qpc = 0;
    uint64_t last_trace_qpc = 0;
    uint64_t frame_count = 0;
    int32_t min_x = 9999999, max_x = -9999999;
    int32_t min_y = 9999999, max_y = -9999999;
    DWORD lastErrTime = 0;

    auto sendMouseUp = [](DWORD flag) noexcept {
        INPUT in{};
        in.type = INPUT_MOUSE;
        in.mi.dwFlags = flag;
        DirectSendInput(1, &in, sizeof(INPUT));
    };

    auto resetState = [&]() noexcept {
        if (lastPressed) {
            sendMouseUp(MOUSEEVENTF_LEFTUP);
            lastPressed = false;
        }
        if (lastRightPressed) {
            sendMouseUp(MOUSEEVENTF_RIGHTUP);
            lastRightPressed = false;
        }
        inProximityFrames = 0;
        lastInRange = false;
        activeTip = false;
        rangeCounter = 0;
        lastPackedDxy = 0xFFFFFFFFFFFFFFFFULL;
        lastRawX = -1;
        lastRawY = -1;
        localLastReportQpc = 0;
        localMeasuredIntervalQpc = 0;
        activeEndpointIdx = -1;
        activeEndpointQpc = 0;
        extrapolator.Reset();
        if (g_debugMode) [[unlikely]] {
            g_livePen.current.in_range = 0;
            g_livePen.current.pressure = 0;
            g_livePen.current.tip = 0;
            g_livePen.current.barrel = 0;
        }
    };

    auto checkWatchdog = [&](uint64_t nowQpc) noexcept {
        if (localLastReportQpc == 0) return;

        uint64_t interval = localMeasuredIntervalQpc;
        uint64_t minWaitQpc = (static_cast<uint64_t>(g_qpcFreq.QuadPart) * 15) / 1000;
        uint64_t watchdogThreshold = (std::max)(minWaitQpc, interval * 4);

        if ((nowQpc - localLastReportQpc) > watchdogThreshold) {
            if (lastPressed && g_debugMode) {
                ConsoleLock();
                printf("[EVENT] Synthetic click injected: UP (watchdog timeout)\n");
                fflush(stdout);
                ConsoleUnlock();
            }
            if (inProximityFrames > 0 && g_debugMode) {
                ConsoleLock();
                printf("[EVENT] LEFT PROXIMITY (watchdog timeout)\n");
                fflush(stdout);
                ConsoleUnlock();
            }
            resetState();
        }
    };

    while (!stoken.stop_requested()) {
        const uint32_t curSpecSeq = g_specStore.GetSequence();
        if (curSpecSeq != localSpecSeq) [[unlikely]] {
            localSpec = g_specStore.Load(&localSpecSeq);
        }

        RawPacket* pPkt = g_packetRing.Peek();

        if (!pPkt) {
            if (localLastReportQpc > 0 && g_qpcToUs > 0.0) {
                const int spinPct = localCfg.spin_percent;
                if (spinPct <= 0) {
                    for (uint32_t spin = 0; spin < 8u && !stoken.stop_requested(); ++spin) {
                        _mm_pause();
                        pPkt = g_packetRing.Peek();
                        if (pPkt) break;
                    }
                } else {
                    const uint64_t baseIntvUs = (localMeasuredIntervalQpc > 0)
                        ? std::clamp(static_cast<uint64_t>(localMeasuredIntervalQpc * g_qpcToUs), 500ULL, 8500ULL)
                        : 4000ULL;
                    const uint64_t preSpinUs = (std::min)(baseIntvUs, static_cast<uint64_t>(spinPct) * 6ULL);
                    const uint64_t graceUs = 250ULL;

                    LARGE_INTEGER qNow;
                    QueryPerformanceCounter(&qNow);
                    const uint64_t nowQpc = static_cast<uint64_t>(qNow.QuadPart);
                    const uint64_t elapsedUs = (nowQpc > localLastReportQpc)
                        ? static_cast<uint64_t>((nowQpc - localLastReportQpc) * g_qpcToUs)
                        : 0ULL;

                    if (elapsedUs <= baseIntvUs + graceUs) {
                        const uint64_t spinStartUs = (baseIntvUs > preSpinUs) ? (baseIntvUs - preSpinUs) : 0ULL;
                        if (elapsedUs + 1200ULL < spinStartUs) {
                            // Sleep cheaply while far from expected USB frame arrival; WakeByAddressSingle still wakes on early packets
                            uint32_t waitVal = 1;
                            g_dispatcherWaitFlag.store(1, std::memory_order_seq_cst);
                            pPkt = g_packetRing.Peek();
                            if (pPkt) {
                                g_dispatcherWaitFlag.store(0, std::memory_order_relaxed);
                            } else {
                                if (g_debugMode) [[unlikely]] g_waitWakeTotal.fetch_add(1, std::memory_order_relaxed);
                                WaitOnAddress(&g_dispatcherWaitFlag, &waitVal, sizeof(waitVal), 1);
                                g_dispatcherWaitFlag.store(0, std::memory_order_relaxed);
                                pPkt = g_packetRing.Peek();
                                if (pPkt) {
                                    continue;
                                }
                                QueryPerformanceCounter(&qNow);
                            }
                        }

                        const uint64_t curElapsedUs = (static_cast<uint64_t>(qNow.QuadPart) > localLastReportQpc)
                            ? static_cast<uint64_t>((static_cast<uint64_t>(qNow.QuadPart) - localLastReportQpc) * g_qpcToUs)
                            : 0ULL;

                        if (!pPkt && curElapsedUs >= spinStartUs && curElapsedUs <= baseIntvUs + graceUs) {
                            const uint64_t spinEndQpc = localLastReportQpc + static_cast<uint64_t>((baseIntvUs + graceUs) / g_qpcToUs);
                            for (uint32_t spin = 0; !stoken.stop_requested(); ++spin) {
                                _mm_pause();
                                _mm_pause();
                                _mm_pause();
                                _mm_pause();
                                pPkt = g_packetRing.Peek();
                                if (pPkt) {
                                    if (g_debugMode) [[unlikely]] {
                                        g_spinWakeHits.fetch_add(1, std::memory_order_relaxed);
                                        g_waitWakeTotal.fetch_add(1, std::memory_order_relaxed);
                                    }
                                    break;
                                }
                                if ((spin & 63u) == 63u) {
                                    LARGE_INTEGER qCur;
                                    QueryPerformanceCounter(&qCur);
                                    if (static_cast<uint64_t>(qCur.QuadPart) >= spinEndQpc) {
                                        break;
                                    }
                                }
                            }
                        }
                    }
                }
            }

            if (!pPkt && !stoken.stop_requested()) {
                LARGE_INTEGER qNow;
                QueryPerformanceCounter(&qNow);
                checkWatchdog(static_cast<uint64_t>(qNow.QuadPart));
                uint32_t waitVal = 1;
                g_dispatcherWaitFlag.store(1, std::memory_order_seq_cst);
                pPkt = g_packetRing.Peek();
                if (pPkt) {
                    g_dispatcherWaitFlag.store(0, std::memory_order_relaxed);
                } else {
                    if (g_debugMode) [[unlikely]] g_waitWakeTotal.fetch_add(1, std::memory_order_relaxed);
                    DWORD waitTimeout = (localLastReportQpc > 0) ? 5 : 500;
                    WaitOnAddress(&g_dispatcherWaitFlag, &waitVal, sizeof(waitVal), waitTimeout);
                    g_dispatcherWaitFlag.store(0, std::memory_order_relaxed);
                    pPkt = g_packetRing.Peek();
                }
            }
        }

        if (!pPkt || stoken.stop_requested()) {
            continue;
        }

        if (g_debugMode) [[unlikely]] {
            uint32_t depth = static_cast<uint32_t>(g_packetRing.Available());
            uint32_t prevMax = g_ringMaxDepth.load(std::memory_order_relaxed);
            while (depth > prevMax && !g_ringMaxDepth.compare_exchange_weak(prevMax, depth, std::memory_order_relaxed)) {}
        }

        if (pPkt->endpointIdx == static_cast<uint32_t>(-1)) {
            resetState();
            g_packetRing.Pop();
            continue;
        }

        const BYTE* data = pPkt->data;
        int len = static_cast<int>(pPkt->len);
        int endpointIdx = static_cast<int>(pPkt->endpointIdx);
        uint64_t curNowQpc = pPkt->qpc;

        if (activeEndpointIdx != -1 && endpointIdx != activeEndpointIdx) {
            if ((curNowQpc - activeEndpointQpc) < static_cast<uint64_t>(g_qpcFreq.QuadPart / 10)) {
                g_packetRing.Pop();
                continue;
            }
        }

        PenSample out_sample{};
        DecodeReason reason = DecodeSample(data, len, localSpec, out_sample);

        if (dumpReportsFp) {
            fwrite(data, 1, len, dumpReportsFp);
            fflush(dumpReportsFp);
        }

        g_packetRing.Pop();

        if (g_debugMode) {
            bool is_reject = (reason != DecodeReason::Ok && reason != DecodeReason::ZeroFrame && reason != DecodeReason::LiftSignature);
            if (is_reject) {
                if ((curNowQpc - last_reject_qpc) >= static_cast<uint64_t>(g_qpcFreq.QuadPart / 10)) {
                    last_reject_qpc = curNowQpc;
                    char hexBuf[48] = "";
                    int hexLen = (std::min)(len, 12);
                    int pos = 0;
                    for (int i = 0; i < hexLen; ++i) pos += snprintf(hexBuf + pos, sizeof(hexBuf) - pos, "%02X ", data[i]);
                    ConsoleLock();
                    printf("[REJECT] EP%d len=%d [%s] reason=%s\n", endpointIdx, len, hexBuf, DecodeReasonToString(reason));
                    fflush(stdout);
                    ConsoleUnlock();
                }
            }
        }

        if (reason == DecodeReason::ZeroFrame) {
            extrapolator.Reset();
            localLastReportQpc = 0;
            if (activeTip || lastPressed || lastRightPressed) {
                out_sample.flags = 0;
                out_sample.raw_x = prevPacket.x;
                out_sample.raw_y = prevPacket.y;
                reason = DecodeReason::Ok;
            } else {
                inProximityFrames = 0;
                rangeCounter = 0;
                if (g_debugMode) [[unlikely]] {
                    g_livePen.current.in_range = 0;
                }
            }
        } else if (reason == DecodeReason::Ok) {
            rangeCounter++;
            lastInRangeQpc = curNowQpc;
        } else if (reason == DecodeReason::LiftSignature) {
            extrapolator.Reset();
            localLastReportQpc = 0;
            if (activeTip || lastPressed || lastRightPressed) {
                out_sample.flags = 0;
                out_sample.raw_x = prevPacket.x;
                out_sample.raw_y = prevPacket.y;
                reason = DecodeReason::Ok;
            } else {
                inProximityFrames = 0;
                rangeCounter = 0;
                extrapolator.Reset();
                if (g_debugMode) [[unlikely]] {
                    g_livePen.current.in_range = 0;
                }
            }
        }

        if (reason != DecodeReason::Ok) {
            checkWatchdog(curNowQpc);
            if (g_debugMode && endpointIdx == 0) [[unlikely]] {
                if (reason != DecodeReason::LiftSignature && reason != DecodeReason::ZeroFrame) {
                    g_wacomStats.rejected.fetch_add(1, std::memory_order_relaxed);
                }
            }
            continue;
        }

        activeEndpointIdx = endpointIdx;
        activeEndpointQpc = curNowQpc;
        const uint32_t prevSeq = localSeq;
        const uint32_t curSeq = g_cfgStore.GetSequence();
        if (curSeq != localSeq) [[unlikely]] {
            localCfg = g_cfgStore.Load(&localSeq);
            vmx = _mm_load_pd(localCfg.mx);
            vmy = _mm_load_pd(localCfg.my);
            vmc = _mm_load_pd(localCfg.mc);
            vknx = _mm_load_pd(localCfg.knx);
            vkny = _mm_load_pd(localCfg.kny);
            vknc = _mm_load_pd(localCfg.knc);
            vvscale = _mm_load_pd(localCfg.vscale);
            vvshift = _mm_load_pd(localCfg.vshift);
            cachedFp.user_cutoff = g_mf_cutoff;
            cachedFp.user_v_start = g_mf_v_start;
            cachedFp.user_v_full = g_mf_v_full;
            ComputeFilterParams(localCfg.filter_percent, localCfg.motion_filter_percent, cachedFp);
            cachedUnitsPerMmX = (localCfg.width_mm > 0.01) ? (localCfg.vscale[0] / localCfg.width_mm) : 1.0;
            cachedUnitsPerMmY = (localCfg.height_mm > 0.01) ? (localCfg.vscale[1] / localCfg.height_mm) : 1.0;
            cachedPluginsActive = !g_pluginsBypass && (g_reconEnabled || g_resamplerEnabled);
            if (!cachedPluginsActive) {
                reconInit = false;
                resInit = false;
                resCurQpc = 0;
            }
        }

        int32_t rx = out_sample.raw_x, ry = out_sample.raw_y;
        bool pressed = (out_sample.flags & 1) != 0;
        activeTip = pressed;

        if (localSpec.max_x > 0 && localSpec.max_y > 0 && prevPacket.qpc > 0) {
            if (g_debugMode) [[unlikely]] {
                if ((curNowQpc - prevPacket.qpc) * 1000 / g_qpcFreq.QuadPart < 20) {
                    double dx = (double)(rx - prevPacket.x) / localSpec.max_x;
                    double dy = (double)(ry - prevPacket.y) / localSpec.max_y;
                    if (dx*dx + dy*dy > 0.0625) {
                        g_wacomStats.glitches.fetch_add(1, std::memory_order_relaxed);
                    }
                }
            }
        }
        prevPacket.qpc = curNowQpc;
        prevPacket.x = rx;
        prevPacket.y = ry;
        prevPacket.len = len;

        if (localLastReportQpc > 0 && curNowQpc > localLastReportQpc) {
            uint64_t intv = curNowQpc - localLastReportQpc;
            if (intv >= (static_cast<uint64_t>(g_qpcFreq.QuadPart) / 5000) &&
                intv <= (static_cast<uint64_t>(g_qpcFreq.QuadPart) / 50)) {
                if (localMeasuredIntervalQpc == 0) {
                    localMeasuredIntervalQpc = intv;
                } else {
                    localMeasuredIntervalQpc = (localMeasuredIntervalQpc * 7 + intv) / 8;
                }
                if (g_debugMode && g_qpcToUs > 0.0) [[unlikely]] {
                    uint64_t intvUs = static_cast<uint64_t>(intv * g_qpcToUs);
                    if (intvUs >= 200 && intvUs <= 20000) {
                        g_jitterStats.RecordInterval(intvUs);
                        uint32_t u32 = static_cast<uint32_t>(intvUs);
                        uint32_t curMin = g_intvMinUs.load(std::memory_order_relaxed);
                        if (curMin == 0 || u32 < curMin) g_intvMinUs.store(u32, std::memory_order_relaxed);
                        uint32_t curMax = g_intvMaxUs.load(std::memory_order_relaxed);
                        if (u32 > curMax) g_intvMaxUs.store(u32, std::memory_order_relaxed);
                    }
                }
            }
        }
        localLastReportQpc = curNowQpc;
        if (g_debugMode) {
            g_wacomStats.accepted.fetch_add(1, std::memory_order_relaxed);
            g_reportsReceived.fetch_add(1, std::memory_order_relaxed);
        }

        out_sample.qpc = curNowQpc;
        out_sample.endpoint = static_cast<uint8_t>(endpointIdx);

        if (inProximityFrames < 3) {
            inProximityFrames++;
        }

        const bool penClick = g_penClick.load(std::memory_order_relaxed);
        const bool barrelClick = g_barrelClick.load(std::memory_order_relaxed);

        const bool rawTip = ((out_sample.flags & 1) != 0);
        const bool rawHwTip = ((out_sample.flags & 0x09) != 0);
        const uint16_t pressure = out_sample.pressure;
        const uint16_t thresh = localSpec.tip_pressure_threshold;

        bool curPressed = false;
        if (inProximityFrames > 0 && penClick) {
            if (thresh > 0) {
                const uint16_t releaseThresh = (thresh > 4) ? static_cast<uint16_t>(thresh * 3 / 4) : static_cast<uint16_t>(thresh - 1);
                if (lastPressed) {
                    curPressed = (pressure >= releaseThresh) && rawHwTip;
                } else {
                    curPressed = (pressure >= thresh) && rawTip;
                }
            } else {
                curPressed = rawHwTip;
            }
        }

        const bool leftBtnEdge = (curPressed != lastPressed);
        if (leftBtnEdge) {
            lastPressed = curPressed;
        }

        const bool curRightPressed = (inProximityFrames > 0) && ((out_sample.flags & 4) != 0) && barrelClick;
        const bool rightBtnEdge = (curRightPressed != lastRightPressed);
        if (rightBtnEdge) {
            lastRightPressed = curRightPressed;
        }
        const bool curInRange = (inProximityFrames > 0);
        if (curInRange != lastInRange) {
            lastInRange = curInRange;
        }

        if (rx == lastRawX && ry == lastRawY && !leftBtnEdge && !rightBtnEdge &&
            localSeq == prevSeq && !extrapolator.HasActiveLead()) [[unlikely]] {
            if (g_debugMode) g_reportsDeduped.fetch_add(1, std::memory_order_relaxed);
            continue;
        }

        if (!leftBtnEdge && !rightBtnEdge && !g_calibrate && !dumpReportsFp) {
            while (true) {
                const RawPacket* nextPkt = g_packetRing.Peek();
                if (!nextPkt || nextPkt->len < 4 || nextPkt->endpointIdx != static_cast<uint32_t>(endpointIdx)) {
                    break;
                }
                PenSample nextSample{};
                if (DecodeSample(nextPkt->data, static_cast<int>(nextPkt->len), localSpec, nextSample) != DecodeReason::Ok) {
                    break;
                }
                if ((nextSample.flags & 0x0D) != (out_sample.flags & 0x0D)) {
                    break;
                }
                if (thresh > 0 && penClick) {
                    const uint16_t releaseThresh = (thresh > 4) ? static_cast<uint16_t>(thresh * 3 / 4) : static_cast<uint16_t>(thresh - 1);
                    const bool nextRawTip = ((nextSample.flags & 1) != 0);
                    const bool nextRawHwTip = ((nextSample.flags & 0x09) != 0);
                    const bool nextPressed = lastPressed
                        ? ((nextSample.pressure >= releaseThresh) && nextRawHwTip)
                        : ((nextSample.pressure >= thresh) && nextRawTip);
                    if (nextPressed != curPressed) {
                        break;
                    }
                }
                if (cachedFp.enabled || localCfg.extrapolation_mm > 0.0) {
                    const __m128d vfxSkip = _mm_set1_pd(static_cast<double>(out_sample.raw_x));
                    const __m128d vfySkip = _mm_set1_pd(static_cast<double>(out_sample.raw_y));
                    const __m128d voutSkip = FmaddPd(vfxSkip, vmx, FmaddPd(vfySkip, vmy, vmc));
                    const double skipX = _mm_cvtsd_f64(voutSkip);
                    const double skipY = _mm_cvtsd_f64(_mm_unpackhi_pd(voutSkip, voutSkip));
                    double dummyX = 0.0, dummyY = 0.0;
                    extrapolator.Update(skipX, skipY, curNowQpc, static_cast<uint64_t>(g_qpcFreq.QuadPart), cachedFp, localCfg.extrapolation_mm, cachedUnitsPerMmX, cachedUnitsPerMmY, dummyX, dummyY);
                }
                if (nextPkt->qpc > curNowQpc) {
                    uint64_t intv = nextPkt->qpc - curNowQpc;
                    if (intv >= (static_cast<uint64_t>(g_qpcFreq.QuadPart) / 5000) &&
                        intv <= (static_cast<uint64_t>(g_qpcFreq.QuadPart) / 50)) {
                        localMeasuredIntervalQpc = (localMeasuredIntervalQpc == 0) ? intv : ((localMeasuredIntervalQpc * 7 + intv) / 8);
                    }
                    localLastReportQpc = nextPkt->qpc;
                }
                if (g_debugMode) [[unlikely]] {
                    g_reportsDeduped.fetch_add(1, std::memory_order_relaxed);
                    g_reportsCoalesced.fetch_add(1, std::memory_order_relaxed);
                }
                out_sample = nextSample;
                rx = out_sample.raw_x;
                ry = out_sample.raw_y;
                curNowQpc = nextPkt->qpc;
                prevPacket.qpc = curNowQpc;
                prevPacket.x = rx;
                prevPacket.y = ry;
                out_sample.qpc = curNowQpc;
                g_packetRing.Pop();
            }
        }
        lastRawX = rx;
        lastRawY = ry;

        const __m128d vfx = _mm_set1_pd(static_cast<double>(out_sample.raw_x));
        const __m128d vfy = _mm_set1_pd(static_cast<double>(out_sample.raw_y));
        __m128d vn = vZero;
        bool isOutside = false;
        __m128d vout;
        if (localCfg.clip_area || g_debugMode || g_calibrate) [[unlikely]] {
            vn = FmaddPd(vfx, vknx, FmaddPd(vfy, vkny, vknc));
            const __m128d cmpLo = _mm_cmplt_pd(vn, vZero);
            const __m128d cmpHi = _mm_cmpgt_pd(vn, vOne);
            isOutside = (_mm_movemask_pd(_mm_or_pd(cmpLo, cmpHi)) != 0);
            vout = FmaddPd(vn, vvscale, vvshift);
        } else {
            vout = FmaddPd(vfx, vmx, FmaddPd(vfy, vmy, vmc));
        }

        // Reconstructor: reverse hardware EMA smoothing on the device stream
        // (OTD order - runs before extrapolation and anti-noise filters).
        if (cachedPluginsActive && g_reconEnabled && g_reconEmaWeight < 0.999) [[unlikely]] {
            const uint64_t reconGap = static_cast<uint64_t>(g_qpcFreq.QuadPart / 10);
            if (reconInit && reconLastQpc > 0 && curNowQpc - reconLastQpc > reconGap) reconInit = false;
            reconLastQpc = curNowQpc;

            const double w = g_reconEmaWeight;
            const double rawX = _mm_cvtsd_f64(vout);
            const double rawY = _mm_cvtsd_f64(_mm_unpackhi_pd(vout, vout));
            if (!reconInit) {
                reconPrevX = rawX;
                reconPrevY = rawY;
                reconInit = true;
            }
            // x_t = (s_t - (1 - w) * s_{t-1}) / w  (reverse exponential moving average)
            const double recX = (rawX - (1.0 - w) * reconPrevX) / w;
            const double recY = (rawY - (1.0 - w) * reconPrevY) / w;
            reconPrevX = rawX;
            reconPrevY = rawY;
            vout = _mm_set_pd(recY, recX);
        }

        // Adaptive Kinematic Extrapolation & 1-Euro Filter:
        const bool isClipped = (localCfg.clip_area && isOutside);
        if (isClipped) [[unlikely]] {
            extrapolator.Reset();
            if (g_debugMode) [[unlikely]] {
                g_reportsClipped.fetch_add(1, std::memory_order_relaxed);
            }
        } else if (cachedFp.enabled || localCfg.extrapolation_mm > 0.0) {
            const double rawOutX = _mm_cvtsd_f64(vout);
            const double rawOutY = _mm_cvtsd_f64(_mm_unpackhi_pd(vout, vout));
            double extrapX = rawOutX;
            double extrapY = rawOutY;
            extrapolator.Update(rawOutX, rawOutY, curNowQpc, static_cast<uint64_t>(g_qpcFreq.QuadPart), cachedFp, localCfg.extrapolation_mm, cachedUnitsPerMmX, cachedUnitsPerMmY, extrapX, extrapY);
            vout = _mm_set_pd(extrapY, extrapX);
            if (g_debugMode) [[unlikely]] {
                g_diagSpeedMmS10.store(static_cast<uint32_t>(extrapolator.LastSpeedMmS() * 10.0), std::memory_order_relaxed);
                g_diagAlpha1000.store(static_cast<uint32_t>(extrapolator.LastAlpha() * 1000.0), std::memory_order_relaxed);
                g_diagLeadMm100.store(static_cast<uint32_t>(extrapolator.LastLeadMm() * 100.0), std::memory_order_relaxed);
            }
        } else {
            extrapolator.Reset();
            if (g_debugMode) [[unlikely]] {
                g_diagAlpha1000.store(1000, std::memory_order_relaxed);
                g_diagLeadMm100.store(0, std::memory_order_relaxed);
            }
        }

        vout = _mm_min_pd(_mm_max_pd(vout, vZero), vMaxVal);

        // Plugin Manager stage: Temporal Resampler on the output stream.
        // Single branch when disabled - zero overhead for the default path.
        if (cachedPluginsActive) [[unlikely]] {
            double plX = _mm_cvtsd_f64(vout);
            double plY = _mm_cvtsd_f64(_mm_unpackhi_pd(vout, vout));

            if (g_resamplerEnabled) {
                // Reverse EMA on the device stream (removes hardware smoothing),
                // same formula as OTD: smoothed = bE + (real - bE) / reverseSmoothing
                if (g_resamplerReverseEma < 0.999) {
                    if (!resRevInit) {
                        resRevPx = plX;
                        resRevPy = plY;
                        resRevInit = true;
                    }
                    plX = resRevPx + (plX - resRevPx) / g_resamplerReverseEma;
                    plY = resRevPy + (plY - resRevPy) / g_resamplerReverseEma;
                    resRevPx = plX;
                    resRevPy = plY;
                } else {
                    resRevInit = false;
                }

                // Reset state after a report gap (pen lift / re-enter),
                // otherwise the first sample of a new stroke warps the cursor.
                const uint64_t gapLimit = static_cast<uint64_t>(g_qpcFreq.QuadPart / 10);
                if (resInit && resCurQpc > 0 && curNowQpc - resCurQpc > gapLimit) resInit = false;

                if (!resInit) {
                    resPrev2Sx = resPrevSx = resCurSx = plX;
                    resPrev2Sy = resPrevSy = resCurSy = plY;
                    resEmitSx = plX;
                    resEmitSy = plY;
                    resCurQpc = curNowQpc;
                    resRpsAvg = 0;
                    resInit = true;
                } else if (curNowQpc > resCurQpc) {
                    const double dtMs = static_cast<double>(curNowQpc - resCurQpc) * 1000.0 / static_cast<double>(g_qpcFreq.QuadPart);
                    // measured report rate (hawku-style EMA, as in OTD)
                    if (dtMs > 0) {
                        const double inst = 1000.0 / dtMs;
                        resRpsAvg += (inst - resRpsAvg) * (1.0 - std::exp(-2.0 * dtMs / 1000.0));
                    }
                    resPrev2Sx = resPrevSx;
                    resPrev2Sy = resPrevSy;
                    resPrevSx = resCurSx;
                    resPrevSy = resCurSy;
                    resCurSx = plX;
                    resCurSy = plY;
                    resCurQpc = curNowQpc;
                }

                // Emission position: t is the elapsed time since the newest
                // report in report intervals (1.0 right on the report);
                // Prediction Ratio shifts t forward (hawku-style: 1.0 == no
                // added latency). OTD clamps t to 3.
                double t = 1.0 + (resRpsAvg > 1.0
                    ? static_cast<double>(curNowQpc - resCurQpc) * resRpsAvg / 1000.0
                    : 0.0) + g_resamplerPredRatio;
                t = (t < 0.0) ? 0.0 : ((t > 3.0) ? 3.0 : t);
                plX = resPrevSx + (resCurSx - resPrevSx) * t;
                plY = resPrevSy + (resCurSy - resPrevSy) * t;
            }

            vout = _mm_set_pd(plY, plX);
            // Plugin output must stay clamped too, otherwise a single spike
            // warps the cursor off-screen.
            vout = _mm_min_pd(_mm_max_pd(vout, vZero), vMaxVal);
        }

        const __m128i vi = _mm_cvttpd_epi32(vout);
        const uint64_t packedDxy = static_cast<uint64_t>(_mm_cvtsi128_si64(vi));

        if (g_debugMode) [[unlikely]] {
            alignas(16) double norm_uv[2];
            _mm_store_pd(norm_uv, vn);
            int32_t curPx = static_cast<int32_t>(packedDxy & 0xFFFFFFFF);
            int32_t curPy = static_cast<int32_t>(packedDxy >> 32);

            CompactPenSample s{};
            s.raw_x = out_sample.raw_x;
            s.raw_y = out_sample.raw_y;
            s.px = curPx;
            s.py = curPy;
            s.si_x = curPx;
            s.si_y = curPy;
            s.un = norm_uv[0];
            s.vn = norm_uv[1];
            s.pressure = static_cast<uint16_t>(out_sample.pressure);
            s.tip = (out_sample.flags & 1) ? 1 : 0;
            s.barrel = (out_sample.flags & 4) ? 1 : 0;
            s.in_range = 1;

            g_livePen.current = s;
            uint32_t idx = g_livePen.write_idx.load(std::memory_order_relaxed);
            g_livePen.history[idx % LivePenTelemetry::TRAJ_CAP] = s;
            g_livePen.write_idx.store(idx + 1, std::memory_order_relaxed);
        }

        if (localCfg.clip_area && isOutside) [[unlikely]] {
            if (lastPressed) {
                sendMouseUp(MOUSEEVENTF_LEFTUP);
                lastPressed = false;
            }
            if (lastRightPressed) {
                sendMouseUp(MOUSEEVENTF_RIGHTUP);
                lastRightPressed = false;
            }
            lastPackedDxy = 0xFFFFFFFFFFFFFFFFULL;
            extrapolator.Reset();
            continue;
        }

        if (g_calibrate) {
            frame_count++;
            int32_t px = (int32_t)(packedDxy & 0xFFFFFFFF);
            int32_t py = (int32_t)(packedDxy >> 32);
            if (px < min_x) min_x = px;
            if (px > max_x) max_x = px;
            if (py < min_y) min_y = py;
            if (py > max_y) max_y = py;

            if (frame_count % 64 == 0) {
                alignas(16) double un_vn[2];
                _mm_store_pd(un_vn, vn);
                double inv_sx = localSpec.phys_w / static_cast<double>(localSpec.max_x);
                double inv_sy = localSpec.phys_h / static_cast<double>(localSpec.max_y);
                printf("[TRACE] frame=%llu raw=(%d,%d) -> mm=(%.2f,%.2f) -> un/vn=(%.5f,%.5f) -> px=(%d,%d) | min=(%d,%d) max=(%d,%d)\n",
                    (unsigned long long)frame_count, out_sample.raw_x, out_sample.raw_y,
                    out_sample.raw_x * inv_sx, out_sample.raw_y * inv_sy,
                    un_vn[0], un_vn[1], px, py,
                    min_x, min_y, max_x, max_y);
            }
        }

        if (packedDxy == lastPackedDxy && !leftBtnEdge && !rightBtnEdge) [[unlikely]] {
            if (g_debugMode) g_reportsDeduped.fetch_add(1, std::memory_order_relaxed);
            continue;
        }
        lastPackedDxy = packedDxy;

        std::memcpy(&mouseInput.mi.dx, &packedDxy, sizeof(packedDxy));
#ifndef MOUSEEVENTF_MOVE_NOCOALESCE
#define MOUSEEVENTF_MOVE_NOCOALESCE 0x2000
#endif
        DWORD dwFlags = MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_VIRTUALDESK | MOUSEEVENTF_MOVE_NOCOALESCE;
        if (leftBtnEdge) {
            dwFlags |= curPressed ? MOUSEEVENTF_LEFTDOWN : MOUSEEVENTF_LEFTUP;
        }
        if (rightBtnEdge) {
            dwFlags |= curRightPressed ? MOUSEEVENTF_RIGHTDOWN : MOUSEEVENTF_RIGHTUP;
        }
        mouseInput.mi.dwFlags = dwFlags;

        if (DirectSendInput(1, &mouseInput, sizeof(INPUT)) == 0) [[unlikely]] {
            DWORD nowTick = GetTickCount();
            if (nowTick - lastErrTime > 1000) {
                LogMessage("ERROR: SendInput failed with error " + std::to_string(GetLastError()));
                lastErrTime = nowTick;
            }
        } else if (g_debugMode) [[unlikely]] {
            g_sendInputsSent.fetch_add(1, std::memory_order_relaxed);
            LARGE_INTEGER postInput;
            QueryPerformanceCounter(&postInput);
            uint64_t endQpc = static_cast<uint64_t>(postInput.QuadPart);
            uint64_t startQpc = out_sample.qpc;
            if (endQpc >= startQpc && g_qpcToUs > 0.0) {
                uint64_t latUs = static_cast<uint64_t>((endQpc - startQpc) * g_qpcToUs);
                g_latencyStats.Record(latUs);
            }
        }

        // Temporal Resampler timer: emit the interpolated trajectory position
        // at the target Frequency between tablet reports (OTD-style UpdateState).
        if (cachedPluginsActive && g_resamplerEnabled && resCurQpc != 0) {
            const int hz = static_cast<int>(g_resamplerFrequency < 1.0 ? 1.0 : g_resamplerFrequency);
            uint64_t emitIntv = static_cast<uint64_t>(g_qpcFreq.QuadPart / static_cast<uint64_t>(hz));
            if (emitIntv == 0) emitIntv = 1;
            uint64_t tick = resCurQpc + emitIntv;
            const double maxDx = g_resamplerFollowRadius * cachedUnitsPerMmX;
            const double maxDy = g_resamplerFollowRadius * cachedUnitsPerMmY;
            for (int k = 0; k < 64; ++k) {
                for (;;) {
                    LARGE_INTEGER q;
                    QueryPerformanceCounter(&q);
                    if (static_cast<uint64_t>(q.QuadPart) >= tick) break;
                    _mm_pause();
                }
                // Quadratic trajectory through the last three points
                // (t=-1 -> prev2, t=0 -> prev, t=1 -> cur), evaluated at
                // t = 1 + elapsed*rps + predRatio. The quadratic averages the
                // velocity over two intervals, damping report jitter.
                double t = 1.0 + (resRpsAvg > 1.0
                    ? static_cast<double>(tick - resCurQpc) * resRpsAvg / 1000.0
                    : 0.0) + g_resamplerPredRatio;
                t = (t < 0.0) ? 0.0 : ((t > 3.0) ? 3.0 : t);
                double ex = 0.5 * t * (t - 1) * resPrev2Sx - (t * t - 1) * resPrevSx + 0.5 * (t + 1) * t * resCurSx;
                double ey = 0.5 * t * (t - 1) * resPrev2Sy - (t * t - 1) * resPrevSy + 0.5 * (t + 1) * t * resCurSy;
                // hawku latency EMA on the emitted stream (damps quantization noise)
                if (g_resamplerLatencyMs > 0.0) {
                    const double a = 1.0 - std::exp(-(1000.0 / hz) / g_resamplerLatencyMs);
                    resEmitSx += a * (ex - resEmitSx);
                    resEmitSy += a * (ey - resEmitSy);
                    ex = resEmitSx;
                    ey = resEmitSy;
                }
                if (g_resamplerFollowRadius > 0.0) {
                    if (ex > resCurSx + maxDx) ex = resCurSx + maxDx;
                    if (ex < resCurSx - maxDx) ex = resCurSx - maxDx;
                    if (ey > resCurSy + maxDy) ey = resCurSy + maxDy;
                    if (ey < resCurSy - maxDy) ey = resCurSy - maxDy;
                }
                __m128d voutE = _mm_set_pd(ey, ex);
                voutE = _mm_min_pd(_mm_max_pd(voutE, vZero), vMaxVal);
                const uint64_t packedE = static_cast<uint64_t>(_mm_cvtsi128_si64(_mm_cvttpd_epi32(voutE)));
                if (packedE != lastPackedDxy) {
                    lastPackedDxy = packedE;
                    std::memcpy(&mouseInput.mi.dx, &packedE, sizeof(packedE));
                    mouseInput.mi.dwFlags = MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_VIRTUALDESK | MOUSEEVENTF_MOVE_NOCOALESCE;
                    if (DirectSendInput(1, &mouseInput, sizeof(INPUT)) != 0 && g_debugMode) [[unlikely]] {
                        g_sendInputsSent.fetch_add(1, std::memory_order_relaxed);
                    }
                }
                tick += emitIntv;
                if (g_packetRing.Peek()) break;   // new report ready - process it
                LARGE_INTEGER q2;
                QueryPerformanceCounter(&q2);
                if (static_cast<uint64_t>(q2.QuadPart) > tick + emitIntv) break; // cannot keep up
            }
        }
    }

    resetState();

    if (dumpReportsFp) {
        fclose(dumpReportsFp);
        dumpReportsFp = nullptr;
    }

    if (hMmcss) {
        AvRevertMmThreadCharacteristics(hMmcss);
    }
}

void StartDriverPipeline() {
    g_specStore.Store(g_spec.ToRuntimeSpec());

    if (!g_hDeviceChangeEvent) {
        g_hDeviceChangeEvent = CreateEventA(nullptr, FALSE, FALSE, nullptr);
    }
    QueryPerformanceFrequency(&g_qpcFreq);
    g_qpcToUs = (g_qpcFreq.QuadPart > 0) ? (1000000.0 / static_cast<double>(g_qpcFreq.QuadPart)) : 0.0;

    g_readerThread = std::jthread(ReaderThread);
    g_dispatchThread = std::jthread(InputDispatchThread);
}

void StopDriverPipeline() {
    g_readerThread.request_stop();
    g_dispatchThread.request_stop();

    NotifyDispatcher();
    HANDLE hDev = g_hDevice.load(std::memory_order_acquire);
    if (hDev != INVALID_HANDLE_VALUE) {
        CancelIoEx(hDev, nullptr);
    }
    if (g_hDeviceChangeEvent) {
        SetEvent(g_hDeviceChangeEvent);
    }
    if (g_readerThread.joinable()) g_readerThread.join();
    if (g_dispatchThread.joinable()) g_dispatchThread.join();

    if (g_hDeviceChangeEvent) { CloseHandle(g_hDeviceChangeEvent); g_hDeviceChangeEvent = NULL; }
}
