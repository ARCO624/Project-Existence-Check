
#include <windows.h>
#include <setupapi.h>
#include <hidsdi.h>
#include <hidpi.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <iostream>
#include <vector>

#pragma comment(lib, "setupapi.lib")
#pragma comment(lib, "hid.lib")

struct GamepadState {
    uint16_t buttons = 0;

    int8_t lx = 0;
    int8_t ly = 0;
    int8_t rx = 0;
    int8_t ry = 0;

    bool ps = false;

    uint8_t l2Pressure = 0;
    uint8_t r2Pressure = 0;

    bool operator==(const GamepadState& other) const {
    return buttons == other.buttons &&
           lx == other.lx &&
           ly == other.ly &&
           rx == other.rx &&
           ry == other.ry &&
           ps == other.ps &&
           l2Pressure == other.l2Pressure &&
           r2Pressure == other.r2Pressure;
}
};

int8_t normalizeAxis(uint8_t value) {
    int result = static_cast<int>(value) - 128;
    result = std::clamp(result, -127, 127);
    return static_cast<int8_t>(result);
}

GamepadState decodeReport(const BYTE* report, DWORD length) {
    GamepadState state{};

    if (length < 20 || report[0] != 0x01)
        return state;

    // Analog sticks
    state.lx = normalizeAxis(report[1]);
    state.ly = normalizeAxis(report[2]);
    state.rx = normalizeAxis(report[3]);
    state.ry = normalizeAxis(report[4]);

    // Face buttons
    if (report[5] & 0x40) state.buttons |= (1 << 0); // Cross
    if (report[5] & 0x20) state.buttons |= (1 << 1); // Circle
    if (report[5] & 0x80) state.buttons |= (1 << 2); // Square
    if (report[5] & 0x10) state.buttons |= (1 << 3); // Triangle

    // Shoulder buttons and stick clicks
    if (report[6] & 0x40) state.buttons |= (1 << 4); // L1
    if (report[6] & 0x80) state.buttons |= (1 << 5); // R1
    if (report[6] & 0x10) state.buttons |= (1 << 6); // L2
    if (report[6] & 0x20) state.buttons |= (1 << 7); // R2
    if (report[6] & 0x02) state.buttons |= (1 << 8); // L3
    if (report[6] & 0x04) state.buttons |= (1 << 9); // R3
    if (report[6] & 0x08) state.buttons |= (1 << 10); // Start
    if (report[6] & 0x01) state.buttons |= (1 << 11); // Select

    // D-pad: lower nibble of byte 5
    switch (report[5] & 0x0F) {
        case 0: // Up
            state.buttons |= (1 << 12);
            break;

        case 1: // Up + Right
            state.buttons |= (1 << 12) | (1 << 15);
            break;

        case 2: // Right
            state.buttons |= (1 << 15);
            break;

        case 3: // Down + Right
            state.buttons |= (1 << 13) | (1 << 15);
            break;

        case 4: // Down
            state.buttons |= (1 << 13);
            break;

        case 5: // Down + Left
            state.buttons |= (1 << 13) | (1 << 14);
            break;

        case 6: // Left
            state.buttons |= (1 << 14);
            break;

        case 7: // Up + Left
            state.buttons |= (1 << 12) | (1 << 14);
            break;

        case 8: // Neutral
            break;
    }

    // PS button is kept separate from the 16 gamepad buttons.
    state.ps = (report[7] & 0x01) != 0;

    // Analog pressure values for the triggers.
    state.l2Pressure = report[8];
    state.r2Pressure = report[9];

    return state;
}

void printState(const GamepadState& s) {
    static const std::array<const char*, 16> names = {
        "Cross", "Circle", "Square", "Triangle",
        "L1", "R1", "L2", "R2",
        "L3", "R3", "Start", "Select",
        "D-pad Up", "D-pad Down", "D-pad Left", "D-pad Right"
    };

    std::cout << "\n========== GAMEPAD STATE ==========\n";

    std::cout << "Buttons: ";

    bool any = false;

    for (int i = 0; i < 16; ++i) {
        if (s.buttons & (1 << i)) {
            std::cout << names[i] << " ";
            any = true;
        }
    }

    if (!any)
        std::cout << "None";

    std::cout << "\nPS button: " << (s.ps ? "Pressed" : "Released");

    std::cout << "\nLeft stick:  X=" << static_cast<int>(s.lx)
              << " Y=" << static_cast<int>(s.ly);

    std::cout << "\nRight stick: X=" << static_cast<int>(s.rx)
              << " Y=" << static_cast<int>(s.ry);

    std::cout << "\nL2 pressure: " << static_cast<int>(s.l2Pressure)
              << " | R2 pressure: " << static_cast<int>(s.r2Pressure);

    std::cout << "\n===================================\n";
}

