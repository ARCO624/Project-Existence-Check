
#define DIRECTINPUT_VERSION 0x0800

#include <windows.h>
#include <dinput.h>
#include <iostream>
#include <iomanip>
#include <thread>
#include <chrono>

#pragma comment(lib, "dinput8.lib")
#pragma comment(lib, "dxguid.lib")

int main()
{
    IDirectInput8* di = nullptr;
    IDirectInputDevice8* device = nullptr;

    HRESULT hr = DirectInput8Create(
        GetModuleHandle(nullptr),
        DIRECTINPUT_VERSION,
        IID_IDirectInput8,
        (void**)&di,
        nullptr
    );

    if (FAILED(hr)) {
        std::cout << "DirectInput initialization failed.\n";
        return 1;
    }

    DIDEVICEINSTANCE instance{};
    instance.dwSize = sizeof(instance);

    struct SearchData {
        IDirectInput8* di;
        IDirectInputDevice8** device;
    } search{di, &device};

    auto callback = [](const DIDEVICEINSTANCE* info, VOID* context)
        -> BOOL
    {
        auto data = static_cast<SearchData*>(context);

        HRESULT result = data->di->CreateDevice(
            info->guidInstance, data->device, nullptr);

        if (SUCCEEDED(result)) {
            std::wcout << L"Using: "
                       << info->tszProductName << L"\n";
            return DIENUM_STOP;
        }

        return DIENUM_CONTINUE;
    };

    di->EnumDevices(
        DI8DEVCLASS_GAMECTRL,
        callback,
        &search,
        DIEDFL_ATTACHEDONLY
    );

    if (!device) {
        std::cout << "No controller found.\n";
        di->Release();
        return 1;
    }

    hr = device->SetDataFormat(&c_dfDIJoystick2);

    if (FAILED(hr)) {
        std::cout << "Data format failed.\n";
        return 1;
    }

    hr = device->SetCooperativeLevel(
        GetConsoleWindow(),
        DISCL_BACKGROUND | DISCL_NONEXCLUSIVE
    );

    if (FAILED(hr)) {
        std::cout << "Cooperative level failed.\n";
        return 1;
    }

    hr = device->Acquire();

    std::cout << "Acquire: 0x"
              << std::hex << hr << std::dec << "\n";

    std::cout << "\nMove each stick and press each trigger.\n";
    std::cout << "Ctrl+C to stop.\n\n";

    DIJOYSTATE2 state{};

    while (true) {
        hr = device->Poll();

        if (FAILED(hr)) {
            device->Acquire();
        }

        hr = device->GetDeviceState(
            sizeof(state), &state);

        if (SUCCEEDED(hr)) {
            std::cout
                << "\rX: " << std::setw(5) << state.lX
                << " | Y: " << std::setw(5) << state.lY
                << " | Z: " << std::setw(5) << state.lZ
                << " | RX: " << std::setw(5) << state.lRx
                << " | RY: " << std::setw(5) << state.lRy
                << " | RZ: " << std::setw(5) << state.lRz
                << " | Buttons: ";

            bool any = false;

            for (int i = 0; i < 16; i++) {
                if (state.rgbButtons[i] & 0x80) {
                    std::cout << i << " ";
                    any = true;
                }
            }

            if (!any)
                std::cout << "None";

            std::cout << " | POV: ";

            for (int i = 0; i < 4; i++) {
                if (state.rgdwPOV[i] == 0xFFFFFFFF)
                    std::cout << "- ";
                else
                    std::cout << state.rgdwPOV[i] << " ";
            }

            std::cout << "       " << std::flush;
        }
        else {
            std::cout << "\nRead error: 0x"
                      << std::hex << hr << std::dec << "\n";
        }

        std::this_thread::sleep_for(
            std::chrono::milliseconds(20));
    }

    return 0;
}
