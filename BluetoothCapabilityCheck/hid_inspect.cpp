
#include <windows.h>
#include <setupapi.h>
#include <hidsdi.h>
#include <hidpi.h>

#include <iostream>
#include <iomanip>
#include <vector>
#include <string>

#pragma comment(lib, "setupapi.lib")
#pragma comment(lib, "hid.lib")

int main()
{
    GUID hidGuid;
    HidD_GetHidGuid(&hidGuid);

    HDEVINFO devices = SetupDiGetClassDevsW(
        &hidGuid,
        nullptr,
        nullptr,
        DIGCF_PRESENT | DIGCF_DEVICEINTERFACE
    );

    if (devices == INVALID_HANDLE_VALUE)
    {
        std::cout << "Failed to enumerate HID devices.\n";
        return 1;
    }

    SP_DEVICE_INTERFACE_DATA interfaceData{};
    interfaceData.cbSize = sizeof(interfaceData);

    int index = 0;
    int found = 0;

    while (SetupDiEnumDeviceInterfaces(
        devices, nullptr, &hidGuid, index++, &interfaceData))
    {
        DWORD requiredSize = 0;

        SetupDiGetDeviceInterfaceDetailW(
            devices, &interfaceData, nullptr, 0,
            &requiredSize, nullptr
        );

        if (requiredSize == 0)
            continue;

        std::vector<BYTE> buffer(requiredSize);

        auto detail =
            reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*>(
                buffer.data()
            );

        detail->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);

        if (!SetupDiGetDeviceInterfaceDetailW(
            devices, &interfaceData, detail,
            requiredSize, nullptr, nullptr))
        {
            continue;
        }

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

        HIDD_ATTRIBUTES attributes{};
        attributes.Size = sizeof(attributes);

        if (!HidD_GetAttributes(device, &attributes))
        {
            CloseHandle(device);
            continue;
        }

        if (attributes.VendorID == 0x054C &&
            attributes.ProductID == 0x0268)
        {
            found++;

            std::cout << "\n========== DS3 HID INTERFACE ==========\n";

            std::cout << "Vendor ID: 0x"
                      << std::hex << attributes.VendorID << "\n";

            std::cout << "Product ID: 0x"
                      << attributes.ProductID << "\n";

            std::cout << "Revision: 0x"
                      << attributes.VersionNumber << std::dec << "\n";

            PHIDP_PREPARSED_DATA preparsed = nullptr;

            if (HidD_GetPreparsedData(device, &preparsed))
            {
                HIDP_CAPS caps{};

                NTSTATUS status = HidP_GetCaps(
                    preparsed, &caps
                );

                if (status == HIDP_STATUS_SUCCESS)
                {
                    std::cout << "\n--- HID CAPABILITIES ---\n";

                    std::cout << "Usage Page: 0x"
                              << std::hex << caps.UsagePage << "\n";

                    std::cout << "Usage: 0x"
                              << caps.Usage << std::dec << "\n";

                    std::cout << "Input report bytes: "
                              << caps.InputReportByteLength << "\n";

                    std::cout << "Output report bytes: "
                              << caps.OutputReportByteLength << "\n";

                    std::cout << "Feature report bytes: "
                              << caps.FeatureReportByteLength << "\n";

                    std::cout << "Input button caps: "
                              << caps.NumberInputButtonCaps << "\n";

                    std::cout << "Input value caps: "
                              << caps.NumberInputValueCaps << "\n";

                    std::cout << "Input data indices: "
                              << caps.NumberInputDataIndices << "\n";
                }
                else
                {
                    std::cout << "HidP_GetCaps failed. Status: 0x"
                              << std::hex << status << std::dec << "\n";
                }

                HidD_FreePreparsedData(preparsed);
            }
            else
            {
                std::cout << "Could not retrieve preparsed data.\n";
            }

            std::cout << "\nDevice path:\n";
            std::wcout << detail->DevicePath << L"\n";

            std::cout << "=======================================\n";

        }

        CloseHandle(device);
    }

    SetupDiDestroyDeviceInfoList(devices);

    if (found == 0)
        std::cout << "No matching DS3 HID interfaces found.\n";
    else
        std::cout << "\nMatching interfaces found: " << found << "\n";

    return 0;
}
