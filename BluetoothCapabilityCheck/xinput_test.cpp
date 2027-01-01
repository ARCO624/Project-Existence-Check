
#include <windows.h>
#include <Xinput.h>
#include <iostream>
#include <thread>
#include <chrono>

#pragma comment(lib, "xinput9_1_0.lib")

int main()
{
    std::cout << "Laptop2Pad - XInput Test\n";

    while (true)
    {
        XINPUT_STATE state{};

        for (DWORD i = 0; i < 4; i++)
        {
            if (XInputGetState(i, &state) == ERROR_SUCCESS)
            {
                std::cout
                    << "\rController " << i
                    << " | Buttons: " << state.Gamepad.wButtons
                    << " | LX: " << state.Gamepad.sThumbLX
                    << " | LY: " << state.Gamepad.sThumbLY
                    << "       " << std::flush;
                break;
            }
        }

        std::this_thread::sleep_for(
            std::chrono::milliseconds(30)
        );
    }
}
