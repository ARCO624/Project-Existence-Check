
#include <windows.h>
#include <setupapi.h>
#include <hidsdi.h>
#include <hidpi.h>

#include <iostream>
#include <iomanip>
#include <vector>

#pragma comment(lib, "setupapi.lib")
#pragma comment(lib, "hid.lib")

int main()
{
    GUID guid;
    HidD_GetHidGuid(&guid);

    HDEVINFO devices = SetupDiGetClassDevsW(
        &guid, nullptr, nullptr,
        DIGCF_PRESENT | DIGCF_DEVICEINTERFACE
    );

    if (devices == INVALID_HANDLE_VALUE)
    {
        std::cout << "Device enumeration failed.\n";
        return 1;
    }

    SP_DEVICE_INTERFACE_DATA interfaceData{};
    interfaceData.cbSize = sizeof(interfaceData);

    bool found = false;

    for (DWORD i = 0;
         SetupDiEnumDeviceInterfaces(
             devices, nullptr, &guid, i, &interfaceData);
         i++)
    {
        DWORD size = 0;

        SetupDiGetDeviceInterfaceDetailW(
            devices, &interfaceData, nullptr, 0,
            &size, nullptr
        );

        if (!size)
            continue;

        std::vector<BYTE> buffer(size);

        auto detail =
            reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*>(
                buffer.data());

        detail->cbSize =
            sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);

        if (!SetupDiGetDeviceInterfaceDetailW(
            devices, &interfaceData, detail,
            size, nullptr, nullptr))
            continue;

        HANDLE device = CreateFileW(
            detail->DevicePath,
            GENERIC_READ | GENERIC_WRITE,
            FILE_SHARE_READ | FILE_SHARE_WRITE,
            nullptr,
            OPEN_EXISTING,
            0,
            nullptr
        );

        if (device == INVALID_HANDLE_VALUE)
            continue;

        HIDD_ATTRIBUTES attr{};
        attr.Size = sizeof(attr);

        if (!HidD_GetAttributes(device, &attr) ||
            attr.VendorID != 0x054C ||
            attr.ProductID != 0x0268)
        {
            CloseHandle(device);
            continue;
        }

        found = true;

        PHIDP_PREPARSED_DATA preparsed = nullptr;

        if (!HidD_GetPreparsedData(device, &preparsed))
        {
            std::cout << "Could not get preparsed data.\n";
            CloseHandle(device);
            continue;
        }

        HIDP_CAPS caps{};

        if (HidP_GetCaps(preparsed, &caps)
            != HIDP_STATUS_SUCCESS)
        {
            std::cout << "Could not get HID capabilities.\n";
            HidD_FreePreparsedData(preparsed);
            CloseHandle(device);
            continue;
        }

        std::cout << "\n=== DS3 INPUT BUTTON CAPS ===\n";

        std::vector<HIDP_BUTTON_CAPS> buttons(
            caps.NumberInputButtonCaps);

        USHORT buttonCount = caps.NumberInputButtonCaps;

        if (buttonCount &&
            HidP_GetButtonCaps(
                HidP_Input, buttons.data(),
                &buttonCount, preparsed)
                == HIDP_STATUS_SUCCESS)
        {
            for (const auto& b : buttons)
            {
                std::cout
                    << "Page: 0x" << std::hex << b.UsagePage
                    << " | Report ID: 0x"
                    << static_cast<int>(b.ReportID)
                    << std::dec;

                if (b.IsRange)
                {
                    std::cout
                        << " | Usage range: "
                        << b.Range.UsageMin
                        << "-" << b.Range.UsageMax;
                }
                else
                {
                    std::cout
                        << " | Usage: "
                        << b.NotRange.Usage;
                }

                std::cout << "\n";
            }
        }

        std::cout << "\n=== DS3 INPUT VALUE CAPS ===\n";

        std::vector<HIDP_VALUE_CAPS> values(
            caps.NumberInputValueCaps);

        USHORT valueCount = caps.NumberInputValueCaps;

        if (valueCount &&
            HidP_GetValueCaps(
                HidP_Input, values.data(),
                &valueCount, preparsed)
                == HIDP_STATUS_SUCCESS)
        {
            for (const auto& v : values)
            {
                std::cout
                    << "Page: 0x" << std::hex << v.UsagePage
                    << " | Report ID: 0x"
                    << static_cast<int>(v.ReportID)
                    << std::dec;

                if (v.IsRange)
                {
                    std::cout
                        << " | Usage range: "
                        << v.Range.UsageMin
                        << "-" << v.Range.UsageMax;
                }
                else
                {
                    std::cout
                        << " | Usage: "
                        << v.NotRange.Usage;
                }

                std::cout
                    << " | Bits: " << v.BitSize
                    << " | Logical range: "
                    << v.LogicalMin
                    << "-" << v.LogicalMax
                    << " | Link: " << v.LinkCollection
                    << "\n";
            }
        }

        HidD_FreePreparsedData(preparsed);
        CloseHandle(device);
    }

    SetupDiDestroyDeviceInfoList(devices);

    if (!found)
        std::cout << "DS3 HID interface not found.\n";

    return 0;
}
