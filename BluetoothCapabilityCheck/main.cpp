#include <windows.h>

#include <setupapi.h>

#include <hidsdi.h>



#include <winrt/Windows.Foundation.h>

#include <winrt/Windows.Foundation.Collections.h>

#include <winrt/Windows.Storage.Streams.h>

#include <winrt/Windows.Devices.Bluetooth.h>

#include <winrt/Windows.Devices.Bluetooth.GenericAttributeProfile.h>



#include <iostream>

#include <cstdint>

#include <initializer_list>

#include <string>

#include <thread>

#include <chrono>

#include <array>

#include <vector>

#include <algorithm>



#pragma comment(lib, "windowsapp.lib")

#pragma comment(lib, "setupapi.lib")

#pragma comment(lib, "hid.lib")



using namespace winrt;

using namespace Windows::Devices::Bluetooth;

using namespace Windows::Devices::Bluetooth::GenericAttributeProfile;

using namespace Windows::Storage::Streams;



// ------------------------------------------------------------

// BUFFER HELPERS

// ------------------------------------------------------------



IBuffer MakeBuffer(std::initializer_list<uint8_t> bytes)

{

    DataWriter writer;



    writer.WriteBytes(array_view<uint8_t const>{

        bytes.begin(), bytes.end()

    });



    return writer.DetachBuffer();

}



IBuffer MakeBuffer(const std::array<uint8_t, 9>& bytes)

{

    DataWriter writer;



    writer.WriteBytes(array_view<uint8_t const>{

        bytes.data(), bytes.data() + bytes.size()

    });



    return writer.DetachBuffer();

}



guid BluetoothUuid(uint32_t value)

{

    return guid{

        value, 0x0000, 0x1000,

        {0x80, 0x00, 0x00, 0x80,

         0x5F, 0x9B, 0x34, 0xFB}

    };

}



// ------------------------------------------------------------

// BLE CHARACTERISTICS

// ------------------------------------------------------------



void CreateReadCharacteristic(

    GattServiceProvider provider,

    guid uuid,

    IBuffer value)

{

    GattLocalCharacteristicParameters parameters;



    parameters.CharacteristicProperties(

        GattCharacteristicProperties::Read

    );



    parameters.ReadProtectionLevel(

        GattProtectionLevel::Plain

    );



    parameters.StaticValue(value);



    auto result = provider.Service()

        .CreateCharacteristicAsync(uuid, parameters).get();



    if (result.Error() != BluetoothError::Success)

        throw hresult_error(E_FAIL);

}



fire_and_forget HandleWrite(

    GattLocalCharacteristic const&,

    GattWriteRequestedEventArgs args,

    std::wstring label)

{

    auto deferral = args.GetDeferral();



    try

    {

        auto request = co_await args.GetRequestAsync();



        if (request)

        {

            auto reader = DataReader::FromBuffer(request.Value());



            if (reader.UnconsumedBufferLength() > 0)

            {

                uint8_t value = reader.ReadByte();



                std::wcout

                    << L"\n[HID] "

                    << label

                    << L" write: "

                    << static_cast<int>(value)

                    << L"\n";

            }



            if (request.Option() == GattWriteOption::WriteWithResponse)

                request.Respond();

        }

    }

    catch (...)

    {

        std::wcerr << L"\n[HID] Write handling failed.\n";

    }



    deferral.Complete();

}



GattLocalCharacteristic CreateWriteCharacteristic(

    GattServiceProvider provider,

    guid uuid,

    GattCharacteristicProperties properties,

    IBuffer initialValue,

    std::wstring label)

{

    GattLocalCharacteristicParameters parameters;



    parameters.CharacteristicProperties(properties);

    parameters.ReadProtectionLevel(GattProtectionLevel::Plain);

    parameters.WriteProtectionLevel(GattProtectionLevel::Plain);

    parameters.StaticValue(initialValue);



    auto result = provider.Service()

        .CreateCharacteristicAsync(uuid, parameters).get();



    if (result.Error() != BluetoothError::Success)

        throw hresult_error(E_FAIL);



    auto characteristic = result.Characteristic();



    characteristic.WriteRequested(

        [label](GattLocalCharacteristic const& sender,

                GattWriteRequestedEventArgs const& args)

        {

            HandleWrite(sender, args, label);

        }

    );



    return characteristic;

}



