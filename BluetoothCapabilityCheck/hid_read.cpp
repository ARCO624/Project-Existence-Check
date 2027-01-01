
#include <windows.h>
#include <setupapi.h>
#include <hidsdi.h>
#include <hidpi.h>

#include <iostream>
#include <iomanip>
#include <vector>
#include <algorithm>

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
        std::cout << "HID enumeration failed.\n";
        return 1;
    }

    HANDLE controller = INVALID_HANDLE_VALUE;
    DWORD reportLength = 0;

    SP_DEVICE_INTERFACE_DATA interfaceData{};
    interfaceData.cbSize = sizeof(interfaceData);

    for (DWORD i = 0;
         SetupDiEnumDeviceInterfaces(
             devices, nullptr, &guid, i, &interfaceData);
         i++)
    {
        DWORD size = 0;

        SetupDiGetDeviceInterfaceDetailW(
            devices, &interfaceData, nullptr,
            0, &size, nullptr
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

        HANDLE h = CreateFileW(
            detail->DevicePath,
            GENERIC_READ,
            FILE_SHARE_READ | FILE_SHARE_WRITE,
            nullptr,
            OPEN_EXISTING,
            0,
            nullptr
        );

        if (h == INVALID_HANDLE_VALUE)
            continue;

        HIDD_ATTRIBUTES attr{};
        attr.Size = sizeof(attr);

        if (HidD_GetAttributes(h, &attr) &&
            attr.VendorID == 0x054C &&
            attr.ProductID == 0x0268)
        {
            PHIDP_PREPARSED_DATA preparsed = nullptr;

            if (HidD_GetPreparsedData(h, &preparsed))
            {
                HIDP_CAPS caps{};

                if (HidP_GetCaps(preparsed, &caps)
                    == HIDP_STATUS_SUCCESS)
                {
                    reportLength = caps.InputReportByteLength;
                }

                HidD_FreePreparsedData(preparsed);
            }

            controller = h;
            break;
        }

        CloseHandle(h);
    }

    SetupDiDestroyDeviceInfoList(devices);

    if (controller == INVALID_HANDLE_VALUE)
    {
        std::cout << "DS3 HID interface not found.\n";
        return 1;
    }

    std::cout << "DS3 found!\n";
    std::cout << "Input report length: "
              << reportLength << " bytes\n";

    if (reportLength == 0)
    {
        CloseHandle(controller);
        return 1;
    }

    std::vector<BYTE> report(reportLength);
    std::vector<BYTE> previous(reportLength, 0xFF);

    std::cout << "\nMove the sticks and press buttons.\n";
    std::cout << "Only changed reports will be displayed.\n";
    std::cout << "Press Ctrl+C to stop.\n\n";

    while (true)
    {
        DWORD bytesRead = 0;

        BOOL success = ReadFile(
            controller,
            report.data(),
            reportLength,
            &bytesRead,
            nullptr
        );

        if (!success)
        {
            std::cout << "\nReadFile failed. Error: "
                      << GetLastError() << "\n";
            break;
        }

        if (bytesRead == 0)
            continue;

        if (!std::equal(
            report.begin(),
            report.begin() + bytesRead,
            previous.begin()))
        {
            std::cout << "Report ID: 0x"
                      << std::hex
                      << static_cast<int>(report[0])
                      << " | ";

            for (DWORD i = 0; i < bytesRead; i++)
            {
                std::cout << std::setw(2)
                          << std::setfill('0')
                          << static_cast<int>(report[i])
                          << " ";
            }

            std::cout << std::dec << "\n";

            previous = report;
        }
    }

    CloseHandle(controller);
    return 0;
}