int main() {
    GUID hidGuid{};
    HidD_GetHidGuid(&hidGuid);

    HDEVINFO devices = SetupDiGetClassDevsW(
        &hidGuid, nullptr, nullptr,
        DIGCF_PRESENT | DIGCF_DEVICEINTERFACE
    );

    if (devices == INVALID_HANDLE_VALUE) {
        std::cerr << "Could not enumerate HID devices.\n";
        return 1;
    }

    HANDLE controller = INVALID_HANDLE_VALUE;
    USHORT reportLength = 0;

    for (DWORD index = 0;; ++index) {
        SP_DEVICE_INTERFACE_DATA interfaceData{};
        interfaceData.cbSize = sizeof(interfaceData);

        if (!SetupDiEnumDeviceInterfaces(
            devices, nullptr, &hidGuid, index, &interfaceData))
            break;

        DWORD required = 0;

        SetupDiGetDeviceInterfaceDetailW(
            devices, &interfaceData, nullptr, 0, &required, nullptr
        );

        if (required == 0)
            continue;

        std::vector<BYTE> buffer(required);

        auto* detail =
            reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*>(
                buffer.data()
            );

        detail->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);

        if (!SetupDiGetDeviceInterfaceDetailW(
            devices, &interfaceData, detail,
            required, nullptr, nullptr))
            continue;

        HANDLE candidate = CreateFileW(
            detail->DevicePath,
            GENERIC_READ,
            FILE_SHARE_READ | FILE_SHARE_WRITE,
            nullptr,
            OPEN_EXISTING,
            FILE_ATTRIBUTE_NORMAL,
            nullptr
        );

        if (candidate == INVALID_HANDLE_VALUE)
            continue;

        HIDD_ATTRIBUTES attributes{};
        attributes.Size = sizeof(attributes);

        if (HidD_GetAttributes(candidate, &attributes) &&
            attributes.VendorID == 0x054C &&
            attributes.ProductID == 0x0268) {

            PHIDP_PREPARSED_DATA preparsed = nullptr;

            if (HidD_GetPreparsedData(candidate, &preparsed)) {
                HIDP_CAPS caps{};

                if (HidP_GetCaps(preparsed, &caps) ==
                    HIDP_STATUS_SUCCESS) {
                    reportLength = caps.InputReportByteLength;
                }

                HidD_FreePreparsedData(preparsed);
            }

            if (reportLength > 0) {
                controller = candidate;
                break;
            }
        }

        CloseHandle(candidate);
    }

    SetupDiDestroyDeviceInfoList(devices);

    if (controller == INVALID_HANDLE_VALUE) {
        std::cerr << "DS3 controller not found.\n";
        return 1;
    }

    std::cout << "DS3 found!\n";
    std::cout << "Input report length: "
              << reportLength << " bytes\n";
    std::cout << "Laptop2Pad DS3 parser running.\n";
    std::cout << "Move sticks and press buttons.\n";
    std::cout << "Press Ctrl+C to stop.\n";

    std::vector<BYTE> report(reportLength);

    GamepadState previous{};
    bool firstReport = true;

    while (true) {
        DWORD bytesRead = 0;

        BOOL success = ReadFile(
            controller,
            report.data(),
            reportLength,
            &bytesRead,
            nullptr
        );

        if (!success) {
            std::cerr << "ReadFile failed. Error: "
                      << GetLastError() << "\n";
            break;
        }

        if (bytesRead < 20)
            continue;

        GamepadState current =
            decodeReport(report.data(), bytesRead);

        if (firstReport || !(current == previous)) {
            printState(current);
            previous = current;
            firstReport = false;
        }
    }

    CloseHandle(controller);
    return 0;
}