// ------------------------------------------------------------

// DS3 INPUT STATE

// ------------------------------------------------------------



struct GamepadState
{
    // Button order: Cross, Circle, Square, Triangle, L1, R1, L2, R2,
    // Select, Start, L3, R3, PS.
    uint32_t buttons = 0;
    uint8_t hat = 8; // 0..7 directions; 8 = neutral.

    int8_t lx = 0;
    int8_t ly = 0;
    int8_t rx = 0;
    int8_t ry = 0;
    uint8_t l2Pressure = 0;
    uint8_t r2Pressure = 0;

    bool operator==(const GamepadState& other) const
    {
        return buttons == other.buttons && hat == other.hat &&
               lx == other.lx && ly == other.ly &&
               rx == other.rx && ry == other.ry &&
               l2Pressure == other.l2Pressure &&
               r2Pressure == other.r2Pressure;
    }
};



int8_t ConvertAxis(uint8_t value)

{

    int result = static_cast<int>(value) - 128;



    result = std::clamp(result, -127, 127);



    return static_cast<int8_t>(result);

}



// ------------------------------------------------------------

// FIND DS3 HID DEVICE

// ------------------------------------------------------------



HANDLE FindDS3()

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

        return INVALID_HANDLE_VALUE;



    HANDLE foundDevice = INVALID_HANDLE_VALUE;



    for (DWORD index = 0; ; ++index)

    {

        SP_DEVICE_INTERFACE_DATA interfaceData{};

        interfaceData.cbSize = sizeof(interfaceData);



        if (!SetupDiEnumDeviceInterfaces(

            devices,

            nullptr,

            &hidGuid,

            index,

            &interfaceData))

        {

            break;

        }



        DWORD requiredSize = 0;



        SetupDiGetDeviceInterfaceDetailW(

            devices,

            &interfaceData,

            nullptr,

            0,

            &requiredSize,

            nullptr

        );



        if (requiredSize == 0)

            continue;



        std::vector<uint8_t> buffer(requiredSize);



        auto detail =

            reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*>(

                buffer.data()

            );



        detail->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);



        if (!SetupDiGetDeviceInterfaceDetailW(

            devices,

            &interfaceData,

            detail,

            requiredSize,

            nullptr,

            nullptr))

        {

            continue;

        }



        HANDLE device = CreateFileW(

            detail->DevicePath,

            GENERIC_READ,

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



        if (HidD_GetAttributes(device, &attributes))

        {

            if (attributes.VendorID == 0x054C &&

                attributes.ProductID == 0x0268)

            {

                foundDevice = device;

                break;

            }

        }



        CloseHandle(device);

    }



    SetupDiDestroyDeviceInfoList(devices);



    return foundDevice;

}



// ------------------------------------------------------------

// PARSE DS3 REPORT

// ------------------------------------------------------------



bool ParseDS3Report(

    const uint8_t* report,

    DWORD length,

    GamepadState& state)

{

    if (length < 20 || report[0] != 0x01)

        return false;



    state = {};



    // Face buttons: byte 5.
    const uint8_t face = report[5];

    if (face & 0x40) state.buttons |= 1u << 0;  // Cross
    if (face & 0x20) state.buttons |= 1u << 1;  // Circle
    if (face & 0x80) state.buttons |= 1u << 3;  // Square
    if (face & 0x10) state.buttons |= 1u << 4;  // Triangle

    // Other controls: byte 6.
    const uint8_t controls = report[6];

    if (controls & 0x40) state.buttons |= 1u << 6;  // L1
    if (controls & 0x80) state.buttons |= 1u << 7;  // R1
    if (controls & 0x10) state.buttons |= 1u << 8;  // L2
    if (controls & 0x20) state.buttons |= 1u << 9;  // R2
    if (controls & 0x02) state.buttons |= 1u << 10; // L3
    if (controls & 0x04) state.buttons |= 1u << 11; // R3
    if (controls & 0x08) state.buttons |= 1u << 12; // Start
    if (controls & 0x01) state.buttons |= 1u << 13; // Select

    // DS3 hat: 0..7 directions, 8 means neutral.
    const uint8_t rawHat = report[5] & 0x0F;
    state.hat = (rawHat <= 7) ? rawHat : 8;

    // PS button: byte 7.
    if (report[7] & 0x01)
        state.buttons |= 1u << 14; // PS

    // Analog sticks

    state.lx = ConvertAxis(report[1]);

    state.ly = ConvertAxis(report[2]);



    state.rx = ConvertAxis(report[3]);

    state.ry = ConvertAxis(report[4]);



    // Analog trigger pressure

    state.l2Pressure = report[8];

    state.r2Pressure = report[9];



    return true;

}



// ------------------------------------------------------------

// PRINT INPUT STATE

// ------------------------------------------------------------



void PrintState(const GamepadState& state)
{
    static const wchar_t* names[] = {
        L"Cross", L"Circle", L"Square", L"Triangle",
        L"L1", L"R1", L"L2", L"R2",
        L"Select", L"Start", L"L3", L"R3", L"PS"
    };

    std::wcout << L"\n[INPUT] Buttons: ";
    bool any = false;

    for (int i = 0; i < 13; ++i)
    {
        if (state.buttons & (1u << i))
        {
            if (any) std::wcout << L", ";
            std::wcout << names[i];
            any = true;
        }
    }

    if (!any)
        std::wcout << L"None";

    static const wchar_t* hatNames[] = {
        L"Up", L"Up-Right", L"Right", L"Down-Right",
        L"Down", L"Down-Left", L"Left", L"Up-Left", L"Neutral"
    };

    std::wcout
        << L"\nD-pad: " << hatNames[state.hat]
        << L"\nLeft stick:  X=" << static_cast<int>(state.lx)
        << L" Y=" << static_cast<int>(state.ly)
        << L"\nRight stick: X=" << static_cast<int>(state.rx)
        << L" Y=" << static_cast<int>(state.ry)
        << L"\nL2 pressure: " << static_cast<int>(state.l2Pressure)
        << L" | R2 pressure: " << static_cast<int>(state.r2Pressure)
        << L"\n";
}


std::array<uint8_t, 9> BuildHIDReport(const GamepadState& state)
{
    const uint16_t buttonBits =
        static_cast<uint16_t>(state.buttons & 0x7FFF);

    return {
        static_cast<uint8_t>(buttonBits & 0xFF),
        static_cast<uint8_t>((buttonBits >> 8) & 0x7F),
        static_cast<uint8_t>(state.hat & 0x0F),
        static_cast<uint8_t>(state.lx),
        static_cast<uint8_t>(state.ly),
        static_cast<uint8_t>(state.rx),
        static_cast<uint8_t>(state.ry),
        state.l2Pressure,
        state.r2Pressure
    };
}


// ------------------------------------------------------------

// MAIN

// ------------------------------------------------------------



int main()

{

    init_apartment();



    HANDLE ds3 = INVALID_HANDLE_VALUE;



    try

    {

        std::wcout << L"Laptop2Pad - DS3 Bluetooth HID Mode\n\n";



        // Find the physical DS3 controller

        std::wcout << L"Searching for DS3 HID device...\n";



        ds3 = FindDS3();



        if (ds3 == INVALID_HANDLE_VALUE)

        {

            std::wcerr

                << L"DS3 not found!\n"

                << L"Check DsHidMini and make sure the controller uses SDF mode.\n";



            return 1;

        }



        std::wcout << L"DS3 found!\n";



        // BLE UUIDs

        auto hidService = BluetoothUuid(0x1812);

        auto hidInformation = BluetoothUuid(0x2A4A);

        auto reportMapUuid = BluetoothUuid(0x2A4B);

        auto controlPointUuid = BluetoothUuid(0x2A4C);

        auto reportUuid = BluetoothUuid(0x2A4D);

        auto protocolModeUuid = BluetoothUuid(0x2A4E);

        auto reportReferenceUuid = BluetoothUuid(0x2908);



        // Create HID service

        std::wcout << L"Creating HID service...\n";



        auto result =

            GattServiceProvider::CreateAsync(hidService).get();



        if (result.Error() != BluetoothError::Success)

        {

            std::wcerr << L"HID service creation failed.\n";

            CloseHandle(ds3);

            return 1;

        }



        auto provider = result.ServiceProvider();



        // HID Information

        CreateReadCharacteristic(

            provider,

            hidInformation,

            MakeBuffer({0x11, 0x01, 0x00, 0x02})

        );



        // Gamepad Report Map

        //

        // Report ID: 1

        // 17 buttons

        // 7 padding bits

        // 4 axes: X, Y, Rx, Ry

        // 2 triggers: Z, Rz



        auto gamepadMap = MakeBuffer({
            0x05, 0x01,       // Usage Page (Generic Desktop)
            0x09, 0x05,       // Usage (Game Pad)
            0xA1, 0x01,       // Collection (Application)
            0x85, 0x01,       // Report ID 1

            // Buttons 1..15 in Android HID usage order.
            0x05, 0x09,
            0x19, 0x01,
            0x29, 0x0F,
            0x15, 0x00,
            0x25, 0x01,
            0x75, 0x01,
            0x95, 0x0F,
            0x81, 0x02,

            // One padding bit to complete two button bytes.
            0x75, 0x01,
            0x95, 0x01,
            0x81, 0x03,

            // D-pad as a real HID hat switch.
            0x05, 0x01,
            0x09, 0x39,
            0x15, 0x00,
            0x25, 0x07,
            0x35, 0x00,
            0x46, 0x3B, 0x01,
            0x65, 0x14,
            0x75, 0x04,
            0x95, 0x01,
            0x81, 0x42,

            // Four padding bits to complete the hat byte.
            0x75, 0x04,
            0x95, 0x01,
            0x81, 0x03,

            // Reset hat-switch physical units before defining axes.
            0x65, 0x00,
            0x35, 0x00,
            0x45, 0x00,

            // Left and right stick axes: X, Y, Rx, Ry.
            0x09, 0x30,
            0x09, 0x31,
            0x09, 0x33,
            0x09, 0x34,
            0x15, 0x81,
            0x25, 0x7F,
            0x75, 0x08,
            0x95, 0x04,
            0x81, 0x02,

            // Analog triggers: Z and Rz, range 0..255.
            0x09, 0x32,
            0x09, 0x35,
            0x15, 0x00,
            0x26, 0xFF, 0x00,
            0x75, 0x08,
            0x95, 0x02,
            0x81, 0x02,

            0xC0
        });



        CreateReadCharacteristic(

            provider,

            reportMapUuid,

            gamepadMap

        );



        // HID Control Point

        CreateWriteCharacteristic(

            provider,

            controlPointUuid,

            GattCharacteristicProperties::WriteWithoutResponse,

            MakeBuffer({0x00}),

            L"HID Control Point"

        );



        // Protocol Mode

        CreateWriteCharacteristic(

            provider,

            protocolModeUuid,

            GattCharacteristicProperties::Read |

            GattCharacteristicProperties::WriteWithoutResponse,

            MakeBuffer({0x01}),

            L"Protocol Mode"

        );



        // HID Input Report

        GattLocalCharacteristicParameters reportParameters;



        reportParameters.CharacteristicProperties(

            GattCharacteristicProperties::Read |

            GattCharacteristicProperties::Notify

        );



        reportParameters.ReadProtectionLevel(

            GattProtectionLevel::Plain

        );



        reportParameters.StaticValue(

            MakeBuffer({

                0x00, 0x00, 0x00,

                0x00, 0x00, 0x00, 0x00,

                0x00, 0x00

            })

        );



        auto reportResult = provider.Service()

            .CreateCharacteristicAsync(

                reportUuid,

                reportParameters

            ).get();



        if (reportResult.Error() != BluetoothError::Success)

            throw hresult_error(E_FAIL);



        auto inputReport = reportResult.Characteristic();



        // Report Reference: ID 1, Input Report

        GattLocalDescriptorParameters descriptorParameters;



        descriptorParameters.ReadProtectionLevel(

            GattProtectionLevel::Plain

        );



        descriptorParameters.StaticValue(

            MakeBuffer({0x01, 0x01})

        );



        auto descriptorResult =

            inputReport.CreateDescriptorAsync(

                reportReferenceUuid,

                descriptorParameters

            ).get();



        if (descriptorResult.Error() != BluetoothError::Success)

            throw hresult_error(E_FAIL);



        // Detect phone subscription

        inputReport.SubscribedClientsChanged(

            [](GattLocalCharacteristic const& sender,

               Windows::Foundation::IInspectable const&)

            {

                auto clients = sender.SubscribedClients();



                std::wcout

                    << L"\n[BLE] Subscriber count: "

                    << clients.Size()

                    << L"\n";

            }

        );



        // Start advertising

        GattServiceProviderAdvertisingParameters advertising;



        advertising.IsDiscoverable(true);

        advertising.IsConnectable(true);



        provider.StartAdvertising(advertising);



        std::wcout << L"\nHID service advertising.\n";

        std::wcout << L"Connect your Samsung over Bluetooth.\n";

        std::wcout << L"DS3 HID device is ready.\n";



        std::wcout << L"\nPress ENTER after the phone connects.\n";



        std::wstring input;

        std::getline(std::wcin, input);



        auto clients = inputReport.SubscribedClients();



        std::wcout

            << L"\nFinal subscriber count: "

            << clients.Size()

            << L"\n";



        if (clients.Size() == 0)

        {

            std::wcout << L"No phone subscriber detected.\n";

        }

        else

        {

            std::wcout << L"\nLaptop2Pad live mode started!\n";

            std::wcout << L"Reading DS3 HID reports...\n";

            std::wcout << L"Sending input to Android.\n";

            std::wcout << L"Press Ctrl+C to stop.\n\n";



            std::array<uint8_t, 39> rawReport{};



            std::array<uint8_t, 9> previous{};

            bool firstReport = true;



            GamepadState previousState{};

            bool firstState = true;



            while (true)

            {

                DWORD bytesRead = 0;



                BOOL success = ReadFile(

                    ds3,

                    rawReport.data(),

                    static_cast<DWORD>(rawReport.size()),

                    &bytesRead,

                    nullptr

                );



                if (!success)

                {

                    std::wcerr

                        << L"\n[INPUT] ReadFile failed. Error: "

                        << GetLastError()

                        << L"\n";



                    break;

                }



                GamepadState state{};



                if (!ParseDS3Report(

                    rawReport.data(),

                    bytesRead,

                    state))

                {

                    continue;

                }



                if (firstState || !(state == previousState))

                {

                    PrintState(state);



                    previousState = state;

                    firstState = false;

                }



                auto current = BuildHIDReport(state);



                // Send only when the report changes

                if (firstReport || current != previous)

                {

                    auto report = MakeBuffer(current);



                    inputReport.NotifyValueAsync(report).get();



                    previous = current;

                    firstReport = false;

                }

            }

        }



        provider.StopAdvertising();

        CloseHandle(ds3);

    }

    catch (hresult_error const& error)

    {

        std::wcerr << L"\nWindows error: "

                   << error.message().c_str() << L"\n";



        std::wcerr << L"Code: 0x"

                   << std::hex

                   << static_cast<unsigned long>(error.code())

                   << L"\n";



        if (ds3 != INVALID_HANDLE_VALUE)

            CloseHandle(ds3);



        return 1;

    }

    catch (...)

    {

        std::wcerr << L"\nUnexpected error occurred.\n";



        if (ds3 != INVALID_HANDLE_VALUE)

            CloseHandle(ds3);



        return 1;

    }



    return 0;

}